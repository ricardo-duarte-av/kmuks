// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QString>

namespace kmuks
{
/**
 * BlurHash (https://blurha.sh), as Matrix clients put it in `info["xyz.amorgan.blurhash"]`
 * (MSC2448): a few dozen characters that decode to a blurred stand-in for a picture.
 */
namespace Blurhash
{
/** Encodes @p image with @p xComponents × @p yComponents (1–9 each). Scale the image down first: it's O(w·h). */
QString encode(const QImage &image, int xComponents = 4, int yComponents = 3);
/** Decodes @p hash to a @p width × @p height picture; a null image if the hash isn't valid. */
QImage decode(const QString &hash, int width, int height);
bool isValid(const QString &hash);
}
}
