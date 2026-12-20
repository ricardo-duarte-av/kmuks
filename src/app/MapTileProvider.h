// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickAsyncImageProvider>

class QNetworkAccessManager;

namespace kmuks
{
/**
 * Serves `image://maptile/<tile URL, percent-encoded>`: map tiles for location messages, fetched
 * with kmuks' own User-Agent (tile servers such as OpenStreetMap's ask for one) and kept in a disk
 * cache. Only http(s) URLs.
 */
class MapTileProvider : public QQuickAsyncImageProvider
{
public:
    MapTileProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QNetworkAccessManager *m_nam = nullptr;
};
}
