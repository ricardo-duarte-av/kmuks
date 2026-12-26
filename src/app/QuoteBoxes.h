// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QRectF>
#include <QTimer>

namespace kmuks
{
/**
 * Where the quotes of a message are in its TextEdit, to draw boxes behind them: Qt Quick draws
 * no borders or backgrounds of its own there. A quote is a table of one cell whose left padding
 * is `indent` (MessageDelegate.markQuotes makes them so).
 */
class QuoteBoxes : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /** The TextEdit's textDocument. */
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(int indent MEMBER m_indent NOTIFY documentChanged)
    /** Outer quotes before the ones in them. */
    Q_PROPERTY(QList<QRectF> boxes READ boxes NOTIFY boxesChanged)

public:
    explicit QuoteBoxes(QObject *parent = nullptr);

    QQuickTextDocument *document() const
    {
        return m_document;
    }
    void setDocument(QQuickTextDocument *document);
    QList<QRectF> boxes() const
    {
        return m_boxes;
    }

    /** Looks again, soon: the text was laid out anew. */
    Q_INVOKABLE void update();

Q_SIGNALS:
    void documentChanged();
    void boxesChanged();

private:
    void find();

    QPointer<QQuickTextDocument> m_document;
    QTimer m_timer;
    int m_indent = 0;
    QList<QRectF> m_boxes;
};
}
