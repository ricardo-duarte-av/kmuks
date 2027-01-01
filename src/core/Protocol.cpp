// SPDX-License-Identifier: GPL-3.0-or-later
#include "Protocol.h"

#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace kmuks
{
QJsonObject Event::perMessageProfile() const
{
    const QString type = effectiveType();
    if (type != u"m.room.message"_s && type != u"m.sticker"_s) {
        return {};
    }
    const QJsonObject profile = effectiveContent().value(u"com.beeper.per_message_profile"_s).toObject();
    for (const char *key : {"id", "displayname", "avatar_url"}) {
        const QJsonValue field = profile.value(QLatin1String(key));
        if (!field.isUndefined() && !field.isString()) {
            return {};
        }
    }
    return profile;
}

Event Event::fromJson(const QJsonObject &json)
{
    Event e;
    e.rowId = json.value(u"rowid"_s).toInteger();
    e.timelineRowId = json.value(u"timeline_rowid"_s).toInteger();
    e.roomId = json.value(u"room_id"_s).toString();
    e.eventId = json.value(u"event_id"_s).toString();
    e.sender = json.value(u"sender"_s).toString();
    e.type = json.value(u"type"_s).toString();
    e.hasStateKey = json.contains(u"state_key"_s);
    e.stateKey = json.value(u"state_key"_s).toString();
    e.timestamp = json.value(u"timestamp"_s).toInteger();
    e.content = json.value(u"content"_s).toObject();
    e.decrypted = json.value(u"decrypted"_s).toObject();
    e.decryptedType = json.value(u"decrypted_type"_s).toString();
    e.unsignedData = json.value(u"unsigned"_s).toObject();
    e.localContent = json.value(u"local_content"_s).toObject();
    e.transactionId = json.value(u"transaction_id"_s).toString();
    e.redactedBy = json.value(u"redacted_by"_s).toString();
    e.relatesTo = json.value(u"relates_to"_s).toString();
    e.relationType = json.value(u"relation_type"_s).toString();
    e.decryptionError = json.value(u"decryption_error"_s).toString();
    e.sendError = json.value(u"send_error"_s).toString();
    e.pending = json.value(u"pending"_s).toBool();
    e.reactions = json.value(u"reactions"_s).toObject();
    e.lastEditRowId = json.value(u"last_edit_rowid"_s).toInteger();
    e.unreadType = json.value(u"unread_type"_s).toInt();
    return e;
}

QString Event::previewText() const
{
    if (!redactedBy.isEmpty()) {
        return {};
    }
    const QString preview = localContent.value(u"preview_text"_s).toString();
    if (!preview.isEmpty()) {
        return preview;
    }
    return effectiveContent().value(u"body"_s).toString();
}

RoomMeta RoomMeta::fromJson(const QJsonObject &json)
{
    RoomMeta m;
    m.roomId = json.value(u"room_id"_s).toString();
    m.creationContent = json.value(u"creation_content"_s).toObject();
    m.tombstone = json.value(u"tombstone"_s).toObject();
    m.name = json.value(u"name"_s).toString();
    m.nameQuality = json.value(u"name_quality"_s).toInt();
    m.avatar = json.value(u"avatar"_s).toString();
    m.explicitAvatar = json.value(u"explicit_avatar"_s).toBool();
    m.dmUserId = json.value(u"dm_user_id"_s).toString();
    m.topic = json.value(u"topic"_s).toString();
    m.canonicalAlias = json.value(u"canonical_alias"_s).toString();
    const QJsonObject summary = json.value(u"lazy_load_summary"_s).toObject();
    for (const QJsonValue &hero : summary.value(u"m.heroes"_s).toArray()) {
        m.heroes.append(hero.toString());
    }
    m.joinedMemberCount = summary.value(u"m.joined_member_count"_s).toInt();
    m.invitedMemberCount = summary.value(u"m.invited_member_count"_s).toInt();
    m.encrypted = json.contains(u"encryption_event"_s) && !json.value(u"encryption_event"_s).isNull();
    m.hasMemberList = json.value(u"has_member_list"_s).toBool();
    m.previewEventRowId = json.value(u"preview_event_rowid"_s).toInteger();
    m.sortingTimestamp = json.value(u"sorting_timestamp"_s).toInteger();
    m.unreadHighlights = json.value(u"unread_highlights"_s).toInt();
    m.unreadNotifications = json.value(u"unread_notifications"_s).toInt();
    m.unreadMessages = json.value(u"unread_messages"_s).toInt();
    m.markedUnread = json.value(u"marked_unread"_s).toBool();
    return m;
}

QString RoomMeta::roomType() const
{
    return creationContent.value(u"type"_s).toString();
}

bool RoomMeta::isSpace() const
{
    return roomType() == u"m.space"_s;
}

SpaceEdge SpaceEdge::fromJson(const QJsonObject &json)
{
    SpaceEdge edge;
    edge.childId = json.value(u"child_id"_s).toString();
    edge.order = json.value(u"order"_s).toString();
    edge.suggested = json.value(u"suggested"_s).toBool();
    edge.canonical = json.value(u"canonical"_s).toBool();
    return edge;
}

InvitedRoom InvitedRoom::fromJson(const QJsonObject &json, const QString &ownUserId)
{
    InvitedRoom invite;
    invite.roomId = json.value(u"room_id"_s).toString();
    invite.createdAt = json.value(u"created_at"_s).toInteger();
    QHash<QString, QString> displayNames;
    for (const QJsonValue &value : json.value(u"invite_state"_s).toArray()) {
        const QJsonObject event = value.toObject();
        const QString type = event.value(u"type"_s).toString();
        const QJsonObject content = event.value(u"content"_s).toObject();
        const QString stateKey = event.value(u"state_key"_s).toString();
        if (type == u"m.room.name"_s) {
            invite.name = content.value(u"name"_s).toString();
        } else if (type == u"m.room.avatar"_s) {
            invite.avatar = content.value(u"url"_s).toString();
        } else if (type == u"m.room.topic"_s) {
            invite.topic = content.value(u"topic"_s).toString();
        } else if (type == u"m.room.create"_s) {
            invite.isSpace = content.value(u"type"_s).toString() == u"m.space"_s;
        } else if (type == u"m.room.member"_s) {
            displayNames.insert(stateKey, content.value(u"displayname"_s).toString());
            if (stateKey == ownUserId) {
                invite.inviter = event.value(u"sender"_s).toString();
                invite.isDirect = content.value(u"is_direct"_s).toBool();
            }
        }
    }
    invite.inviterName = displayNames.value(invite.inviter);
    return invite;
}

ClientState ClientState::fromJson(const QJsonObject &json)
{
    ClientState state;
    state.initialized = json.value(u"is_initialized"_s).toBool();
    state.loggedIn = json.value(u"is_logged_in"_s).toBool();
    state.verified = json.value(u"is_verified"_s).toBool();
    state.userId = json.value(u"user_id"_s).toString();
    state.deviceId = json.value(u"device_id"_s).toString();
    state.homeserverUrl = json.value(u"homeserver_url"_s).toString();
    state.displayName = json.value(u"displayname"_s).toString();
    state.avatarUrl = json.value(u"avatar_url"_s).toString();
    return state;
}
}
