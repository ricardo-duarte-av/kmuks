// SPDX-License-Identifier: GPL-3.0-or-later
#include "RoomListModel.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/BridgeScanner.h"
#include "core/ExecClient.h"
#include "core/SpaceOrder.h"

#include <KLocalizedString>

#include <QJsonObject>
#include <QLoggingCategory>
#include <QUrl>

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
    connect(store, &AccountStore::spacesChanged, this, &RoomListModel::spacesChanged);
    // Muting changes the push rules (global account data): every row may change.
    connect(store, &AccountStore::accountDataChanged, this, [this](const QStringList &types) {
        if (types.contains(u"m.push_rules"_s) && !m_ids.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(int(m_ids.size()) - 1), {IsMutedRole});
        }
    });
    connect(store, &AccountStore::cleared, this, &RoomListModel::spacesChanged);
    rebuild();
}

QSet<QString> RoomListModel::roomsInSpace(const QString &spaceId) const
{
    const auto &edges = m_account->store()->spaceEdges();
    QSet<QString> rooms;
    QSet<QString> visited{spaceId};
    QStringList queue{spaceId};
    while (!queue.isEmpty()) {
        const QString space = queue.takeFirst();
        for (const SpaceEdge &edge : edges.value(space)) {
            rooms.insert(edge.childId);
            if (edges.contains(edge.childId) && !visited.contains(edge.childId)) {
                visited.insert(edge.childId);
                queue.append(edge.childId);
            }
        }
    }
    return rooms;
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

void RoomListModel::refreshRooms(const QStringList &roomIds, const QList<int> &roles)
{
    for (const QString &id : roomIds) {
        const auto row = m_rows.constFind(id);
        if (row != m_rows.constEnd()) {
            Q_EMIT dataChanged(index(*row), index(*row), roles);
        }
    }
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

    if (role == BridgeAvatarRole || role == BridgeNameRole) {
        const auto bridge = m_account->bridges() ? m_account->bridges()->bridge(id) : std::nullopt;
        if (role == BridgeNameRole) {
            return bridge ? bridge->network : QString();
        }
        return bridge ? m_account->mediaUrl(bridge->networkAvatar, false, true) : QUrl();
    }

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
        // An empty QVariant reaches QML as undefined, which a string binding shows as "undefined".
        return QString();
    case PreviewSenderRole:
        if (const EventPtr preview = room->event(meta.previewEventRowId)) {
            if (preview->sender == store->clientState().userId) {
                return QString();
            }
            return store->memberDisplayName(id, preview->sender);
        }
        return QString();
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
    case IsFavouriteRole:
        return room->accountData.value(u"m.tag"_s).value(u"tags"_s).toObject().contains(u"m.favourite"_s);
    case IsLowPriorityRole:
        return room->accountData.value(u"m.tag"_s).value(u"tags"_s).toObject().contains(u"m.lowpriority"_s);
    case IsMutedRole:
        return store->isRoomMuted(id);
    case FavouriteOrderRole:
        return room->accountData.value(u"m.tag"_s).value(u"tags"_s).toObject().value(u"m.favourite"_s).toObject().value(u"order"_s).toDouble();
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
        {IsFavouriteRole, "isFavourite"},
        {IsLowPriorityRole, "isLowPriority"},
        {FavouriteOrderRole, "favouriteOrder"},
        {IsMutedRole, "isMuted"},
        {BridgeAvatarRole, "bridgeAvatar"},
        {BridgeNameRole, "bridgeName"},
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
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_collator.setNumericMode(true);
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

void RoomListProxy::setSection(const QString &section)
{
    if (m_section == section) {
        return;
    }
    beginFilterUpdate();
    m_section = section;
    updateSpaceRooms();
    endFilterUpdate();
    Q_EMIT sectionChanged();
}

void RoomListProxy::setSourceModel(QAbstractItemModel *model)
{
    disconnect(m_spacesConnection);
    QSortFilterProxyModel::setSourceModel(model);
    if (auto *rooms = qobject_cast<RoomListModel *>(model)) {
        m_spacesConnection = connect(rooms, &RoomListModel::spacesChanged, this, [this] {
            beginFilterUpdate();
            updateSpaceRooms();
            endFilterUpdate();
        });
    }
    updateSpaceRooms();
}

void RoomListProxy::updateSpaceRooms()
{
    m_spaceRooms.clear();
    auto *rooms = qobject_cast<RoomListModel *>(sourceModel());
    if (rooms && m_section != u"home"_s && m_section != u"dms"_s) {
        m_spaceRooms = rooms->roomsInSpace(m_section);
    }
}

bool RoomListProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (idx.data(RoomListModel::IsSpaceRole).toBool()) {
        return false;
    }
    if (!m_filterText.isEmpty() && !idx.data(RoomListModel::DisplayNameRole).toString().contains(m_filterText, Qt::CaseInsensitive)) {
        return false;
    }
    // A search looks everywhere.
    if (!m_filterText.isEmpty() || m_section == u"home"_s) {
        return true;
    }
    if (m_section == u"dms"_s) {
        return idx.data(RoomListModel::IsDirectRole).toBool();
    }
    return m_spaceRooms.contains(idx.data(RoomListModel::RoomIdRole).toString());
}

void RoomListProxy::setPinFavorites(bool pin)
{
    if (m_pinFavorites != pin) {
        m_pinFavorites = pin;
        invalidate();
        Q_EMIT orderChanged();
    }
}

void RoomListProxy::setPinLowPriority(bool pin)
{
    if (m_pinLowPriority != pin) {
        m_pinLowPriority = pin;
        invalidate();
        Q_EMIT orderChanged();
    }
}

void RoomListProxy::setAlphabetical(bool alphabetical)
{
    if (m_alphabetical != alphabetical) {
        m_alphabetical = alphabetical;
        invalidate();
        Q_EMIT orderChanged();
    }
}

bool RoomListProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    // Invitations first; then, as the preferences say, favourites (in their order) and low
    // priority at the bottom; by recent activity (or by name) within each.
    auto rank = [this](const QModelIndex &idx) {
        if (idx.data(RoomListModel::IsInviteRole).toBool()) {
            return 0;
        }
        if (m_pinFavorites && idx.data(RoomListModel::IsFavouriteRole).toBool()) {
            return 1;
        }
        return m_pinLowPriority && idx.data(RoomListModel::IsLowPriorityRole).toBool() ? 3 : 2;
    };
    const int leftRank = rank(left);
    const int rightRank = rank(right);
    if (leftRank != rightRank) {
        return leftRank < rightRank;
    }
    if (leftRank == 1) {
        const double leftOrder = left.data(RoomListModel::FavouriteOrderRole).toDouble();
        const double rightOrder = right.data(RoomListModel::FavouriteOrderRole).toDouble();
        if (leftOrder != rightOrder) {
            return leftOrder < rightOrder;
        }
    }
    if (m_alphabetical) {
        const int byName = m_collator.compare(left.data(RoomListModel::DisplayNameRole).toString(), right.data(RoomListModel::DisplayNameRole).toString());
        if (byName != 0) {
            return byName < 0;
        }
    }
    return left.data(RoomListModel::TimestampRole).toLongLong() > right.data(RoomListModel::TimestampRole).toLongLong();
}

SpaceListModel::SpaceListModel(Account *account, RoomListModel *rooms, QObject *parent)
    : QAbstractListModel(parent)
    , m_account(account)
    , m_rooms(rooms)
{
    connect(rooms, &RoomListModel::spacesChanged, this, &SpaceListModel::rebuild);
    // Unread counts change with every sync: recount once per batch.
    auto queueRecount = [this] {
        if (!m_recountQueued) {
            m_recountQueued = true;
            QMetaObject::invokeMethod(this, &SpaceListModel::recount, Qt::QueuedConnection);
        }
    };
    connect(rooms, &QAbstractItemModel::dataChanged, this, queueRecount);
    connect(rooms, &QAbstractItemModel::rowsInserted, this, queueRecount);
    connect(rooms, &QAbstractItemModel::rowsRemoved, this, queueRecount);
    connect(rooms, &QAbstractItemModel::modelReset, this, queueRecount);
    rebuild();
}

QStringList SpaceListModel::subspaces(const QString &spaceId) const
{
    QStringList out;
    const AccountStore *store = m_account->store();
    for (const SpaceEdge &edge : store->spaceEdges().value(spaceId)) {
        const RoomData *room = store->room(edge.childId);
        if (room && room->meta.isSpace()) {
            out << edge.childId;
        }
    }
    return out;
}

void SpaceListModel::addSpace(const QString &spaceId, int depth, QSet<QString> &seen)
{
    // A space can be in several, even in itself: each shown once.
    if (seen.contains(spaceId)) {
        return;
    }
    seen.insert(spaceId);
    m_sections << spaceId;
    m_depths << depth;
    if (m_expanded.contains(spaceId)) {
        for (const QString &child : subspaces(spaceId)) {
            addSpace(child, depth + 1, seen);
        }
    }
}

void SpaceListModel::toggleExpanded(const QString &spaceId)
{
    if (!m_expanded.remove(spaceId)) {
        m_expanded.insert(spaceId);
    }
    rebuild();
}

void SpaceListModel::setAllExpanded(bool expanded)
{
    m_expanded.clear();
    if (expanded) {
        QStringList pending = m_account->store()->topLevelSpaces();
        while (!pending.isEmpty()) {
            const QString space = pending.takeLast();
            if (m_expanded.contains(space)) {
                continue;
            }
            const QStringList children = subspaces(space);
            if (!children.isEmpty()) {
                m_expanded.insert(space);
                pending << children;
            }
        }
    }
    rebuild();
}

int SpaceListModel::topLevelIndex(int row) const
{
    // Rows before @p row that are top-level spaces.
    int index = 0;
    for (int i = 2; i < row && i < m_sections.size(); ++i) {
        if (m_depths.value(i) == 0) {
            ++index;
        }
    }
    return index;
}

void SpaceListModel::moveSpace(const QString &spaceId, int to)
{
    QStringList spaces = currentTopLevel();
    if (!spaces.contains(spaceId)) {
        return;
    }
    spaces.removeAll(spaceId);
    spaces.insert(qBound(0, to, int(spaces.size())), spaceId);
    setSpaceOrder(spaces);
}

QStringList SpaceListModel::currentTopLevel() const
{
    QStringList spaces;
    for (int i = 2; i < m_sections.size(); ++i) {
        if (m_depths.value(i) == 0) {
            spaces << m_sections.at(i);
        }
    }
    return spaces;
}

QVariantList SpaceListModel::topLevelSpaces() const
{
    QVariantList out;
    for (const QString &id : currentTopLevel()) {
        const RoomData *room = m_account->store()->room(id);
        out << QVariantMap{
            {u"id"_s, id},
            {u"name"_s, m_account->store()->roomDisplayName(id)},
            {u"avatar"_s, room ? m_account->mediaImageUrl(room->meta.avatar) : QUrl()},
        };
    }
    return out;
}

void SpaceListModel::setSpaceOrder(const QStringList &spaceIds)
{
    AccountStore *store = m_account->store();
    const QStringList spaces = store->topLevelSpaces();
    // Only a new order of the same spaces.
    if (QSet<QString>(spaceIds.cbegin(), spaceIds.cend()) != QSet<QString>(spaces.cbegin(), spaces.cend()) || spaceIds.size() != spaces.size()) {
        return;
    }
    QHash<QString, QString> orders;
    for (const QString &id : spaces) {
        if (const RoomData *room = store->room(id)) {
            const QJsonValue order = room->accountData.value(u"org.matrix.msc3230.space_order"_s).value(u"order"_s);
            if (order.isString() && !order.toString().isEmpty()) {
                orders.insert(id, order.toString());
            }
        }
    }
    const QHash<QString, QString> changes = SpaceOrder::reorder(spaceIds, orders);
    qCInfo(lcRoomList) << "Reordering spaces:" << changes.size() << "of" << spaceIds.size() << "change";
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const QJsonObject params{
            {u"room_id"_s, it.key()},
            {u"type"_s, u"org.matrix.msc3230.space_order"_s},
            {u"content"_s, QJsonObject{{u"order"_s, it.value()}}},
        };
        m_account->exec()->exec(u"set_account_data"_s, params, ExecMode::Write, this, [this](const ExecResult &result) {
            if (!result.ok()) {
                qCWarning(lcRoomList) << "Could not reorder spaces:" << result.message;
                m_pendingOrder.clear();
                rebuild();
            }
        });
    }
    // Shown at once; gomuks' new top-level order follows by sync.
    m_pendingOrder = spaceIds;
    rebuild();
}

void SpaceListModel::rebuild()
{
    beginResetModel();
    m_sections = QStringList{u"home"_s, u"dms"_s};
    m_depths = {0, 0};
    QStringList topLevel = m_account->store()->topLevelSpaces();
    if (!m_pendingOrder.isEmpty()) {
        // Until gomuks' order catches up with a move.
        if (QSet<QString>(topLevel.cbegin(), topLevel.cend()) == QSet<QString>(m_pendingOrder.cbegin(), m_pendingOrder.cend()) && topLevel != m_pendingOrder) {
            topLevel = m_pendingOrder;
        } else {
            m_pendingOrder.clear();
        }
    }
    QSet<QString> seen;
    for (const QString &space : std::as_const(topLevel)) {
        addSpace(space, 0, seen);
    }
    m_counts.clear();
    for (const QString &section : std::as_const(m_sections)) {
        m_counts.append(count(section));
    }
    endResetModel();
}

void SpaceListModel::recount()
{
    m_recountQueued = false;
    for (int i = 0; i < m_sections.size(); ++i) {
        const Counts counts = count(m_sections[i]);
        if (counts.unread != m_counts[i].unread || counts.notifying != m_counts[i].notifying || counts.highlight != m_counts[i].highlight) {
            m_counts[i] = counts;
            Q_EMIT dataChanged(index(i), index(i), {UnreadRoomsRole, NotifyingRoomsRole, HighlightRoomsRole});
        }
    }
}

SpaceListModel::Counts SpaceListModel::count(const QString &section) const
{
    const AccountStore *store = m_account->store();
    QStringList ids;
    if (section == u"home"_s || section == u"dms"_s) {
        ids = store->roomIds();
    } else {
        const QSet<QString> inSpace = m_rooms->roomsInSpace(section);
        ids = QStringList(inSpace.cbegin(), inSpace.cend());
    }
    Counts counts;
    for (const QString &id : std::as_const(ids)) {
        const RoomData *room = store->room(id);
        if (!room || room->meta.isSpace()) {
            continue;
        }
        if (section == u"dms"_s && store->directChatPartner(id).isEmpty()) {
            continue;
        }
        const RoomMeta &meta = room->meta;
        if (meta.unreadMessages > 0 || meta.markedUnread) {
            ++counts.unread;
        }
        if (meta.unreadNotifications > 0 || meta.markedUnread) {
            ++counts.notifying;
        }
        if (meta.unreadHighlights > 0) {
            ++counts.highlight;
        }
    }
    return counts;
}

int SpaceListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_sections.size());
}

QVariant SpaceListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const QString &section = m_sections[index.row()];
    const bool home = section == u"home"_s;
    const bool dms = section == u"dms"_s;
    switch (role) {
    case SectionRole:
        return section;
    case Qt::DisplayRole:
    case DisplayNameRole:
        if (home) {
            return i18nc("@item:inlistbox all rooms", "Home");
        }
        if (dms) {
            return i18nc("@item:inlistbox", "Direct Messages");
        }
        return m_account->store()->roomDisplayName(section);
    case AvatarRole:
        if (home || dms) {
            return QUrl();
        }
        if (const RoomData *room = m_account->store()->room(section)) {
            return m_account->mediaImageUrl(room->meta.avatar);
        }
        return QUrl();
    case IconNameRole:
        return home ? u"go-home"_s : dms ? u"im-user"_s : QString();
    case DepthRole:
        return m_depths.value(index.row());
    case HasSubspacesRole:
        return !home && !dms && !subspaces(section).isEmpty();
    case ExpandedRole:
        return m_expanded.contains(section);
    case UnreadRoomsRole:
        return m_counts[index.row()].unread;
    case NotifyingRoomsRole:
        return m_counts[index.row()].notifying;
    case HighlightRoomsRole:
        return m_counts[index.row()].highlight;
    }
    return {};
}

QHash<int, QByteArray> SpaceListModel::roleNames() const
{
    return {
        {SectionRole, "section"},
        {DisplayNameRole, "displayName"},
        {AvatarRole, "avatar"},
        {IconNameRole, "iconName"},
        {UnreadRoomsRole, "unreadRooms"},
        {NotifyingRoomsRole, "notifyingRooms"},
        {HighlightRoomsRole, "highlightRooms"},
        {DepthRole, "depth"},
        {HasSubspacesRole, "hasSubspaces"},
        {ExpandedRole, "expanded"},
    };
}
}
