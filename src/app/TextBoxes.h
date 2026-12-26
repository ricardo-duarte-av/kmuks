// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QRectF>
#include <QTimer>
#include <QVariantList>

namespace kmuks
{
/**
 * Where the quotes and pills of a message are in its TextEdit, to draw boxes behind them: Qt Quick
 * draws no borders or rounded backgrounds of its own there. A quote is a table of one cell whose
 * left padding is `indent` (MessageDelegate.markQuotes makes them so); a pill is a matrix: link
 * that isn't underlined (MessageDelegate.markPills).
 */
class TextBoxes : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /** The TextEdit's textDocument. */
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(int indent MEMBER m_indent NOTIFY documentChanged)
    /** Outer quotes before the ones in them. */
    Q_PROPERTY(QList<QRectF> boxes READ boxes NOTIFY boxesChanged)
    /** Space before a pill's text that belongs to it (what follows is part of the text). */
    Q_PROPERTY(qreal pillPadding MEMBER m_pillPadding NOTIFY documentChanged)
    /** [{rect, link}], one for each line a pill is on. */
    Q_PROPERTY(QVariantList pills READ pills NOTIFY pillsChanged)

public:
    explicit TextBoxes(QObject *parent = nullptr);

    QQuickTextDocument *document() const
    {
        return m_document;
    }
    void setDocument(QQuickTextDocument *document);
    QList<QRectF> boxes() const
    {
        return m_boxes;
    }
    QVariantList pills() const
    {
        return m_pills;
    }

    /** Looks again, soon: the text was laid out anew. */
    Q_INVOKABLE void update();

Q_SIGNALS:
    void documentChanged();
    void boxesChanged();
    void pillsChanged();

private:
    void find();
    QVariantList findPills(const QTextDocument *text) const;

    QPointer<QQuickTextDocument> m_document;
    QTimer m_timer;
    int m_indent = 0;
    QList<QRectF> m_boxes;
    qreal m_pillPadding = 0;
    QVariantList m_pills;
};
}
