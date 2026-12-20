// SPDX-License-Identifier: GPL-3.0-or-later
#include "ExecClient.h"

#include "GomuksHttp.h"
#include "ServerUrl.h"
#include "Session.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>

#include <array>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcExec, "kmuks.exec", QtInfoMsg)

namespace kmuks
{
namespace
{
constexpr std::array RetryDelaysMs{500, 1'500, 4'000};
constexpr int ExecTimeoutMs = 120'000;

bool isRetryable(const ExecResult &result)
{
    // Proxy/backend hiccups where the command did not run (or is de-duplicated by txn_id).
    return result.kind == ExecResult::NetworkError
        || (result.kind == ExecResult::CommandError && (result.status == 502 || result.status == 503 || result.status == 504));
}

ExecResult toResult(const HttpResponse &response)
{
    ExecResult result;
    result.status = response.status;
    if (response.status == 0) {
        result.kind = ExecResult::NetworkError;
        result.message = response.errorString;
        result.neverReached = response.neverSent;
        return result;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(response.body);
    if (response.isSuccess()) {
        result.kind = ExecResult::Ok;
        if (doc.isObject()) {
            result.data = doc.object();
        } else if (doc.isArray()) {
            result.data = doc.array();
        } else {
            // Scalars (strings, numbers) are not documents; wrap to parse them.
            const QJsonDocument wrapped = QJsonDocument::fromJson("[" + response.body + "]");
            result.data = wrapped.isArray() && !wrapped.array().isEmpty() ? wrapped.array().first() : QJsonValue();
        }
        return result;
    }
    result.kind = ExecResult::CommandError;
    const QJsonObject obj = doc.object();
    result.errcode = obj.value(u"errcode"_s).toString();
    result.message = obj.value(u"error"_s).toString(response.errorString);
    return result;
}

QByteArray toBody(const QJsonValue &data)
{
    if (data.isObject()) {
        return QJsonDocument(data.toObject()).toJson(QJsonDocument::Compact);
    }
    if (data.isArray()) {
        return QJsonDocument(data.toArray()).toJson(QJsonDocument::Compact);
    }
    if (data.isUndefined() || data.isNull()) {
        return "{}"_ba;
    }
    // A bare scalar: serialise through an array and strip the brackets.
    QByteArray wrapped = QJsonDocument(QJsonArray{data}).toJson(QJsonDocument::Compact);
    return wrapped.mid(1, wrapped.size() - 2);
}
}

ExecClient::ExecClient(GomuksHttp *http, QObject *parent)
    : QObject(parent)
    , m_http(http)
{
}

QString ExecClient::newTxnId()
{
    return u"kmuks-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
}

void ExecClient::exec(const QString &command, const QJsonValue &data, ExecMode mode, QObject *context, Callback done)
{
    QUrl url = gomuksUrl(m_http->session()->server(), {u"exec"_s, command});
    if (mode == ExecMode::Write) {
        QUrlQuery query;
        query.addQueryItem(u"txn_id"_s, newTxnId());
        query.addQueryItem(u"start_ts"_s, QString::number(QDateTime::currentMSecsSinceEpoch()));
        url.setQuery(query);
    }
    if (lcExec().isDebugEnabled()) {
        QElapsedTimer timer;
        timer.start();
        done = [command, timer, done = std::move(done)](const ExecResult &result) {
            qCDebug(lcExec).noquote() << command << (result.ok() ? u"ok"_s : u"failed"_s) << timer.elapsed() << "ms"
                                      << (result.data.isArray() ? QString::number(result.data.toArray().size()) + u" items"_s : QString());
            done(result);
        };
    }
    attempt(url, toBody(data), 0, context, context != nullptr, std::move(done));
}

void ExecClient::execOnce(const QString &command, const QJsonValue &data, const QString &txnId, qint64 startTs, QObject *context, Callback done)
{
    QUrl url = gomuksUrl(m_http->session()->server(), {u"exec"_s, command});
    QUrlQuery query;
    query.addQueryItem(u"txn_id"_s, txnId);
    query.addQueryItem(u"start_ts"_s, QString::number(startTs));
    url.setQuery(query);
    const QPointer<QObject> guard(context);
    const bool hasContext = context != nullptr;
    m_http->post(url, toBody(data), ExecTimeoutMs, [guard, hasContext, done = std::move(done)](const HttpResponse &response) {
        if (hasContext && !guard) {
            return;
        }
        done(toResult(response));
    });
}

void ExecClient::attempt(const QUrl &url, const QByteArray &body, int attemptNo, QPointer<QObject> context, bool hasContext, Callback done)
{
    m_http->post(url, body, ExecTimeoutMs, [this, url, body, attemptNo, context, hasContext, done = std::move(done)](const HttpResponse &response) mutable {
        if (hasContext && !context) {
            return;
        }
        ExecResult result = toResult(response);
        if (!isRetryable(result) || attemptNo >= int(RetryDelaysMs.size())) {
            done(result);
            return;
        }
        QTimer::singleShot(RetryDelaysMs[attemptNo], this, [this, url, body, attemptNo, context, hasContext, done = std::move(done)]() mutable {
            attempt(url, body, attemptNo + 1, context, hasContext, std::move(done));
        });
    });
}
}
