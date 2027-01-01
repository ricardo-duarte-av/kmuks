// SPDX-License-Identifier: GPL-3.0-or-later
#include "GomuksConnection.h"

#include "GomuksHttp.h"
#include "ServerUrl.h"
#include "Session.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcConnection, "kmuks.connection", QtInfoMsg)

namespace kmuks
{
namespace
{
constexpr qint64 InitialBackoffMs = 1'000;
constexpr qint64 MaxBackoffMs = 30'000;
/** Waiting this long for the stream to start (gomuks answering at all) means it won't. Once it
 * has started, a quiet stream is normal: gomuks pings only once, and TCP keepalive (see
 * GomuksHttp::request()) tells a dead connection from a quiet one. */
constexpr int WatchdogMs = 45'000;
/** On reconnectNow() (the network changed), a stream quiet this long may have died with it. */
constexpr qint64 StaleMs = 20'000;
/** gomuks' docs recommend acking about once a minute. Acks also go out with nothing new to
 * acknowledge: the answer tells whether gomuks restarted without the stream noticing. */
constexpr int AckIntervalMs = 30'000;
}

GomuksConnection::GomuksConnection(std::shared_ptr<Session> session)
    : m_session(std::move(session))
{
    qRegisterMetaType<kmuks::Frame>();
    qRegisterMetaType<QList<kmuks::Frame>>();
    qRegisterMetaType<kmuks::ConnectionStatus>();
}

GomuksConnection::~GomuksConnection() = default;

void GomuksConnection::start()
{
    if (!m_http) {
        m_http = new GomuksHttp(m_session, this);
        // Qt (6.12) doesn't tell an HTTP/2 stream that its connection timed out: the event stream
        // would stay "live" forever, receiving nothing. And once the proxy retires the connection
        // (GOAWAY; nginx does after an hour), Qt holds new requests until the event stream ends,
        // so acks never leave.
        m_http->disableHttp2();
        m_retryTimer = new QTimer(this);
        m_retryTimer->setSingleShot(true);
        connect(m_retryTimer, &QTimer::timeout, this, &GomuksConnection::connectStream);
        m_watchdog = new QTimer(this);
        m_watchdog->setSingleShot(true);
        m_watchdog->setInterval(WatchdogMs);
        connect(m_watchdog, &QTimer::timeout, this, [this] {
            qCWarning(lcConnection) << "gomuks did not start the stream in" << WatchdogMs / 1000 << "s, reconnecting";
            if (m_reply) {
                m_reply->disconnect(this);
                m_reply->abort();
                m_reply->deleteLater();
            }
            // A stream that was live is resumed straight away and quietly, and the user only hears
            // of it if that fails.
            if (m_status.state == ConnectionStatus::Live) {
                m_quietReconnect = true;
                connectStream();
                return;
            }
            scheduleRetry(u"gomuks did not answer for %1 s"_s.arg(WatchdogMs / 1000));
        });
        m_ackTimer = new QTimer(this);
        m_ackTimer->setInterval(AckIntervalMs);
        connect(m_ackTimer, &QTimer::timeout, this, &GomuksConnection::sendAck);
    }
    if (m_running && m_status.state != ConnectionStatus::AuthFailed) {
        return;
    }
    m_running = true;
    m_status.attempt = 0;
    m_authRetried = false;
    m_ackTimer->start();
    connectStream();
}

void GomuksConnection::stop()
{
    m_running = false;
    if (m_retryTimer) {
        m_retryTimer->stop();
        m_watchdog->stop();
        m_ackTimer->stop();
    }
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    setStatus(ConnectionStatus::Idle);
}

void GomuksConnection::reconnectNow(bool force)
{
    if (!m_running || m_status.state == ConnectionStatus::AuthFailed) {
        return;
    }
    if (m_retryTimer->isActive()) {
        qCInfo(lcConnection) << "Reconnecting now instead of waiting";
        m_retryTimer->stop();
        m_status.attempt = 0;
        connectStream();
        return;
    }
    const bool stale = m_lastData.isValid() && m_lastData.elapsed() > StaleMs;
    if (m_reply && (force || stale)) {
        qCInfo(lcConnection) << "Dropping a possibly dead stream" << (force ? "(forced)" : "(stale)");
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_status.attempt = 0;
        connectStream();
    }
}

void GomuksConnection::setCatchupTimestamp(qint64 serverTs)
{
    m_resume.lastServerTs = serverTs;
}

void GomuksConnection::resetResume()
{
    m_resume = {};
}

void GomuksConnection::connectStream()
{
    if (!m_running) {
        return;
    }
    setStatus(ConnectionStatus::Connecting);
    m_http->ensureToken([this](const AuthResult &auth) {
        if (!m_running) {
            return;
        }
        switch (auth.outcome) {
        case AuthResult::Success:
            break;
        case AuthResult::BadCredentials:
            m_watchdog->stop();
            setStatus(ConnectionStatus::AuthFailed, u"The gomuks username or password was rejected"_s);
            return;
        case AuthResult::InsecureTransport:
            m_watchdog->stop();
            setStatus(ConnectionStatus::AuthFailed, u"Refusing to send the password over unencrypted HTTP"_s);
            return;
        default:
            scheduleRetry(auth.message.isEmpty() ? u"Could not log in to gomuks"_s : auth.message);
            return;
        }

        QUrl url = gomuksUrl(m_session->server(), {u"sse"_s});
        QUrlQuery query;
        if (!m_resume.runId.isEmpty()) {
            query.addQueryItem(u"run_id"_s, m_resume.runId);
        }
        if (m_resume.lastRequestId != 0) {
            query.addQueryItem(u"last_received_event"_s, QString::number(m_resume.lastRequestId));
        }
        if (m_resume.listenerId != 0) {
            query.addQueryItem(u"prev_listener_id"_s, QString::number(m_resume.listenerId));
        }
        if (m_resume.lastServerTs != 0) {
            query.addQueryItem(u"last_server_ts"_s, QString::number(m_resume.lastServerTs));
        }
        url.setQuery(query);

        QNetworkRequest request = m_http->authorizedRequest(url);
        request.setRawHeader("Accept", "application/jsonl");
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        // The stream is one compressed frame that never ends; the zip-bomb heuristic would trip.
        request.setDecompressedSafetyCheckThreshold(-1);

        qCInfo(lcConnection) << "Opening" << url.toDisplayString(QUrl::RemoveUserInfo);
        m_buffer.clear();
        m_statusChecked = false;
        m_reply = m_http->nam()->get(request);
        connect(m_reply, &QNetworkReply::readyRead, this, &GomuksConnection::onReadyRead);
        connect(m_reply, &QNetworkReply::finished, this, &GomuksConnection::onFinished);
        m_lastData.start();
        m_watchdog->start();
    });
}

void GomuksConnection::onReadyRead()
{
    QNetworkReply *reply = m_reply;
    if (!reply) {
        return;
    }
    // It started: from here on silence is fine (see WatchdogMs).
    m_watchdog->stop();
    m_lastData.restart();
    if (!m_statusChecked) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200) {
            return; // the body is an error message: onFinished() handles it
        }
        m_statusChecked = true;
    }
    m_buffer += reply->readAll();
    QList<Frame> batch;
    qsizetype start = 0;
    for (qsizetype newline = m_buffer.indexOf('\n'); newline >= 0; newline = m_buffer.indexOf('\n', start)) {
        handleLine(QByteArrayView(m_buffer).sliced(start, newline - start), batch);
        start = newline + 1;
        if (!m_reply) {
            return; // handling a line tore the stream down
        }
    }
    m_buffer.remove(0, start);
    if (!batch.isEmpty()) {
        Q_EMIT framesReceived(batch);
    }
}

void GomuksConnection::handleLine(QByteArrayView line, QList<Frame> &batch)
{
    bool malformed = false;
    std::optional<Frame> frame = decodeFrame(line, &malformed);
    if (malformed) {
        qCWarning(lcConnection) << "Ignoring an undecodable line from gomuks:" << line.left(200);
        return;
    }
    if (!frame) {
        return; // keepalive
    }

    if (frame->command == u"run_id"_s) {
        const QJsonObject data = frame->data.toObject();
        const QString runId = data.value(u"run_id"_s).toString();
        if (runId != m_resume.runId) {
            // A new backend run invalidates buffered request IDs.
            m_resume.lastRequestId = 0;
        }
        m_resume.runId = runId;
        m_resume.listenerId = data.value(u"listener_id"_s).toInteger();
    }
    if (frame->requestId < 0) {
        m_resume.lastRequestId = frame->requestId;
    }

    if (frame->command == u"sync_complete"_s && m_status.state != ConnectionStatus::Live) {
        const QJsonObject data = frame->data.toObject();
        const int before = m_status.state == ConnectionStatus::Initializing ? m_status.rooms : 0;
        m_status.rooms = before + int(data.value(u"rooms"_s).toObject().size());
        m_status.catchup = data.value(u"catchup"_s).toBool();
        setStatus(ConnectionStatus::Initializing);
    } else if (frame->command == u"init_complete"_s) {
        m_status.attempt = 0;
        m_authRetried = false;
        setStatus(ConnectionStatus::Live);
    }

    batch.append(std::move(*frame));
}

void GomuksConnection::onFinished()
{
    QNetworkReply *reply = m_reply;
    if (!reply) {
        return;
    }
    reply->deleteLater();
    m_reply.clear();
    m_watchdog->stop();
    if (!m_running) {
        return;
    }
    const HttpResponse response = GomuksHttp::readResponse(reply);
    if (response.status == 401 && !m_authRetried) {
        // The token expired or the backend's token key changed: log in again, once.
        qCInfo(lcConnection) << "Stream rejected with 401, logging in again";
        m_authRetried = true;
        m_session->dropToken(m_session->token());
        connectStream();
        return;
    }
    QString error;
    if (response.status == 0) {
        error = reply->errorString();
    } else if (response.status == 200) {
        error = u"gomuks closed the stream"_s;
    } else {
        error = u"HTTP %1: %2"_s.arg(response.status).arg(response.errorString);
    }
    qCInfo(lcConnection) << "Stream ended:" << error;
    scheduleRetry(error);
}

void GomuksConnection::scheduleRetry(const QString &error)
{
    if (!m_running) {
        return;
    }
    m_quietReconnect = false;
    const qint64 wait = backoffMs(m_status.attempt++);
    setStatus(ConnectionStatus::Retrying, error, wait);
    m_retryTimer->start(int(wait));
}

qint64 GomuksConnection::backoffMs(int attempt) const
{
    const qint64 base = std::min(InitialBackoffMs << std::min(attempt, 5), MaxBackoffMs);
    return base / 2 + QRandomGenerator::global()->bounded(base / 2 + 1);
}

void GomuksConnection::setStatus(ConnectionStatus::State state, const QString &error, qint64 retryInMs)
{
    // A quiet reconnect stays "live" until it is live again, or fails (which goes through a retry).
    if (m_quietReconnect && (state == ConnectionStatus::Connecting || state == ConnectionStatus::Initializing)) {
        return;
    }
    if (state != ConnectionStatus::Connecting && state != ConnectionStatus::Initializing) {
        m_quietReconnect = false;
    }
    if (state != ConnectionStatus::Initializing) {
        m_status.rooms = 0;
        m_status.catchup = false;
    }
    m_status.state = state;
    m_status.error = error;
    m_status.retryInMs = retryInMs;
    Q_EMIT statusChanged(m_status);
}

void GomuksConnection::sendAck()
{
    const ResumePoint point = m_resume;
    if (point.runId.isEmpty() || point.listenerId == 0 || point.lastRequestId == 0 || m_status.state != ConnectionStatus::Live) {
        return;
    }
    QUrl url = gomuksUrl(m_session->server(), {u"sse"_s, u"ping"_s});
    QUrlQuery query;
    query.addQueryItem(u"run_id"_s, point.runId);
    query.addQueryItem(u"listener_id"_s, QString::number(point.listenerId));
    query.addQueryItem(u"last_received_event"_s, QString::number(point.lastRequestId));
    url.setQuery(query);
    m_http->post(url, QByteArray(), 15'000, [this, point](const HttpResponse &response) {
        if (response.isSuccess()) {
            return;
        }
        qCInfo(lcConnection) << "Ack failed:" << response.status << response.errorString;
        // Another run of gomuks answered: the one this stream belongs to is gone. Unless the stream
        // was already replaced while the ack was on its way.
        const QString errcode = QJsonDocument::fromJson(response.body).object().value(u"errcode"_s).toString();
        if (errcode == u"M_BAD_STATE"_s && m_status.state == ConnectionStatus::Live && point.runId == m_resume.runId
            && point.listenerId == m_resume.listenerId) {
            qCWarning(lcConnection) << "gomuks restarted and the stream didn't notice, reconnecting";
            reconnectNow(true);
        }
    });
}
}
