// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>

namespace kmuks
{
/**
 * Draws onto @p image (@p svg as Qt SVG rendered it) the HTML in its <foreignObject> elements,
 * which Qt SVG leaves out: Wikipedia-style user boxes and similar are nothing but that. Drawn
 * with Qt's rich text, so simple HTML only (tables, colours, bold…); nothing outside the file is
 * loaded. @p image unchanged if there is none.
 */
QImage drawSvgForeignObjects(const QByteArray &svg, QImage image);

/** Whether every pixel of @p image is fully transparent (an SVG drawn with nothing Qt can draw). */
bool isBlankImage(const QImage &image);
}
