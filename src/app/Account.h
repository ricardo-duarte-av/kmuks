// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "MediaTransfers.h"
#include "RoomListModel.h"
#include "core/GomuksConnection.h"

#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>

#include <memory>

class QThread;

namespace kmuks
{
class AccountStore;
class ExecClient;
class GomuksHttp;
class MediaTransfers;
class Outbox;
class Session;

/** One gomuks backend the user is logged in to: its connection, data and commands. */
class Account : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Accounts come from AccountManager")

    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString serverUrl READ serverUrl CONSTANT)
    Q_PROPERTY(QString username READ username CONSTANT)
    Q_PROPERTY(QString userId READ userId NOTIFY clientStateChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY clientStateChanged)
    Q_PROPERTY(QString avatarMxc READ avatarMxc NOTIFY clientStateChanged)
    Q_PROPERTY(bool matrixLoggedIn READ matrixLoggedIn NOTIFY clientStateChanged)
    Q_PROPERTY(bool verified READ verified NOTIFY clientStateChanged)
    Q_PROPERTY(bool clientStateKnown READ clientStateKnown NOTIFY clientStateChanged)
    Q_PROPERTY(State connectionState READ connectionState NOTIFY connectionStatusChanged)
    Q_PROPERTY(QString connectionError READ connectionError NOTIFY connectionStatusChanged)
    Q_PROPERTY(int retryInSeconds READ retryInSeconds NOTIFY connectionStatusChanged)
    Q_PROPERTY(int initialSyncRooms READ initialSyncRooms NOTIFY connectionStatusChanged)
    Q_PROPERTY(bool initialSyncDone READ initialSyncDone NOTIFY initialSyncDoneChanged)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY syncStatusChanged)
    Q_PROPERTY(QString syncError READ syncError NOTIFY syncStatusChanged)
    Q_PROPERTY(bool needsPassword READ needsPassword NOTIFY needsPasswordChanged)
    Q_PROPERTY(kmuks::RoomListModel *rooms READ rooms CONSTANT)
    Q_PROPERTY(kmuks::SpaceListModel *spaces READ spaces CONSTANT)
    Q_PROPERTY(kmuks::MediaTransfers *transfers READ transfers CONSTANT)

public:
    enum State {
        Idle = ConnectionStatus::Idle,
        Connecting = ConnectionStatus::Connecting,
        Initializing = ConnectionStatus::Initializing,
        Live = ConnectionStatus::Live,
        Retrying = ConnectionStatus::Retrying,
        AuthFailed = ConnectionStatus::AuthFailed,
    };
    Q_ENUM(State)

    Account(const QString &id, const QUrl &server, const QString &username, QObject *parent = nullptr);
    ~Account() override;

    QString id() const
    {
        return m_id;
    }
    QString serverUrl() const;
    QUrl server() const
    {
        return m_server;
    }
    QString username() const
    {
        return m_username;
    }
    QString userId() const;
    QString displayName() const;
    QString avatarMxc() const;
    bool matrixLoggedIn() const;
    bool verified() const;
    bool clientStateKnown() const
    {
        return m_clientStateKnown;
    }
    State connectionState() const
    {
        return State(m_status.state);
    }
    QString connectionError() const
    {
        return m_status.error;
    }
    int retryInSeconds() const
    {
        return int((m_status.retryInMs + 999) / 1000);
    }
    int initialSyncRooms() const
    {
        return m_status.rooms;
    }
    bool initialSyncDone() const;
    QString syncStatus() const;
    QString syncError() const;
    bool needsPassword() const
    {
        return m_needsPassword;
    }

    AccountStore *store() const
    {
        return m_store;
    }
    ExecClient *exec() const
    {
        return m_exec;
    }
    GomuksHttp *http() const
    {
        return m_http;
    }
    RoomListModel *rooms() const
    {
        return m_rooms;
    }
    SpaceListModel *spaces() const
    {
        return m_spaces;
    }
    MediaTransfers *transfers() const
    {
        return m_transfers;
    }
    Outbox *outbox() const
    {
        return m_outbox;
    }

    /** Starts connecting with @p password (from the keychain, or typed in after AuthFailed). */
    void start(const QString &password);
    void stop();
    Q_INVOKABLE void reconnectNow(bool force = false);

    /** `image://kmuks/<account>/<server>/<media>` for an mxc:// URI, or empty. */
    Q_INVOKABLE QUrl mediaImageUrl(const QString &mxc, bool avatarThumbnail = true) const;
    /** Like mediaImageUrl, for media in an event (possibly end-to-end encrypted). */
    QUrl mediaUrl(const QString &mxc, bool encrypted, bool avatarThumbnail = false) const;
    /** Data to drop when the account is removed (the outbox). */
    void wipeLocalData();

    /** Sets the read receipt in @p roomId at @p eventId. */
    void markRead(const QString &roomId, const QString &eventId);
    /** Queues a text message (markdown) for @p roomId in the outbox. */
    void sendText(const QString &roomId, const QString &text);

    Q_INVOKABLE bool isInvite(const QString &roomId) const;

    /** Marks everything in @p roomId as read (its newest event) and clears "marked unread". */
    Q_INVOKABLE void markRoomRead(const QString &roomId);
    Q_INVOKABLE void setMarkedUnread(const QString &roomId, bool unread);
    /** Adds or removes a room tag such as m.favourite or m.lowpriority. */
    Q_INVOKABLE void setRoomTag(const QString &roomId, const QString &tag, bool on);
    Q_INVOKABLE void setMuted(const QString &roomId, bool muted);
    Q_INVOKABLE bool isMuted(const QString &roomId) const;
    /**
     * Opens a direct chat with @p userId: the existing one, or a new (encrypted) room inviting them.
     * @p done(roomId, error) runs when the room is known (it may take a moment to arrive).
     */
    Q_INVOKABLE void startDirectChat(const QString &userId, const QJSValue &done = {});
    /** Joins a room by ID or alias (#room:server), or a matrix.to link to one. */
    Q_INVOKABLE void joinRoom(const QString &roomIdOrAlias, const QJSValue &done = {});
    /** Creates a room; @p done(roomId, error). */
    Q_INVOKABLE void createRoom(const QString &name, const QString &topic, bool isPublic, bool encrypted, const QJSValue &done = {});
    Q_INVOKABLE void leaveRoom(const QString &roomId, const QJSValue &done = {});
    /** Tells the room we are typing (for @p timeoutMs), or that we stopped (0). */
    Q_INVOKABLE void setTyping(const QString &roomId, int timeoutMs);

    /** Joins an invited room; @p done(error) runs with an empty error on success. */
    Q_INVOKABLE void acceptInvite(const QString &roomId, const QJSValue &done = {});
    Q_INVOKABLE void declineInvite(const QString &roomId, const QJSValue &done = {});

    /** Mark that no password is available, so the UI asks for it. */
    void setNeedsPassword(bool needs);

Q_SIGNALS:
    void clientStateChanged();
    void connectionStatusChanged();
    void initialSyncDoneChanged();
    void syncStatusChanged();
    void needsPasswordChanged();

private:
    void onStatus(const ConnectionStatus &status);

    QString m_id;
    QUrl m_server;
    QString m_username;
    std::shared_ptr<Session> m_session;
    GomuksHttp *m_http;
    ExecClient *m_exec;
    AccountStore *m_store;
    RoomListModel *m_rooms;
    SpaceListModel *m_spaces;
    Outbox *m_outbox;
    MediaTransfers *m_transfers;
    QThread *m_thread;
    GomuksConnection *m_connection;
    ConnectionStatus m_status;
    bool m_clientStateKnown = false;
    bool m_needsPassword = false;
};
}
