// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QStringList>
#include <QVariant>

#include <functional>

namespace kmuks
{
class AccountStore;

/**
 * gomuks' preferences (web/src/api/types/preferences), with the same keys, defaults and scopes as
 * gomuks web and xmuks, so a value set in any of them means the same in the others. A value is
 * looked up in the most specific scope the preference allows and has it set: this room on this
 * device, this room, this device, the account; else the default.
 *
 * The account's and each room's values are account data (`fi.mau.gomuks.preferences`), shared
 * with the other clients; this device's are kept in a local JSON file, never synced.
 *
 * Only preferences kmuks acts on are defined: values the others set for the rest are left alone.
 */
class Preferences : public QObject
{
    Q_OBJECT
    /** Bumped on every change, for QML bindings to re-read values. */
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    enum class Scope {
        RoomDevice,
        RoomAccount,
        Device,
        Account,
    };
    Q_ENUM(Scope)

    struct Definition {
        QString key;
        /** "bool", "number", "choice" or "string". */
        QString type;
        QJsonValue defaultValue;
        /** Most specific first, as they are looked up. */
        QList<Scope> scopes;
        QStringList choices;
        double minimum = 0;
        double maximum = 0;
    };
    static const QList<Definition> &definitions();
    static const Definition *definition(const QString &key);

    static constexpr auto AccountDataType = "fi.mau.gomuks.preferences";

    /** Writes account data: (roomId or empty, content, done(error)). */
    using AccountDataWriter = std::function<void(const QString &roomId, const QJsonObject &content, std::function<void(const QString &)> done)>;

    Preferences(AccountStore *store, const QString &devicePath, AccountDataWriter writer, QObject *parent = nullptr);

    int revision() const
    {
        return m_revision;
    }

    /** @p key's value in @p roomId (empty: outside any room). */
    QJsonValue value(const QString &key, const QString &roomId = {}) const;
    bool boolValue(const QString &key, const QString &roomId = {}) const
    {
        return value(key, roomId).toBool();
    }
    /** Where @p key's value comes from, or nullopt-like -1 for its default. */
    int source(const QString &key, const QString &roomId = {}) const;
    /** @p key's value set in @p scope itself (undefined if not set there). */
    QJsonValue valueIn(const QString &key, Scope scope, const QString &roomId = {}) const;

    /** Sets (or with an undefined @p value, removes) @p key in @p scope; @p done(error). */
    void set(const QString &key, Scope scope, const QJsonValue &value, const QString &roomId = {}, std::function<void(const QString &)> done = {});

    // For QML: values as variants, scopes as ints (Scope).
    Q_INVOKABLE QVariant get(const QString &key, const QString &roomId = {}) const;
    Q_INVOKABLE int sourceOf(const QString &key, const QString &roomId = {}) const
    {
        return source(key, roomId);
    }
    Q_INVOKABLE QVariant getIn(const QString &key, int scope, const QString &roomId = {}) const;
    Q_INVOKABLE bool allowedIn(const QString &key, int scope) const;
    Q_INVOKABLE void setIn(const QString &key, int scope, const QVariant &value, const QString &roomId = {});
    Q_INVOKABLE void clearIn(const QString &key, int scope, const QString &roomId = {});

Q_SIGNALS:
    /** Values changed: in @p roomId only, or everywhere (empty). */
    void changed(const QString &roomId);
    void writeFailed(const QString &error);

private:
    QJsonObject layer(Scope scope, const QString &roomId) const;
    void loadDevice();
    void saveDevice();
    void bump(const QString &roomId);

    AccountStore *m_store;
    QString m_devicePath;
    AccountDataWriter m_writer;
    /** This device's values: "" for global, room IDs for rooms. */
    QHash<QString, QJsonObject> m_device;
    /** Each room's account values as last seen, to tell when they change. */
    QHash<QString, QJsonObject> m_roomAccount;
    int m_revision = 0;
};
}
