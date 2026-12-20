// SPDX-License-Identifier: GPL-3.0-or-later
#include "TrayIcon.h"

#include "Account.h"
#include "AccountManager.h"
#include "core/AccountStore.h"

#include <KLocalizedString>
#include <KStatusNotifierItem>

#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPen>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
/** @p icon with a filled dot of @p colour in its top right corner, at the sizes trays use. */
QIcon badgedIcon(const QIcon &icon, const QColor &colour)
{
    QIcon out;
    for (const int size : {16, 22, 24, 32, 48, 64, 128}) {
        QPixmap pixmap = icon.pixmap(size, size);
        if (pixmap.isNull()) {
            continue;
        }
        pixmap.setDevicePixelRatio(1);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal diameter = size * 0.5;
        const QRectF circle(size - diameter, 0, diameter, diameter);
        // A ring in the background colour keeps the dot apart from the icon underneath.
        painter.setPen(QPen(Qt::white, qMax<qreal>(1, size / 16.0)));
        painter.setBrush(colour);
        painter.drawEllipse(circle.adjusted(0.5, 0.5, -0.5, -0.5));
        painter.end();
        out.addPixmap(pixmap);
    }
    return out;
}
}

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
    // kmuks' own icon with a dot, not a mail envelope: red for mentions, orange for the rest.
    const QColor dot = highlights > 0 ? QColor(0xda, 0x44, 0x53) : QColor(0xf6, 0x74, 0x00);
    if (dot != m_attentionColor) {
        m_attentionColor = dot;
        m_item->setAttentionIconByPixmap(badgedIcon(QGuiApplication::windowIcon(), dot));
    }
    m_item->setStatus(notifying > 0 || invites > 0 ? KStatusNotifierItem::NeedsAttention : KStatusNotifierItem::Active);
}
}
