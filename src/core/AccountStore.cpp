// SPDX-License-Identifier: GPL-3.0-or-later
#include "AccountStore.h"

#include <QJsonArray>
#include <QLoggingCategory>

#include <algorithm>
#include <limits>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStore, "kmuks.store", QtInfoMsg)

namespace kmuks
{
EventPtr RoomData::stateEvent(const QString &type, const QString &stateKey) const
{
    const auto byType = state.constFind(type);
    if (byType == state.constEnd()) {
        return nullptr;
    }
    const auto row = byType->constFind(stateKey);
    return row == byType->constEnd() ? nullptr : events.value(*row);
}

QSet<QString> RoomData::serviceMembers() const
{
    QSet<QString> members;
    // The stable type, and Element's older one.
    for (const QString &type : {u"m.member_hints"_s, u"io.element.functional_members"_s}) {
        const EventPtr event = stateEvent(type);
        if (!event || !event->redactedBy.isEmpty()) {
            continue;
        }
        for (const QJsonValue &member : event->content.value(u"service_members"_s).toArray()) {
            if (member.isString()) {
                members.insert(member.toString());
            }
        }
    }
    return members;
}

QJsonObject RoomData::memberProfile(const QString &userId) const
{
    const EventPtr member = stateEvent(u"m.room.member"_s, userId);
    if (!member) {
        return {};
    }
    const QJsonObject &content = member->content;
    if (!member->redactedBy.isEmpty()) {
        return {{u"membership"_s, content.value(u"membership"_s)}};
    }
    if (!content.contains(u"displayname"_s) && !content.contains(u"avatar_url"_s) && content.value(u"membership"_s).toString() == u"leave"_s) {
        const QJsonObject previous = member->unsignedData.value(u"prev_content"_s).toObject();
        if (!previous.isEmpty()) {
            return previous;
        }
    }
    return content;
}

AccountStore::AccountStore(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<kmuks::SyncNotification>();
}

const RoomData *AccountStore::room(const QString &roomId) const
{
    const auto it = m_rooms.constFind(roomId);
    return it == m_rooms.constEnd() ? nullptr : &*it;
}

RoomData *AccountStore::mutableRoom(const QString &roomId)
{
    const auto it = m_rooms.find(roomId);
    return it == m_rooms.end() ? nullptr : &*it;
}

void AccountStore::clear()
{
    m_rooms.clear();
    m_invites.clear();
    m_spaceEdges.clear();
    m_topLevelSpaces.clear();
    m_accountData.clear();
    m_directPartners.clear();
    m_initialSyncDone = false;
    m_connectionLive = false;
    m_pendingServerTs = 0;
    Q_EMIT cleared();
}

void AccountStore::apply(const QList<Frame> &frames)
{
    for (const Frame &frame : frames) {
        const QString &command = frame.command;
        if (command == u"sync_complete"_s) {
            const QJsonObject data = frame.data.toObject();
            applySync(data);
            const qint64 ts = data.value(u"server_timestamp"_s).toInteger();
            if (ts != 0) {
                if (m_connectionLive) {
                    Q_EMIT catchupPointChanged(ts);
                } else {
                    // Part of an initial payload: only resumable from once all of it is applied.
                    m_pendingServerTs = ts;
                }
            }
        } else if (command == u"events_decrypted"_s) {
            applyEventsDecrypted(frame.data.toObject());
        } else if (command == u"send_complete"_s) {
            applySendComplete(frame.data.toObject());
        } else if (command == u"typing"_s) {
            const QJsonObject data = frame.data.toObject();
            const QString roomId = data.value(u"room_id"_s).toString();
            if (RoomData *room = mutableRoom(roomId)) {
                room->typing.clear();
                for (const QJsonValue &user : data.value(u"user_ids"_s).toArray()) {
                    room->typing.append(user.toString());
                }
                Q_EMIT typingChanged(roomId);
            }
        } else if (command == u"run_id"_s) {
            m_connectionLive = false;
            m_pendingServerTs = 0;
        } else if (command == u"init_complete"_s) {
            m_connectionLive = true;
            if (m_pendingServerTs != 0) {
                Q_EMIT catchupPointChanged(m_pendingServerTs);
                m_pendingServerTs = 0;
            }
            if (!m_initialSyncDone) {
                m_initialSyncDone = true;
            }
            Q_EMIT initialSyncDone();
        } else if (command == u"client_state"_s) {
            const ClientState state = ClientState::fromJson(frame.data.toObject());
            const bool otherUser = !m_clientState.userId.isEmpty() && !state.userId.isEmpty() && state.userId != m_clientState.userId;
            m_clientState = state;
            if (otherUser) {
                qCWarning(lcStore) << "gomuks is now logged in as" << state.userId << "- discarding local data";
                clear();
                Q_EMIT resyncRequired();
            }
            Q_EMIT clientStateChanged();
        } else if (command == u"sync_status"_s) {
            const QJsonObject data = frame.data.toObject();
            m_syncStatus = data.value(u"type"_s).toString();
            m_syncError = data.value(u"error"_s).toString();
            Q_EMIT syncStatusChanged();
        } else if (command == u"image_auth_token"_s) {
            m_imageAuthToken = frame.data.toString();
            Q_EMIT imageAuthTokenChanged();
        }
    }
}

void AccountStore::applySync(const QJsonObject &data)
{
    if (data.value(u"clear_state"_s).toBool()) {
        m_rooms.clear();
        m_invites.clear();
        m_spaceEdges.clear();
        m_topLevelSpaces.clear();
        m_accountData.clear();
        m_directPartners.clear();
        Q_EMIT cleared();
    }

    QSet<QString> changedRooms;
    QList<SyncNotification> notifications;

    const QJsonObject accountData = data.value(u"account_data"_s).toObject();
    if (!accountData.isEmpty()) {
        QStringList types;
        for (auto it = accountData.begin(); it != accountData.end(); ++it) {
            m_accountData.insert(it.key(), it.value().toObject().value(u"content"_s).toObject());
            types.append(it.key());
        }
        if (types.contains(u"m.direct"_s)) {
            m_directPartners.clear();
            const QJsonObject direct = m_accountData.value(u"m.direct"_s);
            for (auto it = direct.begin(); it != direct.end(); ++it) {
                for (const QJsonValue &roomId : it.value().toArray()) {
                    m_directPartners.insert(roomId.toString(), it.key());
                    changedRooms.insert(roomId.toString());
                }
            }
        }
        Q_EMIT accountDataChanged(types);
    }

    const QJsonObject rooms = data.value(u"rooms"_s).toObject();
    bool invitesTouched = false;
    for (auto it = rooms.begin(); it != rooms.end(); ++it) {
        if (m_invites.remove(it.key())) {
            invitesTouched = true;
        }
        applyRoom(it.key(), it.value().toObject(), changedRooms, notifications);
    }

    QStringList removed;
    for (const QJsonValue &value : data.value(u"left_rooms"_s).toArray()) {
        const QString roomId = value.toString();
        if (m_rooms.remove(roomId)) {
            removed.append(roomId);
            changedRooms.remove(roomId);
        }
        if (m_invites.remove(roomId)) {
            invitesTouched = true;
        }
    }

    for (const QJsonValue &value : data.value(u"invited_rooms"_s).toArray()) {
        const InvitedRoom invite = InvitedRoom::fromJson(value.toObject(), m_clientState.userId);
        if (!m_rooms.contains(invite.roomId)) {
            m_invites.insert(invite.roomId, invite);
            invitesTouched = true;
        }
    }

    bool spacesTouched = false;
    const QJsonObject edges = data.value(u"space_edges"_s).toObject();
    for (auto it = edges.begin(); it != edges.end(); ++it) {
        QList<SpaceEdge> list;
        for (const QJsonValue &edge : it.value().toArray()) {
            list.append(SpaceEdge::fromJson(edge.toObject()));
        }
        m_spaceEdges.insert(it.key(), list);
        spacesTouched = true;
    }
    if (data.contains(u"top_level_spaces"_s)) {
        m_topLevelSpaces.clear();
        for (const QJsonValue &value : data.value(u"top_level_spaces"_s).toArray()) {
            m_topLevelSpaces.append(value.toString());
        }
        spacesTouched = true;
    }

    qCDebug(lcStore) << "Applied sync:" << rooms.size() << "rooms," << changedRooms.size() << "changed," << m_rooms.size() << "known";
    if (!removed.isEmpty()) {
        Q_EMIT roomsRemoved(removed);
    }
    if (!changedRooms.isEmpty()) {
        Q_EMIT roomsChanged(changedRooms);
    }
    if (invitesTouched) {
        Q_EMIT invitesChanged();
    }
    if (spacesTouched) {
        Q_EMIT spacesChanged();
    }
    if (!notifications.isEmpty()) {
        Q_EMIT notificationsReceived(notifications);
    }
}

QList<qint64> AccountStore::storeEvents(RoomData &room, const QJsonArray &events)
{
    QList<qint64> updated;
    for (const QJsonValue &value : events) {
        auto event = std::make_shared<Event>(Event::fromJson(value.toObject()));
        if (room.events.contains(event->rowId)) {
            updated.append(event->rowId);
        }
        if (!event->eventId.isEmpty()) {
            room.rowIdByEventId.insert(event->eventId, event->rowId);
        }
        const qint64 rowId = event->rowId;
        room.events.insert(rowId, std::move(event));
    }
    return updated;
}

void AccountStore::applyRoom(const QString &roomId, const QJsonObject &sync, QSet<QString> &changedRooms, QList<SyncNotification> &notifications)
{
    RoomData &room = m_rooms[roomId];
    const QList<qint64> updated = storeEvents(room, sync.value(u"events"_s).toArray());

    if (sync.contains(u"meta"_s)) {
        room.meta = RoomMeta::fromJson(sync.value(u"meta"_s).toObject());
    }
    if (room.meta.roomId.isEmpty()) {
        room.meta.roomId = roomId;
    }

    const QJsonArray timeline = sync.value(u"timeline"_s).toArray();
    if (sync.value(u"reset"_s).toBool()) {
        room.timeline.clear();
        for (const QJsonValue &value : timeline) {
            const QJsonObject row = value.toObject();
            room.timeline.append({row.value(u"timeline_rowid"_s).toInteger(), row.value(u"event_rowid"_s).toInteger()});
        }
        Q_EMIT timelineReset(roomId);
        dropEchoesInTimeline(roomId, room);
    } else if (!timeline.isEmpty()) {
        QList<TimelineRow> added;
        const qint64 last = room.timeline.isEmpty() ? std::numeric_limits<qint64>::min() : room.timeline.last().timelineRowId;
        for (const QJsonValue &value : timeline) {
            const QJsonObject row = value.toObject();
            const TimelineRow entry{row.value(u"timeline_rowid"_s).toInteger(), row.value(u"event_rowid"_s).toInteger()};
            if (entry.timelineRowId > last) {
                added.append(entry);
            }
        }
        room.timeline.append(added);
        if (!added.isEmpty()) {
            Q_EMIT timelineAppended(roomId, added);
            dropEchoesInTimeline(roomId, room);
        }
    }

    const QJsonObject state = sync.value(u"state"_s).toObject();
    for (auto type = state.begin(); type != state.end(); ++type) {
        auto &byKey = room.state[type.key()];
        const QJsonObject keys = type.value().toObject();
        for (auto key = keys.begin(); key != keys.end(); ++key) {
            byKey.insert(key.key(), key.value().toInteger());
        }
    }

    const QJsonObject accountData = sync.value(u"account_data"_s).toObject();
    for (auto it = accountData.begin(); it != accountData.end(); ++it) {
        room.accountData.insert(it.key(), it.value().toObject().value(u"content"_s).toObject());
    }

    const QJsonObject receipts = sync.value(u"receipts"_s).toObject();
    if (!receipts.isEmpty()) {
        applyReceipts(room, receipts);
        Q_EMIT receiptsChanged(roomId);
    }

    if (sync.value(u"dismiss_notifications"_s).toBool()) {
        Q_EMIT notificationsDismissed(roomId);
    }
    for (const QJsonValue &value : sync.value(u"notifications"_s).toArray()) {
        const QJsonObject json = value.toObject();
        notifications.append({roomId, json.value(u"event_rowid"_s).toInteger(), json.value(u"sound"_s).toBool(), json.value(u"highlight"_s).toBool()});
    }

    if (!updated.isEmpty()) {
        Q_EMIT eventsUpdated(roomId, updated);
    }
    changedRooms.insert(roomId);
}

void AccountStore::applyReceipts(RoomData &room, const QJsonObject &receipts)
{
    for (auto it = receipts.begin(); it != receipts.end(); ++it) {
        for (const QJsonValue &value : it.value().toArray()) {
            const QJsonObject json = value.toObject();
            Receipt receipt{json.value(u"user_id"_s).toString(), json.value(u"receipt_type"_s).toString(), json.value(u"thread_id"_s).toString(),
                            json.value(u"event_id"_s).toString(), json.value(u"timestamp"_s).toInteger()};
            const QString key = receipt.receiptType + u'\n' + receipt.userId;
            const auto existing = room.receipts.constFind(key);
            if (existing == room.receipts.constEnd() || existing->timestamp <= receipt.timestamp) {
                room.receipts.insert(key, receipt);
            }
        }
    }
}

QList<TimelineRow> AccountStore::applyPagination(const QString &roomId, const QJsonObject &response)
{
    RoomData *room = mutableRoom(roomId);
    if (!room) {
        return {};
    }
    const QJsonArray events = response.value(u"events"_s).toArray();
    storeEvents(*room, events);
    storeEvents(*room, response.value(u"related_events"_s).toArray());
    applyReceipts(*room, response.value(u"receipts"_s).toObject());
    room->hasMoreHistory = response.value(u"has_more"_s).toBool();

    // Events come newest first, each with its timeline row ID.
    const qint64 first = room->timeline.isEmpty() ? std::numeric_limits<qint64>::max() : room->timeline.first().timelineRowId;
    QList<TimelineRow> added;
    for (qsizetype i = events.size() - 1; i >= 0; --i) {
        const QJsonObject event = events[i].toObject();
        const TimelineRow row{event.value(u"timeline_rowid"_s).toInteger(), event.value(u"rowid"_s).toInteger()};
        if (row.timelineRowId < first && (added.isEmpty() || row.timelineRowId > added.last().timelineRowId)) {
            added.append(row);
        }
    }
    room->timeline = added + room->timeline;
    if (!added.isEmpty()) {
        Q_EMIT timelinePrepended(roomId, added);
    }
    return added;
}

void AccountStore::addLocalEcho(const QJsonObject &event)
{
    const QString roomId = event.value(u"room_id"_s).toString();
    RoomData *room = mutableRoom(roomId);
    if (!room) {
        return;
    }
    const qint64 rowId = event.value(u"rowid"_s).toInteger();
    const QList<qint64> updated = storeEvents(*room, QJsonArray{event});
    if (!updated.isEmpty()) {
        Q_EMIT eventsUpdated(roomId, updated);
    }
    const bool inTimeline = std::any_of(room->timeline.crbegin(), room->timeline.crend(), [rowId](const TimelineRow &row) {
        return row.eventRowId == rowId;
    });
    if (!inTimeline && !room->pendingRowIds.contains(rowId)) {
        room->pendingRowIds.append(rowId);
        Q_EMIT pendingChanged(roomId);
    }
}

void AccountStore::dropEchoesInTimeline(const QString &roomId, RoomData &room)
{
    if (room.pendingRowIds.isEmpty()) {
        return;
    }
    QSet<qint64> inTimeline;
    for (const TimelineRow &row : std::as_const(room.timeline)) {
        inTimeline.insert(row.eventRowId);
    }
    if (room.pendingRowIds.removeIf([&](qint64 rowId) {
            return inTimeline.contains(rowId);
        })
        > 0) {
        Q_EMIT pendingChanged(roomId);
    }
}

void AccountStore::applyRoomState(const QString &roomId, const QJsonArray &events, bool members)
{
    RoomData *room = mutableRoom(roomId);
    if (!room) {
        return;
    }
    const QList<qint64> updated = storeEvents(*room, events);
    QStringList memberIds;
    for (const QJsonValue &value : events) {
        const QJsonObject event = value.toObject();
        if (event.contains(u"state_key"_s)) {
            const QString type = event.value(u"type"_s).toString();
            const QString stateKey = event.value(u"state_key"_s).toString();
            room->state[type].insert(stateKey, event.value(u"rowid"_s).toInteger());
            if (type == u"m.room.member"_s) {
                memberIds << stateKey;
            }
        }
    }
    room->stateLoaded = true;
    room->membersLoaded = room->membersLoaded || members;
    if (!updated.isEmpty()) {
        Q_EMIT eventsUpdated(roomId, updated);
    }
    if (!memberIds.isEmpty()) {
        Q_EMIT membersChanged(roomId, memberIds);
    }
    Q_EMIT roomStateLoaded(roomId);
    Q_EMIT roomsChanged({roomId});
}

void AccountStore::applySpecificState(const QJsonArray &events)
{
    QHash<QString, QJsonArray> byRoom;
    for (const QJsonValue &value : events) {
        byRoom[value.toObject().value(u"room_id"_s).toString()].append(value);
    }
    for (auto it = byRoom.cbegin(); it != byRoom.cend(); ++it) {
        RoomData *room = mutableRoom(it.key());
        if (!room) {
            continue;
        }
        storeEvents(*room, it.value());
        QStringList memberIds;
        for (const QJsonValue &value : it.value()) {
            const QJsonObject event = value.toObject();
            const QString type = event.value(u"type"_s).toString();
            const QString stateKey = event.value(u"state_key"_s).toString();
            room->state[type].insert(stateKey, event.value(u"rowid"_s).toInteger());
            if (type == u"m.room.member"_s) {
                memberIds << stateKey;
            }
        }
        if (!memberIds.isEmpty()) {
            Q_EMIT membersChanged(it.key(), memberIds);
        }
    }
}

void AccountStore::applyEventsDecrypted(const QJsonObject &data)
{
    const QString roomId = data.value(u"room_id"_s).toString();
    RoomData *room = mutableRoom(roomId);
    if (!room) {
        return;
    }
    const QJsonArray events = data.value(u"events"_s).toArray();
    storeEvents(*room, events);
    QList<qint64> rowIds;
    for (const QJsonValue &value : events) {
        rowIds.append(value.toObject().value(u"rowid"_s).toInteger());
    }
    if (const qint64 preview = data.value(u"preview_event_rowid"_s).toInteger()) {
        room->meta.previewEventRowId = preview;
    }
    if (const qint64 sorting = data.value(u"sorting_timestamp"_s).toInteger()) {
        room->meta.sortingTimestamp = sorting;
    }
    Q_EMIT eventsUpdated(roomId, rowIds);
    Q_EMIT roomsChanged({roomId});
}

void AccountStore::applySendComplete(const QJsonObject &data)
{
    const QJsonObject json = data.value(u"event"_s).toObject();
    const QString roomId = json.value(u"room_id"_s).toString();
    QString error;
    if (const QJsonValue value = data.value(u"error"_s); value.isString()) {
        error = value.toString();
    }
    if (RoomData *room = mutableRoom(roomId)) {
        const QList<qint64> updated = storeEvents(*room, QJsonArray{json});
        if (!updated.isEmpty()) {
            Q_EMIT eventsUpdated(roomId, updated);
        }
    }
    Q_EMIT sendCompleted(roomId, json.value(u"transaction_id"_s).toString(), error);
}

QList<qint64> AccountStore::mergeEvents(const QString &roomId, const QList<Event> &input)
{
    RoomData *room = mutableRoom(roomId);
    if (!room) {
        return {};
    }
    QList<qint64> updated;
    for (Event event : input) {
        if (event.rowId == 0) {
            event.rowId = room->rowIdByEventId.value(event.eventId);
            if (event.rowId == 0) {
                event.rowId = m_nextStandInRowId--;
            } else if (event.rowId > 0) {
                // gomuks' own copy is the more complete one (edits, reactions).
                updated.append(event.rowId);
                continue;
            }
        }
        updated.append(event.rowId);
        if (!event.eventId.isEmpty()) {
            room->rowIdByEventId.insert(event.eventId, event.rowId);
        }
        room->events.insert(event.rowId, std::make_shared<Event>(event));
    }
    if (!updated.isEmpty()) {
        Q_EMIT eventsUpdated(roomId, updated);
    }
    return updated;
}

void AccountStore::setViewingRedacted(const QString &roomId, qint64 rowId, bool viewing)
{
    RoomData *room = mutableRoom(roomId);
    if (!room || room->viewingRedacted.contains(rowId) == viewing) {
        return;
    }
    if (viewing) {
        room->viewingRedacted.insert(rowId);
    } else {
        room->viewingRedacted.remove(rowId);
    }
    Q_EMIT eventsUpdated(roomId, {rowId});
}

bool AccountStore::restoreRedactedContent(const QString &roomId, const Event &fetched)
{
    RoomData *room = mutableRoom(roomId);
    const EventPtr existing = room ? room->eventById(fetched.eventId) : nullptr;
    if (!existing || (fetched.content.isEmpty() && fetched.decrypted.isEmpty())) {
        return false;
    }
    auto restored = std::make_shared<Event>(*existing);
    restored->content = fetched.content;
    restored->decrypted = fetched.decrypted;
    restored->decryptedType = fetched.decryptedType;
    restored->localContent = fetched.localContent;
    room->events.insert(restored->rowId, restored);
    room->viewingRedacted.insert(restored->rowId);
    Q_EMIT eventsUpdated(roomId, {restored->rowId});
    return true;
}

QString AccountStore::directChatPartner(const QString &roomId) const
{
    if (const RoomData *data = room(roomId); data && !data->meta.dmUserId.isEmpty()) {
        return data->meta.dmUserId;
    }
    return m_directPartners.value(roomId);
}

QString AccountStore::directChatWith(const QString &userId) const
{
    const QJsonArray rooms = m_accountData.value(u"m.direct"_s).value(userId).toArray();
    // The most recently active one, if there are several.
    QString best;
    qint64 bestTs = -1;
    for (const QJsonValue &value : rooms) {
        const RoomData *data = room(value.toString());
        if (data && data->meta.sortingTimestamp > bestTs) {
            best = value.toString();
            bestTs = data->meta.sortingTimestamp;
        }
    }
    return best;
}

bool AccountStore::isRoomMuted(const QString &roomId) const
{
    const QJsonObject global = m_accountData.value(u"m.push_rules"_s).value(u"global"_s).toObject();
    // Muted entirely: an override rule for the room that does nothing.
    for (const QJsonValue &value : global.value(u"override"_s).toArray()) {
        const QJsonObject rule = value.toObject();
        if (rule.value(u"rule_id"_s).toString() == roomId && rule.value(u"enabled"_s).toBool(true)) {
            const QJsonArray actions = rule.value(u"actions"_s).toArray();
            if (actions.isEmpty() || actions.contains(u"dont_notify"_s)) {
                return true;
            }
        }
    }
    const QJsonArray rules = global.value(u"room"_s).toArray();
    for (const QJsonValue &value : rules) {
        const QJsonObject rule = value.toObject();
        if (rule.value(u"rule_id"_s).toString() != roomId || !rule.value(u"enabled"_s).toBool(true)) {
            continue;
        }
        const QJsonArray actions = rule.value(u"actions"_s).toArray();
        return actions.isEmpty() || actions.contains(u"dont_notify"_s);
    }
    return false;
}

QString AccountStore::memberDisplayName(const QString &roomId, const QString &userId) const
{
    if (const RoomData *data = room(roomId)) {
        const QString name = data->memberProfile(userId).value(u"displayname"_s).toString();
        if (!name.isEmpty()) {
            return name;
        }
    }
    return userId;
}

QString AccountStore::roomDisplayName(const QString &roomId) const
{
    const RoomData *data = room(roomId);
    if (!data) {
        const auto invite = m_invites.constFind(roomId);
        if (invite != m_invites.constEnd() && !invite->name.isEmpty()) {
            return invite->name;
        }
        return roomId;
    }
    if (!data->meta.name.isEmpty()) {
        return data->meta.name;
    }
    if (!data->meta.canonicalAlias.isEmpty()) {
        return data->meta.canonicalAlias;
    }
    if (const QString partner = directChatPartner(roomId); !partner.isEmpty()) {
        return memberDisplayName(roomId, partner);
    }
    QStringList names;
    for (const QString &hero : data->meta.heroes) {
        names.append(memberDisplayName(roomId, hero));
    }
    return names.isEmpty() ? roomId : names.join(u", "_s);
}
}
