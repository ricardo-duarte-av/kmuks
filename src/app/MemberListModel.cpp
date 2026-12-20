// SPDX-License-Identifier: GPL-3.0-or-later
#include "MemberListModel.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/PowerLevels.h"

#include <KLocalizedString>

#include <QCollator>
#include <QJsonArray>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kmuks
{
MemberListModel::MemberListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void MemberListModel::setAccount(Account *account)
{
    if (m_account != account) {
        m_account = account;
        Q_EMIT accountChanged();
        if (m_completed) {
            connectStore();
            rebuild();
        }
    }
}

void MemberListModel::setRoomId(const QString &roomId)
{
    if (m_roomId != roomId) {
        m_roomId = roomId;
        Q_EMIT roomIdChanged();
        if (m_completed) {
            rebuild();
        }
    }
}

void MemberListModel::setFilterText(const QString &text)
{
    if (m_filterText != text) {
        m_filterText = text;
        Q_EMIT filterTextChanged();
        if (m_completed) {
            rebuild();
        }
    }
}

void MemberListModel::classBegin()
{
}

void MemberListModel::componentComplete()
{
    m_completed = true;
    connectStore();
    rebuild();
}

void MemberListModel::connectStore()
{
    for (const auto &connection : std::as_const(m_connections)) {
        disconnect(connection);
    }
    m_connections.clear();
    if (!m_account) {
        return;
    }
    AccountStore *store = m_account->store();
    m_connections << connect(store, &AccountStore::roomStateLoaded, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            rebuild();
        }
    });
    m_connections << connect(store, &AccountStore::roomsChanged, this, [this](const QSet<QString> &roomIds) {
        if (roomIds.contains(m_roomId)) {
            rebuild();
        }
    });
    m_connections << connect(store, &AccountStore::membersChanged, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            rebuild();
        }
    });
}

int MemberListModel::powerLevel(const QString &userId) const
{
    const RoomData *room = m_account ? m_account->store()->room(m_roomId) : nullptr;
    return room ? userPowerLevel(*room, userId) : 0;
}

QVariantMap MemberListModel::memberInfo(const QString &userId) const
{
    const RoomData *room = m_account ? m_account->store()->room(m_roomId) : nullptr;
    if (!room) {
        return {};
    }
    const EventPtr member = room->stateEvent(u"m.room.member"_s, userId);
    const QString membership = member ? member->content.value(u"membership"_s).toString() : QString();
    const EventPtr levels = room->stateEvent(u"m.room.power_levels"_s);
    const QJsonObject content = levels ? levels->content : QJsonObject();
    auto needed = [&content](const char *key, int fallback) {
        return content.contains(QLatin1String(key)) ? content.value(QLatin1String(key)).toInt() : fallback;
    };
    const int own = ownPowerLevel();
    const int theirs = powerLevel(userId);
    const bool self = m_account && userId == m_account->userId();
    return {
        {u"membership"_s, membership},
        // Their profile in this room (may differ from their global one).
        {u"roomDisplayName"_s, member ? member->content.value(u"displayname"_s).toString() : QString()},
        {u"roomAvatarMxc"_s, member ? member->content.value(u"avatar_url"_s).toString() : QString()},
        {u"powerLevel"_s, theirs},
        {u"canKick"_s, !self && (membership == u"join"_s || membership == u"invite"_s) && own >= needed("kick", 50) && own > theirs},
        {u"canBan"_s, !self && membership != u"ban"_s && own >= needed("ban", 50) && own > theirs},
        {u"canUnban"_s, membership == u"ban"_s && own >= needed("ban", 50)},
        {u"canInvite"_s, membership != u"join"_s && membership != u"invite"_s && membership != u"ban"_s && own >= needed("invite", 0)},
        // Others' roles only below one's own (one's own down, too); v12 creators have none to change.
        {u"canChangeRole"_s, m_account && canSendState(*room, m_account->userId(), u"m.room.power_levels"_s) && theirs < 150 && (self || own > theirs)},
        {u"maxRoleLevel"_s, qMin(own, 100)},
    };
}

int MemberListModel::ownPowerLevel() const
{
    return m_account ? powerLevel(m_account->userId()) : 0;
}

void MemberListModel::rebuild()
{
    if (!m_listMembers) {
        // Power levels and roles may have changed.
        Q_EMIT countsChanged();
        return;
    }
    if (m_account && !m_roomId.isEmpty()) {
        m_account->loadMembers(m_roomId);
    }
    beginResetModel();
    m_all.clear();
    m_visible.clear();
    m_joined = 0;
    m_invited = 0;
    const RoomData *room = m_account ? m_account->store()->room(m_roomId) : nullptr;
    if (room) {
        const auto members = room->state.value(u"m.room.member"_s);
        for (auto it = members.cbegin(); it != members.cend(); ++it) {
            const EventPtr event = room->event(it.value());
            if (!event) {
                continue;
            }
            const QString membership = event->content.value(u"membership"_s).toString();
            if (membership != u"join"_s && membership != u"invite"_s) {
                continue;
            }
            (membership == u"join"_s ? m_joined : m_invited)++;
            Member member;
            member.userId = it.key();
            member.name = event->content.value(u"displayname"_s).toString();
            member.avatar = event->content.value(u"avatar_url"_s).toString();
            member.membership = membership;
            member.power = powerLevel(member.userId);
            m_all.append(member);
        }
        QCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(m_all.begin(), m_all.end(), [&collator](const Member &a, const Member &b) {
            if (a.membership != b.membership) {
                return a.membership == u"join"_s;
            }
            if (a.power != b.power) {
                return a.power > b.power;
            }
            const QString nameA = a.name.isEmpty() ? a.userId : a.name;
            const QString nameB = b.name.isEmpty() ? b.userId : b.name;
            return collator.compare(nameA, nameB) < 0;
        });
        // "@ali" matches by name or ID; the @ is part of IDs but not of names.
        QString filter = m_filterText.trimmed();
        for (int i = 0; i < m_all.size(); ++i) {
            const Member &member = m_all[i];
            if (filter.isEmpty() || member.name.contains(filter, Qt::CaseInsensitive) || member.userId.contains(filter, Qt::CaseInsensitive)
                || (filter.startsWith(u'@') && member.name.contains(filter.mid(1), Qt::CaseInsensitive))) {
                m_visible.append(i);
            }
        }
    }
    endResetModel();
    Q_EMIT countsChanged();
}

int MemberListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_visible.size());
}

QVariant MemberListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid) || !m_account) {
        return {};
    }
    const Member &member = m_all[m_visible[index.row()]];
    switch (role) {
    case UserIdRole:
        return member.userId;
    case Qt::DisplayRole:
    case DisplayNameRole:
        return member.name.isEmpty() ? member.userId : member.name;
    case AvatarRole:
        return m_account->mediaImageUrl(member.avatar);
    case AvatarMxcRole:
        return member.avatar;
    case MembershipRole:
        return member.membership;
    case PowerLevelRole:
        return member.power;
    case RoleNameRole:
        if (member.power > 100) {
            return i18nc("@info:tooltip room member role", "Owner");
        }
        if (member.power >= 100) {
            return i18nc("@info:tooltip room member role", "Admin");
        }
        if (member.power >= 50) {
            return i18nc("@info:tooltip room member role", "Moderator");
        }
        return member.membership == u"invite"_s ? i18nc("@info:tooltip room member", "Invited") : QString();
    }
    return {};
}

QHash<int, QByteArray> MemberListModel::roleNames() const
{
    return {
        {UserIdRole, "userId"},
        {DisplayNameRole, "displayName"},
        {AvatarRole, "avatar"},
        {AvatarMxcRole, "avatarMxc"},
        {MembershipRole, "membership"},
        {PowerLevelRole, "powerLevel"},
        {RoleNameRole, "roleName"},
    };
}

QString MemberListModel::permalink(const QString &userId)
{
    return u"https://matrix.to/#/"_s + QString::fromUtf8(QUrl::toPercentEncoding(userId, "@:"));
}
}
