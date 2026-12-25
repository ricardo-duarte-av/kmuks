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
    /** How messages are drawn: "flat", or in "bubbles". */
    Q_PROPERTY(QString messageStyle READ messageStyle WRITE setMessageStyle NOTIFY messageStyleChanged)
    /** How the room list marks unread rooms: with the "count" of messages, or a "dot". */
    Q_PROPERTY(QString unreadStyle READ unreadStyle WRITE setUnreadStyle NOTIFY unreadStyleChanged)
    /** Emoticons typed in a message (":)") become emoji. */
    Q_PROPERTY(bool replaceEmoticons READ replaceEmoticons WRITE setReplaceEmoticons NOTIFY replaceEmoticonsChanged)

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
    QString messageStyle() const;
    void setMessageStyle(const QString &style);
    QString unreadStyle() const;
    void setUnreadStyle(const QString &style);
    bool replaceEmoticons() const;
    void setReplaceEmoticons(bool on);

Q_SIGNALS:
    void closeToTrayChanged();
    void mediaCacheMiBChanged();
    void avatarScaleChanged();
    void roomGridChanged();
    void messageStyleChanged();
    void unreadStyleChanged();
    void replaceEmoticonsChanged();

private:
    AppSettings();

    /** Kept: every message, or room, drawn asks for them. */
    QString m_messageStyle;
    QString m_unreadStyle;
};
}
