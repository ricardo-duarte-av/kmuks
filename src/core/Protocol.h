// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wire types for gomuks' sync payloads (pkg/hicli/jsoncmd/events.go, pkg/hicli/database). Kept
// close to the JSON: content stays a QJsonObject, only what the client reasons about is lifted out.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <memory>

namespace kmuks
{
/** A gomuks event row (`database.Event`). For encrypted events, decrypted holds the cleartext. */
struct Event {
    qint64 rowId = 0;
    qint64 timelineRowId = 0;
    QString roomId;
    QString eventId;
    QString sender;
    QString type;
    QString stateKey;
    bool hasStateKey = false;
    qint64 timestamp = 0;
    QJsonObject content;
    QJsonObject decrypted;
    QString decryptedType;
    QJsonObject unsignedData;
    QJsonObject localContent;
    QString transactionId;
    QString redactedBy;
    QString relatesTo;
    QString relationType;
    QString decryptionError;
    QString sendError;
    /** A local echo gomuks hasn't finished sending yet. */
    bool pending = false;
    /** Reaction key → count, aggregated by gomuks. Keys may be mxc:// URIs (custom emoji). */
    QJsonObject reactions;
    qint64 lastEditRowId = 0;
    int unreadType = 0;

    /** The type to render: the decrypted type for encrypted events. */
    QString effectiveType() const
    {
        return decryptedType.isEmpty() ? type : decryptedType;
    }
    /** The content to render: the decrypted content for encrypted events. */
    QJsonObject effectiveContent() const
    {
        return decryptedType.isEmpty() ? content : decrypted;
    }
    QString previewText() const;
    /** MSC4144: the profile a message is sent as (bridges, bots speaking for others), if valid. */
    QJsonObject perMessageProfile() const;

    static Event fromJson(const QJsonObject &json);
};
using EventPtr = std::shared_ptr<const Event>;

/** Room metadata (`database.Room`). */
struct RoomMeta {
    QString roomId;
    QJsonObject creationContent;
    QJsonObject tombstone;
    QString name;
    int nameQuality = 0;
    QString avatar;
    bool explicitAvatar = false;
    QString dmUserId;
    QString topic;
    QString canonicalAlias;
    QStringList heroes;
    int joinedMemberCount = 0;
    int invitedMemberCount = 0;
    bool encrypted = false;
    bool hasMemberList = false;
    qint64 previewEventRowId = 0;
    qint64 sortingTimestamp = 0;
    int unreadHighlights = 0;
    int unreadNotifications = 0;
    int unreadMessages = 0;
    bool markedUnread = false;

    QString roomType() const;
    bool isSpace() const;

    static RoomMeta fromJson(const QJsonObject &json);
};

struct TimelineRow {
    qint64 timelineRowId = 0;
    qint64 eventRowId = 0;
};

struct Receipt {
    QString userId;
    QString receiptType;
    QString threadId;
    QString eventId;
    qint64 timestamp = 0;
};

struct SpaceEdge {
    QString childId;
    QString order;
    bool suggested = false;
    bool canonical = false;

    static SpaceEdge fromJson(const QJsonObject &json);
};

/** A pending invite: only the stripped state from the invite is known. */
struct InvitedRoom {
    QString roomId;
    qint64 createdAt = 0;
    QString name;
    QString avatar;
    QString topic;
    QString inviter;
    QString inviterName;
    bool isDirect = false;
    bool isSpace = false;

    static InvitedRoom fromJson(const QJsonObject &json, const QString &ownUserId);
};

/** `client_state`: whether gomuks is logged in to Matrix and its session verified. */
struct ClientState {
    bool initialized = false;
    bool loggedIn = false;
    bool verified = false;
    QString userId;
    QString deviceId;
    QString homeserverUrl;
    QString displayName;
    QString avatarUrl;

    static ClientState fromJson(const QJsonObject &json);
};
}
