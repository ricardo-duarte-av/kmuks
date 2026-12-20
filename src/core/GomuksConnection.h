// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Frame.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include <memory>

class QNetworkReply;
class QTimer;

namespace kmuks
{
class GomuksHttp;
class Session;

/** Where the stream is up to. All-zero means "fresh initial sync". */
struct ResumePoint {
    /** Backend run the other fields belong to; resuming only works within the same run. */
    QString runId;
    /** Most recent (most negative) buffered request ID received. */
    qint64 lastRequestId = 0;
    qint64 listenerId = 0;
    /**
     * `server_timestamp` of the last fully applied sync. With the data behind it intact, gomuks
     * sends only what changed since (a catch-up) instead of the full snapshot.
     */
    qint64 lastServerTs = 0;
};

class ConnectionStatus
{
    Q_GADGET
public:
    enum State {
        Idle,
        Connecting,
        /** Receiving the initial (or catch-up) sync. */
        Initializing,
        Live,
        Retrying,
        /** The stored password was rejected; nothing more happens until the user logs in again. */
        AuthFailed,
    };
    Q_ENUM(State)

    State state = Idle;
    int attempt = 0;
    /** Retrying: when the next attempt starts, in ms from when this status was sent. */
    qint64 retryInMs = 0;
    QString error;
    /** Initializing: rooms received so far. */
    int rooms = 0;
    bool catchup = false;
};

/**
 * Keeps one `/_gomuks/sse` stream (application/jsonl) open while running: reconnects with capped,
 * jittered backoff, resumes from where it left off, and acknowledges received events so gomuks can
 * free its buffer. Ported from xmuks' GomuksConnection.
 *
 * Lives on a worker thread: reading and JSON-decoding the stream (the initial sync can be large)
 * stays off the GUI thread. Frames reach the GUI thread in batches through framesReceived().
 * Control it with queued calls (QMetaObject::invokeMethod) only.
 */
class GomuksConnection : public QObject
{
    Q_OBJECT
public:
    explicit GomuksConnection(std::shared_ptr<Session> session);
    ~GomuksConnection() override;

public Q_SLOTS:
    void start();
    void stop();
    /**
     * Skips the current backoff wait (the network came back, say). With @p force, also drops a
     * stream that looks alive: after a suspend the socket is almost certainly dead but may take
     * a long time to notice.
     */
    void reconnectNow(bool force = false);
    /** The GUI side has fully applied a sync with this server timestamp. */
    void setCatchupTimestamp(qint64 serverTs);
    /** Forget everything and ask for a full sync on the next connection (local data was reset). */
    void resetResume();

Q_SIGNALS:
    void framesReceived(const QList<kmuks::Frame> &frames);
    void statusChanged(const kmuks::ConnectionStatus &status);

private:
    void connectStream();
    void onReadyRead();
    void onFinished();
    void handleLine(QByteArrayView line, QList<Frame> &batch);
    void scheduleRetry(const QString &error);
    void setStatus(ConnectionStatus::State state, const QString &error = {}, qint64 retryInMs = 0);
    Q_INVOKABLE void sendAck();
    qint64 backoffMs(int attempt) const;

    std::shared_ptr<Session> m_session;
    GomuksHttp *m_http = nullptr;
    QPointer<QNetworkReply> m_reply;
    QTimer *m_retryTimer = nullptr;
    QTimer *m_watchdog = nullptr;
    /** Reconnecting after the watchdog fired on a live stream: not shown until it fails. */
    bool m_quietReconnect = false;
    QTimer *m_ackTimer = nullptr;
    QElapsedTimer m_lastData;

    ConnectionStatus m_status;
    ResumePoint m_resume;
    qint64 m_ackedRequestId = 0;
    QByteArray m_buffer;
    bool m_running = false;
    bool m_statusChecked = false;
    bool m_authRetried = false;
};
}

Q_DECLARE_METATYPE(kmuks::ConnectionStatus)
