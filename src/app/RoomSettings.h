// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kmuks
{
class Account;
struct RoomData;

/**
 * A room's settings, as its state says, and what the user may change: name, topic, avatar,
 * who may join, who may read the history, encryption, addresses, notifications, widgets and
 * members' roles. Changes go to gomuks; the new state comes back by sync.
 */
class RoomSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY accountChanged)
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY roomIdChanged)

    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString topic READ topic NOTIFY changed)
    Q_PROPERTY(QUrl avatar READ avatar NOTIFY changed)
    /** public, invite, knock, restricted, knock_restricted, private. */
    Q_PROPERTY(QString joinRule READ joinRule NOTIFY changed)
    /** The rooms (spaces) whose members may join a restricted room. */
    Q_PROPERTY(QStringList joinRuleRooms READ joinRuleRooms NOTIFY changed)
    /** world_readable, shared, invited, joined. */
    Q_PROPERTY(QString historyVisibility READ historyVisibility NOTIFY changed)
    Q_PROPERTY(bool guestAccess READ guestAccess NOTIFY changed)
    Q_PROPERTY(bool encrypted READ encrypted NOTIFY changed)
    Q_PROPERTY(QString canonicalAlias READ canonicalAlias NOTIFY changed)
    Q_PROPERTY(QStringList altAliases READ altAliases NOTIFY changed)
    Q_PROPERTY(QString roomVersion READ roomVersion NOTIFY changed)
    Q_PROPERTY(bool isSpace READ isSpace NOTIFY changed)
    Q_PROPERTY(bool isDirect READ isDirect NOTIFY changed)
    /** default, all, mentions, mute. */
    Q_PROPERTY(QString notificationLevel READ notificationLevel NOTIFY notificationLevelChanged)
    /** [{id, name, type, url}] with the URL's variables filled in. */
    Q_PROPERTY(QVariantList widgets READ widgets NOTIFY changed)

    Q_PROPERTY(int ownPowerLevel READ ownPowerLevel NOTIFY changed)
    Q_PROPERTY(bool canSetName READ canSetName NOTIFY changed)
    Q_PROPERTY(bool canSetTopic READ canSetTopic NOTIFY changed)
    Q_PROPERTY(bool canSetAvatar READ canSetAvatar NOTIFY changed)
    Q_PROPERTY(bool canSetJoinRule READ canSetJoinRule NOTIFY changed)
    Q_PROPERTY(bool canSetHistoryVisibility READ canSetHistoryVisibility NOTIFY changed)
    Q_PROPERTY(bool canSetGuestAccess READ canSetGuestAccess NOTIFY changed)
    Q_PROPERTY(bool canEnableEncryption READ canEnableEncryption NOTIFY changed)
    Q_PROPERTY(bool canSetAliases READ canSetAliases NOTIFY changed)
    Q_PROPERTY(bool canSetPowerLevels READ canSetPowerLevels NOTIFY changed)
    /** The m.room.power_levels content as it is. */
    Q_PROPERTY(QVariantMap powerLevels READ powerLevels NOTIFY changed)
    Q_PROPERTY(bool canInvite READ canInvite NOTIFY changed)
    /** For a space: whether the user may add and remove its rooms. */
    Q_PROPERTY(bool canManageChildren READ canManageChildren NOTIFY changed)

public:
    explicit RoomSettings(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);

    QString name() const;
    QString topic() const;
    QUrl avatar() const;
    QString joinRule() const;
    QStringList joinRuleRooms() const;
    QString historyVisibility() const;
    bool guestAccess() const;
    bool encrypted() const;
    QString canonicalAlias() const;
    QStringList altAliases() const;
    QString roomVersion() const;
    bool isSpace() const;
    bool isDirect() const;
    QString notificationLevel() const;
    QVariantList widgets() const;

    int ownPowerLevel() const;
    bool canSetName() const;
    bool canSetTopic() const;
    bool canSetAvatar() const;
    bool canSetJoinRule() const;
    bool canSetHistoryVisibility() const;
    bool canSetGuestAccess() const;
    bool canEnableEncryption() const;
    bool canSetAliases() const;
    bool canSetPowerLevels() const;
    QVariantMap powerLevels() const;
    bool canInvite() const;
    bool canManageChildren() const;
    /** The space's rooms as its state lists them: [{roomId, suggested, order}]. */
    Q_INVOKABLE QVariantList children() const;
    /** Adds @p roomId to this space (and names the space as its parent, where allowed). */
    Q_INVOKABLE void addChild(const QString &roomId, const QJSValue &done = {});
    Q_INVOKABLE void removeChild(const QString &roomId, const QJSValue &done = {});
    Q_INVOKABLE void setChildSuggested(const QString &roomId, bool suggested, const QJSValue &done = {});

    // Each calls @p done(error), error empty on success.
    Q_INVOKABLE void setName(const QString &name, const QJSValue &done = {});
    Q_INVOKABLE void setTopic(const QString &topic, const QJSValue &done = {});
    /** @p mxc empty removes the avatar. */
    Q_INVOKABLE void setAvatar(const QString &mxc, const QJSValue &done = {});
    Q_INVOKABLE void setJoinRule(const QString &rule, const QJSValue &done = {});
    Q_INVOKABLE void setHistoryVisibility(const QString &visibility, const QJSValue &done = {});
    Q_INVOKABLE void setGuestAccess(bool allowed, const QJSValue &done = {});
    /** Turns encryption on: it can't be turned off again. */
    Q_INVOKABLE void enableEncryption(const QJSValue &done = {});
    Q_INVOKABLE void setAliases(const QString &canonical, const QStringList &alternatives, const QJSValue &done = {});
    /** Makes @p alias (#name:server) point at this room on its server. */
    Q_INVOKABLE void createAlias(const QString &alias, const QJSValue &done = {});
    /** @p done(published, error): whether the room is in its server's room directory. */
    Q_INVOKABLE void loadPublished(const QJSValue &done);
    Q_INVOKABLE void setPublished(bool published, const QJSValue &done = {});
    Q_INVOKABLE void setNotificationLevel(const QString &level, const QJSValue &done = {});
    /** Gives @p userId the power level @p level (100 admin, 50 moderator, 0 member). */
    Q_INVOKABLE void setUserPowerLevel(const QString &userId, int level, const QJSValue &done = {});
    /** Replaces the whole m.room.power_levels content. */
    Q_INVOKABLE void setPowerLevels(const QVariantMap &content, const QJSValue &done = {});
    /** A member's display name in this room (the ID if none is known). */
    Q_INVOKABLE QString memberName(const QString &userId) const;
    /** The room's state events, by type then state key: [{type, stateKey, eventId, sender, timestamp}]. */
    Q_INVOKABLE QVariantList stateEvents() const;
    Q_INVOKABLE void invite(const QString &userId, const QJSValue &done = {});

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    void changed();
    void notificationLevelChanged();

private:
    const RoomData *room() const;
    QJsonObject stateContent(const QString &type, const QString &stateKey = {}) const;
    bool may(const QString &type) const;
    void setState(const QString &type, const QJsonObject &content, const QJSValue &done, const QString &stateKey = {});
    void reconnect();

    QPointer<Account> m_account;
    QString m_roomId;
    QList<QMetaObject::Connection> m_connections;
};
}
