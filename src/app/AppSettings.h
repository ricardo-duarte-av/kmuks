// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>

namespace kmuks
{
/**
 * kmuks' own settings, as opposed to gomuks' preferences (Preferences): about this program on
 * this computer, kept in kmuksrc.
 */
class AppSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /** With a tray icon, closing the window keeps kmuks running (and notifying). */
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY closeToTrayChanged)
    /** The most disk space cached media may take, in MiB (per account). */
    Q_PROPERTY(int mediaCacheMiB READ mediaCacheMiB WRITE setMediaCacheMiB NOTIFY mediaCacheMiBChanged)
    /** How large avatars are drawn, in percent of the usual size (timeline, room list, spaces). */
    Q_PROPERTY(int avatarScale READ avatarScale WRITE setAvatarScale NOTIFY avatarScaleChanged)
    /** Rooms side by side: a grid of this many rows and columns (1 to 4), as far as the window allows. */
    Q_PROPERTY(int roomGrid READ roomGrid WRITE setRoomGrid NOTIFY roomGridChanged)

public:
    static AppSettings *instance();
    static AppSettings *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
        return instance();
    }

    bool closeToTray() const;
    void setCloseToTray(bool on);
    int mediaCacheMiB() const;
    void setMediaCacheMiB(int mib);
    int avatarScale() const;
    void setAvatarScale(int percent);
    int roomGrid() const;
    void setRoomGrid(int size);

Q_SIGNALS:
    void closeToTrayChanged();
    void mediaCacheMiBChanged();
    void avatarScaleChanged();
    void roomGridChanged();

private:
    AppSettings() = default;
};
}
