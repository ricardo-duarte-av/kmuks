// SPDX-License-Identifier: GPL-3.0-or-later
#include "Notifier.h"

#include "Account.h"
#include "AccountManager.h"
#include "core/GomuksHttp.h"
#include "core/ServerUrl.h"
#include "core/TimelineContent.h"

#include <KLocalizedString>
#include <KNotification>
#include <KNotificationReplyAction>
#include <KWindowSystem>

#include <QAbstractNetworkCache>
#include <QGuiApplication>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPixmap>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
/** How many of a room's latest messages a notification shows. */
constexpr int MaxLines = 5;
}

Notifier::Notifier(AccountManager *accounts, QObject *parent)
    : QObject(parent)
    , m_accounts(accounts)
{
    for (Account *account : accounts->accounts()) {
        watch(account);
    }
    connect(accounts, &AccountManager::accountAdded, this, &Notifier::watch);
    connect(accounts, &AccountManager::accountRemoved, this, &Notifier::unwatch);
}

Notifier::~Notifier()
{
    for (const Shown &shown : std::as_const(m_shown)) {
        if (shown.notification) {
            shown.notification->close();
        }
    }
}

QString Notifier::key(const Account *account, const QString &roomId)
{
    return account->id() + u'\n' + roomId;
}

void Notifier::watch(Account *account)
{
    AccountStore *store = account->store();
    connect(store, &AccountStore::notificationsReceived, this, [this, account](const QList<SyncNotification> &notifications) {
        received(account, notifications);
    });
    connect(store, &AccountStore::notificationsDismissed, this, [this, account](const QString &roomId) {
        dismiss(account, roomId);
    });
    connect(store, &AccountStore::roomsChanged, this, [this, account](const QSet<QString> &roomIds) {
        roomsChanged(account, roomIds);
    });
    connect(store, &AccountStore::invitesChanged, this, [this, account] {
        showInvites(account);
    });
}

void Notifier::unwatch(Account *account)
{
    disconnect(account->store(), nullptr, this, nullptr);
    const QString prefix = account->id() + u'\n';
    for (auto it = m_shown.begin(); it != m_shown.end();) {
        if (it.key().startsWith(prefix)) {
            if (it->notification) {
                it->notification->close();
            }
            it = m_shown.erase(it);
        } else {
            ++it;
        }
    }
}

void Notifier::received(Account *account, const QList<SyncNotification> &notifications)
{
    // Only what happens while connected: the initial sync's backlog is not news.
    if (!account->store()->isInitialSyncDone()) {
        return;
    }
    QHash<QString, QList<SyncNotification>> byRoom;
    QStringList order;
    for (const SyncNotification &notification : notifications) {
        if (!byRoom.contains(notification.roomId)) {
            order.append(notification.roomId);
        }
        byRoom[notification.roomId].append(notification);
    }
    for (const QString &roomId : std::as_const(order)) {
        if (m_accounts->isRoomVisible(account, roomId)) {
            continue;
        }
        show(account, roomId, byRoom.value(roomId));
    }
}

void Notifier::show(Account *account, const QString &roomId, const QList<SyncNotification> &notifications)
{
    const AccountStore *store = account->store();
    const RoomData *room = store->room(roomId);
    if (!room) {
        return;
    }
    const bool direct = !store->directChatPartner(roomId).isEmpty();
    Shown &shown = m_shown[key(account, roomId)];

    bool sound = false;
    bool highlight = false;
    QString senderMxc;
    QString lastSender;
    for (const SyncNotification &notification : notifications) {
        const EventPtr event = room->event(notification.eventRowId);
        if (!event || event->eventId == shown.lastEventId) {
            continue;
        }
        sound = sound || notification.sound;
        highlight = highlight || notification.highlight;
        const QString sender = store->memberDisplayName(roomId, event->sender);
        lastSender = sender;
        if (const EventPtr member = room->stateEvent(u"m.room.member"_s, event->sender)) {
            senderMxc = member->content.value(u"avatar_url"_s).toString();
        }
        QString text = event->previewText();
        const DisplayContent content = resolveContent(*room, *event);
        if (text.isEmpty()) {
            text = content.body;
        }
        if (content.kind == ItemKind::Emote) {
            text = u"* "_s + sender + u' ' + text;
        }
        shown.lines.append(direct ? text : sender + u": "_s + text);
        shown.lastEventId = event->eventId;
    }
    if (lastSender.isEmpty()) {
        return;
    }
    while (shown.lines.size() > MaxLines) {
        shown.lines.removeFirst();
    }

    QString title = direct ? lastSender : store->roomDisplayName(roomId);
    if (m_accounts->count() > 1) {
        title = i18nc("@title notification title, account", "%1 (%2)", title, account->displayName());
    }

    // Replace the room's previous notification, so the new message pops up with the latest ones.
    if (shown.notification) {
        disconnect(shown.notification, nullptr, this, nullptr);
        shown.notification->close();
    }
    const QString eventName = highlight ? u"highlight"_s : sound ? u"message"_s : u"message-silent"_s;
    auto *notification = new KNotification(eventName, KNotification::CloseOnTimeout);
    notification->setTitle(title);
    notification->setText(QStringList(shown.lines).replaceInStrings(u"&"_s, u"&amp;"_s).replaceInStrings(u"<"_s, u"&lt;"_s).join(u"<br>"_s));
    const QPixmap avatar = cachedAvatar(account, direct ? senderMxc : room->meta.avatar);
    if (!avatar.isNull()) {
        notification->setPixmap(avatar);
    }
    notification->setHint(u"x-kde-origin-name"_s, account->displayName());
    if (highlight) {
        notification->setUrgency(KNotification::HighUrgency);
    }

    QPointer<Account> guard(account);
    const QString eventId = shown.lastEventId;
    KNotificationAction *open = notification->addDefaultAction(i18nc("@action:button", "Open"));
    connect(open, &KNotificationAction::activated, this, [this, notification, guard, roomId] {
        if (guard) {
            activate(notification, guard, roomId);
        }
    });
    KNotificationAction *markRead = notification->addAction(i18nc("@action:button", "Mark as Read"));
    connect(markRead, &KNotificationAction::activated, this, [this, guard, roomId, eventId] {
        if (guard) {
            guard->markRead(roomId, eventId);
            dismiss(guard, roomId);
        }
    });
    auto reply = std::make_unique<KNotificationReplyAction>(i18nc("@action:button", "Reply"));
    reply->setPlaceholderText(i18nc("@info:placeholder", "Reply to %1…", direct ? lastSender : store->roomDisplayName(roomId)));
    connect(reply.get(), &KNotificationReplyAction::replied, this, [this, guard, roomId, eventId](const QString &text) {
        if (guard) {
            guard->sendText(roomId, text);
            guard->markRead(roomId, eventId);
            dismiss(guard, roomId);
        }
    });
    notification->setReplyAction(std::move(reply));
    connect(notification, &KNotification::closed, this, [this, notification, k = key(account, roomId)] {
        auto it = m_shown.find(k);
        if (it != m_shown.end() && it->notification == notification) {
            // Closed by the user or timed out: start afresh next time.
            m_shown.erase(it);
        }
    });
    shown.notification = notification;
    notification->sendEvent();
}

void Notifier::showInvites(Account *account)
{
    const AccountStore *store = account->store();
    if (!store->isInitialSyncDone()) {
        // Invites pending at startup are in the room list; only new ones are announced.
        for (const QString &roomId : store->invites().keys()) {
            m_announcedInvites.insert(key(account, roomId));
        }
        return;
    }
    for (auto it = store->invites().cbegin(); it != store->invites().cend(); ++it) {
        const QString k = key(account, it.key());
        if (m_announcedInvites.contains(k)) {
            continue;
        }
        m_announcedInvites.insert(k);
        const InvitedRoom &invite = it.value();
        const QString inviter = invite.inviterName.isEmpty() ? invite.inviter : invite.inviterName;
        auto *notification = new KNotification(u"invite"_s, KNotification::CloseOnTimeout);
        notification->setTitle(invite.isDirect || invite.name.isEmpty() ? inviter : invite.name);
        notification->setText(invite.isDirect ? i18nc("@info", "%1 wants to chat", inviter.toHtmlEscaped())
                                              : i18nc("@info", "%1 invited you", inviter.toHtmlEscaped()));
        const QPixmap avatar = cachedAvatar(account, invite.avatar);
        if (!avatar.isNull()) {
            notification->setPixmap(avatar);
        }
        QPointer<Account> guard(account);
        const QString roomId = it.key();
        KNotificationAction *open = notification->addDefaultAction(i18nc("@action:button", "Open"));
        connect(open, &KNotificationAction::activated, this, [this, notification, guard, roomId] {
            if (guard) {
                activate(notification, guard, roomId);
            }
        });
        notification->sendEvent();
    }
}

void Notifier::dismiss(Account *account, const QString &roomId)
{
    const auto it = m_shown.find(key(account, roomId));
    if (it == m_shown.end()) {
        return;
    }
    if (it->notification) {
        disconnect(it->notification, nullptr, this, nullptr);
        it->notification->close();
    }
    m_shown.erase(it);
}

void Notifier::roomsChanged(Account *account, const QSet<QString> &roomIds)
{
    // Read elsewhere (another client, gomuks web): nothing left to notify about.
    for (const QString &roomId : roomIds) {
        if (!m_shown.contains(key(account, roomId))) {
            continue;
        }
        const RoomData *room = account->store()->room(roomId);
        if (!room || (room->meta.unreadNotifications == 0 && room->meta.unreadHighlights == 0 && !room->meta.markedUnread)) {
            dismiss(account, roomId);
        }
    }
}

QPixmap Notifier::cachedAvatar(Account *account, const QString &mxc) const
{
    // Only what the room list already loaded: a notification shouldn't wait for the network.
    const QUrl imageUrl = account->mediaImageUrl(mxc);
    if (imageUrl.isEmpty()) {
        return {};
    }
    // image://kmuks/<account>/<server>/<media>?query → the gomuks URL the image provider fetched.
    const QStringList parts = imageUrl.path().split(u'/', Qt::SkipEmptyParts);
    if (parts.size() != 3) {
        return {};
    }
    QUrl url = gomuksUrl(account->server(), {u"media"_s, parts[1], parts[2]});
    url.setQuery(imageUrl.query());
    QAbstractNetworkCache *cache = account->http()->nam()->cache();
    if (!cache) {
        return {};
    }
    std::unique_ptr<QIODevice> data(cache->data(url));
    if (!data) {
        return {};
    }
    QImage image;
    image.loadFromData(data->readAll());
    return QPixmap::fromImage(image);
}

void Notifier::activate(KNotification *notification, Account *account, const QString &roomId)
{
    KWindowSystem::setCurrentXdgActivationToken(notification->xdgActivationToken());
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (QWindow *window : windows) {
        if (window->isTopLevel() && window->objectName() != u"QMenuClassWindow"_s && window->flags().testFlag(Qt::Window)) {
            window->show();
            KWindowSystem::activateWindow(window);
            break;
        }
    }
    m_accounts->requestRoom(account, roomId);
    dismiss(account, roomId);
}
}
