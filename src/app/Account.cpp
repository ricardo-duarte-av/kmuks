// SPDX-License-Identifier: GPL-3.0-or-later
#include "Account.h"

#include "RoomListModel.h"
#include "core/AccountStore.h"
#include "core/ExecClient.h"
#include "core/GomuksHttp.h"
#include "core/Session.h"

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
    if (avatarThumbnail) {
        url.setQuery(u"thumbnail=avatar"_s);
    }
    return url;
}

void Account::onStatus(const ConnectionStatus &status)
{
    m_status = status;
    if (status.state == ConnectionStatus::AuthFailed) {
        setNeedsPassword(true);
    }
    Q_EMIT connectionStatusChanged();
}
}
