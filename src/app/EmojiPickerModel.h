// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QPointer>
#include <QQmlEngine>
#include <QUrl>

namespace kmuks
{
class Account;

/**
 * The emoji picker's contents: frequently used emoji (io.element.recent_emoji, shared with
 * gomuks web and Element), the Unicode categories and the custom emoji of the image packs
 * usable in the room; or, in sticker mode, the packs' stickers. All of them in one list, by
 * category, or everything matching the search; in lines of `columns` items, each category's
 * lines after a header line (as gomuks web does: the category buttons only jump).
 */
class EmojiPickerModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY accountChanged)
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY roomIdChanged)
    /** gomuks' show_room_emoji_packs for the room. */
    Q_PROPERTY(bool roomPacks READ roomPacks WRITE setRoomPacks NOTIFY roomPacksChanged)
    /** Stickers instead of emoji. */
    Q_PROPERTY(bool stickers READ stickers WRITE setStickers NOTIFY stickersChanged)
    /** Search text; empty shows the current category. */
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    /** Items in a line. */
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    /** The categories: [{name, emoji, image}] (an emoji or a picture to show for each). */
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)

public:
    /** A line: a category's header (name), or up to `columns` items (cells). */
    enum Roles {
        HeaderRole = Qt::UserRole + 1,
        CellsRole,
        FirstRole,
    };
    Q_ENUM(Roles)

    explicit EmojiPickerModel(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);
    bool roomPacks() const
    {
        return m_roomPacks;
    }
    void setRoomPacks(bool on);
    bool stickers() const
    {
        return m_stickers;
    }
    void setStickers(bool on);
    QString filter() const
    {
        return m_filter;
    }
    void setFilter(const QString &filter);
    int columns() const
    {
        return m_columns;
    }
    void setColumns(int columns);
    QVariantList categories() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** The line of @p category's header (-1 without it, as when searching). */
    Q_INVOKABLE int headerLine(int category) const;
    /** The category @p line belongs to (-1 for search results). */
    Q_INVOKABLE int categoryOfLine(int line) const;
    /** The line holding item @p item. */
    Q_INVOKABLE int lineOfItem(int item) const;
    /** The item @p dx across and @p dy lines from @p item (keys): the nearest there is. */
    Q_INVOKABLE int move(int item, int dx, int dy) const;
    /** How many items (all lines). */
    Q_INVOKABLE int itemCount() const
    {
        return int(m_items.size());
    }

    /**
     * What item @p row is, to use it: {emoji} for a Unicode emoji; {mxc, shortcode, body, info,
     * markdown} for a custom emoji or sticker. Counts it as used (frequently used emoji).
     */
    Q_INVOKABLE QVariantMap choose(int row);
    /** A text reaction: @p text as it is ({ emoji: text, text: true }), counted as used. */
    Q_INVOKABLE QVariantMap chooseText(const QString &text);
    /** Re-reads the packs and frequently used emoji (when the picker opens). */
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    void roomPacksChanged();
    void stickersChanged();
    void filterChanged();
    void columnsChanged();
    void categoriesChanged();

private:
    struct Item {
        QString emoji;
        QString mxc;
        QString shortcode;
        QString name;
        QJsonObject info;
    };
    struct Category {
        QString name;
        QString emoji;
        QString imageMxc;
        QList<Item> items;
    };

    struct Line {
        int category;
        QString header;
        int first = 0;
        int count = 0;
    };

    void rebuild();
    void refill();
    void countUse(const QString &key);

    QPointer<Account> m_account;
    QString m_roomId;
    bool m_roomPacks = true;
    bool m_stickers = false;
    /** Built only once reload() is called (when the picker opens): until then, setters cost nothing. */
    bool m_wanted = false;
    QString m_filter;
    int m_columns = 8;
    QList<Category> m_categories;
    /** Every item shown, in order; lines point into it. */
    QList<Item> m_items;
    QList<Line> m_lines;
};
}
