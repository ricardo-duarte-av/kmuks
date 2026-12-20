// SPDX-License-Identifier: GPL-3.0-or-later
#include "Preferences.h"

#include "AccountStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPrefs, "kmuks.preferences", QtInfoMsg)

namespace kmuks
{
namespace
{
using S = Preferences::Scope;
const QList<S> Any{S::RoomDevice, S::RoomAccount, S::Device, S::Account};
const QList<S> Global{S::Device, S::Account};

bool isRoom(S scope)
{
    return scope == S::RoomDevice || scope == S::RoomAccount;
}
bool isDevice(S scope)
{
    return scope == S::RoomDevice || scope == S::Device;
}
}

const QList<Preferences::Definition> &Preferences::definitions()
{
    // gomuks' keys, defaults and scopes, as they are (gomuks web's desktop defaults).
    static const QList<Definition> all{
        {u"send_read_receipts"_s, u"bool"_s, true, Any},
        {u"send_typing_notifications"_s, u"bool"_s, true, Any},
        {u"display_read_receipts"_s, u"bool"_s, true, Any},
        {u"show_media_previews"_s, u"bool"_s, false, Any},
        {u"autoplay_gifs"_s, u"bool"_s, false, Any},
        {u"show_inline_images"_s, u"bool"_s, true, Any},
        {u"show_invite_avatars"_s, u"bool"_s, false, Global},
        {u"show_redacted_events"_s, u"bool"_s, true, Any},
        {u"show_membership_events"_s, u"bool"_s, true, Any},
        {u"show_profile_changes"_s, u"bool"_s, true, Any},
        {u"show_hidden_events"_s, u"bool"_s, true, Any},
        {u"map_provider"_s, u"choice"_s, u"leaflet"_s, Any, {u"leaflet"_s, u"google"_s, u"none"_s}},
        {u"leaflet_tile_template"_s, u"string"_s, u"https://tile.openstreetmap.org/{z}/{x}/{y}.png"_s, Any},
        {u"render_url_previews"_s, u"bool"_s, true, Any},
        {u"show_date_separators"_s, u"bool"_s, true, Any},
        {u"show_room_emoji_packs"_s, u"bool"_s, true, Any},
        {u"max_image_width"_s, u"number"_s, 320, Any, {}, 80, 1920},
        {u"ctrl_enter_send"_s, u"bool"_s, false, Any},
        {u"send_bundled_url_previews"_s, u"bool"_s, true, Any},
        {u"room_list_preview"_s, u"bool"_s, true, Any},
        {u"pin_favorites"_s, u"bool"_s, false, Global},
        {u"pin_low_priority"_s, u"bool"_s, false, Global},
        {u"mute_low_priority"_s, u"bool"_s, false, Global},
        {u"alphabetical_order"_s, u"bool"_s, false, Global},
    };
    return all;
}

const Preferences::Definition *Preferences::definition(const QString &key)
{
    for (const Definition &d : definitions()) {
        if (d.key == key) {
            return &d;
        }
    }
    return nullptr;
}

Preferences::Preferences(AccountStore *store, const QString &devicePath, AccountDataWriter writer, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_devicePath(devicePath)
    , m_writer(std::move(writer))
{
    loadDevice();
    connect(store, &AccountStore::accountDataChanged, this, [this](const QStringList &types) {
        if (types.contains(QLatin1String(AccountDataType))) {
            bump({});
        }
    });
    // Room account data comes with the room's other changes: tell only when the values differ.
    connect(store, &AccountStore::roomsChanged, this, [this](const QSet<QString> &roomIds) {
        for (const QString &roomId : roomIds) {
            const RoomData *room = m_store->room(roomId);
            const QJsonObject now = room ? room->accountData.value(QLatin1String(AccountDataType)) : QJsonObject();
            if (now != m_roomAccount.value(roomId)) {
                m_roomAccount.insert(roomId, now);
                bump(roomId);
            }
        }
    });
    connect(store, &AccountStore::cleared, this, [this] {
        m_roomAccount.clear();
        bump({});
    });
}

QJsonObject Preferences::layer(Scope scope, const QString &roomId) const
{
    switch (scope) {
    case S::RoomDevice:
        return roomId.isEmpty() ? QJsonObject() : m_device.value(roomId);
    case S::RoomAccount: {
        const RoomData *room = roomId.isEmpty() ? nullptr : m_store->room(roomId);
        return room ? room->accountData.value(QLatin1String(AccountDataType)) : QJsonObject();
    }
    case S::Device:
        return m_device.value(QString());
    case S::Account:
        return m_store->accountData(QLatin1String(AccountDataType));
    }
    return {};
}

QJsonValue Preferences::valueIn(const QString &key, Scope scope, const QString &roomId) const
{
    const Definition *d = definition(key);
    if (!d || !d->scopes.contains(scope)) {
        return QJsonValue::Undefined;
    }
    const QJsonValue value = layer(scope, roomId).value(key);
    // A value of the wrong type (another client's bug) counts as unset.
    if (value.isUndefined() || value.isNull() || (d->type == u"bool"_s && !value.isBool()) || (d->type == u"number"_s && !value.isDouble())
        || (d->type == u"choice"_s && !d->choices.contains(value.toString())) || (d->type == u"string"_s && !value.isString())) {
        return QJsonValue::Undefined;
    }
    return value;
}

int Preferences::source(const QString &key, const QString &roomId) const
{
    const Definition *d = definition(key);
    if (!d) {
        return -1;
    }
    for (const Scope scope : d->scopes) {
        if (!valueIn(key, scope, roomId).isUndefined()) {
            return int(scope);
        }
    }
    return -1;
}

QJsonValue Preferences::value(const QString &key, const QString &roomId) const
{
    const Definition *d = definition(key);
    if (!d) {
        qCWarning(lcPrefs) << "Unknown preference" << key;
        return QJsonValue::Undefined;
    }
    for (const Scope scope : d->scopes) {
        const QJsonValue value = valueIn(key, scope, roomId);
        if (!value.isUndefined()) {
            return value;
        }
    }
    return d->defaultValue;
}

void Preferences::set(const QString &key, Scope scope, const QJsonValue &value, const QString &roomId, std::function<void(const QString &)> done)
{
    auto finish = [this, done](const QString &error) {
        if (!error.isEmpty()) {
            Q_EMIT writeFailed(error);
        }
        if (done) {
            done(error);
        }
    };
    const Definition *d = definition(key);
    if (!d || !d->scopes.contains(scope) || (isRoom(scope) && roomId.isEmpty())) {
        finish(u"%1 can't be set there"_s.arg(key));
        return;
    }
    const QString target = isRoom(scope) ? roomId : QString();
    if (isDevice(scope)) {
        QJsonObject values = m_device.value(target);
        if (value.isUndefined() || value.isNull()) {
            values.remove(key);
        } else {
            values.insert(key, value);
        }
        if (values.isEmpty()) {
            m_device.remove(target);
        } else {
            m_device.insert(target, values);
        }
        saveDevice();
        bump(target);
        finish({});
        return;
    }
    // The other keys in the account data stay as they are: other clients' too.
    QJsonObject content = layer(scope, roomId);
    if (value.isUndefined() || value.isNull()) {
        content.remove(key);
    } else {
        content.insert(key, value);
    }
    m_writer(target, content, finish);
}

QVariant Preferences::get(const QString &key, const QString &roomId) const
{
    return value(key, roomId).toVariant();
}

QVariant Preferences::getIn(const QString &key, int scope, const QString &roomId) const
{
    const QJsonValue v = valueIn(key, Scope(scope), roomId);
    return v.isUndefined() ? QVariant() : v.toVariant();
}

bool Preferences::allowedIn(const QString &key, int scope) const
{
    const Definition *d = definition(key);
    return d && d->scopes.contains(Scope(scope));
}

void Preferences::setIn(const QString &key, int scope, const QVariant &value, const QString &roomId)
{
    set(key, Scope(scope), QJsonValue::fromVariant(value), roomId);
}

void Preferences::clearIn(const QString &key, int scope, const QString &roomId)
{
    set(key, Scope(scope), QJsonValue::Undefined, roomId);
}

void Preferences::loadDevice()
{
    QFile file(m_devicePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    m_device.insert(QString(), root.value(u"global"_s).toObject());
    const QJsonObject rooms = root.value(u"rooms"_s).toObject();
    for (auto it = rooms.begin(); it != rooms.end(); ++it) {
        m_device.insert(it.key(), it.value().toObject());
    }
}

void Preferences::saveDevice()
{
    QJsonObject rooms;
    for (auto it = m_device.cbegin(); it != m_device.cend(); ++it) {
        if (!it.key().isEmpty()) {
            rooms.insert(it.key(), it.value());
        }
    }
    const QJsonObject root{{u"global"_s, m_device.value(QString())}, {u"rooms"_s, rooms}};
    QDir().mkpath(QFileInfo(m_devicePath).absolutePath());
    QSaveFile file(m_devicePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcPrefs) << "Cannot save this device's preferences:" << file.errorString();
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}

void Preferences::bump(const QString &roomId)
{
    ++m_revision;
    Q_EMIT changed(roomId);
}
}
