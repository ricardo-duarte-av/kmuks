// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Frame.h"
#include "Protocol.h"

#include <QHash>
#include <QObject>
#include <QSet>

namespace kmuks
{
/** Everything known about one joined room. */
struct RoomData {
    RoomMeta meta;
    /** Every event row known for the room, by rowid: timeline, state, previews, replies… */
    QHash<qint64, EventPtr> events;
    QHash<QString, qint64> rowIdByEventId;
    /** Deleted messages shown with their content anyway (the user asked to see it). */
    QSet<qint64> viewingRedacted;
    /** The loaded part of the timeline, oldest first. */
    QList<TimelineRow> timeline;
    /** state type → state key → event rowid. */
    QHash<QString, QHash<QString, qint64>> state;
    QHash<QString, QJsonObject> accountData;
    /** Newest receipt per user and receipt type ("type\nuser"). */
    QHash<QString, Receipt> receipts;
    QStringList typing;
    /** Whether older events exist before the first timeline row (unknown until paginated). */
    bool hasMoreHistory = true;
    /** Whether the room's state, members aside, has been fetched with get_room_state. */
    bool stateLoaded = false;
    /** Whether the whole member list has been fetched too (only for what lists members). */
    bool membersLoaded = false;
    /** Users whose member event was asked for with get_specific_room_state. */
    QSet<QString> requestedMembers;
    /** Local echoes gomuks accepted that are not in the timeline yet, oldest first. */
    QList<qint64> pendingRowIds;

    EventPtr event(qint64 rowId) const
    {
        return events.value(rowId);
    }
    EventPtr eventById(const QString &eventId) const
    {
        const auto it = rowIdByEventId.constFind(eventId);
        return it == rowIdByEventId.constEnd() ? nullptr : events.value(*it);
    }
    EventPtr stateEvent(const QString &type, const QString &stateKey = {}) const;
    /**
     * The name and picture to show for @p userId (their m.room.member content), as gomuks web
     * shows them: a leave without either (someone who left) falls back to what they had before
     * (unsigned.prev_content); a redacted one keeps only the membership.
     */
    QJsonObject memberProfile(const QString &userId) const;
    /** Bots, such as a bridge's, that the room names as no one to count among its people (MSC4171). */
    QSet<QString> serviceMembers() const;
};

struct SyncNotification {
    QString roomId;
    qint64 eventRowId = 0;
    bool sound = false;
    bool highlight = false;
};

/**
 * One account's view of gomuks: applies frames from its connection on the GUI thread and announces
 * what changed. In memory only for now; resuming after a reconnect relies on the data being kept
 * for the life of the process.
 */
class AccountStore : public QObject
{
    Q_OBJECT
public:
    explicit AccountStore(QObject *parent = nullptr);

    void apply(const QList<Frame> &frames);
    /** Throw away everything (the backend now belongs to another Matrix account, say). */
    void clear();

    const ClientState &clientState() const
    {
        return m_clientState;
    }
    QString syncStatus() const
    {
        return m_syncStatus;
    }
    QString syncError() const
    {
        return m_syncError;
    }
    QString imageAuthToken() const
    {
        return m_imageAuthToken;
    }
    bool isInitialSyncDone() const
    {
        return m_initialSyncDone;
    }

    const RoomData *room(const QString &roomId) const;
    RoomData *mutableRoom(const QString &roomId);
    QList<QString> roomIds() const
    {
        return m_rooms.keys();
    }
    const QHash<QString, InvitedRoom> &invites() const
    {
        return m_invites;
    }
    const QHash<QString, QList<SpaceEdge>> &spaceEdges() const
    {
        return m_spaceEdges;
    }
    const QStringList &topLevelSpaces() const
    {
        return m_topLevelSpaces;
    }
    QJsonObject accountData(const QString &type) const
    {
        return m_accountData.value(type);
    }

    /** Rooms marked as direct chats in m.direct: room ID → the other user. */
    QString directChatPartner(const QString &roomId) const;
    /** An existing direct chat with @p userId (from m.direct, joined), or empty. */
    QString directChatWith(const QString &userId) const;
    /** Whether the push rules silence @p roomId (a room rule that doesn't notify). */
    bool isRoomMuted(const QString &roomId) const;
    /** A room's name as shown to the user, with the usual fallbacks. */
    QString roomDisplayName(const QString &roomId) const;
    /** A member's display name in a room, if its member event is known. */
    QString memberDisplayName(const QString &roomId, const QString &userId) const;

    /** Merge events fetched by a command (get_event, related events…) into a room. */
    /**
     * Adds or updates events outside the timeline (reply targets, thread pages) and returns their
     * row IDs. Events gomuks has not stored (row ID 0) get a negative stand-in, or the row of an
     * event already known by that ID.
     */
    QList<qint64> mergeEvents(const QString &roomId, const QList<Event> &events);
    /** Shows a deleted message's content (if known), or hides it again. */
    void setViewingRedacted(const QString &roomId, qint64 rowId, bool viewing);
    /**
     * Puts in a deleted message the content @p fetched has (gomuks' get_event with unredact) and
     * shows it. False if the message isn't known here or @p fetched has no content.
     */
    bool restoreRedactedContent(const QString &roomId, const Event &fetched);
    /**
     * Applies a `paginate` response: older timeline rows go in front of the loaded ones. Returns
     * the rows added, oldest first.
     */
    QList<TimelineRow> applyPagination(const QString &roomId, const QJsonObject &response);
    /** gomuks accepted a message to send: shows its local echo until it shows up in the timeline. */
    void addLocalEcho(const QJsonObject &event);
    /** Applies a `get_room_state` response: every current state event of the room. */
    /** Applies get_room_state's answer; @p members: whether it had the member list. */
    void applyRoomState(const QString &roomId, const QJsonArray &events, bool members);
    /** Applies get_specific_room_state's answer (events of any rooms). */
    void applySpecificState(const QJsonArray &events);

Q_SIGNALS:
    void cleared();
    void clientStateChanged();
    void syncStatusChanged();
    void imageAuthTokenChanged();
    void initialSyncDone();
    /** Rooms whose metadata, preview or account data changed (or that are new). */
    void roomsChanged(const QSet<QString> &roomIds);
    void roomsRemoved(const QStringList &roomIds);
    void invitesChanged();
    void spacesChanged();
    void accountDataChanged(const QStringList &types);
    /** New rows at the end of a room's timeline, or the timeline was replaced (reset). */
    void timelineAppended(const QString &roomId, const QList<TimelineRow> &rows);
    void timelineReset(const QString &roomId);
    /** Older rows were loaded in front of the timeline (oldest first). */
    void timelinePrepended(const QString &roomId, const QList<TimelineRow> &rows);
    void roomStateLoaded(const QString &roomId);
    /** Member events of these users arrived (by get_specific_room_state or the member list). */
    void membersChanged(const QString &roomId, const QStringList &userIds);
    /** The room's local echoes (RoomData::pendingRowIds) changed. */
    void pendingChanged(const QString &roomId);
    /** Known events that changed in place: decrypted, edited, reacted to, sent… */
    void eventsUpdated(const QString &roomId, const QList<qint64> &rowIds);
    void receiptsChanged(const QString &roomId);
    void typingChanged(const QString &roomId);
    void notificationsReceived(const QList<kmuks::SyncNotification> &notifications);
    void notificationsDismissed(const QString &roomId);
    void sendCompleted(const QString &roomId, const QString &transactionId, const QString &error);
    /** A sync was fully applied: resuming from @p serverTs gives a correct catch-up. */
    void catchupPointChanged(qint64 serverTs);
    /** Local data can't be continued from: clear it and ask for a full sync. */
    void resyncRequired();

private:
    void applySync(const QJsonObject &data);
    void applyRoom(const QString &roomId, const QJsonObject &sync, QSet<QString> &changedRooms, QList<SyncNotification> &notifications);
    QList<qint64> storeEvents(RoomData &room, const QJsonArray &events);
    void applyReceipts(RoomData &room, const QJsonObject &receipts);
    void dropEchoesInTimeline(const QString &roomId, RoomData &room);
    void applyEventsDecrypted(const QJsonObject &data);
    void applySendComplete(const QJsonObject &data);

    ClientState m_clientState;
    QString m_syncStatus;
    QString m_syncError;
    QString m_imageAuthToken;
    bool m_initialSyncDone = false;
    /** Whether the current connection has finished its initial (or catch-up) payload. */
    bool m_connectionLive = false;
    qint64 m_pendingServerTs = 0;

    QHash<QString, RoomData> m_rooms;
    QHash<QString, InvitedRoom> m_invites;
    QHash<QString, QList<SpaceEdge>> m_spaceEdges;
    QStringList m_topLevelSpaces;
    QHash<QString, QJsonObject> m_accountData;
    qint64 m_nextStandInRowId = -1;
    QHash<QString, QString> m_directPartners;
};
}

Q_DECLARE_METATYPE(kmuks::SyncNotification)
