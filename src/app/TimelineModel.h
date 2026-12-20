// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/AccountStore.h"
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
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasMoreHistory READ hasMoreHistory NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString roomName READ roomName NOTIFY roomChanged)
    Q_PROPERTY(QString topic READ topic NOTIFY roomChanged)
    Q_PROPERTY(QUrl roomAvatar READ roomAvatar NOTIFY roomChanged)
    Q_PROPERTY(bool encrypted READ encrypted NOTIFY roomChanged)
    Q_PROPERTY(QString typingText READ typingText NOTIFY typingChanged)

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
        DurationRole,
        CanEditRole,
        /** Others whose read receipt is at this message: [{ userId, name, avatar }]. */
        ReadByRole,
        /** The last message read before the room was opened: "new messages" start below it. */
        UnreadMarkerRole,
    };
    Q_ENUM(Roles)

    explicit TimelineModel(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);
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
    Q_INVOKABLE void sendText(const QString &text, const QString &replyToEventId = {}, const QStringList &mentions = {});
    /** Replaces the text of one of our own messages. */
    Q_INVOKABLE void editMessage(const QString &eventId, const QString &text);
    /** Our newest message that can be edited: { eventId, text }, or an empty object. */
    Q_INVOKABLE QVariantMap lastEditable() const;
    /** The text to edit for @p eventId (its latest version). */
    Q_INVOKABLE QString editableText(const QString &eventId) const;
    Q_INVOKABLE void react(const QString &eventId, const QString &key);
    Q_INVOKABLE void redact(const QString &eventId, const QString &reason = {});
    /** Marks the newest event as read, if it isn't already. */
    Q_INVOKABLE void markRead();
    Q_INVOKABLE void resend(const QString &localId);
    Q_INVOKABLE void discard(const QString &localId);
    /** Index of the row showing @p eventId, or -1 if it isn't loaded. */
    Q_INVOKABLE int indexOfEvent(const QString &eventId) const;

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    void loadingChanged();
    void errorChanged();
    void roomChanged();
    void typingChanged();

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
    QList<Item> timelineItems(const QList<TimelineRow> &rows) const;
    QList<Item> frontItems() const;
    void refreshFront();
    void appendNewer(const QList<TimelineRow> &rows);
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
    void updateReceipts();
    void updateUnreadMarker();

    QPointer<Account> m_account;
    QString m_roomId;
    QList<Item> m_items;
    /** How many of m_items come before the timeline (outbox and local echoes). */
    int m_frontCount = 0;
    bool m_paginating = false;
    bool m_completed = false;
    bool m_roomLoaded = false;
    QString m_error;
    qint64 m_lastMarkedRead = 0;
    QSet<QString> m_requestedEvents;
    /** Shown event row → users whose newest read receipt is there (or on a hidden event after it). */
    QHash<qint64, QStringList> m_readBy;
    qint64 m_unreadMarkerRowId = 0;
    /** Unread messages when the room was opened; the marker goes above that many. -1 once placed. */
    int m_unreadAtOpen = 0;
    QList<QMetaObject::Connection> m_connections;
    mutable QHash<qint64, DisplayContent> m_contentCache;
    mutable DisplayContent m_scratchContent;
};
}
