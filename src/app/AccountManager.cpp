// SPDX-License-Identifier: GPL-3.0-or-later
#include "AccountManager.h"

#include "AppSettings.h"

#include "Account.h"
#include "core/GomuksHttp.h"
#include "core/ServerUrl.h"
#include "core/Session.h"

#include <KConfigGroup>
#include <kconfig_version.h>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDir>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkInformation>
#include <QStandardPaths>
#include <QUuid>

#include <qt6keychain/keychain.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcAccounts, "kmuks.accounts", QtInfoMsg)

namespace kmuks
{
namespace
{
const auto KeychainService = u"kmuks"_s;
AccountManager *s_instance = nullptr;

QString authErrorMessage(const AuthResult &result)
{
    switch (result.outcome) {
    case AuthResult::BadCredentials:
        return i18n("gomuks rejected the username or password.");
    case AuthResult::InsecureTransport:
        return i18n("The password would be sent unencrypted. Use an https:// address (plain http:// is only allowed to this computer).");
    case AuthResult::ServerError:
        return i18n("gomuks answered with an error (HTTP %1): %2", result.status, result.message);
    case AuthResult::NetworkError:
        return i18n("Could not reach gomuks: %1", result.message);
    case AuthResult::Success:
        break;
    }
    return {};
}

/** A one-shot GomuksHttp to check credentials before an account exists. */
void checkCredentials(QObject *context, const Credentials &credentials, std::function<void(const AuthResult &)> done)
{
    auto *http = new GomuksHttp(std::make_shared<Session>(credentials), context);
    http->authenticate([http, done = std::move(done)](const AuthResult &result) {
        http->deleteLater();
        done(result);
    });
}
}

AccountManager::AccountManager(QObject *parent)
    : QAbstractListModel(parent)
{
    Q_ASSERT(!s_instance);
    s_instance = this;
    watchSystem();
}

AccountManager::~AccountManager()
{
    qDeleteAll(m_accounts);
    s_instance = nullptr;
}

AccountManager *AccountManager::instance()
{
    return s_instance;
}

AccountManager *AccountManager::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

int AccountManager::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_accounts.size());
}

QVariant AccountManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_accounts.size()) {
        return {};
    }
    Account *account = m_accounts[index.row()];
    switch (role) {
    case Qt::DisplayRole:
        return account->displayName().isEmpty() ? account->username() : account->displayName();
    case AccountRole:
        return QVariant::fromValue(account);
    default:
        return {};
    }
}

QHash<int, QByteArray> AccountManager::roleNames() const
{
    return {{Qt::DisplayRole, "display"}, {AccountRole, "account"}};
}

Account *AccountManager::account(const QString &id) const
{
    for (Account *account : m_accounts) {
        if (account->id() == id) {
            return account;
        }
    }
    return nullptr;
}

Account *AccountManager::addAccount(const QString &id, const QUrl &server, const QString &username)
{
    auto *account = new Account(id, server, username, this);

    // Media (avatars, pictures) is cached on disk per account, keyed by URL without credentials.
    auto *cache = new QNetworkDiskCache(account->http()->nam());
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/media/"_s + id);
    cache->setMaximumCacheSize(qint64(AppSettings::instance()->mediaCacheMiB()) * 1024 * 1024);
    connect(AppSettings::instance(), &AppSettings::mediaCacheMiBChanged, cache, [cache] {
        cache->setMaximumCacheSize(qint64(AppSettings::instance()->mediaCacheMiB()) * 1024 * 1024);
    });
    account->http()->nam()->setCache(cache);

    connect(account, &Account::clientStateChanged, this, [this, account] {
        const int row = int(m_accounts.indexOf(account));
        if (row >= 0) {
            Q_EMIT dataChanged(index(row), index(row));
        }
    });

    beginInsertRows({}, int(m_accounts.size()), int(m_accounts.size()));
    m_accounts.append(account);
    endInsertRows();
    Q_EMIT countChanged();
    Q_EMIT accountAdded(account);
    return account;
}

void AccountManager::load()
{
    const KConfigGroup group = KSharedConfig::openConfig()->group(u"Accounts"_s);
    const QStringList ids = group.readEntry("Order", QStringList());
    const QString activeId = group.readEntry("Active", QString());
    for (const QString &id : ids) {
        const KConfigGroup accountGroup = KSharedConfig::openConfig()->group(u"Account "_s + id);
        const std::optional<QUrl> server = parseServerUrl(accountGroup.readEntry("Server", QString()));
        const QString username = accountGroup.readEntry("Username", QString());
        if (!server || username.isEmpty()) {
            qCWarning(lcAccounts) << "Skipping incomplete account" << id;
            continue;
        }
        Account *account = addAccount(id, *server, username);

        auto *job = new QKeychain::ReadPasswordJob(KeychainService, this);
        job->setKey(id);
        connect(job, &QKeychain::Job::finished, account, [account](QKeychain::Job *job) {
            if (job->error() != QKeychain::NoError) {
                qCWarning(lcAccounts) << "No password for account" << account->id() << job->errorString();
                account->setNeedsPassword(true);
                return;
            }
            account->start(static_cast<QKeychain::ReadPasswordJob *>(job)->textData());
        });
        job->start();
    }
    if (!m_accounts.isEmpty()) {
        Account *active = account(activeId);
        setActiveAccount(active ? active : m_accounts.first());
    }
    m_loaded = true;
    Q_EMIT loadedChanged();
}

void AccountManager::saveAccounts() const
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig();
    QStringList ids;
    for (const Account *account : m_accounts) {
        ids.append(account->id());
        KConfigGroup group = config->group(u"Account "_s + account->id());
        group.writeEntry("Server", account->serverUrl());
        group.writeEntry("Username", account->username());
    }
    KConfigGroup group = config->group(u"Accounts"_s);
    group.writeEntry("Order", ids);
    group.writeEntry("Active", m_active ? m_active->id() : QString());
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    config->syncNow();
#else
    config->sync();
#endif
}

void AccountManager::writePassword(const QString &id, const QString &password)
{
    auto *job = new QKeychain::WritePasswordJob(KeychainService, this);
    job->setKey(id);
    job->setTextData(password);
    connect(job, &QKeychain::Job::finished, this, [id](QKeychain::Job *job) {
        if (job->error() != QKeychain::NoError) {
            qCWarning(lcAccounts) << "Could not save the password of" << id << "to the keychain:" << job->errorString();
        }
    });
    job->start();
}

void AccountManager::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        Q_EMIT busyChanged();
    }
}

void AccountManager::login(const QString &serverText, const QString &username, const QString &password)
{
    const std::optional<QUrl> server = parseServerUrl(serverText);
    if (!server) {
        Q_EMIT loginFailed(i18n("That is not a valid server address."));
        return;
    }
    if (username.trimmed().isEmpty() || password.isEmpty()) {
        Q_EMIT loginFailed(i18n("Enter the gomuks username and password."));
        return;
    }
    for (Account *existing : std::as_const(m_accounts)) {
        if (isSameOrigin(existing->server(), *server) && existing->server().path() == server->path() && existing->username() == username.trimmed()) {
            Q_EMIT loginFailed(i18n("This account has already been added."));
            return;
        }
    }
    setBusy(true);
    const Credentials credentials{*server, username.trimmed(), password};
    checkCredentials(this, credentials, [this, credentials](const AuthResult &result) {
        setBusy(false);
        if (result.outcome != AuthResult::Success) {
            Q_EMIT loginFailed(authErrorMessage(result));
            return;
        }
        const QString id = QUuid::createUuid().toString(QUuid::Id128).left(12);
        Account *account = addAccount(id, credentials.server, credentials.username);
        writePassword(id, credentials.password);
        account->start(credentials.password);
        setActiveAccount(account);
        saveAccounts();
        Q_EMIT loginSucceeded();
    });
}

void AccountManager::updatePassword(Account *account, const QString &password)
{
    if (!account) {
        return;
    }
    setBusy(true);
    checkCredentials(this, Credentials{account->server(), account->username(), password}, [this, account = QPointer(account), password](const AuthResult &result) {
        setBusy(false);
        if (!account) {
            return;
        }
        if (result.outcome != AuthResult::Success) {
            Q_EMIT passwordUpdateFailed(account, authErrorMessage(result));
            return;
        }
        writePassword(account->id(), password);
        account->start(password);
    });
}

void AccountManager::removeAccount(Account *account)
{
    const int row = int(m_accounts.indexOf(account));
    if (row < 0) {
        return;
    }
    auto *job = new QKeychain::DeletePasswordJob(KeychainService, this);
    job->setKey(account->id());
    job->start();
    KSharedConfig::openConfig()->deleteGroup(u"Account "_s + account->id());
    account->wipeLocalData();
    QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/media/"_s + account->id()).removeRecursively();

    Q_EMIT accountRemoved(account);
    beginRemoveRows({}, row, row);
    m_accounts.removeAt(row);
    endRemoveRows();
    if (m_active == account) {
        setActiveAccount(m_accounts.isEmpty() ? nullptr : m_accounts.first());
    }
    account->deleteLater();
    saveAccounts();
    Q_EMIT countChanged();
}

void AccountManager::setActiveAccount(Account *account)
{
    if (m_active == account) {
        return;
    }
    m_active = account;
    if (m_loaded) {
        saveAccounts();
    }
    Q_EMIT activeAccountChanged();
}

void AccountManager::setVisibleRoom(Account *account, const QString &roomId)
{
    m_visibleAccount = account;
    m_visibleRoom = roomId;
}

void AccountManager::clearVisibleRoom(Account *account, const QString &roomId)
{
    if (m_visibleAccount == account && m_visibleRoom == roomId) {
        m_visibleAccount = nullptr;
        m_visibleRoom.clear();
    }
}

bool AccountManager::isRoomVisible(const Account *account, const QString &roomId) const
{
    return m_visibleAccount == account && m_visibleRoom == roomId && QGuiApplication::applicationState() == Qt::ApplicationActive;
}

void AccountManager::requestLink(const QString &link)
{
    m_pendingLink = link;
    Q_EMIT linkRequested(link);
}

QString AccountManager::takePendingLink()
{
    return std::exchange(m_pendingLink, QString());
}

void AccountManager::requestShare(const QList<QUrl> &files, const QString &text)
{
    m_pendingShareFiles = files;
    m_pendingShareText = text;
    Q_EMIT shareRequested();
}

QVariantMap AccountManager::takePendingShare()
{
    if (m_pendingShareFiles.isEmpty() && m_pendingShareText.isEmpty()) {
        return {};
    }
    QVariantList files;
    for (const QUrl &file : std::exchange(m_pendingShareFiles, {})) {
        files << file;
    }
    return {{u"files"_s, files}, {u"text"_s, std::exchange(m_pendingShareText, QString())}};
}

Account *AccountManager::accountInRoom(const QString &roomIdOrAlias) const
{
    QList<Account *> order = m_accounts;
    if (m_active) {
        order.removeOne(m_active);
        order.prepend(m_active);
    }
    for (Account *account : std::as_const(order)) {
        const QVariantMap target = account->resolveLink(roomIdOrAlias);
        if (!target.value(u"joinedRoomId"_s).toString().isEmpty()) {
            return account;
        }
    }
    return nullptr;
}

void AccountManager::requestRoom(Account *account, const QString &roomId, const QString &eventId)
{
    if (!m_accounts.contains(account)) {
        return;
    }
    setActiveAccount(account);
    Q_EMIT roomRequested(account, roomId, eventId);
}

void AccountManager::reconnectAll(bool force)
{
    for (Account *account : std::as_const(m_accounts)) {
        account->reconnectNow(force);
    }
}

void AccountManager::onPrepareForSleep(bool start)
{
    if (!start) {
        qCInfo(lcAccounts) << "Resumed from suspend, reconnecting";
        reconnectAll(true);
    }
}

void AccountManager::watchSystem()
{
    if (QNetworkInformation::loadDefaultBackend()) {
        connect(QNetworkInformation::instance(), &QNetworkInformation::reachabilityChanged, this, [this](QNetworkInformation::Reachability reachability) {
            if (reachability == QNetworkInformation::Reachability::Online || reachability == QNetworkInformation::Reachability::Site) {
                qCInfo(lcAccounts) << "Network is back, reconnecting";
                reconnectAll(false);
            }
        });
    }
    // After a suspend, sockets are almost certainly dead but can take minutes to time out.
    QDBusConnection::systemBus().connect(u"org.freedesktop.login1"_s,
                                         u"/org/freedesktop/login1"_s,
                                         u"org.freedesktop.login1.Manager"_s,
                                         u"PrepareForSleep"_s,
                                         this,
                                         SLOT(onPrepareForSleep(bool)));
}
}
