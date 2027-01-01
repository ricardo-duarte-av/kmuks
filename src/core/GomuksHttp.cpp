// SPDX-License-Identifier: GPL-3.0-or-later
#include "GomuksHttp.h"

#include "ServerUrl.h"
#include "Session.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QUrlQuery>

#include <chrono>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
constexpr int AuthTimeoutMs = 30'000;
constexpr int ErrorBodyChars = 200;
}

GomuksHttp::GomuksHttp(std::shared_ptr<Session> session, QObject *parent)
    : QObject(parent)
    , m_session(std::move(session))
    , m_nam(new QNetworkAccessManager(this))
{
    // Cookies are set by hand, per request, for our server only.
    m_nam->setCookieJar(nullptr);
}

GomuksHttp::~GomuksHttp() = default;

HttpResponse GomuksHttp::readResponse(QNetworkReply *reply)
{
    HttpResponse response;
    response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    response.body = reply->readAll();
    if (response.status == 0) {
        response.errorString = reply->errorString();
        switch (reply->error()) {
        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::SslHandshakeFailedError:
            response.neverSent = true;
            break;
        default:
            break;
        }
    } else if (!response.isSuccess()) {
        response.errorString = QString::fromUtf8(response.body.left(ErrorBodyChars));
    }
    return response;
}

void GomuksHttp::authenticate(std::function<void(const AuthResult &)> done)
{
    m_authWaiters.push_back(std::move(done));
    if (m_authenticating) {
        return;
    }
    m_authenticating = true;

    auto finish = [this](const AuthResult &result) {
        m_authenticating = false;
        if (result.outcome == AuthResult::Success) {
            m_session->setToken(result.token);
        }
        auto waiters = std::exchange(m_authWaiters, {});
        for (const auto &waiter : waiters) {
            waiter(result);
        }
    };

    const Credentials credentials = m_session->credentials();
    if (!mayCarryPassword(credentials.server)) {
        finish({AuthResult::InsecureTransport, {}, 0, {}});
        return;
    }

    QUrl url = gomuksUrl(credentials.server, {u"auth"_s});
    QUrlQuery query;
    query.addQueryItem(u"output"_s, u"json"_s);
    query.addQueryItem(u"no_prompt"_s, u"true"_s);
    url.setQuery(query);

    QNetworkRequest request = GomuksHttp::request(url);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, m_http2Allowed);
    const QByteArray basic = (credentials.username + u':' + credentials.password).toUtf8().toBase64();
    request.setRawHeader("Authorization", "Basic " + basic);
    request.setTransferTimeout(AuthTimeoutMs);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"_ba);
    QNetworkReply *reply = m_nam->post(request, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [reply, finish] {
        reply->deleteLater();
        const HttpResponse response = readResponse(reply);
        if (response.isSuccess()) {
            const QString token = QJsonDocument::fromJson(response.body).object().value(u"token"_s).toString();
            if (token.isEmpty()) {
                finish({AuthResult::ServerError, {}, response.status, u"No token in the /auth response"_s});
            } else {
                finish({AuthResult::Success, token, response.status, {}});
            }
        } else if (response.status == 401) {
            finish({AuthResult::BadCredentials, {}, 401, response.errorString});
        } else if (response.status == 0) {
            finish({AuthResult::NetworkError, {}, 0, response.errorString});
        } else {
            finish({AuthResult::ServerError, {}, response.status, response.errorString});
        }
    });
}

void GomuksHttp::ensureToken(std::function<void(const AuthResult &)> done)
{
    if (const QString token = m_session->token(); !token.isEmpty()) {
        done({AuthResult::Success, token, 200, {}});
        return;
    }
    authenticate(std::move(done));
}

QNetworkRequest GomuksHttp::request(const QUrl &url)
{
    QNetworkRequest request(url);
    // TCP keepalive: probes after 15 s of quiet, every 5 s; 3 unanswered (about 30 s) and the
    // kernel drops the connection. It is what notices that the event stream died (gomuks doesn't
    // keep pinging a quiet one), which only works over HTTP/1.1: see GomuksConnection::start(). Set on every request, as they share connections (HTTP/2) and the
    // one that opens a connection decides.
    request.setTcpKeepAliveIdleTimeBeforeProbes(std::chrono::seconds(15));
    request.setTcpKeepAliveIntervalBetweenProbes(std::chrono::seconds(5));
    request.setTcpKeepAliveProbeCount(3);
    return request;
}

QNetworkRequest GomuksHttp::authorizedRequest(const QUrl &url) const
{
    QNetworkRequest request = GomuksHttp::request(url);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, m_http2Allowed);
    if (isSameOrigin(url, m_session->server())) {
        if (const QString token = m_session->token(); !token.isEmpty()) {
            request.setRawHeader("Cookie", "gomuks_auth=" + token.toUtf8());
        }
    }
    return request;
}

void GomuksHttp::post(const QUrl &url, const QByteArray &body, int timeoutMs, std::function<void(const HttpResponse &)> done)
{
    ensureToken([this, url, body, timeoutMs, done = std::move(done)](const AuthResult &auth) mutable {
        if (auth.outcome != AuthResult::Success) {
            HttpResponse failed;
            failed.status = auth.outcome == AuthResult::BadCredentials ? 401 : auth.status;
            failed.errorString = auth.message.isEmpty() ? u"Authentication failed"_s : auth.message;
            failed.neverSent = true;
            done(failed);
            return;
        }
        postOnce(url, body, timeoutMs, true, std::move(done));
    });
}

void GomuksHttp::postOnce(const QUrl &url, const QByteArray &body, int timeoutMs, bool mayRetry, std::function<void(const HttpResponse &)> done)
{
    QNetworkRequest request = authorizedRequest(url);
    const QByteArray usedToken = m_session->token().toUtf8();
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"_ba);
    if (timeoutMs > 0) {
        request.setTransferTimeout(timeoutMs);
    }
    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, body, timeoutMs, mayRetry, usedToken, done = std::move(done)]() mutable {
        reply->deleteLater();
        HttpResponse response = readResponse(reply);
        if (response.status != 401 || !mayRetry) {
            done(response);
            return;
        }
        m_session->dropToken(QString::fromUtf8(usedToken));
        ensureToken([this, url, body, timeoutMs, response, done = std::move(done)](const AuthResult &auth) mutable {
            if (auth.outcome != AuthResult::Success) {
                done(response);
                return;
            }
            postOnce(url, body, timeoutMs, false, std::move(done));
        });
    });
}
}
