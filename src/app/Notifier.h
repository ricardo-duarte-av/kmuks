// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/AccountStore.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class KNotification;

namespace kmuks
{
class Account;
class AccountManager;

/**
 * Desktop notifications: one per room, showing its latest messages, replaced as more arrive (gomuks
 * decides what notifies, from the push rules). Opening it shows the room; it can mark the room as
 * read or reply inline. It goes away when the room is read, here or anywhere else. Nothing is shown
 * for the room the user is looking at.
 */
class Notifier : public QObject
{
    Q_OBJECT
public:
    explicit Notifier(AccountManager *accounts, QObject *parent = nullptr);
    ~Notifier() override;

    /** Brings the window up (with @p xdgActivationToken, so the compositor lets it take focus) and
     * shows @p eventId in @p roomId of @p account; @p eventId may be empty. */
    void open(Account *account, const QString &roomId, const QString &eventId, const QString &xdgActivationToken);

Q_SIGNALS:
    /** The window should come to the front, using @p xdgActivationToken. */
    void raiseRequested(const QString &xdgActivationToken);

private:
    struct Shown {
        QPointer<KNotification> notification;
        /** "Sender: text" lines, oldest first. */
        QStringList lines;
        QString lastEventId;
    };

    void watch(Account *account);
    void unwatch(Account *account);
    void received(Account *account, const QList<SyncNotification> &notifications);
    void show(Account *account, const QString &roomId, const QList<SyncNotification> &notifications);
    void showInvites(Account *account);
    void dismiss(Account *account, const QString &roomId);
    void roomsChanged(Account *account, const QSet<QString> &roomIds);
    QPixmap cachedAvatar(Account *account, const QString &mxc) const;

    static QString key(const Account *account, const QString &roomId);

    AccountManager *m_accounts;
    QHash<QString, Shown> m_shown;
    /** Invites already announced, so a resync doesn't announce them again. */
    QSet<QString> m_announcedInvites;
};
}
