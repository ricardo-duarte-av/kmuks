// SPDX-License-Identifier: GPL-3.0-or-later
#include "MediaImageProvider.h"

#include "Account.h"
#include "AccountManager.h"
#include "core/GomuksHttp.h"
#include "core/ServerUrl.h"
#include "core/SvgHtml.h"

#include <QImageReader>
#include <QBuffer>
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QThreadPool>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
class MediaResponse : public QQuickImageResponse
{
public:
    MediaResponse(AccountManager *accounts, const QString &id, const QSize &requestedSize)
        : m_requestedSize(requestedSize)
    {
        // Called from QML's image loader thread: do the network part on the GUI thread, where the
        // account's network manager lives.
        QMetaObject::invokeMethod(accounts, [this, accounts, id, guard = QPointer<MediaResponse>(this)] {
            if (guard) {
                start(accounts, id);
            }
        });
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override
    {
        return m_error;
    }

    void cancel() override
    {
        if (m_reply) {
            m_reply->abort();
        }
    }

private:
    void fail(const QString &error)
    {
        m_error = error;
        Q_EMIT finished();
    }

    void start(AccountManager *accounts, const QString &id)
    {
        // id: <account>/<server>/<media>[?query]
        const qsizetype q = id.indexOf(u'?');
        const QString path = q < 0 ? id : id.left(q);
        const QString query = q < 0 ? QString() : id.mid(q + 1);
        const QStringList parts = path.split(u'/');
        if (parts.size() != 3) {
            fail(u"Bad media id"_s);
            return;
        }
        Account *account = accounts->account(parts[0]);
        if (!account) {
            fail(u"Unknown account"_s);
            return;
        }
        QUrl url = gomuksUrl(account->server(), {u"media"_s, parts[1], parts[2]});
        url.setQuery(query);
        GomuksHttp *http = account->http();
        http->ensureToken([this, http, url, guard = QPointer<MediaResponse>(this)](const AuthResult &auth) {
            if (!guard) {
                return;
            }
            if (auth.outcome != AuthResult::Success) {
                fail(u"Not logged in"_s);
                return;
            }
            QNetworkRequest request = http->authorizedRequest(url);
            request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
            m_reply = http->nam()->get(request);
            connect(m_reply, &QNetworkReply::finished, this, [this] {
                QNetworkReply *reply = m_reply;
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    fail(reply->errorString());
                    return;
                }
                const QByteArray bytes = reply->readAll();
                // Decode off the GUI thread: full-size pictures can take a while.
                QThreadPool::globalInstance()->start([bytes, requestedSize = m_requestedSize, guard = QPointer<MediaResponse>(this)] {
                    QBuffer buffer;
                    buffer.setData(bytes);
                    QImageReader reader(&buffer);
                    reader.setAutoTransform(true);
                    if (requestedSize.isValid() && reader.size().isValid()) {
                        reader.setScaledSize(reader.size().scaled(requestedSize, Qt::KeepAspectRatioByExpanding).boundedTo(reader.size()));
                    }
                    QImage image = reader.read();
                    QString error = reader.errorString();
                    if (reader.format() == "svg") {
                        // HTML in the SVG (Qt SVG draws none); and nothing at all drawn is a
                        // failure, shown as such rather than as an empty box.
                        image = drawSvgForeignObjects(bytes, std::move(image));
                        if (isBlankImage(image)) {
                            image = QImage();
                            error = u"Nothing in this SVG can be drawn"_s;
                        }
                    }
                    // Back on the GUI thread, where the response lives (and may have been deleted).
                    QMetaObject::invokeMethod(qApp, [image = std::move(image), error, guard] {
                        if (!guard) {
                            return;
                        }
                        guard->m_image = image;
                        if (image.isNull()) {
                            guard->m_error = error;
                        }
                        Q_EMIT guard->finished();
                    });
                });
            });
        });
    }

    QSize m_requestedSize;
    QPointer<QNetworkReply> m_reply;
    QImage m_image;
    QString m_error;
};
}

MediaImageProvider::MediaImageProvider(AccountManager *accounts)
    : m_accounts(accounts)
{
}

QQuickImageResponse *MediaImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *response = new MediaResponse(m_accounts, id, requestedSize);
    response->moveToThread(m_accounts->thread());
    return response;
}
}
