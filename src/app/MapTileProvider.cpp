// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapTileProvider.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QPointer>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
class TileResponse : public QQuickImageResponse
{
public:
    TileResponse(QNetworkAccessManager *nam, const QUrl &url)
    {
        // Called from QML's image loader thread; the network manager lives on the GUI thread.
        QMetaObject::invokeMethod(nam, [this, nam, url, guard = QPointer<TileResponse>(this)] {
            if (guard) {
                start(nam, url);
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
        // On the reply's own thread.
        if (QNetworkReply *reply = m_reply.data()) {
            QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
        }
    }

private:
    void start(QNetworkAccessManager *nam, const QUrl &url)
    {
        if (url.scheme() != u"https"_s && url.scheme() != u"http"_s) {
            m_error = u"Not a tile URL"_s;
            Q_EMIT finished();
            return;
        }
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader,
                          u"kmuks/%1 (+https://github.com/ricardo-duarte-av/kmuks)"_s.arg(QCoreApplication::applicationVersion()));
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        // The reply is handled on the GUI thread, where it lives; the response (made on QML's
        // loader thread) may be gone by then.
        QNetworkReply *reply = nam->get(request);
        m_reply = reply;
        connect(reply, &QNetworkReply::finished, reply, [reply, guard = QPointer<TileResponse>(this)] {
            reply->deleteLater();
            QImage image;
            QString error;
            if (reply->error() != QNetworkReply::NoError) {
                error = reply->errorString();
            } else if (!image.loadFromData(reply->readAll())) {
                error = u"Not a picture"_s;
            }
            if (!guard) {
                return;
            }
            guard->m_image = image;
            guard->m_error = error;
            Q_EMIT guard->finished();
        });
    }

    QPointer<QNetworkReply> m_reply;
    QImage m_image;
    QString m_error;
};
}

MapTileProvider::MapTileProvider()
    : m_nam(new QNetworkAccessManager)
{
    auto *cache = new QNetworkDiskCache(m_nam);
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/maptiles"_s);
    cache->setMaximumCacheSize(50 * 1024 * 1024);
    m_nam->setCache(cache);
}

QQuickImageResponse *MapTileProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    Q_UNUSED(requestedSize)
    return new TileResponse(m_nam, QUrl(QUrl::fromPercentEncoding(id.toUtf8())));
}
}
