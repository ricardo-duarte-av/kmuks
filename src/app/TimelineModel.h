// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/AccountStore.h"
#include "core/BridgeDelivery.h"
#include "core/Outbox.h"
#include "core/TimelineContent.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>
#include <QQmlParserStatus>

namespace kmuks
{
class Account;

/**
 * The timeline of one room, newest first (for a bottom-to-top ListView): messages not yet accepted by
 * gomuks (outbox), then gomuks' local echoes, then the timeline itself. Loads older history on
 * demand with `paginate`.
 */
class TimelineModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY accountChanged)
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY roomIdChanged)
    /**
     * Set for one thread (MSC3440): its root, then its messages. Pages come from the homeserver
     * (paginate_manual); live ones from the room's timeline, which has thread messages too.
     */
    Q_PROPERTY(QString threadRootId READ threadRootId WRITE setThreadRootId NOTIFY threadRootIdChanged)
    /** Messages that were unread when the room was opened (0: none); the marker sits above them. */
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadMarkerChanged)
    /** List mode: only these events (pinned messages, say), newest first, fetched if needed. */
    Q_PROPERTY(QStringList eventIds READ eventIds WRITE setEventIds NOTIFY eventIdsChanged)
    /** Context mode: the messages around this event (get_event_context). */
    Q_PROPERTY(QString contextEventId READ contextEventId WRITE setContextEventId NOTIFY contextEventIdChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasMoreHistory READ hasMoreHistory NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString roomName READ roomName NOTIFY roomChanged)
    Q_PROPERTY(QString topic READ topic NOTIFY roomChanged)
    /** The topic for LinkedText: links, and pills for the users and rooms it names. */
    Q_PROPERTY(QString topicHtml READ topicHtml NOTIFY roomChanged)
    Q_PROPERTY(QUrl roomAvatar READ roomAvatar NOTIFY roomChanged)
    Q_PROPERTY(bool encrypted READ encrypted NOTIFY roomChanged)
    Q_PROPERTY(QString typingText READ typingText NOTIFY typingChanged)
    /** gomuks' preferences as they apply in this room, for the delegates (by key). */
    Q_PROPERTY(QVariantMap prefs READ prefs NOTIFY prefsChanged)
    /** The pinned messages (m.room.pinned_events), newest pin last. */
    Q_PROPERTY(QStringList pinnedEventIds READ pinnedEventIds NOTIFY roomChanged)
    /** Whether the user may change the pinned messages. */
    Q_PROPERTY(bool canPin READ canPin NOTIFY roomChanged)
    /** Goes up when messages were fetched or changed (for previews of them outside the timeline). */
    Q_PROPERTY(int fetchRevision MEMBER m_fetchRevision NOTIFY eventFetched)

public:
    enum Roles {
        KeyRole = Qt::UserRole + 1,
        EventIdRole,
        SenderRole,
        SenderNameRole,
        SenderAvatarRole,
        SenderColorRole,
        IsOwnRole,
        KindRole,
        TextRole,
        PlainTextRole,
        BigEmojiRole,
        EditedRole,
        /** Deleted (redacted), whether its content is shown or not. */
        RedactedRole,
        /** Deleted, and its content shown anyway. */
        ViewingRedactedRole,
        /** Who deleted it and why ("Deleted by Bob: spam"), for a deleted message. */
        RedactionInfoRole,
        TimestampRole,
        TimeTextRole,
        ShowHeaderRole,
        DayLabelRole,
        MediaUrlRole,
        MediaWidthRole,
        MediaHeightRole,
        FileNameRole,
        FileSizeRole,
        ReactionsRole,
        ReplyToEventIdRole,
        ReplySenderNameRole,
        ReplyTextRole,
        SendStateRole,
        SendErrorRole,
        LocalIdRole,
        DecryptionErrorRole,
        MediaMxcRole,
        MediaEncryptedRole,
        ThumbnailUrlRole,
        BlurhashUrlRole,
        DurationRole,
        /** A gallery's pictures and videos: [{kind, url, thumbnailUrl, blurhashUrl, width, height, mxc, encrypted, fileName, duration, warning, warningText}]. */
        GalleryRole,
        /** Media hidden until asked for: MediaInfo's warning and warningText. */
        MediaWarningRole,
        MediaWarningTextRole,
        /** For audio: a voice message (MSC3245). */
        IsVoiceRole,
        /** For audio: the waveform, as levels from 0 to 1. */
        WaveformRole,
        /** For videos that are really GIFs (bridged); for images, whether it is a GIF. */
        IsGifRole,
        MimeTypeRole,
        /** For a poll: {question, answers: [{id, text}], maxSelections, disclosed}. */
        PollRole,
        /** For a location: {latitude, longitude, description, uri}. */
        LocationRole,
        /** Link previews the sender attached: [{url, title, description, siteName, imageUrl, imageWidth, imageHeight, blurhash}]. */
        PreviewsRole,
        /** The account (Matrix ID) that sent a message under another profile; empty for any other message. */
        ViaSenderRole,
        /** The sending account's own name and colour, whatever profile the message shows. */
        AccountNameRole,
        AccountColorRole,
        CanEditRole,
        /** Others whose read receipt is at this message: [{ userId, name, avatar }]. */
        ReadByRole,
        /** The last message read before the room was opened: "new messages" start below it. */
        UnreadMarkerRole,
        /** For a message in a thread (main timeline only): its root, and a preview of it. */
        ThreadRootRole,
        ThreadRootTextRole,
        /** For a thread's root (main timeline only): how many messages the thread has. */
        ThreadRepliesRole,
        /**
         * MSC4604 buttons: [{ id, label, emoji, imageUrl, style, row, action (link, copy, command,
         * unsupported), target, parameters, forMe }].
         */
        ButtonsRole,
        /** For the user's own messages in bridged rooms: "sent", "delivered", "failed", or empty. */
        BridgeDeliveryRole,
        /** Why the bridge failed to deliver it, if it said. */
        BridgeErrorRole,
    };
    Q_ENUM(Roles)

    explicit TimelineModel(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    QStringList pinnedEventIds() const;
    bool canPin() const;
    /** Pins or unpins @p eventId; @p done gets an error, or nothing. */
    Q_INVOKABLE void setPinned(const QString &eventId, bool pinned);
    /** A one-line text for any message of the room (fetched if not loaded): for pins. */
    Q_INVOKABLE QString messagePreview(const QString &eventId);
    /** A message's text as first sent, before any edit. */
    Q_INVOKABLE QString originalText(const QString &eventId) const;
    /** The sender's name of a message, if known. */
    Q_INVOKABLE QString messageSender(const QString &eventId) const;
    QVariantMap prefs() const
    {
        return m_prefs;
    }
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);
    QString threadRootId() const
    {
        return m_threadRootId;
    }
    void setThreadRootId(const QString &rootId);
    int unreadCount() const
    {
        return m_unreadCount;
    }
    /** The row of the unread marker, or -1 while older messages must still load to place it. */
    Q_INVOKABLE int unreadMarkerRow() const;
    QStringList eventIds() const
    {
        return m_eventIds;
    }
    void setEventIds(const QStringList &eventIds);
    QString contextEventId() const
    {
        return m_contextEventId;
    }
    void setContextEventId(const QString &eventId);
    bool loading() const
    {
        return m_paginating;
    }
    bool hasMoreHistory() const;
    QString error() const
    {
        return m_error;
    }
    QString roomName() const;
    QString topic() const;
    QString topicHtml() const;
    QUrl roomAvatar() const;
    bool encrypted() const;
    QString typingText() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override;
    void componentComplete() override;

    /** Loads an older page of history, unless already loading or at the start of the room. */
    Q_INVOKABLE void loadMore();
    /** Sends a text message (markdown, handled by gomuks), optionally as a reply. */
    Q_INVOKABLE void sendText(const QString &text, const QString &replyToEventId = {}, const QStringList &mentions = {}, const QVariantList &previews = {});
    /** Replaces the text of one of our own messages. */
    /**
     * Sends @p text as the command @p command ({source, command, arguments}, from
     * CompletionModel::commandFor): gomuks runs its own and answers with commandReply; a bot's
     * is a message to the bot (MSC4391).
     */
    Q_INVOKABLE void sendCommand(const QString &text, const QVariantMap &command, const QString &replyToEventId = {});
    Q_INVOKABLE void editMessage(const QString &eventId, const QString &text);
    /** Our newest message that can be edited: { eventId, text }, or an empty object. */
    Q_INVOKABLE QVariantMap lastEditable() const;
    /** The text to edit for @p eventId (its latest version). */
    Q_INVOKABLE QString editableText(const QString &eventId) const;
    /** Reacts with @p key: an emoji, or a custom emoji's mxc URI (with its @p shortcode). */
    Q_INVOKABLE void react(const QString &eventId, const QString &key, const QString &shortcode = {});
    /** Sends a sticker from an image pack: {mxc, body, info} as EmojiPickerModel::choose gives. */
    /** Votes in the poll @p pollEventId: @p answerIds (empty takes the vote back). */
    Q_INVOKABLE void votePoll(const QString &pollEventId, const QStringList &answerIds);
    /** Starts a poll (MSC3381). Results show to voters as they vote if @p disclosed, else when it ends. */
    Q_INVOKABLE void sendPoll(const QString &question, const QStringList &answers, int maxSelections, bool disclosed);
    /** Ends the poll @p pollEventId (its creator, or a moderator). */
    Q_INVOKABLE void endPoll(const QString &pollEventId);
    Q_INVOKABLE void sendSticker(const QVariantMap &sticker, const QString &replyToEventId = {});
    Q_INVOKABLE void redact(const QString &eventId, const QString &reason = {});
    /**
     * Shows a deleted message's content (as gomuks web's View content: gomuks' copy if it kept one,
     * else from the homeserver, which usually only lets server admins), or hides it again. Fails
     * with errorChanged.
     */
    Q_INVOKABLE void viewRedacted(const QString &eventId, bool view);
    /** Marks the newest event as read, if it isn't already. */
    Q_INVOKABLE void markRead();
    Q_INVOKABLE void resend(const QString &localId);
    Q_INVOKABLE void discard(const QString &localId);
    /** Index of the row showing @p eventId, or -1 if it isn't loaded. */
    Q_INVOKABLE int indexOfEvent(const QString &eventId) const;
    /** Whether the row at @p row arrived from someone else while the room was open and hasn't been
     * shown arriving yet; asking marks it shown. */
    Q_INVOKABLE bool takeFresh(int row);
    /** Presses a command button of @p eventId; @p arguments are its parameters' values. */
    Q_INVOKABLE void pressButton(const QString &eventId, const QString &buttonId, const QVariantMap &arguments = {});

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    /** A button press could not be sent. */
    void buttonPressFailed(const QString &error);
    void threadRootIdChanged();
    void eventIdsChanged();
    void unreadMarkerChanged();
    void contextEventIdChanged();
    void loadingChanged();
    void errorChanged();
    void roomChanged();
    void typingChanged();
    void prefsChanged();
    void eventFetched();
    /** gomuks' answer to one of its commands, as HTML (or an error, as plain text). */
    void commandReply(const QString &html, bool error);

private:
    struct Item {
        enum Source {
            Timeline,
            Echo,
            Queued,
        };
        Source source = Timeline;
        qint64 rowId = 0;
        QString localId;
    };

    const RoomData *room() const;
    AccountStore *store() const;
    void reload();
    void connectStore();
    /** Rows that show any of @p userIds, whose member events just arrived, are redrawn. */
    void refreshMembers(const QSet<QString> &userIds);
    /** The line drawn for a hidden event. */
    QString hiddenText(const Event &event) const;
    /** Re-reads the preferences; reloads if what the timeline shows changed and @p reloadIfNeeded. */
    void updatePreferences(bool reloadIfNeeded);
    /** gomuks' HTML ready to show: inline images as the preferences say, and links to users and rooms as pills. */
    QString richText(const QString &html) const;
    QList<Item> timelineItems(const QList<TimelineRow> &rows) const;
    QList<Item> frontItems() const;
    void refreshFront();
    void appendNewer(const QList<TimelineRow> &rows);
    /** Notes which of @p items came from others, as they arrive. */
    void markFresh(const QList<Item> &items);
    void prependOlder(const QList<TimelineRow> &rows);
    void eventsUpdated(const QList<qint64> &rowIds);
    void loadRoomState();
    const DisplayContent &content(const Item &item) const;
    EventPtr eventFor(const Item &item) const;
    QString stateText(const Event &event) const;
    QVariantList reactions(const Event &event) const;
    /** Event ID of the user's own reaction with @p key to @p eventId, if any. */
    QString ownReaction(const QString &eventId, const QString &key) const;
    QString replyText(const QString &eventId) const;
    QString senderName(const QString &userId) const;
    QUrl senderAvatar(const QString &userId) const;
    void setError(const QString &error);
    void fetchReplyTargets(int first, int count);
    void requestEvent(const QString &eventId);
    void updateReceipts();
    void updateBridgeDelivery();
    void updateUnreadMarker();
    bool isThreadMode() const
    {
        return !m_threadRootId.isEmpty();
    }
    /** Thread mode: whether @p event is a message of this thread. */
    bool inThread(const Event &event) const;
    /** Thread mode: the thread's rows, newest first, root last. */
    QList<Item> threadItems() const;
    /** Thread mode: brings the rows up to date, inserting where it can rather than resetting. */
    void refreshThread();
    void loadThreadPage();
    void countThreads();
    /** List or context mode: a fixed set of events, not the live timeline. */
    bool isListMode() const
    {
        return !m_eventIds.isEmpty() || !m_contextEventId.isEmpty();
    }
    /** List or context mode: its rows, newest first. */
    QList<Item> listItems() const;
    void refreshList();
    void loadContext();

    QPointer<Account> m_account;
    QString m_roomId;
    QList<Item> m_items;
    /** How many of m_items come before the timeline (outbox and local echoes). */
    int m_frontCount = 0;
    bool m_paginating = false;
    bool m_completed = false;
    TimelineFilter m_filter;
    int m_fetchRevision = 0;
    QVariantMap m_prefs;
    bool m_roomLoaded = false;
    QString m_error;
    qint64 m_lastMarkedRead = 0;
    QSet<QString> m_requestedEvents;
    /** Shown event row → users whose newest read receipt is there (or on a hidden event after it). */
    QHash<qint64, QStringList> m_readBy;
    /** When each reader read up to where they are shown (ms since the epoch). */
    QHash<QString, qint64> m_readAt;
    /** How the user's messages fared on the bridged network, by event ID. */
    QHash<QString, BridgeDelivery> m_bridgeDelivery;
    /** Rows that arrived from others while the room was open, not yet shown arriving. */
    QSet<qint64> m_freshRowIds;
    qint64 m_unreadMarkerRowId = 0;
    QString m_threadRootId;
    QStringList m_eventIds;
    QString m_contextEventId;
    /** Context mode: the events get_event_context gave. */
    QStringList m_contextIds;
    /** Thread mode: rows of messages fetched with paginate_manual. */
    QSet<qint64> m_threadRowIds;
    QString m_threadNextBatch;
    bool m_threadHasMore = true;
    /** Main timeline: messages seen per thread root. */
    QHash<QString, int> m_threadCounts;
    /** Unread messages when the room was opened; the marker goes above that many. -1 once placed. */
    int m_unreadAtOpen = 0;
    int m_unreadCount = 0;
    QList<QMetaObject::Connection> m_connections;
    mutable QHash<qint64, DisplayContent> m_contentCache;
    mutable DisplayContent m_scratchContent;
};
}
