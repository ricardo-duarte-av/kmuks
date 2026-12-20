// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>
#include <QQmlParserStatus>

namespace kmuks
{
class Account;

/**
 * The members of a room (joined and invited), most powerful first, then by name. Filtered by
 * filterText (name or user ID), as the member list and @-mention completion need.
 */
class MemberListModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY accountChanged)
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY roomIdChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    /**
     * Whether to list the members (and fetch the whole member list for that). Off, it only
     * answers about single members (power levels, roles), with no rows.
     */
    Q_PROPERTY(bool listMembers MEMBER m_listMembers NOTIFY listMembersChanged)
    Q_PROPERTY(int joinedCount READ joinedCount NOTIFY countsChanged)
    Q_PROPERTY(int invitedCount READ invitedCount NOTIFY countsChanged)
    /** The user's own power level in the room. */
    Q_PROPERTY(int ownPowerLevel READ ownPowerLevel NOTIFY countsChanged)

public:
    enum Roles {
        UserIdRole = Qt::UserRole + 1,
        DisplayNameRole,
        AvatarRole,
        AvatarMxcRole,
        MembershipRole,
        PowerLevelRole,
        RoleNameRole,
    };
    Q_ENUM(Roles)

    explicit MemberListModel(QObject *parent = nullptr);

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
    QString filterText() const
    {
        return m_filterText;
    }
    void setFilterText(const QString &text);
    int joinedCount() const
    {
        return m_joined;
    }
    int invitedCount() const
    {
        return m_invited;
    }
    int ownPowerLevel() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override;
    void componentComplete() override;

    /**
     * What the user may do to @p userId here: { membership, powerLevel, canKick, canBan, canUnban,
     * canInvite }. Kicking and banning need a higher power level than theirs.
     */
    Q_INVOKABLE QVariantMap memberInfo(const QString &userId) const;

    /** A matrix.to link to @p userId, as mentions use. */
    Q_INVOKABLE static QString permalink(const QString &userId);

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    void filterTextChanged();
    void listMembersChanged();
    void countsChanged();

private:
    struct Member {
        QString userId;
        QString name;
        QString avatar;
        QString membership;
        int power = 0;
    };
    void rebuild();
    void connectStore();
    int powerLevel(const QString &userId) const;

    QPointer<Account> m_account;
    QString m_roomId;
    QString m_filterText;
    QList<Member> m_all;
    QList<int> m_visible;
    int m_joined = 0;
    int m_invited = 0;
    bool m_completed = false;
    bool m_listMembers = true;
    QList<QMetaObject::Connection> m_connections;
};
}
