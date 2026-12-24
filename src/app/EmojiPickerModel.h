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
 * usable in the room; or, in sticker mode, the packs' stickers. One category at a time, or
 * everything matching the search.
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
    Q_PROPERTY(int category READ category WRITE setCategory NOTIFY categoryChanged)
    /** The categories: [{name, emoji, image}] (an emoji or a picture to show for each). */
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)

public:
    enum Roles {
        EmojiRole = Qt::UserRole + 1,
        ImageRole,
        ShortcodeRole,
        NameRole,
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
    int category() const
    {
        return m_category;
    }
    void setCategory(int category);
    QVariantList categories() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /**
     * What @p row is, to use it: {emoji} for a Unicode emoji; {mxc, shortcode, body, info,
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
    void categoryChanged();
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
    int m_category = 0;
    QList<Category> m_categories;
    QList<Item> m_items;
};
}
