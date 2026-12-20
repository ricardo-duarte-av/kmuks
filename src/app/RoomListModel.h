// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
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
    };
    Q_ENUM(Roles)

    RoomListModel(Account *account, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void rebuild();
    void onRoomsChanged(const QSet<QString> &roomIds);
    void onRoomsRemoved(const QStringList &roomIds);
    void onInvitesChanged();

    Account *m_account;
    QStringList m_ids;
    QHash<QString, int> m_rows;
};

/** The room list as shown: filtered (rooms, DMs, spaces, a search term) and sorted by activity. */
class RoomListProxy : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(bool showSpaces READ showSpaces WRITE setShowSpaces NOTIFY showSpacesChanged)

public:
    explicit RoomListProxy(QObject *parent = nullptr);

    QString filterText() const
    {
        return m_filterText;
    }
    void setFilterText(const QString &text);
    bool showSpaces() const
    {
        return m_showSpaces;
    }
    void setShowSpaces(bool show);

Q_SIGNALS:
    void filterTextChanged();
    void showSpacesChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    void beginFilterUpdate();
    void endFilterUpdate();

    QString m_filterText;
    bool m_showSpaces = false;
};
}
