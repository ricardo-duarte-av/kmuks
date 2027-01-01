// SPDX-License-Identifier: GPL-3.0-or-later
//
// GomuksConnection against a tiny fake gomuks (HTTP/1.1 over QTcpServer).
#include "core/GomuksConnection.h"
#include "core/Session.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUrlQuery>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
struct Request {
    QByteArray method;
    QUrl url;
    QHash<QByteArray, QByteArray> headers;
};

class FakeGomuks : public QObject
{
    Q_OBJECT
public:
    QString password = u"secret"_s;
    QByteArray validToken = "tok1";
    int authCount = 0;
    QList<Request> sseRequests;
    QList<Request> pings;
    /** Answer acks as a gomuks that restarted since the stream opened. */
    bool restarted = false;
    QPointer<QTcpSocket> stream;
    /** Lines sent right after a stream opens. */
    QList<QByteArray> greeting;

    FakeGomuks()
    {
        server.listen(QHostAddress::LocalHost);
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onData(socket); });
            }
        });
    }

    QUrl url() const
    {
        return QUrl(u"http://127.0.0.1:%1"_s.arg(server.serverPort()));
    }

    void send(const QByteArray &line)
    {
        stream->write(line + "\n");
        stream->flush();
    }

    void closeStream()
    {
        stream->disconnectFromHost();
    }

Q_SIGNALS:
    void streamOpened();

private:
    void onData(QTcpSocket *socket)
    {
        QByteArray &buffer = buffers[socket];
        buffer += socket->readAll();
        const qsizetype end = buffer.indexOf("\r\n\r\n");
        if (end < 0) {
            return;
        }
        const QList<QByteArray> lines = buffer.left(end).split('\n');
        buffer.clear();
        Request request;
        const QList<QByteArray> first = lines.first().trimmed().split(' ');
        request.method = first.value(0);
        request.url = QUrl(QString::fromLatin1(first.value(1)));
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const qsizetype colon = lines[i].indexOf(':');
            if (colon > 0) {
                request.headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
            }
        }
        const QString path = request.url.path();
        const bool cookieOk = request.headers.value("cookie") == "gomuks_auth=" + validToken;

        if (path == u"/_gomuks/auth"_s) {
            ++authCount;
            const QByteArray expected = "Basic " + QByteArray("alice:" + password.toUtf8()).toBase64();
            if (request.headers.value("authorization") == expected) {
                reply(socket, 200, R"({"token":")" + validToken + R"("})");
            } else {
                reply(socket, 401, "Incorrect basic auth credentials");
            }
        } else if (path == u"/_gomuks/sse"_s) {
            if (!cookieOk) {
                reply(socket, 401, R"({"errcode":"FI.MAU.GOMUKS.INVALID_COOKIE"})");
                return;
            }
            sseRequests.append(request);
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/jsonl\r\nConnection: close\r\n\r\n");
            stream = socket;
            for (const QByteArray &line : std::as_const(greeting)) {
                send(line);
            }
            Q_EMIT streamOpened();
        } else if (path == u"/_gomuks/sse/ping"_s) {
            pings.append(request);
            if (restarted) {
                reply(socket, 400, R"({"errcode":"M_BAD_STATE","error":"Run ID mismatch"})");
            } else {
                reply(socket, 200, "{}");
            }
        } else {
            reply(socket, 404, "{}");
        }
    }

    static void reply(QTcpSocket *socket, int status, const QByteArray &body)
    {
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size())
                      + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    QTcpServer server;
    QHash<QTcpSocket *, QByteArray> buffers;
};

const QByteArray RunId = R"({"command":"run_id","request_id":0,"data":{"run_id":"77","listener_id":5}})";
const QByteArray Init = R"({"command":"init_complete","request_id":0,"data":{}})";

ConnectionStatus::State lastState(const QSignalSpy &spy)
{
    return spy.isEmpty() ? ConnectionStatus::Idle : spy.last().first().value<ConnectionStatus>().state;
}
}

class ConnectionTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void goesLiveAndDeliversFrames()
    {
        FakeGomuks gomuks;
        gomuks.greeting = {RunId, "null", Init};
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"secret"_s});
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        QSignalSpy frames(&connection, &GomuksConnection::framesReceived);
        connection.start();

        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);
        QStringList commands;
        for (const auto &args : frames) {
            for (const Frame &frame : args.first().value<QList<Frame>>()) {
                commands.append(frame.command);
            }
        }
        QCOMPARE(commands, (QStringList{u"run_id"_s, u"init_complete"_s}));
        QCOMPARE(gomuks.authCount, 1);
        // First connection: nothing to resume from.
        QVERIFY(gomuks.sseRequests.first().url.query().isEmpty());
        QCOMPARE(gomuks.sseRequests.first().headers.value("accept"), "application/jsonl");
    }

    void resumesAfterDrop()
    {
        FakeGomuks gomuks;
        gomuks.greeting = {RunId, Init};
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"secret"_s});
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        connection.start();
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);

        gomuks.send(R"({"command":"typing","request_id":-9,"data":{"room_id":"!r:x","user_ids":[]}})");
        connection.setCatchupTimestamp(1234);
        QTest::qWait(100);
        gomuks.closeStream();

        QTRY_VERIFY(gomuks.sseRequests.size() == 2);
        const QUrlQuery query(gomuks.sseRequests[1].url);
        QCOMPARE(query.queryItemValue(u"run_id"_s), u"77"_s);
        QCOMPARE(query.queryItemValue(u"last_received_event"_s), u"-9"_s);
        QCOMPARE(query.queryItemValue(u"prev_listener_id"_s), u"5"_s);
        QCOMPARE(query.queryItemValue(u"last_server_ts"_s), u"1234"_s);
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);
        // The token was still good: no second login.
        QCOMPARE(gomuks.authCount, 1);
    }

    void reauthenticatesOnRejectedToken()
    {
        FakeGomuks gomuks;
        gomuks.greeting = {RunId, Init};
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"secret"_s});
        session->setToken(u"stale"_s);
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        connection.start();
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);
        QCOMPARE(gomuks.authCount, 1);
        QCOMPARE(session->token(), u"tok1"_s);
    }

    void wrongPasswordStops()
    {
        FakeGomuks gomuks;
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"wrong"_s});
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        connection.start();
        QTRY_COMPARE(lastState(status), ConnectionStatus::AuthFailed);
        QTest::qWait(1500);
        QCOMPARE(gomuks.authCount, 1);
        QVERIFY(gomuks.sseRequests.isEmpty());
    }

    void acksReceivedEvents()
    {
        FakeGomuks gomuks;
        gomuks.greeting = {RunId, R"({"command":"typing","request_id":-4,"data":{}})", Init};
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"secret"_s});
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        connection.start();
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);
        // The ack timer runs every 30 s; don't wait for it in a unit test.
        QMetaObject::invokeMethod(&connection, "sendAck");
        QTRY_COMPARE(gomuks.pings.size(), 1);
        const QUrlQuery query(gomuks.pings.first().url);
        QCOMPARE(query.queryItemValue(u"run_id"_s), u"77"_s);
        QCOMPARE(query.queryItemValue(u"listener_id"_s), u"5"_s);
        QCOMPARE(query.queryItemValue(u"last_received_event"_s), u"-4"_s);

        // Nothing new to acknowledge: still sent, to check on gomuks. All is well, so no reconnect.
        QMetaObject::invokeMethod(&connection, "sendAck");
        QTRY_COMPARE(gomuks.pings.size(), 2);
        QTest::qWait(100);
        QCOMPARE(gomuks.sseRequests.size(), 1);
    }

    void reconnectsWhenGomuksRestartedUnnoticed()
    {
        FakeGomuks gomuks;
        gomuks.greeting = {RunId, R"({"command":"typing","request_id":-4,"data":{}})", Init};
        auto session = std::make_shared<Session>(Credentials{gomuks.url(), u"alice"_s, u"secret"_s});
        GomuksConnection connection(session);
        QSignalSpy status(&connection, &GomuksConnection::statusChanged);
        connection.start();
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);

        // The old stream stays open and silent; only the ack's answer gives the restart away.
        gomuks.restarted = true;
        gomuks.greeting = {R"({"command":"run_id","request_id":0,"data":{"run_id":"78","listener_id":1}})", Init};
        QMetaObject::invokeMethod(&connection, "sendAck");
        QTRY_COMPARE(gomuks.sseRequests.size(), 2);
        QTRY_COMPARE(lastState(status), ConnectionStatus::Live);
    }
};

QTEST_GUILESS_MAIN(ConnectionTest)
#include "ConnectionTest.moc"
