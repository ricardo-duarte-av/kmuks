// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ExecClient.h"
#include "core/Outbox.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
/** A transport that records attempts and answers them when the test says so. */
struct FakeTransport {
    struct Call {
        OutboxEntry entry;
        std::function<void(const ExecResult &)> done;
    };
    QList<Call> calls;

    Outbox::Transport transport()
    {
        return [this](const OutboxEntry &entry, QObject *, std::function<void(const ExecResult &)> done) {
            calls.append({entry, std::move(done)});
        };
    }

    void answer(int i, ExecResult result)
    {
        auto done = std::move(calls[i].done);
        done(result);
    }
};

ExecResult ok(const QJsonObject &event = {})
{
    ExecResult result;
    result.kind = ExecResult::Ok;
    result.data = event;
    result.status = 200;
    return result;
}

ExecResult networkError(bool neverReached)
{
    ExecResult result;
    result.kind = ExecResult::NetworkError;
    result.neverReached = neverReached;
    return result;
}

ExecResult commandError(int status, const QString &errcode = {}, const QString &message = u"nope"_s)
{
    ExecResult result;
    result.kind = ExecResult::CommandError;
    result.status = status;
    result.errcode = errcode;
    result.message = message;
    return result;
}
}

class OutboxTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void acceptedEntryIsGone()
    {
        QTemporaryDir dir;
        FakeTransport fake;
        Outbox outbox(dir.filePath(u"outbox.json"_s), fake.transport());
        QSignalSpy accepted(&outbox, &Outbox::accepted);
        outbox.start();
        const QString id = outbox.enqueue(u"!r:x"_s, u"send_message"_s, {{u"text"_s, u"hi"_s}});
        QTRY_COMPARE(fake.calls.size(), 1);
        QCOMPARE(fake.calls[0].entry.localId, id);
        fake.answer(0, ok({{u"rowid"_s, 5}}));
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted[0][2].toJsonObject().value(u"rowid"_s).toInt(), 5);
        QVERIFY(outbox.entries(u"!r:x"_s).isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(u"outbox.json"_s)));
    }

    void orderWithinRoomAndRoomsIndependent()
    {
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {{u"text"_s, u"a1"_s}});
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {{u"text"_s, u"a2"_s}});
        outbox.enqueue(u"!b:x"_s, u"send_message"_s, {{u"text"_s, u"b1"_s}});
        // One in flight per room: a1 and b1, not a2.
        QTRY_COMPARE(fake.calls.size(), 2);
        QCOMPARE(fake.calls[0].entry.params.value(u"text"_s).toString(), u"a1"_s);
        QCOMPARE(fake.calls[1].entry.params.value(u"text"_s).toString(), u"b1"_s);
        fake.answer(0, ok());
        QTRY_COMPARE(fake.calls.size(), 3);
        QCOMPARE(fake.calls[2].entry.params.value(u"text"_s).toString(), u"a2"_s);
    }

    void networkErrorRetriesSameEnvelope()
    {
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {});
        QTRY_COMPARE(fake.calls.size(), 1);
        fake.answer(0, networkError(false));
        outbox.poke();
        QTRY_COMPARE(fake.calls.size(), 2);
        QCOMPARE(fake.calls[1].entry.txnId, fake.calls[0].entry.txnId);
        QCOMPARE(fake.calls[1].entry.startTs, fake.calls[0].entry.startTs);
    }

    void pastWindowMaybeDeliveredBecomesUnknown()
    {
        qint64 now = 1'000'000;
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.setClock([&now] {
            return now;
        });
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {});
        QTRY_COMPARE(fake.calls.size(), 1);
        // The request may have reached gomuks (timeout, not a refused connection).
        fake.answer(0, networkError(false));
        now += Outbox::SafeWindowMs + 1;
        outbox.poke();
        QTRY_COMPARE(outbox.entries(u"!a:x"_s).value(0).state, OutboxEntry::Unknown);
        QTest::qWait(50);
        QCOMPARE(fake.calls.size(), 1);

        // The user decides to send it again: a new envelope.
        outbox.resend(outbox.entries(u"!a:x"_s).value(0).localId);
        QTRY_COMPARE(fake.calls.size(), 2);
        QVERIFY(fake.calls[1].entry.txnId != fake.calls[0].entry.txnId);
    }

    void pastWindowNeverReachedGetsFreshEnvelope()
    {
        qint64 now = 1'000'000;
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.setClock([&now] {
            return now;
        });
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {});
        QTRY_COMPARE(fake.calls.size(), 1);
        fake.answer(0, networkError(true));
        now += Outbox::SafeWindowMs + 1;
        outbox.poke();
        QTRY_COMPARE(fake.calls.size(), 2);
        QVERIFY(fake.calls[1].entry.txnId != fake.calls[0].entry.txnId);
        QCOMPARE(fake.calls[1].entry.startTs, now);
    }

    void commandErrorFails()
    {
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {});
        QTRY_COMPARE(fake.calls.size(), 1);
        fake.answer(0, commandError(418, {}, u"room not found"_s));
        const OutboxEntry entry = outbox.entries(u"!a:x"_s).value(0);
        QCOMPARE(entry.state, OutboxEntry::Failed);
        QCOMPARE(entry.error, u"room not found"_s);
        QVERIFY(!entry.maybeDelivered);
    }

    void expiredEnvelopeRenewedIfNeverSent()
    {
        FakeTransport fake;
        Outbox outbox({}, fake.transport());
        outbox.start();
        outbox.enqueue(u"!a:x"_s, u"send_message"_s, {});
        QTRY_COMPARE(fake.calls.size(), 1);
        fake.answer(0, commandError(400, u"FI.MAU.GOMUKS.REQUEST_EXPIRED"_s));
        QTRY_COMPARE(fake.calls.size(), 2);
        QVERIFY(fake.calls[1].entry.txnId != fake.calls[0].entry.txnId);
    }

    void survivesRestartAsPossiblySent()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"outbox.json"_s);
        {
            FakeTransport fake;
            Outbox outbox(path, fake.transport());
            outbox.start();
            outbox.enqueue(u"!a:x"_s, u"send_message"_s, {{u"text"_s, u"hi"_s}});
            // Quit while the request is in flight.
            QTRY_COMPARE(fake.calls.size(), 1);
        }
        qint64 now = QDateTime::currentMSecsSinceEpoch() + Outbox::SafeWindowMs + 1;
        FakeTransport fake;
        Outbox outbox(path, fake.transport());
        outbox.setClock([&now] {
            return now;
        });
        QCOMPARE(outbox.entries(u"!a:x"_s).size(), 1);
        QVERIFY(outbox.entries(u"!a:x"_s)[0].maybeDelivered);
        outbox.start();
        QTRY_COMPARE(outbox.entries(u"!a:x"_s).value(0).state, OutboxEntry::Unknown);
        QCOMPARE(fake.calls.size(), 0);
    }
};

QTEST_GUILESS_MAIN(OutboxTest)
#include "OutboxTest.moc"
