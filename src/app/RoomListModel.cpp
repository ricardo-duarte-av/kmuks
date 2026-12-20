// SPDX-License-Identifier: GPL-3.0-or-later
#include "RoomListModel.h"

#include "Account.h"
#include "core/AccountStore.h"

#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcRoomList, "kmuks.roomlist", QtInfoMsg)

namespace kmuks
{
RoomListModel::RoomListModel(Account *account, QObject *parent)
    : QAbstractListModel(parent)
    , m_account(account)
{
    AccountStore *store = account->store();
    connect(store, &AccountStore::cleared, this, &RoomListModel::rebuild);
    connect(store, &AccountStore::roomsChanged, this, &RoomListModel::onRoomsChanged);
    connect(store, &AccountStore::roomsRemoved, this, &RoomListModel::onRoomsRemoved);
    connect(store, &AccountStore::invitesChanged, this, &RoomListModel::onInvitesChanged);
    rebuild();
}

void RoomListModel::rebuild()
{
    beginResetModel();
    m_ids = m_account->store()->roomIds();
    m_ids += m_account->store()->invites().keys();
    m_rows.clear();
    for (int i = 0; i < m_ids.size(); ++i) {
        m_rows.insert(m_ids[i], i);
    }
    endResetModel();
}

void RoomListModel::onRoomsChanged(const QSet<QString> &roomIds)
{
    QStringList added;
    for (const QString &id : roomIds) {
        const auto row = m_rows.constFind(id);
        if (row == m_rows.constEnd()) {
            if (m_account->store()->room(id)) {
                added.append(id);
            }
        } else {
            const QModelIndex idx = index(*row);
            Q_EMIT dataChanged(idx, idx);
        }
    }
    if (!added.isEmpty()) {
        beginInsertRows({}, int(m_ids.size()), int(m_ids.size() + added.size() - 1));
        for (const QString &id : added) {
            m_rows.insert(id, int(m_ids.size()));
            m_ids.append(id);
        }
        endInsertRows();
    }
    qCDebug(lcRoomList) << "rows" << m_ids.size() << "added" << added.size();
}

void RoomListModel::onRoomsRemoved(const QStringList &roomIds)
{
    for (const QString &id : roomIds) {
        const auto row = m_rows.constFind(id);
        if (row == m_rows.constEnd() || m_account->store()->invites().contains(id)) {
            continue;
        }
        const int r = *row;
        beginRemoveRows({}, r, r);
        m_ids.removeAt(r);
        m_rows.remove(id);
        for (int i = r; i < m_ids.size(); ++i) {
            m_rows[m_ids[i]] = i;
        }
        endRemoveRows();
    }
}

void RoomListModel::onInvitesChanged()
{
    const AccountStore *store = m_account->store();
    // Invites come and go rarely: drop rows that are neither a room nor an invite any more,
    // then add the new invites.
    for (int r = int(m_ids.size()) - 1; r >= 0; --r) {
        const QString &id = m_ids[r];
        if (!store->room(id) && !store->invites().contains(id)) {
            beginRemoveRows({}, r, r);
            m_rows.remove(id);
            m_ids.removeAt(r);
            endRemoveRows();
        }
    }
    for (int i = 0; i < m_ids.size(); ++i) {
        m_rows[m_ids[i]] = i;
    }
    QStringList added;
    for (const QString &id : store->invites().keys()) {
        if (!m_rows.contains(id)) {
            added.append(id);
        } else {
            const QModelIndex idx = index(m_rows.value(id));
            Q_EMIT dataChanged(idx, idx);
        }
    }
    if (!added.isEmpty()) {
        beginInsertRows({}, int(m_ids.size()), int(m_ids.size() + added.size() - 1));
        for (const QString &id : added) {
            m_rows.insert(id, int(m_ids.size()));
            m_ids.append(id);
        }
        endInsertRows();
    }
}

int RoomListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_ids.size());
}

QVariant RoomListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_ids.size()) {
        return {};
    }
    const QString &id = m_ids[index.row()];
    const AccountStore *store = m_account->store();
    const RoomData *room = store->room(id);

    if (!room) {
        const InvitedRoom invite = store->invites().value(id);
        switch (role) {
        case RoomIdRole:
            return id;
        case Qt::DisplayRole:
        case DisplayNameRole:
            return invite.name.isEmpty() ? (invite.inviterName.isEmpty() ? invite.inviter : invite.inviterName) : invite.name;
        case AvatarRole:
            return m_account->mediaImageUrl(invite.avatar);
        case TopicRole:
            return invite.topic;
        case PreviewRole:
            return invite.inviterName.isEmpty() ? invite.inviter : invite.inviterName;
        case TimestampRole:
            return invite.createdAt;
        case IsDirectRole:
            return invite.isDirect;
        case IsSpaceRole:
            return invite.isSpace;
        case IsInviteRole:
            return true;
        case InviterRole:
            return invite.inviter;
        default:
            return {};
        }
    }

    const RoomMeta &meta = room->meta;
    switch (role) {
    case RoomIdRole:
        return id;
    case Qt::DisplayRole:
    case DisplayNameRole:
        return store->roomDisplayName(id);
    case AvatarRole:
        return m_account->mediaImageUrl(meta.avatar);
    case TopicRole:
        return meta.topic;
    case PreviewRole:
        if (const EventPtr preview = room->event(meta.previewEventRowId)) {
            return preview->previewText();
        }
        return {};
    case PreviewSenderRole:
        if (const EventPtr preview = room->event(meta.previewEventRowId)) {
            if (preview->sender == store->clientState().userId) {
                return QString();
            }
            return store->memberDisplayName(id, preview->sender);
        }
        return {};
    case TimestampRole:
        return meta.sortingTimestamp;
    case UnreadMessagesRole:
        return meta.unreadMessages;
    case UnreadNotificationsRole:
        return meta.unreadNotifications;
    case UnreadHighlightsRole:
        return meta.unreadHighlights;
    case MarkedUnreadRole:
        return meta.markedUnread;
    case IsDirectRole:
        return !store->directChatPartner(id).isEmpty();
    case IsSpaceRole:
        return meta.isSpace();
    case IsInviteRole:
        return false;
    case IsEncryptedRole:
        return meta.encrypted;
    default:
        return {};
    }
}

QHash<int, QByteArray> RoomListModel::roleNames() const
{
    return {
        {RoomIdRole, "roomId"},
        {DisplayNameRole, "displayName"},
        {AvatarRole, "avatar"},
        {TopicRole, "topic"},
        {PreviewRole, "preview"},
        {PreviewSenderRole, "previewSender"},
        {TimestampRole, "timestamp"},
        {UnreadMessagesRole, "unreadMessages"},
        {UnreadNotificationsRole, "unreadNotifications"},
        {UnreadHighlightsRole, "unreadHighlights"},
        {MarkedUnreadRole, "markedUnread"},
        {IsDirectRole, "isDirect"},
        {IsSpaceRole, "isSpace"},
        {IsInviteRole, "isInvite"},
        {IsEncryptedRole, "isEncrypted"},
        {InviterRole, "inviter"},
    };
}

void RoomListProxy::beginFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
}

void RoomListProxy::endFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

RoomListProxy::RoomListProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0);
}

void RoomListProxy::setFilterText(const QString &text)
{
    if (m_filterText == text) {
        return;
    }
    beginFilterUpdate();
    m_filterText = text;
    endFilterUpdate();
    Q_EMIT filterTextChanged();
}

void RoomListProxy::setShowSpaces(bool show)
{
    if (m_showSpaces == show) {
        return;
    }
    beginFilterUpdate();
    m_showSpaces = show;
    endFilterUpdate();
    Q_EMIT showSpacesChanged();
}

bool RoomListProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (idx.data(RoomListModel::IsSpaceRole).toBool() != m_showSpaces) {
        return false;
    }
    if (!m_filterText.isEmpty()) {
        return idx.data(RoomListModel::DisplayNameRole).toString().contains(m_filterText, Qt::CaseInsensitive);
    }
    return true;
}

bool RoomListProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    // Invites first, then most recent activity first.
    const bool leftInvite = left.data(RoomListModel::IsInviteRole).toBool();
    const bool rightInvite = right.data(RoomListModel::IsInviteRole).toBool();
    if (leftInvite != rightInvite) {
        return leftInvite;
    }
    return left.data(RoomListModel::TimestampRole).toLongLong() > right.data(RoomListModel::TimestampRole).toLongLong();
}
}
