// SPDX-License-Identifier: GPL-3.0-or-later
#include "BlurhashImageProvider.h"

#include "core/Blurhash.h"

#include <algorithm>

namespace kmuks
{
BlurhashImageProvider::BlurhashImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage BlurhashImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString hash = QString::fromLatin1(QByteArray::fromHex(id.toLatin1()));
    // More pixels add nothing: a blurhash holds at most 9×9 colours.
    const int width = std::clamp(requestedSize.width() > 0 ? requestedSize.width() : 32, 1, 64);
    const int height = std::clamp(requestedSize.height() > 0 ? requestedSize.height() : 32, 1, 64);
    QImage image = Blurhash::decode(hash, width, height);
    if (size) {
        *size = image.size();
    }
    return image;
}
}
