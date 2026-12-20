// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

namespace kmuks
{
/** A thumbnail made before sending: JPEG bytes (empty when the picture is small enough as it is) and a blurhash. */
struct Thumbnail {
    QByteArray jpeg;
    /** The thumbnail's size; for a picture too small to need one, the picture's own. */
    QSize size;
    QString blurhash;
    /** The source picture's size, EXIF rotation applied. */
    QSize sourceSize;
};

/** The longest side of a thumbnail, like xmuks and Element. */
constexpr int ThumbnailSide = 800;

/** Thumbnail of a picture already in memory (a video frame); always makes the JPEG. */
Thumbnail makeThumbnail(const QImage &image, int maxSide = ThumbnailSide);

/**
 * Thumbnail of a picture file: a JPEG only when the picture is bigger than @p maxSide or than
 * @p maxBytes on disk, and not for GIFs (a still would replace the animation). An empty result if
 * Qt can't read it.
 */
Thumbnail thumbnailOfImageFile(const QString &path, int maxSide = ThumbnailSide, qint64 maxBytes = 1024 * 1024);
}
