// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickImageProvider>

namespace kmuks
{
/**
 * Serves `image://blurhash/<hash as hex>` (hex: a blurhash has characters a URL would mangle),
 * decoded small; QML stretches it smoothly, which is all the blur it needs.
 */
class BlurhashImageProvider : public QQuickImageProvider
{
public:
    BlurhashImageProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
}
