// SPDX-License-Identifier: GPL-3.0-or-later
#include "TrayIcon.h"

#include "Account.h"
#include "AccountManager.h"
#include "core/AccountStore.h"

#include <KLocalizedString>
#include <KStatusNotifierItem>

#include <QGuiApplication>
#include <QIcon>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace kmuks
{
TrayIcon::TrayIcon(AccountManager *accounts, QWindow *window, QObject *parent)
    : QObject(parent)
    , m_accounts(accounts)
    , m_item(new KStatusNotifierItem(u"kmuks"_s, this))
{
    // The tray is drawn by another process: a bundled icon (AppImage) is only reachable as pixels.
    if (qEnvironmentVariableIsSet("APPIMAGE") || !QIcon::hasThemeIcon(QStringLiteral(KMUKS_APP_ID))) {
        m_item->setIconByPixmap(QGuiApplication::windowIcon());
    } else {
        m_item->setIconByName(QStringLiteral(KMUKS_APP_ID));
    }
    m_item->setTitle(i18nc("@title", "kmuks"));
    m_item->setCategory(KStatusNotifierItem::Communications);
    m_item->setStatus(KStatusNotifierItem::Passive);
    m_item->setAssociatedWindow(window);
    m_item->setStandardActionsEnabled(true);

    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(200);
    connect(&m_updateTimer, &QTimer::timeout, this, &TrayIcon::update);

    for (Account *account : accounts->accounts()) {
        watch(account);
    }
    connect(accounts, &AccountManager::accountAdded, this, &TrayIcon::watch);
    connect(accounts, &AccountManager::countChanged, &m_updateTimer, qOverload<>(&QTimer::start));
    update();
}

void TrayIcon::watch(Account *account)
{
    connect(account->store(), &AccountStore::roomsChanged, &m_updateTimer, qOverload<>(&QTimer::start));
    connect(account->store(), &AccountStore::cleared, &m_updateTimer, qOverload<>(&QTimer::start));
    connect(account->store(), &AccountStore::invitesChanged, &m_updateTimer, qOverload<>(&QTimer::start));
}

void TrayIcon::update()
{
    int notifying = 0;
    int highlights = 0;
    int invites = 0;
    for (const Account *account : m_accounts->accounts()) {
        const AccountStore *store = account->store();
        for (const QString &roomId : store->roomIds()) {
            const RoomMeta &meta = store->room(roomId)->meta;
            if (meta.unreadNotifications > 0 || meta.markedUnread) {
                ++notifying;
            }
            if (meta.unreadHighlights > 0) {
                ++highlights;
            }
        }
        for (auto it = store->invites().cbegin(); it != store->invites().cend(); ++it) {
            if (!store->room(it.key())) {
                ++invites;
            }
        }
    }
    QStringList lines;
    if (notifying > 0) {
        lines.append(i18ncp("@info:tooltip", "%1 room with new messages", "%1 rooms with new messages", notifying));
    }
    if (highlights > 0) {
        lines.append(i18ncp("@info:tooltip", "%1 mention", "%1 mentions", highlights));
    }
    if (invites > 0) {
        lines.append(i18ncp("@info:tooltip", "%1 invitation", "%1 invitations", invites));
    }
    m_item->setToolTip(QStringLiteral(KMUKS_APP_ID), i18nc("@title", "kmuks"), lines.isEmpty() ? i18nc("@info:tooltip", "No new messages") : lines.join(u"<br>"_s));
    m_item->setStatus(notifying > 0 || invites > 0 ? KStatusNotifierItem::NeedsAttention : KStatusNotifierItem::Active);
    m_item->setAttentionIconByName(u"mail-unread-new"_s);
}
}
