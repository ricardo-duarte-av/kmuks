// SPDX-License-Identifier: GPL-3.0-or-later
#include "Foreground.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcForeground, "kmuks.foreground", QtInfoMsg)

namespace kmuks
{
Foreground::Foreground(QObject *parent)
    : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &Foreground::update);

    const auto service = u"org.freedesktop.ScreenSaver"_s;
    const auto path = u"/org/freedesktop/ScreenSaver"_s;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, service, u"ActiveChanged"_s, this, SLOT(setScreenLocked(bool)));
    // Started under the lock screen (session restore). No such service: never locked.
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(service, path, service, u"GetActive"_s)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (const QDBusPendingReply<bool> reply = *watcher; reply.isValid()) {
            setScreenLocked(reply.value());
        }
    });
}

void Foreground::setWindow(QWindow *window)
{
    if (m_window) {
        m_window->disconnect(this);
    }
    m_window = window;
    if (window) {
        connect(window, &QWindow::visibilityChanged, this, &Foreground::update);
    }
    update();
}

void Foreground::setScreenLocked(bool locked)
{
    m_locked = locked;
    update();
}

void Foreground::update()
{
    const bool active = QGuiApplication::applicationState() == Qt::ApplicationActive && !m_locked && m_window && m_window->isVisible()
        && m_window->visibility() != QWindow::Minimized;
    qCDebug(lcForeground) << "active:" << active << "application:" << QGuiApplication::applicationState() << "locked:" << m_locked
                          << "window:" << (m_window ? m_window->visibility() : QWindow::Hidden);
    if (m_active != active) {
        m_active = active;
        Q_EMIT activeChanged();
    }
}
}
