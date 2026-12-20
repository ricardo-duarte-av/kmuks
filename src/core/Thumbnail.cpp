// SPDX-License-Identifier: GPL-3.0-or-later
#include "Thumbnail.h"

#include "Blurhash.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>

namespace kmuks
{
namespace
{
QString blurhashOf(const QImage &image)
{
    // A tiny copy: the hash only holds 4×3 colours anyway, and encoding is O(pixels).
    const QImage small = image.width() > 64 || image.height() > 64 ? image.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    return Blurhash::encode(small, 4, 3);
}

QByteArray jpegOf(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    // Transparent areas would turn black in a JPEG: put them on white.
    QImage opaque = image;
    if (image.hasAlphaChannel()) {
        opaque = QImage(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QImage src = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < src.height(); ++y) {
            auto *out = reinterpret_cast<QRgb *>(opaque.scanLine(y));
            const auto *in = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            for (int x = 0; x < src.width(); ++x) {
                const int a = qAlpha(in[x]);
                out[x] = qRgb(qRed(in[x]) + 255 - a, qGreen(in[x]) + 255 - a, qBlue(in[x]) + 255 - a);
            }
        }
    }
    if (!opaque.save(&buffer, "JPEG", 80)) {
        return {};
    }
    return bytes;
}
}

Thumbnail makeThumbnail(const QImage &image, int maxSide)
{
    Thumbnail thumbnail;
    if (image.isNull()) {
        return thumbnail;
    }
    thumbnail.sourceSize = image.size();
    const QImage scaled = image.width() > maxSide || image.height() > maxSide
        ? image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : image;
    thumbnail.jpeg = jpegOf(scaled);
    thumbnail.size = thumbnail.jpeg.isEmpty() ? QSize() : scaled.size();
    thumbnail.blurhash = blurhashOf(scaled);
    return thumbnail;
}

Thumbnail thumbnailOfImageFile(const QString &path, int maxSide, qint64 maxBytes)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QByteArray format = reader.format();
    const QSize raw = reader.size();
    if (format.isEmpty() || !raw.isValid()) {
        return {};
    }
    const bool rotated = reader.transformation() & QImageIOHandler::TransformationRotate90;
    const QSize shown = rotated ? raw.transposed() : raw;
    const bool needsThumbnail = format != "gif" && (shown.width() > maxSide || shown.height() > maxSide || QFileInfo(path).size() > maxBytes);

    // Big pictures are decoded straight at thumbnail size: far quicker for a 15 MB JPEG.
    if (raw.width() > maxSide || raw.height() > maxSide) {
        reader.setScaledSize(raw.scaled(maxSide, maxSide, Qt::KeepAspectRatio));
    }
    const QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    Thumbnail thumbnail;
    thumbnail.sourceSize = shown;
    thumbnail.blurhash = blurhashOf(image);
    if (needsThumbnail) {
        thumbnail.jpeg = jpegOf(image);
    }
    thumbnail.size = thumbnail.jpeg.isEmpty() ? shown : image.size();
    return thumbnail;
}
}
