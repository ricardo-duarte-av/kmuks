// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QNetworkReply>
#include <QObject>

#include <functional>
#include <memory>

class QNetworkAccessManager;

namespace kmuks
{
class Session;

struct AuthResult {
    enum Outcome {
        Success,
        /** Username or password rejected. */
        BadCredentials,
        /** Refused to send the password over plain HTTP to another machine. */
        InsecureTransport,
        ServerError,
        NetworkError,
    };
    Outcome outcome = NetworkError;
    QString token;
    int status = 0;
    QString message;
};

struct HttpResponse {
    /** HTTP status; 0 when no response arrived at all. */
    int status = 0;
    QByteArray body;
    QString errorString;
    /** The request provably never reached the server (refused, no such host, TLS failure, no token). */
    bool neverSent = false;

    bool isSuccess() const
    {
        return status >= 200 && status < 300;
    }
};

/**
 * HTTP to one account's gomuks, from one thread. Sends the session token as the `gomuks_auth`
 * cookie to that server only, fetching a token first when there is none. A 401 drops the token,
 * fetches a new one with the stored password and retries once: a 401 means the command never ran,
 * so the retry can't run it twice.
 */
class GomuksHttp : public QObject
{
    Q_OBJECT
public:
    GomuksHttp(std::shared_ptr<Session> session, QObject *parent = nullptr);
    ~GomuksHttp() override;

    QNetworkAccessManager *nam() const
    {
        return m_nam;
    }
    std::shared_ptr<Session> session() const
    {
        return m_session;
    }

    /**
     * Makes every request from here use HTTP/1.1. All of them, and before the first one: Qt shares
     * connections by host only, so a single HTTP/2 request would bring the others along.
     */
    void disableHttp2()
    {
        m_http2Allowed = false;
    }

    /** `POST /_gomuks/auth?output=json` with HTTP Basic; stores the token on success. */
    void authenticate(std::function<void(const AuthResult &)> done);

    /** Calls @p done with no failure once a token is available (fetching one if needed). */
    void ensureToken(std::function<void(const AuthResult &)> done);

    /** A request to gomuks (or its media), with the connection settings all of them use. */
    static QNetworkRequest request(const QUrl &url);
    /** A request to @p url carrying the current token, if @p url is on the account's server. */
    QNetworkRequest authorizedRequest(const QUrl &url) const;

    /** POST with auth and one retry after re-authenticating on 401. */
    void post(const QUrl &url, const QByteArray &body, int timeoutMs, std::function<void(const HttpResponse &)> done);

    static HttpResponse readResponse(QNetworkReply *reply);

private:
    void postOnce(const QUrl &url, const QByteArray &body, int timeoutMs, bool mayRetry, std::function<void(const HttpResponse &)> done);

    std::shared_ptr<Session> m_session;
    QNetworkAccessManager *m_nam;
    bool m_http2Allowed = true;
    bool m_authenticating = false;
    std::vector<std::function<void(const AuthResult &)>> m_authWaiters;
};
}
