// SPDX-License-Identifier: GPL-3.0-or-later
#include "TextBoxes.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextTable>

#include <algorithm>
#include <array>
#include <functional>

using namespace Qt::StringLiterals;

namespace kmuks
{
TextBoxes::TextBoxes(QObject *parent)
    : QObject(parent)
{
    // Several changes at once (text, width, size): one look for all.
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &TextBoxes::find);
    connect(this, &TextBoxes::documentChanged, this, &TextBoxes::update);
}

void TextBoxes::setDocument(QQuickTextDocument *document)
{
    if (m_document == document) {
        return;
    }
    if (m_document && m_document->textDocument()) {
        disconnect(m_document->textDocument(), nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document && m_document->textDocument()) {
        connect(m_document->textDocument(), &QTextDocument::contentsChanged, this, &TextBoxes::update);
    }
    Q_EMIT documentChanged();
}

void TextBoxes::update()
{
    m_timer.start();
}

void TextBoxes::find()
{
    QList<QRectF> boxes;
    QVariantList pills;
    if (QTextDocument *text = m_document ? m_document->textDocument() : nullptr) {
        const QAbstractTextDocumentLayout *layout = text->documentLayout();
        const std::function<void(const QTextFrame *)> look = [&](const QTextFrame *frame) {
            for (QTextFrame *child : frame->childFrames()) {
                const auto *table = qobject_cast<QTextTable *>(child);
                if (m_indent > 0 && table && table->rows() == 1 && table->columns() == 1) {
                    const QTextTableCellFormat cell = table->cellAt(0, 0).format().toTableCellFormat();
                    if (qRound(cell.leftPadding()) == m_indent) {
                        // Qt's position is that of the text in the cell, its size that of the
                        // table with its margins.
                        const QTextFrameFormat format = table->format();
                        const QRectF rect = layout->frameBoundingRect(child);
                        boxes << QRectF(rect.x() - cell.leftPadding(),
                                        rect.y() - cell.topPadding(),
                                        rect.width() - format.leftMargin() - format.rightMargin(),
                                        rect.height() - format.topMargin() - format.bottomMargin());
                    }
                }
                look(child);
            }
        };
        look(text->rootFrame());
        pills = findPills(text);
    }
    if (m_boxes != boxes) {
        m_boxes = boxes;
        Q_EMIT boxesChanged();
    }
    if (m_pills != pills) {
        m_pills = pills;
        Q_EMIT pillsChanged();
    }
}

QVariantList TextBoxes::findPills(const QTextDocument *text) const
{
    QVariantList pills;
    for (QTextBlock block = text->begin(); block.isValid(); block = block.next()) {
        const QTextLayout *layout = block.layout();
        // Not laid out yet.
        if (!layout || layout->lineCount() == 0) {
            continue;
        }
        QPointF origin;
        bool haveOrigin = false;
        for (auto it = block.begin(); !it.atEnd();) {
            const QTextCharFormat format = it.fragment().charFormat();
            const QString link = format.anchorHref();
            if (!format.isAnchor() || format.fontUnderline() || !link.startsWith(u"matrix:"_s)) {
                ++it;
                continue;
            }
            // Several fragments: its last character has a format of its own, for one.
            const int start = it.fragment().position() - block.position();
            int end = start;
            for (; !it.atEnd() && it.fragment().charFormat().anchorHref() == link; ++it) {
                end = it.fragment().position() + it.fragment().length() - block.position();
            }
            if (!haveOrigin) {
                origin = text->documentLayout()->blockBoundingRect(block).topLeft();
                haveOrigin = true;
            }
            QFont font = format.font().resolve(text->defaultFont());
            // Headings, <small>…: sizes relative to the text's, as Qt's text layout scales them.
            if (const int step = format.intProperty(QTextFormat::FontSizeAdjustment); step != 0 && font.pointSizeF() > 0) {
                static constexpr std::array scales{0.7, 0.8, 1.0, 1.2, 1.5, 2.0, 2.4};
                font.setPointSizeF(font.pointSizeF() * scales[std::clamp(step + 2, 0, int(scales.size()) - 1)]);
            }
            const QFontMetricsF metrics(font);
            for (int i = 0; i < layout->lineCount(); ++i) {
                const QTextLine line = layout->lineAt(i);
                const int from = std::max(start, line.textStart());
                const int to = std::min(end, line.textStart() + line.textLength());
                if (from >= to) {
                    continue;
                }
                const qreal x1 = line.cursorToX(from);
                const qreal x2 = line.cursorToX(to);
                const qreal padding = from == start ? m_pillPadding : 0;
                const QRectF rect(origin.x() + std::min(x1, x2) - padding,
                                  origin.y() + line.y() + line.ascent() - metrics.ascent(),
                                  std::abs(x2 - x1) + padding,
                                  metrics.ascent() + metrics.descent());
                pills << QVariantMap{{u"rect"_s, rect}, {u"link"_s, link}};
            }
        }
    }
    return pills;
}
}
