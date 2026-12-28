// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Account.h"
#include "Foreground.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QUrl>
#include <QQmlEngine>

namespace kmuks
{
/**
 * The gomuks accounts the user has added: kept in kmuksrc (server and username) and the system
 * keychain (password). Every account stays connected; one is shown at a time.
 *
 * Also watches the system for moments when connections need a nudge: the network coming back,
 * and waking up from suspend.
 */
class AccountManager : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(kmuks::Account *activeAccount READ activeAccount NOTIFY activeAccountChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    /** The user can be looking at the main window; only then are open rooms marked read. */
    Q_PROPERTY(bool foreground READ isForeground NOTIFY foregroundChanged)

public:
    enum Roles {
        AccountRole = Qt::UserRole + 1,
    };

    explicit AccountManager(QObject *parent);
    ~AccountManager() override;

    static AccountManager *instance();
    static AccountManager *create(QQmlEngine *, QJSEngine *);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const
    {
        return int(m_accounts.size());
    }
    Account *activeAccount() const
    {
        return m_active;
    }
    bool loaded() const
    {
        return m_loaded;
    }
    bool busy() const
    {
        return m_busy;
    }
    bool isForeground() const
    {
        return m_foreground.isActive();
    }
    /** The main window, showing the rooms. */
    void setWindow(QWindow *window)
    {
        m_foreground.setWindow(window);
    }
    Account *account(const QString &id) const;
    const QList<Account *> &accounts() const
    {
        return m_accounts;
    }

    /** A room shown in the window (there can be several, side by side), so its messages don't
     * notify while the user looks at it. */
    Q_INVOKABLE void setVisibleRoom(kmuks::Account *account, const QString &roomId);
    /** @p roomId is no longer shown (its page closed or hidden). */
    Q_INVOKABLE void clearVisibleRoom(kmuks::Account *account, const QString &roomId);
    bool isRoomVisible(const Account *account, const QString &roomId) const;
    /** Asks the window to show @p roomId of @p account (from a notification, for instance), and
     * in it @p eventId if given. */
    Q_INVOKABLE void requestRoom(kmuks::Account *account, const QString &roomId, const QString &eventId = {});
    /** Asks the window to follow a link (matrix: from the command line or the desktop). */
    void requestLink(const QString &link);
    /** A link asked for before the window was ready; taken once. */
    Q_INVOKABLE QString takePendingLink();
    /** Asks the window to share @p files and/or @p text (from the command line or "Open With"). */
    void requestShare(const QList<QUrl> &files, const QString &text);
    /** The share asked for, if any, taken once: {files: [url], text}. */
    Q_INVOKABLE QVariantMap takePendingShare();
    /** The account that is in @p roomId (or knows the alias), the active one first; null if none. */
    Q_INVOKABLE kmuks::Account *accountInRoom(const QString &roomIdOrAlias) const;

    /** Reads the saved accounts and their passwords, and connects them. */
    void load();

    /** Checks the credentials with gomuks, then saves and connects the account. */
    Q_INVOKABLE void login(const QString &server, const QString &username, const QString &password);
    /** Tries a new password for an account gomuks rejected, saving it if it works. */
    Q_INVOKABLE void updatePassword(kmuks::Account *account, const QString &password);
    /** Forgets an account on this computer. gomuks itself stays logged in to Matrix. */
    Q_INVOKABLE void removeAccount(kmuks::Account *account);
    Q_INVOKABLE void setActiveAccount(kmuks::Account *account);

Q_SIGNALS:
    void countChanged();
    void activeAccountChanged();
    void loadedChanged();
    void busyChanged();
    void foregroundChanged();
    void loginFailed(const QString &message);
    void loginSucceeded();
    void accountAdded(kmuks::Account *account);
    void accountRemoved(kmuks::Account *account);
    void roomRequested(kmuks::Account *account, const QString &roomId, const QString &eventId);
    void linkRequested(const QString &link);
    void shareRequested();
    void passwordUpdateFailed(kmuks::Account *account, const QString &message);

private Q_SLOTS:
    void onPrepareForSleep(bool start);

private:
    Account *addAccount(const QString &id, const QUrl &server, const QString &username);
    void saveAccounts() const;
    void setBusy(bool busy);
    void writePassword(const QString &id, const QString &password);
    void watchSystem();
    void reconnectAll(bool force);

    QList<Account *> m_accounts;
    Account *m_active = nullptr;
    /** Rooms on screen: account (by address, only compared) and room ID. */
    QSet<std::pair<const Account *, QString>> m_visibleRooms;
    Foreground m_foreground;
    bool m_loaded = false;
    bool m_busy = false;
    QString m_pendingLink;
    QList<QUrl> m_pendingShareFiles;
    QString m_pendingShareText;
};
}
