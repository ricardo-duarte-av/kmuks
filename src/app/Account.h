// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "MediaTransfers.h"
#include "RoomListModel.h"
#include "core/GomuksConnection.h"
#include "core/BotCommands.h"
#include "core/Preferences.h"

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
class BridgeScanner;

/** One gomuks backend the user is logged in to: its connection, data and commands. */
/** gomuks' preferences (core, no QML) as a QML type. */
struct PreferencesForeign {
    Q_GADGET
    QML_FOREIGN(kmuks::Preferences)
    QML_NAMED_ELEMENT(Preferences)
    QML_UNCREATABLE("Each Account has one")
};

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
    /** gomuks' preferences, shared with gomuks web and xmuks. */
    Q_PROPERTY(kmuks::Preferences *preferences READ preferences CONSTANT)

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
    /** gomuks' own slash commands (get_command_definitions), once fetched. */
    const QList<BotCommand> &gomuksCommands() const
    {
        return m_gomuksCommands;
    }
    Preferences *preferences() const
    {
        return m_preferences;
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
    /** A matrix.to link to @p userId (what mentions link to). */
    Q_INVOKABLE QString permalink(const QString &userId) const;
    /**
     * gomuks' sanitised HTML with its inline images (`_gomuks/media/...`) made loadable here; with
     * @p show false, their alt text instead. Custom emoji are @p emojiHeight tall (0: a line).
     */
    Q_INVOKABLE QString inlineImages(const QString &html, bool show = true, int emojiHeight = 0) const;
    /**
     * inlineImages, and links to users and rooms as pills (see Pills.h). Users go by their name in
     * @p roomId, asked for if it isn't known yet.
     */
    Q_INVOKABLE QString richText(const QString &html, const QString &roomId, bool showImages = true, int emojiHeight = 0);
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
    /** Joins with servers to join through (from a link's via=). */
    Q_INVOKABLE void joinRoomVia(const QString &roomIdOrAlias, const QStringList &via, const QJSValue &done = {});
    /**
     * What a link points at in Matrix: {kind: "user" or "room", identifier, eventId, via,
     * joinedRoomId (if the user is in that room)}; empty for other links.
     */
    Q_INVOKABLE QVariantMap resolveLink(const QString &link) const;
    /** Whether the user is in @p roomId. */
    Q_INVOKABLE bool isJoined(const QString &roomId) const;
    /** The rooms (not spaces) the user is in, by name: [{roomId, name, avatar}]. */
    Q_INVOKABLE QVariantList joinedRooms() const;
    /** Rooms something can be shared or forwarded to (not spaces, not replaced ones, and where the
     * user may post), most recent first: [{roomId, name, avatar, direct}]. */
    Q_INVOKABLE QVariantList shareTargets() const;
    /** Whether @p eventId of @p roomId is a message that can be forwarded (known, not redacted). */
    Q_INVOKABLE bool canForward(const QString &roomId, const QString &eventId) const;
    /** Sends a copy of message @p eventId of @p roomId (latest edit, without its reply, thread or
     * mentions) to @p targetRoomId as @p target, which may be another account. */
    Q_INVOKABLE bool forwardEvent(const QString &roomId, const QString &eventId, kmuks::Account *target, const QString &targetRoomId) const;
    /**
     * Fetches the member events of @p userIds in @p roomId that aren't known yet (for their
     * names and avatars there). Requests made in the same turn of the event loop go to gomuks
     * together, as one get_specific_room_state.
     */
    void requestMembers(const QString &roomId, const QStringList &userIds);
    Q_INVOKABLE void requestMember(const QString &roomId, const QString &userId)
    {
        requestMembers(roomId, {userId});
    }
    /**
     * Fetches the state of the emoji and sticker packs the user subscribed to in other rooms
     * (m.image_pack.rooms), which only comes with those rooms' state otherwise.
     */
    void loadEmojiPacks();
    /** Fetches the whole member list of @p roomId, if not done yet (for member lists and completion). */
    Q_INVOKABLE void loadMembers(const QString &roomId);
    /** What the room is bridged to, as far as known: {network, networkAvatar (URL), channel}, or empty. */
    Q_INVOKABLE QVariantMap bridgeInfo(const QString &roomId) const;
    BridgeScanner *bridges() const
    {
        return m_bridges;
    }
    /**
     * Asks gomuks for a preview of @p url (its image uploaded, encrypted if @p encrypt), to
     * attach to a message: @p done(preview as sent, the preview for display, error).
     */
    Q_INVOKABLE void urlPreview(const QString &url, bool encrypt, const QJSValue &done);
    /** A link preview (com.beeper.linkpreviews item) for display: see TimelineModel's previews. */
    QVariantMap displayPreview(const QJsonObject &preview) const;
    /** Creates a room; @p done(roomId, error). */
    Q_INVOKABLE void createRoom(const QString &name, const QString &topic, bool isPublic, bool encrypted, const QJSValue &done = {});
    Q_INVOKABLE void leaveRoom(const QString &roomId, const QJSValue &done = {});
    /** Tells the room we are typing (for @p timeoutMs), or that we stopped (0). */
    /**
     * Runs a gomuks command for QML: @p done(error, data) gets an empty error and gomuks' answer
     * on success. @p write: the command has side effects (sent once, retried safely).
     */
    Q_INVOKABLE void exec(const QString &command, const QVariant &params, bool write, const QJSValue &done = {});
    /** Global account data of @p type (its content), and setting it. */
    Q_INVOKABLE QVariantMap accountData(const QString &type) const;
    Q_INVOKABLE void setAccountData(const QString &type, const QVariantMap &content, const QJSValue &done = {});
    /** A room's name as the room list shows it, and its avatar. */
    Q_INVOKABLE QString roomDisplayName(const QString &roomId) const;
    Q_INVOKABLE QUrl roomAvatar(const QString &roomId) const;
    /** The direct chat with @p userId, if there is one. */
    Q_INVOKABLE QString directChatWith(const QString &userId) const;
    Q_INVOKABLE bool isIgnored(const QString &userId) const;
    Q_INVOKABLE void setIgnored(const QString &userId, bool ignored, const QJSValue &done = {});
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
    /** Global account data of these types changed. */
    void accountDataChanged(const QStringList &types);
    void gomuksCommandsChanged();
    /** The packs of subscribed rooms arrived (see loadEmojiPacks). */
    void emojiPacksChanged();

private:
    void onStatus(const ConnectionStatus &status);

    QString m_id;
    QUrl m_server;
    BridgeScanner *m_bridges = nullptr;
    QString m_username;
    std::shared_ptr<Session> m_session;
    GomuksHttp *m_http;
    ExecClient *m_exec;
    AccountStore *m_store;
    RoomListModel *m_rooms;
    SpaceListModel *m_spaces;
    Outbox *m_outbox;
    MediaTransfers *m_transfers;
    Preferences *m_preferences = nullptr;
    QList<BotCommand> m_gomuksCommands;
    void fetchCommands();
    void sendMemberRequests();
    /** Member events waiting to be asked for: room ID → user IDs. */
    QHash<QString, QStringList> m_memberRequests;
    QSet<QString> m_loadingMembers;
    QThread *m_thread;
    GomuksConnection *m_connection;
    ConnectionStatus m_status;
    bool m_clientStateKnown = false;
    bool m_needsPassword = false;
};
}
