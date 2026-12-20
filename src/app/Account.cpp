// SPDX-License-Identifier: GPL-3.0-or-later
#include "Account.h"

#include "RoomListModel.h"
#include "core/AccountStore.h"
#include "core/ExecClient.h"
#include "core/GomuksHttp.h"
#include "core/Outbox.h"
#include "core/Session.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QThread>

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
    connect(m_store, &AccountStore::cleared, this, &Account::initialSyncDoneChanged);
    connect(m_store, &AccountStore::syncStatusChanged, this, &Account::syncStatusChanged);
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
                 QJsonObject{{u"room_id"_s, roomId}, {u"event_id"_s, eventId}, {u"receipt_type"_s, u"m.read"_s}},
                 ExecMode::Write,
                 this,
                 [](const ExecResult &) { });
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

void Account::leaveRoom(const QString &roomId, const QJSValue &done)
{
    declineInvite(roomId, done);
}

void Account::setTyping(const QString &roomId, int timeoutMs)
{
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
    Q_EMIT connectionStatusChanged();
}
}
