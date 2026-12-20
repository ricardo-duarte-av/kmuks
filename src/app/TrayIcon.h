// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QColor>
#include <QTimer>

class KStatusNotifierItem;
class QWindow;

namespace kmuks
{
class Account;
class AccountManager;

/**
 * The system tray entry: shows and hides the window, and asks for attention while rooms have
 * notifying messages. With it, closing the window keeps kmuks running (and notifying).
 */
class TrayIcon : public QObject
{
    Q_OBJECT
public:
    TrayIcon(AccountManager *accounts, QWindow *window, QObject *parent = nullptr);

private:
    void watch(Account *account);
    void update();

    AccountManager *m_accounts;
    KStatusNotifierItem *m_item;
    QTimer m_updateTimer;
    /** The dot's colour on the attention icon now. */
    QColor m_attentionColor;
};
}
