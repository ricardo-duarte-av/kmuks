// SPDX-License-Identifier: GPL-3.0-or-later
#include "Account.h"
#include "MemberListModel.h"

#include <QGuiApplication>

#include <QFontMetrics>

#include <QRegularExpression>

#include "RoomListModel.h"
#include "core/AccountStore.h"
#include "core/Blurhash.h"
#include "core/BridgeScanner.h"
#include "core/MatrixUri.h"
#include "core/Pills.h"
#include "core/Preferences.h"
#include "core/ExecClient.h"
#include "core/GomuksHttp.h"
#include "core/Outbox.h"
#include "core/PowerLevels.h"
#include "core/ServerUrl.h"
#include "core/Session.h"

#include <KLocalizedString>
#include <QCollator>
#include <QJSEngine>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QJsonArray>
#include <QTimer>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QThread>

Q_LOGGING_CATEGORY(lcAccount, "kmuks.account", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace kmuks
{
Account::Account(const QString &id, const QUrl &server, const QString &username, QObject *parent)
    : QObject(parent)
    , m_id(id)
    , m_server(server)
    , m_username(username)
    , m_session(std::make_shared<Session>(Credentials{server, username, {}}))
    , m_http(new GomuksHttp(m_session, this))
    , m_exec(new ExecClient(m_http, this))
    , m_store(new AccountStore(this))
    , m_rooms(new RoomListModel(this, this))
    , m_spaces(new SpaceListModel(this, m_rooms, this))
    , m_outbox(new Outbox(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/outbox/"_s + id + u".json"_s,
                          [this](const OutboxEntry &entry, QObject *context, std::function<void(const ExecResult &)> done) {
                              m_exec->execOnce(entry.command, entry.params, entry.txnId, entry.startTs, context, std::move(done));
                          },
                          this))
    , m_transfers(new MediaTransfers(this))
    , m_thread(new QThread(this))
    , m_connection(new GomuksConnection(m_session))
{
    m_preferences = new Preferences(m_store,
                                    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/preferences/"_s + id + u".json"_s,
                                    [this](const QString &roomId, const QJsonObject &content, std::function<void(const QString &)> done) {
                                        QJsonObject params{{u"type"_s, QLatin1String(Preferences::AccountDataType)}, {u"content"_s, content}};
                                        if (!roomId.isEmpty()) {
                                            params.insert(u"room_id"_s, roomId);
                                        }
                                        m_exec->exec(u"set_account_data"_s, params, ExecMode::Write, this, [done](const ExecResult &result) {
                                            done(result.ok() ? QString() : (result.message.isEmpty() ? result.errcode : result.message));
                                        });
                                    },
                                    this);
    m_bridges = new BridgeScanner(m_store, m_exec, QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/bridges/"_s + id + u".json"_s, this);
    connect(m_bridges, &BridgeScanner::bridgesChanged, m_rooms, [this](const QStringList &roomIds) {
        m_rooms->refreshRooms(roomIds, {RoomListModel::BridgeAvatarRole, RoomListModel::BridgeNameRole});
    });
    m_thread->setObjectName(u"gomuks-sse-"_s + id);
    m_connection->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_connection, &QObject::deleteLater);
    m_thread->start();

    connect(m_connection, &GomuksConnection::framesReceived, m_store, &AccountStore::apply);
    connect(m_connection, &GomuksConnection::statusChanged, this, &Account::onStatus);
    connect(m_store, &AccountStore::catchupPointChanged, m_connection, &GomuksConnection::setCatchupTimestamp);
    connect(m_store, &AccountStore::resyncRequired, this, [this] {
        QMetaObject::invokeMethod(m_connection, &GomuksConnection::resetResume);
        QMetaObject::invokeMethod(m_connection, "reconnectNow", Q_ARG(bool, true));
    });
    connect(m_store, &AccountStore::clientStateChanged, this, [this] {
        m_clientStateKnown = true;
        Q_EMIT clientStateChanged();
    });
    connect(m_store, &AccountStore::initialSyncDone, this, &Account::initialSyncDoneChanged);
    connect(m_store, &AccountStore::initialSyncDone, this, &Account::fetchCommands);
    connect(m_store, &AccountStore::cleared, this, &Account::initialSyncDoneChanged);
    connect(m_store, &AccountStore::syncStatusChanged, this, &Account::syncStatusChanged);
    connect(m_store, &AccountStore::accountDataChanged, this, &Account::accountDataChanged);
    connect(m_store, &AccountStore::initialSyncDone, this, &Account::loadEmojiPacks);
    connect(m_store, &AccountStore::accountDataChanged, this, [this](const QStringList &types) {
        if (types.contains(u"m.image_pack.rooms"_s) || types.contains(u"im.ponies.emote_rooms"_s)) {
            loadEmojiPacks();
        }
    });
    connect(m_outbox, &Outbox::accepted, m_store, [this](const QString &, const QString &, const QJsonObject &event) {
        if (!event.isEmpty()) {
            m_store->addLocalEcho(event);
        }
    });
    m_outbox->start();
}

Account::~Account()
{
    QMetaObject::invokeMethod(m_connection, &GomuksConnection::stop, Qt::BlockingQueuedConnection);
    m_thread->quit();
    m_thread->wait();
}

QString Account::serverUrl() const
{
    return m_server.toString();
}

QString Account::userId() const
{
    return m_store->clientState().userId;
}

QString Account::displayName() const
{
    const QString name = m_store->clientState().displayName;
    return name.isEmpty() ? userId() : name;
}

QString Account::avatarMxc() const
{
    return m_store->clientState().avatarUrl;
}

bool Account::matrixLoggedIn() const
{
    return m_store->clientState().loggedIn;
}

bool Account::verified() const
{
    return m_store->clientState().verified;
}

void Account::fetchCommands()
{
    if (!m_gomuksCommands.isEmpty()) {
        return;
    }
    m_exec->exec(u"get_command_definitions"_s, QJsonObject(), ExecMode::Read, this, [this](const ExecResult &result) {
        if (!result.ok()) {
            return;
        }
        QList<BotCommand> commands;
        for (const QJsonValue &value : result.data.toArray()) {
            if (auto command = BotCommand::fromContent(u"@gomuks"_s, value.toObject())) {
                commands << *command;
            }
        }
        m_gomuksCommands = commands;
        Q_EMIT gomuksCommandsChanged();
    });
}

bool Account::initialSyncDone() const
{
    return m_store->isInitialSyncDone();
}

QString Account::syncStatus() const
{
    return m_store->syncStatus();
}

QString Account::syncError() const
{
    return m_store->syncError();
}

void Account::start(const QString &password)
{
    m_session->setPassword(password);
    setNeedsPassword(false);
    QMetaObject::invokeMethod(m_connection, &GomuksConnection::start);
}

void Account::stop()
{
    QMetaObject::invokeMethod(m_connection, &GomuksConnection::stop);
}

void Account::reconnectNow(bool force)
{
    QMetaObject::invokeMethod(m_connection, "reconnectNow", Q_ARG(bool, force));
}

void Account::setNeedsPassword(bool needs)
{
    if (m_needsPassword != needs) {
        m_needsPassword = needs;
        Q_EMIT needsPasswordChanged();
    }
}

QString Account::permalink(const QString &userId) const
{
    return MemberListModel::permalink(userId);
}

QUrl Account::mediaImageUrl(const QString &mxc, bool avatarThumbnail) const
{
    return mediaUrl(mxc, false, avatarThumbnail);
}

namespace
{
void runCallback(QJSValue callback, const ExecResult &result)
{
    if (callback.isCallable()) {
        callback.call({QJSValue(result.ok() ? QString() : (result.message.isEmpty() ? result.errcode : result.message))});
    }
}
}

void Account::markRead(const QString &roomId, const QString &eventId)
{
    m_exec->exec(u"mark_read"_s,
                 // Without public receipts, a private one: it still syncs our other devices.
                 QJsonObject{{u"room_id"_s, roomId},
                             {u"event_id"_s, eventId},
                             {u"receipt_type"_s, m_preferences->boolValue(u"send_read_receipts"_s, roomId) ? u"m.read"_s : u"m.read.private"_s}},
                 ExecMode::Write,
                 this,
                 [](const ExecResult &result) {
                     if (!result.ok()) {
                         qCWarning(lcAccount) << "mark_read failed:" << result.message;
                     }
                 });
}

void Account::sendText(const QString &roomId, const QString &text)
{
    if (text.trimmed().isEmpty()) {
        return;
    }
    m_outbox->enqueue(roomId,
                      u"send_message"_s,
                      QJsonObject{
                          {u"room_id"_s, roomId},
                          {u"text"_s, text.trimmed()},
                          {u"mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray()}, {u"room"_s, false}}},
                      });
}

bool Account::isInvite(const QString &roomId) const
{
    return m_store->invites().contains(roomId) && !m_store->room(roomId);
}

void Account::markRoomRead(const QString &roomId)
{
    const RoomData *room = m_store->room(roomId);
    if (!room) {
        return;
    }
    if (room->meta.markedUnread) {
        setMarkedUnread(roomId, false);
    }
    for (auto it = room->timeline.crbegin(); it != room->timeline.crend(); ++it) {
        const EventPtr event = room->event(it->eventRowId);
        if (event && event->eventId.startsWith(u'$')) {
            markRead(roomId, event->eventId);
            return;
        }
    }
    if (const EventPtr preview = room->event(room->meta.previewEventRowId); preview && preview->eventId.startsWith(u'$')) {
        markRead(roomId, preview->eventId);
    }
}

void Account::setMarkedUnread(const QString &roomId, bool unread)
{
    m_exec->exec(u"set_account_data"_s,
                 QJsonObject{{u"room_id"_s, roomId}, {u"type"_s, u"m.marked_unread"_s}, {u"content"_s, QJsonObject{{u"unread"_s, unread}}}},
                 ExecMode::Write,
                 this,
                 [](const ExecResult &) { });
}

void Account::setRoomTag(const QString &roomId, const QString &tag, bool on)
{
    const RoomData *room = m_store->room(roomId);
    if (!room) {
        return;
    }
    QJsonObject tags = room->accountData.value(u"m.tag"_s).value(u"tags"_s).toObject();
    if (on) {
        tags.insert(tag, QJsonObject());
        // A room is either a favourite or low priority.
        tags.remove(tag == u"m.favourite"_s ? u"m.lowpriority"_s : tag == u"m.lowpriority"_s ? u"m.favourite"_s : QString());
    } else {
        tags.remove(tag);
    }
    m_exec->exec(u"set_account_data"_s,
                 QJsonObject{{u"room_id"_s, roomId}, {u"type"_s, u"m.tag"_s}, {u"content"_s, QJsonObject{{u"tags"_s, tags}}}},
                 ExecMode::Write,
                 this,
                 [](const ExecResult &) { });
}

void Account::setMuted(const QString &roomId, bool muted)
{
    m_exec->exec(u"mute_room"_s, QJsonObject{{u"room_id"_s, roomId}, {u"muted"_s, muted}}, ExecMode::Write, this, [](const ExecResult &) { });
}

bool Account::isMuted(const QString &roomId) const
{
    return m_store->isRoomMuted(roomId);
}

namespace
{
/** Calls @p done(roomId, error) once @p roomId is in the store (joined rooms arrive by sync). */
void whenRoomKnown(Account *account, const QString &roomId, QJSValue done)
{
    if (!done.isCallable()) {
        return;
    }
    if (account->store()->room(roomId)) {
        done.call({QJSValue(roomId), QJSValue(QString())});
        return;
    }
    auto connection = std::make_shared<QMetaObject::Connection>();
    auto timeout = new QTimer(account);
    timeout->setSingleShot(true);
    *connection = QObject::connect(account->store(), &AccountStore::roomsChanged, account, [account, roomId, done, connection, timeout](const QSet<QString> &ids) mutable {
        if (ids.contains(roomId) && account->store()->room(roomId)) {
            QObject::disconnect(*connection);
            timeout->deleteLater();
            done.call({QJSValue(roomId), QJSValue(QString())});
        }
    });
    QObject::connect(timeout, &QTimer::timeout, account, [roomId, done, connection, timeout]() mutable {
        QObject::disconnect(*connection);
        timeout->deleteLater();
        // Joined, but not synced yet: still worth opening.
        done.call({QJSValue(roomId), QJSValue(QString())});
    });
    timeout->start(15000);
}

QString errorText(const ExecResult &result)
{
    return result.message.isEmpty() ? result.errcode : result.message;
}

/** Room ID or alias from what the user typed: an ID, an alias, or a matrix.to link. */
QString roomTarget(QString input)
{
    input = input.trimmed();
    const QString prefix = u"https://matrix.to/#/"_s;
    if (input.startsWith(prefix)) {
        input = QUrl::fromPercentEncoding(input.mid(prefix.size()).section(u'?', 0, 0).section(u'/', 0, 0).toUtf8());
    }
    return input;
}
}

void Account::startDirectChat(const QString &userId, const QJSValue &done)
{
    const QString existing = m_store->directChatWith(userId);
    if (!existing.isEmpty()) {
        whenRoomKnown(this, existing, done);
        return;
    }
    const QJsonObject params{
        {u"is_direct"_s, true},
        {u"invite"_s, QJsonArray{userId}},
        {u"preset"_s, u"trusted_private_chat"_s},
        {u"initial_state"_s,
         QJsonArray{QJsonObject{{u"type"_s, u"m.room.encryption"_s}, {u"state_key"_s, QString()}, {u"content"_s, QJsonObject{{u"algorithm"_s, u"m.megolm.v1.aes-sha2"_s}}}}}},
    };
    m_exec->exec(u"create_room"_s, params, ExecMode::Write, this, [this, done](const ExecResult &result) mutable {
        if (!result.ok()) {
            if (done.isCallable()) {
                done.call({QJSValue(QString()), QJSValue(errorText(result))});
            }
            return;
        }
        whenRoomKnown(this, result.data.toObject().value(u"room_id"_s).toString(), done);
    });
}

void Account::joinRoom(const QString &roomIdOrAlias, const QJSValue &done)
{
    const QString target = roomTarget(roomIdOrAlias);
    m_exec->exec(u"join_room"_s, QJsonObject{{u"room_id_or_alias"_s, target}}, ExecMode::Write, this, [this, done](const ExecResult &result) mutable {
        if (!result.ok()) {
            if (done.isCallable()) {
                done.call({QJSValue(QString()), QJSValue(errorText(result))});
            }
            return;
        }
        whenRoomKnown(this, result.data.toObject().value(u"room_id"_s).toString(), done);
    });
}

void Account::joinRoomVia(const QString &roomIdOrAlias, const QStringList &via, const QJSValue &done)
{
    QJsonObject params{{u"room_id_or_alias"_s, roomTarget(roomIdOrAlias)}};
    if (!via.isEmpty()) {
        params.insert(u"via"_s, QJsonArray::fromStringList(via));
    }
    m_exec->exec(u"join_room"_s, params, ExecMode::Write, this, [this, done](const ExecResult &result) mutable {
        if (!result.ok()) {
            if (done.isCallable()) {
                done.call({QJSValue(QString()), QJSValue(errorText(result))});
            }
            return;
        }
        whenRoomKnown(this, result.data.toObject().value(u"room_id"_s).toString(), done);
    });
}

QVariantMap Account::resolveLink(const QString &link) const
{
    if (const QString mxc = mxcFromLink(link); !mxc.isEmpty()) {
        return {{u"kind"_s, u"media"_s}, {u"mxc"_s, mxc}};
    }
    const auto uri = MatrixUri::parseAny(link);
    if (!uri) {
        return {};
    }
    QVariantMap result{
        {u"kind"_s, uri->isUser() ? u"user"_s : u"room"_s},
        {u"identifier"_s, uri->identifier},
        {u"eventId"_s, uri->eventId},
        {u"via"_s, uri->via},
        {u"action"_s, uri->action},
    };
    if (!uri->isUser()) {
        for (const QString &roomId : m_store->roomIds()) {
            const RoomData *room = m_store->room(roomId);
            if (room && (roomId == uri->identifier || (uri->isRoomAlias() && room->meta.canonicalAlias == uri->identifier))) {
                result.insert(u"joinedRoomId"_s, roomId);
                break;
            }
        }
    }
    return result;
}

void Account::urlPreview(const QString &url, bool encrypt, const QJSValue &done)
{
    QUrl request = gomuksUrl(m_server, {u"url_preview"_s});
    request.setQuery((encrypt ? u"encrypt=true&url="_s : u"encrypt=false&url="_s) + QString::fromLatin1(QUrl::toPercentEncoding(url)));
    m_http->ensureToken([this, request, done](const AuthResult &auth) {
        auto reply_ = [this, done](const QJsonObject &preview, const QString &error) {
            QJSValue callback = done;
            QJSEngine *engine = qjsEngine(this);
            if (callback.isCallable() && engine) {
                callback.call({engine->toScriptValue(preview), engine->toScriptValue(displayPreview(preview)), QJSValue(error)});
            }
        };
        if (auth.outcome != AuthResult::Success) {
            reply_({}, i18nc("@info", "Not logged in to gomuks"));
            return;
        }
        QNetworkReply *reply = m_http->nam()->get(m_http->authorizedRequest(request));
        reply->setParent(this);
        connect(reply, &QNetworkReply::finished, this, [reply, reply_] {
            reply->deleteLater();
            const HttpResponse response = GomuksHttp::readResponse(reply);
            const QJsonObject body = QJsonDocument::fromJson(response.body).object();
            if (!response.isSuccess()) {
                reply_({}, body.value(u"error"_s).toString(response.errorString));
                return;
            }
            reply_(body, {});
        });
    });
}

bool Account::isJoined(const QString &roomId) const
{
    return m_store->room(roomId) != nullptr;
}

QVariantList Account::joinedRooms() const
{
    struct Entry {
        QString id;
        QString name;
    };
    QList<Entry> entries;
    for (const QString &id : m_store->roomIds()) {
        const RoomData *room = m_store->room(id);
        if (room && !room->meta.isSpace()) {
            entries.append({id, m_store->roomDisplayName(id)});
        }
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(entries.begin(), entries.end(), [&collator](const Entry &a, const Entry &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    QVariantList out;
    for (const Entry &entry : std::as_const(entries)) {
        out << QVariantMap{{u"roomId"_s, entry.id}, {u"name"_s, entry.name}, {u"avatar"_s, mediaImageUrl(m_store->room(entry.id)->meta.avatar)}};
    }
    return out;
}

QVariantList Account::shareTargets() const
{
    struct Entry {
        QString id;
        qint64 sortTs;
    };
    QList<Entry> entries;
    for (const QString &id : m_store->roomIds()) {
        const RoomData *room = m_store->room(id);
        if (!room || room->meta.isSpace() || !room->meta.tombstone.isEmpty()) {
            continue;
        }
        if (userPowerLevel(*room, userId()) < requiredLevel(*room, u"m.room.message"_s, false)) {
            continue;
        }
        entries.append({id, room->meta.sortingTimestamp});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.sortTs > b.sortTs;
    });
    QVariantList out;
    for (const Entry &entry : std::as_const(entries)) {
        const RoomData *room = m_store->room(entry.id);
        out << QVariantMap{{u"roomId"_s, entry.id},
                           {u"name"_s, m_store->roomDisplayName(entry.id)},
                           {u"avatar"_s, mediaImageUrl(room->meta.avatar)},
                           {u"direct"_s, !room->meta.dmUserId.isEmpty()}};
    }
    return out;
}

namespace
{
/** The content a forwarded copy of @p event would have, or nothing if it can't be forwarded. */
QJsonObject forwardedContent(const RoomData &room, const Event &event)
{
    const QString type = event.effectiveType();
    if (!event.redactedBy.isEmpty() || (type != u"m.room.message"_s && type != u"m.sticker"_s)) {
        return {};
    }
    QJsonObject content = event.effectiveContent();
    if (event.lastEditRowId != 0) {
        if (const EventPtr edit = room.event(event.lastEditRowId)) {
            const QJsonObject newContent = edit->effectiveContent().value(u"m.new_content"_s).toObject();
            if (!newContent.isEmpty()) {
                content = newContent;
            }
        }
    }
    if (content.isEmpty() || !content.contains(u"body"_s)) {
        return {};
    }
    // A copy: not a reply, not in a thread, and pinging nobody again.
    content.remove(u"m.relates_to"_s);
    content.remove(u"m.new_content"_s);
    content.insert(u"m.mentions"_s, QJsonObject());
    return content;
}
}

bool Account::canForward(const QString &roomId, const QString &eventId) const
{
    const RoomData *room = m_store->room(roomId);
    const EventPtr event = room ? room->eventById(eventId) : nullptr;
    return event && !event->pending && !forwardedContent(*room, *event).isEmpty();
}

bool Account::forwardEvent(const QString &roomId, const QString &eventId, Account *target, const QString &targetRoomId) const
{
    const RoomData *room = m_store->room(roomId);
    const EventPtr event = room ? room->eventById(eventId) : nullptr;
    if (!event || !target || targetRoomId.isEmpty()) {
        return false;
    }
    const QJsonObject content = forwardedContent(*room, *event);
    if (content.isEmpty()) {
        return false;
    }
    target->outbox()->enqueue(targetRoomId, u"send_event"_s,
                              QJsonObject{{u"room_id"_s, targetRoomId}, {u"type"_s, event->effectiveType()}, {u"content"_s, content}});
    return true;
}

void Account::requestMembers(const QString &roomId, const QStringList &userIds)
{
    RoomData *room = m_store->mutableRoom(roomId);
    if (!room || room->membersLoaded) {
        return;
    }
    const bool first = m_memberRequests.isEmpty();
    for (const QString &userId : userIds) {
        if (userId.isEmpty() || room->requestedMembers.contains(userId) || room->state.value(u"m.room.member"_s).contains(userId)) {
            continue;
        }
        room->requestedMembers.insert(userId);
        m_memberRequests[roomId].append(userId);
    }
    if (first && !m_memberRequests.isEmpty()) {
        QTimer::singleShot(0, this, &Account::sendMemberRequests);
    }
}

void Account::sendMemberRequests()
{
    const QHash<QString, QStringList> requests = std::exchange(m_memberRequests, {});
    QJsonArray keys;
    for (auto it = requests.cbegin(); it != requests.cend(); ++it) {
        for (const QString &userId : it.value()) {
            keys.append(QJsonObject{{u"room_id"_s, it.key()}, {u"type"_s, u"m.room.member"_s}, {u"state_key"_s, userId}});
        }
    }
    if (keys.isEmpty()) {
        return;
    }
    m_exec->exec(u"get_specific_room_state"_s, QJsonObject{{u"keys"_s, keys}}, ExecMode::Read, this, [this, requests](const ExecResult &result) {
        if (result.ok()) {
            m_store->applySpecificState(result.data.toArray());
            return;
        }
        qCWarning(lcAccount) << "get_specific_room_state failed:" << result.message;
        // Asked again next time they're needed.
        for (auto it = requests.cbegin(); it != requests.cend(); ++it) {
            if (RoomData *room = m_store->mutableRoom(it.key())) {
                for (const QString &userId : it.value()) {
                    room->requestedMembers.remove(userId);
                }
            }
        }
    });
}

void Account::loadEmojiPacks()
{
    QJsonObject subscriptions = m_store->accountData(u"m.image_pack.rooms"_s);
    if (subscriptions.isEmpty()) {
        subscriptions = m_store->accountData(u"im.ponies.emote_rooms"_s);
    }
    // Both the stable and the unstable type, like gomuks web: either may hold the pack.
    QJsonArray keys;
    const QJsonObject rooms = subscriptions.value(u"rooms"_s).toObject();
    for (auto room = rooms.begin(); room != rooms.end(); ++room) {
        const RoomData *data = m_store->room(room.key());
        if (!data) {
            continue;
        }
        const QJsonObject stateKeys = room.value().toObject();
        for (auto key = stateKeys.begin(); key != stateKeys.end(); ++key) {
            for (const QString &type : {u"m.room.image_pack"_s, u"im.ponies.room_emotes"_s}) {
                if (!data->state.value(type).contains(key.key())) {
                    keys.append(QJsonObject{{u"room_id"_s, room.key()}, {u"type"_s, type}, {u"state_key"_s, key.key()}});
                }
            }
        }
    }
    qCDebug(lcAccount) << "Emoji pack subscriptions:" << rooms.size() << "rooms," << keys.size() << "pack states to fetch";
    if (keys.isEmpty()) {
        return;
    }
    m_exec->exec(u"get_specific_room_state"_s, QJsonObject{{u"keys"_s, keys}}, ExecMode::Read, this, [this](const ExecResult &result) {
        if (!result.ok()) {
            qCWarning(lcAccount) << "Could not load the subscribed emoji packs:" << result.message;
            return;
        }
        m_store->applySpecificState(result.data.toArray());
        Q_EMIT emojiPacksChanged();
    });
}

void Account::loadMembers(const QString &roomId)
{
    const RoomData *room = m_store->room(roomId);
    if (!room || room->membersLoaded || m_loadingMembers.contains(roomId)) {
        return;
    }
    m_loadingMembers.insert(roomId);
    const QJsonObject params{
        {u"room_id"_s, roomId},
        {u"fetch_members"_s, !room->meta.hasMemberList},
        {u"include_members"_s, true},
    };
    m_exec->exec(u"get_room_state"_s, params, ExecMode::Read, this, [this, roomId](const ExecResult &result) {
        m_loadingMembers.remove(roomId);
        if (result.ok()) {
            m_store->applyRoomState(roomId, result.data.toArray(), true);
        } else {
            qCWarning(lcAccount) << "Could not load the members of" << roomId << result.message;
        }
    });
}

QVariantMap Account::bridgeInfo(const QString &roomId) const
{
    const auto bridge = m_bridges->bridge(roomId);
    if (!bridge) {
        return {};
    }
    return {
        {u"network"_s, bridge->network},
        {u"networkAvatar"_s, mediaUrl(bridge->networkAvatar, false, true)},
        {u"channel"_s, bridge->channel},
    };
}

QVariantMap Account::displayPreview(const QJsonObject &preview) const
{
    const QJsonObject encryption = preview.value(u"beeper:image:encryption"_s).toObject();
    const QString mxc = encryption.isEmpty() ? preview.value(u"og:image"_s).toString() : encryption.value(u"url"_s).toString();
    QString url = preview.value(u"og:url"_s).toString();
    if (url.isEmpty()) {
        url = preview.value(u"matched_url"_s).toString();
    }
    return {
        {u"url"_s, url},
        {u"title"_s, preview.value(u"og:title"_s).toString()},
        {u"description"_s, preview.value(u"og:description"_s).toString()},
        {u"siteName"_s, preview.value(u"og:site_name"_s).toString()},
        {u"imageUrl"_s, mediaUrl(mxc, !encryption.isEmpty())},
        {u"imageWidth"_s, preview.value(u"og:image:width"_s).toInt()},
        {u"imageHeight"_s, preview.value(u"og:image:height"_s).toInt()},
        {u"blurhashUrl"_s, Blurhash::isValid(preview.value(u"matrix:image:blurhash"_s).toString())
                               ? QUrl(u"image://blurhash/"_s + QString::fromLatin1(preview.value(u"matrix:image:blurhash"_s).toString().toLatin1().toHex()))
                               : QUrl()},
    };
}

void Account::createRoom(const QString &name, const QString &topic, bool isPublic, bool encrypted, const QJSValue &done)
{
    QJsonObject params{
        {u"name"_s, name},
        {u"preset"_s, isPublic ? u"public_chat"_s : u"private_chat"_s},
        {u"visibility"_s, isPublic ? u"public"_s : u"private"_s},
    };
    if (!topic.isEmpty()) {
        params.insert(u"topic"_s, topic);
    }
    if (encrypted) {
        params.insert(u"initial_state"_s,
                      QJsonArray{QJsonObject{{u"type"_s, u"m.room.encryption"_s},
                                             {u"state_key"_s, QString()},
                                             {u"content"_s, QJsonObject{{u"algorithm"_s, u"m.megolm.v1.aes-sha2"_s}}}}});
    }
    m_exec->exec(u"create_room"_s, params, ExecMode::Write, this, [this, done](const ExecResult &result) mutable {
        if (!result.ok()) {
            if (done.isCallable()) {
                done.call({QJSValue(QString()), QJSValue(errorText(result))});
            }
            return;
        }
        whenRoomKnown(this, result.data.toObject().value(u"room_id"_s).toString(), done);
    });
}

void Account::leaveRoom(const QString &roomId, const QJSValue &done)
{
    declineInvite(roomId, done);
}

QVariantMap Account::accountData(const QString &type) const
{
    return m_store->accountData(type).toVariantMap();
}

void Account::setAccountData(const QString &type, const QVariantMap &content, const QJSValue &done)
{
    m_exec->exec(u"set_account_data"_s,
                 QJsonObject{{u"type"_s, type}, {u"content"_s, QJsonObject::fromVariantMap(content)}},
                 ExecMode::Write,
                 this,
                 [done](const ExecResult &result) {
                     runCallback(done, result);
                 });
}

QString Account::roomDisplayName(const QString &roomId) const
{
    return m_store->room(roomId) ? m_store->roomDisplayName(roomId) : roomId;
}

QUrl Account::roomAvatar(const QString &roomId) const
{
    const RoomData *room = m_store->room(roomId);
    return room && !room->meta.avatar.isEmpty() ? mediaImageUrl(room->meta.avatar) : QUrl();
}

QString Account::directChatWith(const QString &userId) const
{
    return m_store->directChatWith(userId);
}

bool Account::isIgnored(const QString &userId) const
{
    return m_store->accountData(u"m.ignored_user_list"_s).value(u"ignored_users"_s).toObject().contains(userId);
}

void Account::setIgnored(const QString &userId, bool ignored, const QJSValue &done)
{
    QJsonObject content = m_store->accountData(u"m.ignored_user_list"_s);
    QJsonObject users = content.value(u"ignored_users"_s).toObject();
    if (ignored) {
        users.insert(userId, QJsonObject());
    } else {
        users.remove(userId);
    }
    content.insert(u"ignored_users"_s, users);
    setAccountData(u"m.ignored_user_list"_s, content.toVariantMap(), done);
}

void Account::exec(const QString &command, const QVariant &params, bool write, const QJSValue &done)
{
    m_exec->exec(command, QJsonValue::fromVariant(params), write ? ExecMode::Write : ExecMode::Read, this, [this, done](const ExecResult &result) {
        QJSValue callback = done;
        if (!callback.isCallable()) {
            return;
        }
        const QString error = result.ok() ? QString() : (result.message.isEmpty() ? result.errcode : result.message);
        QJSEngine *engine = qjsEngine(this);
        callback.call({QJSValue(error), engine ? engine->toScriptValue(result.data) : QJSValue()});
    });
}

void Account::setTyping(const QString &roomId, int timeoutMs)
{
    // Stopping is always sent: the preference may have changed while typing.
    if (timeoutMs > 0 && !m_preferences->boolValue(u"send_typing_notifications"_s, roomId)) {
        return;
    }
    m_exec->exec(u"set_typing"_s, QJsonObject{{u"room_id"_s, roomId}, {u"timeout"_s, timeoutMs}}, ExecMode::Write, this, [](const ExecResult &) { });
}

void Account::acceptInvite(const QString &roomId, const QJSValue &done)
{
    m_exec->exec(u"join_room"_s, QJsonObject{{u"room_id_or_alias"_s, roomId}}, ExecMode::Write, this, [done](const ExecResult &result) {
        runCallback(done, result);
    });
}

void Account::declineInvite(const QString &roomId, const QJSValue &done)
{
    m_exec->exec(u"leave_room"_s, QJsonObject{{u"room_id"_s, roomId}, {u"reason"_s, QString()}}, ExecMode::Write, this, [done](const ExecResult &result) {
        runCallback(done, result);
    });
}

void Account::wipeLocalData()
{
    m_outbox->clear();
}

QString Account::inlineImages(const QString &html, bool show, int emojiHeight) const
{
    if (!html.contains(u"<img"_s)) {
        return html;
    }
    // gomuks puts a hidden link before each inline image, for browsers that can't show it; Qt's
    // rich text can't hide it, and shows images by itself.
    static const QRegularExpression fallback(uR"re(<a class="hicli-inline-img-fallback[^"]*"[^>]*>.*?</a>)re"_s);
    static const QRegularExpression img(uR"re(<img\b([^>]*)>)re"_s);
    static const QRegularExpression src(uR"re(\bsrc="_gomuks/media/([^/"]+)/([^?"]+)[^"]*")re"_s);
    static const QRegularExpression alt(uR"re(\balt="([^"]*)")re"_s);
    static const QRegularExpression style(uR"re(\bstyle="width: ([0-9.]+)px; height: ([0-9.]+)px;")re"_s);
    QString out = html;
    out.remove(fallback);
    const int line = emojiHeight > 0 ? emojiHeight : QFontMetrics(QGuiApplication::font()).height();
    QString result;
    qsizetype last = 0;
    auto it = img.globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        result += QStringView(out).mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        const QString attributes = m.captured(1);
        const QRegularExpressionMatch srcMatch = src.match(attributes);
        const QString altText = alt.match(attributes).captured(1);
        if (!show || !srcMatch.hasMatch()) {
            result += altText; // already escaped by gomuks
            continue;
        }
        const QUrl url = mediaUrl(u"mxc://"_s + srcMatch.captured(1) + u'/' + srcMatch.captured(2), false);
        // Custom emoji are as tall as the text; other inline images keep gomuks' size.
        int width = 0;
        int height = line;
        if (!attributes.contains(u"hicli-custom-emoji"_s)) {
            const QRegularExpressionMatch size = style.match(attributes);
            if (size.hasMatch()) {
                width = qRound(size.captured(1).toDouble());
                height = qRound(size.captured(2).toDouble());
            }
        }
        result += u"<img src=\""_s + url.toString().toHtmlEscaped() + u"\" alt=\""_s + altText + u"\" height=\""_s + QString::number(height) + u'"'
            + (width > 0 ? u" width=\""_s + QString::number(width) + u'"' : QString()) + u" style=\"vertical-align: middle\">"_s;
    }
    result += QStringView(out).mid(last);
    return result;
}

QString Account::richText(const QString &html, const QString &roomId, bool showImages, int emojiHeight)
{
    requestMembers(roomId, unnamedMentions(html));
    const QString marked = markPills(html, [this, &roomId](const MatrixUri &uri) -> QString {
        if (uri.isUser()) {
            return m_store->memberDisplayName(roomId, uri.identifier);
        }
        const QString joined = resolveLink(uri.identifier).value(u"joinedRoomId"_s).toString();
        const QString name = !joined.isEmpty() ? m_store->roomDisplayName(joined) : uri.isRoomAlias() ? uri.identifier : QString();
        if (uri.eventId.isEmpty() || name.isEmpty()) {
            return name;
        }
        return i18nc("@info a link to a message; %1 is a room's name", "Message in %1", name);
    });
    return inlineImages(marked, showImages, emojiHeight);
}

QUrl Account::mediaUrl(const QString &mxc, bool encrypted, bool avatarThumbnail) const
{
    if (!mxc.startsWith(u"mxc://"_s)) {
        return {};
    }
    const QString path = mxc.mid(6);
    const qsizetype slash = path.indexOf(u'/');
    if (slash <= 0 || slash == path.size() - 1) {
        return {};
    }
    QUrl url;
    url.setScheme(u"image"_s);
    url.setHost(u"kmuks"_s);
    url.setPath(u'/' + m_id + u'/' + path);
    QString query = encrypted ? u"encrypted=true"_s : u"encrypted=false"_s;
    if (avatarThumbnail) {
        query += u"&thumbnail=avatar"_s;
    }
    url.setQuery(query);
    return url;
}

void Account::onStatus(const ConnectionStatus &status)
{
    m_status = status;
    if (status.state == ConnectionStatus::AuthFailed) {
        setNeedsPassword(true);
    } else if (status.state == ConnectionStatus::Live) {
        m_outbox->poke();
    }
    m_bridges->setLive(status.state == ConnectionStatus::Live);
    Q_EMIT connectionStatusChanged();
}
}
