// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QWindow>

namespace kmuks
{
/**
 * Whether the user can be looking at the main window: the application is the active one, the
 * window is neither hidden (closed to the tray) nor minimised, and the screen isn't locked.
 *
 * The application's state alone is not enough: the compositor may leave the window active under
 * the lock screen.
 */
class Foreground : public QObject
{
    Q_OBJECT

public:
    explicit Foreground(QObject *parent = nullptr);

    /** The window showing the rooms. Nothing is in the foreground until it's set. */
    void setWindow(QWindow *window);
    bool isActive() const
    {
        return m_active;
    }

Q_SIGNALS:
    void activeChanged();

public Q_SLOTS:
    /** The screen was locked or unlocked (org.freedesktop.ScreenSaver's ActiveChanged). */
    void setScreenLocked(bool locked);

private:
    void update();

    QPointer<QWindow> m_window;
    bool m_locked = false;
    bool m_active = false;
};
}
