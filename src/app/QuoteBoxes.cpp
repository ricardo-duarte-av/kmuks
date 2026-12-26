// SPDX-License-Identifier: GPL-3.0-or-later
#include "QuoteBoxes.h"

#include <QAbstractTextDocumentLayout>
#include <QTextDocument>
#include <QTextTable>

#include <functional>

namespace kmuks
{
QuoteBoxes::QuoteBoxes(QObject *parent)
    : QObject(parent)
{
    // Several changes at once (text, width, size): one look for all.
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &QuoteBoxes::find);
    connect(this, &QuoteBoxes::documentChanged, this, &QuoteBoxes::update);
}

void QuoteBoxes::setDocument(QQuickTextDocument *document)
{
    if (m_document == document) {
        return;
    }
    if (m_document && m_document->textDocument()) {
        disconnect(m_document->textDocument(), nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document && m_document->textDocument()) {
        connect(m_document->textDocument(), &QTextDocument::contentsChanged, this, &QuoteBoxes::update);
    }
    Q_EMIT documentChanged();
}

void QuoteBoxes::update()
{
    m_timer.start();
}

void QuoteBoxes::find()
{
    QList<QRectF> boxes;
    if (QTextDocument *text = m_document ? m_document->textDocument() : nullptr) {
        const QAbstractTextDocumentLayout *layout = text->documentLayout();
        const std::function<void(const QTextFrame *)> look = [&](const QTextFrame *frame) {
            for (QTextFrame *child : frame->childFrames()) {
                const auto *table = qobject_cast<QTextTable *>(child);
                if (table && table->rows() == 1 && table->columns() == 1) {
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
    }
    if (m_boxes != boxes) {
        m_boxes = boxes;
        Q_EMIT boxesChanged();
    }
}
}
