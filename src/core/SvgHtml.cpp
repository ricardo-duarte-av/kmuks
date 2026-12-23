// SPDX-License-Identifier: GPL-3.0-or-later
#include "SvgHtml.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextDocument>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
/** Rich text that loads nothing: no pictures or style sheets from disk or anywhere else. */
class SealedDocument : public QTextDocument
{
protected:
    QVariant loadResource(int, const QUrl &) override
    {
        return {};
    }
};

/** An SVG length ("239", "239px", "100%") in pixels; @p whole is what a percentage is of. */
qreal length(QStringView value, qreal whole, qreal fallback)
{
    value = value.trimmed();
    if (value.isEmpty()) {
        return fallback;
    }
    bool ok = false;
    if (value.endsWith(u'%')) {
        const qreal percent = value.chopped(1).toDouble(&ok);
        return ok ? whole * percent / 100 : fallback;
    }
    if (value.endsWith(u"px")) {
        value.chop(2);
    }
    const qreal pixels = value.toDouble(&ok);
    return ok ? pixels : fallback;
}

struct ForeignObject {
    QRectF rect;
    QString html;
};
}

QImage drawSvgForeignObjects(const QByteArray &svg, QImage image)
{
    if (image.isNull() || !svg.contains("foreignObject")) {
        return image;
    }
    const QString text = QString::fromUtf8(svg);
    QXmlStreamReader xml(text);
    QSizeF size;
    QList<ForeignObject> objects;
    qint64 innerStart = -1;
    QRectF rect;
    int depth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            ++depth;
            const QXmlStreamAttributes attributes = xml.attributes();
            if (xml.name() == u"svg"_s && size.isEmpty()) {
                size = QSizeF(length(attributes.value(u"width"_s), 0, image.width()), length(attributes.value(u"height"_s), 0, image.height()));
            } else if (xml.name() == u"foreignObject"_s && innerStart < 0) {
                rect = QRectF(length(attributes.value(u"x"_s), size.width(), 0),
                              length(attributes.value(u"y"_s), size.height(), 0),
                              length(attributes.value(u"width"_s), size.width(), size.width()),
                              length(attributes.value(u"height"_s), size.height(), size.height()));
                innerStart = xml.characterOffset();
                depth = 0;
            }
        } else if (xml.isEndElement()) {
            if (innerStart >= 0 && depth == 0 && xml.name() == u"foreignObject"_s) {
                // The offset is past "</foreignObject>".
                const qint64 innerEnd = text.lastIndexOf(u"</"_s, xml.characterOffset() - 1);
                objects.append({rect, text.mid(innerStart, innerEnd - innerStart)});
                innerStart = -1;
            }
            --depth;
        }
    }
    if (objects.isEmpty() || size.isEmpty()) {
        return image;
    }
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.scale(image.width() / size.width(), image.height() / size.height());
    for (const ForeignObject &object : std::as_const(objects)) {
        SealedDocument document;
        document.setDocumentMargin(0);
        document.setTextWidth(object.rect.width());
        document.setHtml(object.html);
        painter.save();
        painter.translate(object.rect.topLeft());
        painter.setClipRect(QRectF(QPointF(), object.rect.size()));
        QAbstractTextDocumentLayout::PaintContext context;
        context.palette.setColor(QPalette::Text, Qt::black);
        document.documentLayout()->draw(&painter, context);
        painter.restore();
    }
    return image;
}

bool isBlankImage(const QImage &image)
{
    if (image.isNull() || !image.hasAlphaChannel()) {
        return false;
    }
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < argb.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x) {
            if (qAlpha(line[x]) != 0) {
                return false;
            }
        }
    }
    return true;
}
}
