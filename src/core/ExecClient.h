// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonValue>
#include <QObject>
#include <QPointer>

#include <functional>

namespace kmuks
{
class GomuksHttp;

struct ExecResult {
    enum Kind {
        Ok,
        /** gomuks ran the command and it failed (HTTP 418), or rejected the request (4xx/5xx). */
        CommandError,
        /** Never got an answer. For a Write the command may or may not have run. */
        NetworkError,
    };
    Kind kind = NetworkError;
    QJsonValue data;
    int status = 0;
    QString errcode;
    QString message;
    /** For a NetworkError: the request provably never reached gomuks. */
    bool neverReached = false;

    bool ok() const
    {
        return kind == Ok;
    }
};

enum class ExecMode {
    /** Safe to repeat: retried on network errors as-is. */
    Read,
    /**
     * Has side effects: sent with a `txn_id` + `start_ts` envelope and retried under the same
     * envelope, so gomuks collapses a retry of a command that already ran into the first result.
     */
    Write,
};

/** `POST /_gomuks/exec/{command}`: the RPC command set over plain HTTP. */
class ExecClient : public QObject
{
    Q_OBJECT
public:
    using Callback = std::function<void(const ExecResult &)>;

    explicit ExecClient(GomuksHttp *http, QObject *parent = nullptr);

    /** Runs @p command; @p done is called unless @p context is destroyed first. */
    void exec(const QString &command, const QJsonValue &data, ExecMode mode, QObject *context, Callback done);

    /**
     * One attempt under a caller-owned envelope, no retries: for an outbox, which keeps @p txnId and
     * @p startTs across attempts and decides itself when to try again.
     */
    void execOnce(const QString &command, const QJsonValue &data, const QString &txnId, qint64 startTs, QObject *context, Callback done);

    static QString newTxnId();

private:
    void attempt(const QUrl &url, const QByteArray &body, int attemptNo, QPointer<QObject> context, bool hasContext, Callback done);

    GomuksHttp *m_http;
};
}
