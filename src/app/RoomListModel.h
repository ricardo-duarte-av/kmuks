// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QSet>
#include <QCollator>
#include <QSortFilterProxyModel>

namespace kmuks
{
class Account;

/**
 * Every joined room and pending invite of an account, unsorted. Rows are keyed by room ID and
 * updated in place as syncs arrive; sorting and filtering happen in RoomListProxy.
 */
class RoomListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Each Account has one")

public:
    enum Roles {
        RoomIdRole = Qt::UserRole + 1,
        DisplayNameRole,
        AvatarRole,
        TopicRole,
        PreviewRole,
        PreviewSenderRole,
        TimestampRole,
        UnreadMessagesRole,
        UnreadNotificationsRole,
        UnreadHighlightsRole,
        MarkedUnreadRole,
        IsDirectRole,
        IsSpaceRole,
        IsInviteRole,
        IsEncryptedRole,
        InviterRole,
        IsFavouriteRole,
        IsLowPriorityRole,
        /** The m.favourite tag's order (0 without one). */
        FavouriteOrderRole,
        IsMutedRole,
    };
    Q_ENUM(Roles)

    RoomListModel(Account *account, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Account *account() const
    {
        return m_account;
    }
    /** Every room in @p spaceId, its subspaces included. */
    QSet<QString> roomsInSpace(const QString &spaceId) const;

Q_SIGNALS:
    /** Space hierarchy changed: space filters need recomputing. */
    void spacesChanged();

private:
    void rebuild();
    void onRoomsChanged(const QSet<QString> &roomIds);
    void onRoomsRemoved(const QStringList &roomIds);
    void onInvitesChanged();

    Account *m_account;
    QStringList m_ids;
    QHash<QString, int> m_rows;
};

/**
 * The room list as shown: one section (everything, direct chats, or one space), a search term;
 * sorted invites first, then favourites, then by activity, low priority last.
 */
class RoomListProxy : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    /** "home", "dms", or a space's room ID. */
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY sectionChanged)
    /**
     * gomuks' room list preferences: favourites kept on top (in their order), low priority kept at
     * the bottom, and by name instead of by recent activity. Invitations always come first.
     */
    Q_PROPERTY(bool pinFavorites MEMBER m_pinFavorites WRITE setPinFavorites NOTIFY orderChanged)
    Q_PROPERTY(bool pinLowPriority MEMBER m_pinLowPriority WRITE setPinLowPriority NOTIFY orderChanged)
    Q_PROPERTY(bool alphabetical MEMBER m_alphabetical WRITE setAlphabetical NOTIFY orderChanged)

public:
    explicit RoomListProxy(QObject *parent = nullptr);

    QString filterText() const
    {
        return m_filterText;
    }
    void setFilterText(const QString &text);
    QString section() const
    {
        return m_section;
    }
    void setPinFavorites(bool pin);
    void setPinLowPriority(bool pin);
    void setAlphabetical(bool alphabetical);
    void setSection(const QString &section);
    void setSourceModel(QAbstractItemModel *model) override;

Q_SIGNALS:
    void filterTextChanged();
    void sectionChanged();
    void orderChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    void beginFilterUpdate();
    void endFilterUpdate();
    void updateSpaceRooms();

    QString m_filterText;
    bool m_pinFavorites = false;
    bool m_pinLowPriority = false;
    bool m_alphabetical = false;
    QCollator m_collator;
    QString m_section = QStringLiteral("home");
    QSet<QString> m_spaceRooms;
    QMetaObject::Connection m_spacesConnection;
};

/**
 * The sections next to the room list: everything ("home"), direct chats ("dms"), then each
 * top-level space, with how many rooms in each have something unread.
 */
class SpaceListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Each Account has one")

public:
    enum Roles {
        SectionRole = Qt::UserRole + 1,
        DisplayNameRole,
        AvatarRole,
        IconNameRole,
        UnreadRoomsRole,
        NotifyingRoomsRole,
        HighlightRoomsRole,
    };
    Q_ENUM(Roles)

    SpaceListModel(Account *account, RoomListModel *rooms, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    struct Counts {
        int unread = 0;
        int notifying = 0;
        int highlight = 0;
    };
    void rebuild();
    void recount();
    Counts count(const QString &section) const;

    Account *m_account;
    RoomListModel *m_rooms;
    QStringList m_sections;
    QList<Counts> m_counts;
    bool m_recountQueued = false;
};
}
