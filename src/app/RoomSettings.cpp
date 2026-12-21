// SPDX-License-Identifier: GPL-3.0-or-later
#include "RoomSettings.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/ExecClient.h"
#include "core/PowerLevels.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
void reply(const QJSValue &done, const QString &error)
{
    QJSValue callback = done;
    if (callback.isCallable()) {
        callback.call({QJSValue(error)});
    }
}

QString errorOf(const ExecResult &result)
{
    if (result.ok()) {
        return {};
    }
    return result.message.isEmpty() ? result.errcode : result.message;
}

QJsonObject pushRules(const AccountStore *store)
{
    return store->accountData(u"m.push_rules"_s).value(u"global"_s).toObject();
}

QJsonObject findRule(const QJsonObject &rules, const QString &kind, const QString &ruleId)
{
    for (const QJsonValue &value : rules.value(kind).toArray()) {
        const QJsonObject rule = value.toObject();
        if (rule.value(u"rule_id"_s).toString() == ruleId) {
            return rule;
        }
    }
    return {};
}
}

RoomSettings::RoomSettings(QObject *parent)
    : QObject(parent)
{
}

void RoomSettings::setAccount(Account *account)
{
    if (m_account == account) {
        return;
    }
    m_account = account;
    reconnect();
    Q_EMIT accountChanged();
}

void RoomSettings::setRoomId(const QString &roomId)
{
    if (m_roomId == roomId) {
        return;
    }
    m_roomId = roomId;
    reconnect();
    Q_EMIT roomIdChanged();
}

void RoomSettings::reconnect()
{
    for (const auto &connection : std::as_const(m_connections)) {
        disconnect(connection);
    }
    m_connections.clear();
    if (m_account) {
        AccountStore *store = m_account->store();
        m_connections << connect(store, &AccountStore::roomsChanged, this, [this](const QSet<QString> &ids) {
            if (ids.contains(m_roomId)) {
                Q_EMIT changed();
            }
        });
        m_connections << connect(store, &AccountStore::roomStateLoaded, this, [this](const QString &roomId) {
            if (roomId == m_roomId) {
                Q_EMIT changed();
            }
        });
        m_connections << connect(store, &AccountStore::accountDataChanged, this, [this](const QStringList &types) {
            if (types.contains(u"m.push_rules"_s)) {
                Q_EMIT notificationLevelChanged();
            }
        });
    }
    Q_EMIT changed();
    Q_EMIT notificationLevelChanged();
}

const RoomData *RoomSettings::room() const
{
    return m_account ? m_account->store()->room(m_roomId) : nullptr;
}

QJsonObject RoomSettings::stateContent(const QString &type, const QString &stateKey) const
{
    const RoomData *data = room();
    const EventPtr event = data ? data->stateEvent(type, stateKey) : nullptr;
    return event ? event->content : QJsonObject();
}

QString RoomSettings::name() const
{
    return stateContent(u"m.room.name"_s).value(u"name"_s).toString();
}

QString RoomSettings::topic() const
{
    return stateContent(u"m.room.topic"_s).value(u"topic"_s).toString();
}

QUrl RoomSettings::avatar() const
{
    const QString mxc = stateContent(u"m.room.avatar"_s).value(u"url"_s).toString();
    return m_account ? m_account->mediaUrl(mxc, false, true) : QUrl();
}

QString RoomSettings::joinRule() const
{
    // Without the event the room is invite-only.
    return stateContent(u"m.room.join_rules"_s).value(u"join_rule"_s).toString(u"invite"_s);
}

QStringList RoomSettings::joinRuleRooms() const
{
    QStringList rooms;
    for (const QJsonValue &value : stateContent(u"m.room.join_rules"_s).value(u"allow"_s).toArray()) {
        const QJsonObject allow = value.toObject();
        if (allow.value(u"type"_s).toString() == u"m.room_membership"_s) {
            rooms << allow.value(u"room_id"_s).toString();
        }
    }
    return rooms;
}

QString RoomSettings::historyVisibility() const
{
    return stateContent(u"m.room.history_visibility"_s).value(u"history_visibility"_s).toString(u"shared"_s);
}

bool RoomSettings::guestAccess() const
{
    return stateContent(u"m.room.guest_access"_s).value(u"guest_access"_s).toString() == u"can_join"_s;
}

bool RoomSettings::encrypted() const
{
    const RoomData *data = room();
    return data && (data->meta.encrypted || data->stateEvent(u"m.room.encryption"_s));
}

QString RoomSettings::canonicalAlias() const
{
    return stateContent(u"m.room.canonical_alias"_s).value(u"alias"_s).toString();
}

QStringList RoomSettings::altAliases() const
{
    QStringList aliases;
    for (const QJsonValue &value : stateContent(u"m.room.canonical_alias"_s).value(u"alt_aliases"_s).toArray()) {
        aliases << value.toString();
    }
    return aliases;
}

QString RoomSettings::roomVersion() const
{
    const RoomData *data = room();
    QString version = stateContent(u"m.room.create"_s).value(u"room_version"_s).toString();
    if (version.isEmpty() && data) {
        version = data->meta.creationContent.value(u"room_version"_s).toString();
    }
    return version.isEmpty() ? u"1"_s : version;
}

bool RoomSettings::isSpace() const
{
    const RoomData *data = room();
    return data && data->meta.creationContent.value(u"type"_s).toString() == u"m.space"_s;
}

bool RoomSettings::isDirect() const
{
    const RoomData *data = room();
    return data && !data->meta.dmUserId.isEmpty();
}

QString RoomSettings::notificationLevel() const
{
    if (!m_account) {
        return u"default"_s;
    }
    const QJsonObject rules = pushRules(m_account->store());
    const QJsonObject override = findRule(rules, u"override"_s, m_roomId);
    if (!override.isEmpty() && override.value(u"enabled"_s).toBool(true)) {
        const QJsonArray actions = override.value(u"actions"_s).toArray();
        if (actions.isEmpty() || actions.contains(u"dont_notify"_s)) {
            return u"mute"_s;
        }
    }
    const QJsonObject roomRule = findRule(rules, u"room"_s, m_roomId);
    if (!roomRule.isEmpty() && roomRule.value(u"enabled"_s).toBool(true)) {
        const QJsonArray actions = roomRule.value(u"actions"_s).toArray();
        return actions.contains(u"notify"_s) ? u"all"_s : u"mentions"_s;
    }
    return u"default"_s;
}

QVariantList RoomSettings::widgets() const
{
    QVariantList out;
    const RoomData *data = room();
    if (!data || !m_account) {
        return out;
    }
    for (const QString &type : {u"m.widget"_s, u"im.vector.modular.widgets"_s}) {
        const auto byKey = data->state.value(type);
        for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
            const EventPtr event = data->event(it.value());
            if (!event || event->content.isEmpty()) {
                continue;
            }
            const QJsonObject content = event->content;
            QString url = content.value(u"url"_s).toString();
            if (url.isEmpty()) {
                continue;
            }
            const QString id = content.value(u"id"_s).toString(it.key());
            // The URL's template variables (widget API), longest names first.
            QList<std::pair<QString, QString>> variables{
                {u"$matrix_user_id"_s, m_account->userId()},
                {u"$matrix_room_id"_s, m_roomId},
                {u"$matrix_display_name"_s, m_account->displayName()},
                {u"$matrix_avatar_url"_s, m_account->avatarMxc()},
                {u"$matrix_widget_id"_s, id},
                {u"$org.matrix.msc2873.client_id"_s, u"pt.aguiarvieira.kmuks"_s},
                {u"$org.matrix.msc2873.client_theme"_s, u"dark"_s},
                {u"$org.matrix.msc2873.client_language"_s, QLocale().name()},
            };
            const QJsonObject widgetData = content.value(u"data"_s).toObject();
            for (auto d = widgetData.begin(); d != widgetData.end(); ++d) {
                if (d.value().isString()) {
                    variables.append({u"$"_s + d.key(), d.value().toString()});
                }
            }
            std::sort(variables.begin(), variables.end(), [](const auto &a, const auto &b) {
                return a.first.size() > b.first.size();
            });
            for (const auto &[name, value] : variables) {
                url.replace(name, QString::fromUtf8(QUrl::toPercentEncoding(value)));
            }
            QString name = content.value(u"name"_s).toString();
            if (name.isEmpty()) {
                name = QUrl(url).host();
            }
            out << QVariantMap{
                {u"id"_s, id},
                {u"name"_s, name},
                {u"type"_s, content.value(u"type"_s).toString()},
                {u"url"_s, url},
            };
        }
    }
    return out;
}

int RoomSettings::ownPowerLevel() const
{
    const RoomData *data = room();
    return data && m_account ? userPowerLevel(*data, m_account->userId()) : 0;
}

bool RoomSettings::may(const QString &type) const
{
    const RoomData *data = room();
    return data && m_account && canSendState(*data, m_account->userId(), type);
}

bool RoomSettings::canSetName() const
{
    return may(u"m.room.name"_s);
}

bool RoomSettings::canSetTopic() const
{
    return may(u"m.room.topic"_s);
}

bool RoomSettings::canSetAvatar() const
{
    return may(u"m.room.avatar"_s);
}

bool RoomSettings::canSetJoinRule() const
{
    return may(u"m.room.join_rules"_s);
}

bool RoomSettings::canSetHistoryVisibility() const
{
    return may(u"m.room.history_visibility"_s);
}

bool RoomSettings::canSetGuestAccess() const
{
    return may(u"m.room.guest_access"_s);
}

bool RoomSettings::canEnableEncryption() const
{
    return !encrypted() && may(u"m.room.encryption"_s);
}

bool RoomSettings::canSetAliases() const
{
    return may(u"m.room.canonical_alias"_s);
}

bool RoomSettings::canSetPowerLevels() const
{
    return may(u"m.room.power_levels"_s);
}

bool RoomSettings::canInvite() const
{
    const RoomData *data = room();
    return data && m_account && userPowerLevel(*data, m_account->userId()) >= actionLevel(*data, u"invite"_s);
}

void RoomSettings::setState(const QString &type, const QJsonObject &content, const QJSValue &done, const QString &stateKey)
{
    if (!m_account) {
        return;
    }
    const QJsonObject params{
        {u"room_id"_s, m_roomId},
        {u"type"_s, type},
        {u"state_key"_s, stateKey},
        {u"content"_s, content},
    };
    m_account->exec()->exec(u"set_state"_s, params, ExecMode::Write, this, [done](const ExecResult &result) {
        reply(done, errorOf(result));
    });
}

void RoomSettings::setName(const QString &name, const QJSValue &done)
{
    setState(u"m.room.name"_s, QJsonObject{{u"name"_s, name.trimmed()}}, done);
}

void RoomSettings::setTopic(const QString &topic, const QJSValue &done)
{
    QJsonObject content = stateContent(u"m.room.topic"_s);
    content.insert(u"topic"_s, topic.trimmed());
    // The rich form (MSC3765) would keep the old text: send only the new plain one.
    content.remove(u"m.topic"_s);
    setState(u"m.room.topic"_s, content, done);
}

void RoomSettings::setAvatar(const QString &mxc, const QJSValue &done)
{
    setState(u"m.room.avatar"_s, mxc.isEmpty() ? QJsonObject() : QJsonObject{{u"url"_s, mxc}}, done);
}

void RoomSettings::setJoinRule(const QString &rule, const QJSValue &done)
{
    QJsonObject content = stateContent(u"m.room.join_rules"_s);
    content.insert(u"join_rule"_s, rule);
    if (rule != u"restricted"_s && rule != u"knock_restricted"_s) {
        content.remove(u"allow"_s);
    } else if (content.value(u"allow"_s).toArray().isEmpty()) {
        // Restricted to the spaces the room is in.
        QJsonArray allow;
        const RoomData *data = room();
        if (data && m_account) {
            const auto parents = data->state.value(u"m.space.parent"_s);
            for (auto it = parents.cbegin(); it != parents.cend(); ++it) {
                const EventPtr parent = data->event(it.value());
                if (parent && !parent->content.isEmpty()) {
                    allow.append(QJsonObject{{u"type"_s, u"m.room_membership"_s}, {u"room_id"_s, it.key()}});
                }
            }
        }
        content.insert(u"allow"_s, allow);
    }
    setState(u"m.room.join_rules"_s, content, done);
}

void RoomSettings::setHistoryVisibility(const QString &visibility, const QJSValue &done)
{
    setState(u"m.room.history_visibility"_s, QJsonObject{{u"history_visibility"_s, visibility}}, done);
}

void RoomSettings::setGuestAccess(bool allowed, const QJSValue &done)
{
    setState(u"m.room.guest_access"_s, QJsonObject{{u"guest_access"_s, allowed ? u"can_join"_s : u"forbidden"_s}}, done);
}

void RoomSettings::enableEncryption(const QJSValue &done)
{
    setState(u"m.room.encryption"_s, QJsonObject{{u"algorithm"_s, u"m.megolm.v1.aes-sha2"_s}}, done);
}

void RoomSettings::setAliases(const QString &canonical, const QStringList &alternatives, const QJSValue &done)
{
    QJsonObject content = stateContent(u"m.room.canonical_alias"_s);
    if (canonical.isEmpty()) {
        content.remove(u"alias"_s);
    } else {
        content.insert(u"alias"_s, canonical);
    }
    QStringList alts = alternatives;
    alts.removeAll(canonical);
    alts.removeDuplicates();
    if (alts.isEmpty()) {
        content.remove(u"alt_aliases"_s);
    } else {
        content.insert(u"alt_aliases"_s, QJsonArray::fromStringList(alts));
    }
    setState(u"m.room.canonical_alias"_s, content, done);
}

void RoomSettings::createAlias(const QString &alias, const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    m_account->exec()->exec(u"create_alias"_s,
                            QJsonObject{{u"room_id"_s, m_roomId}, {u"alias"_s, alias.trimmed()}},
                            ExecMode::Write,
                            this,
                            [done](const ExecResult &result) {
                                reply(done, errorOf(result));
                            });
}

void RoomSettings::loadPublished(const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    m_account->exec()->exec(u"get_room_visibility"_s, QJsonObject{{u"room_id"_s, m_roomId}}, ExecMode::Read, this, [done](const ExecResult &result) {
        QJSValue callback = done;
        if (callback.isCallable()) {
            callback.call({QJSValue(result.data.toObject().value(u"visibility"_s).toString() == u"public"_s), QJSValue(errorOf(result))});
        }
    });
}

void RoomSettings::setPublished(bool published, const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    m_account->exec()->exec(u"publish_room"_s,
                            QJsonObject{{u"room_id"_s, m_roomId}, {u"visibility"_s, published ? u"public"_s : u"private"_s}},
                            ExecMode::Write,
                            this,
                            [done](const ExecResult &result) {
                                reply(done, errorOf(result));
                            });
}

void RoomSettings::setNotificationLevel(const QString &level, const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    // One room rule (all messages, or none but mentions) or one override (nothing at all).
    struct Step {
        QString kind;
        QString action;
        QJsonObject content;
    };
    QList<Step> steps;
    const QJsonObject rules = pushRules(m_account->store());
    const bool hasOverride = !findRule(rules, u"override"_s, m_roomId).isEmpty();
    const bool hasRoomRule = !findRule(rules, u"room"_s, m_roomId).isEmpty();
    if (level != u"mute"_s && hasOverride) {
        steps.append({u"override"_s, u"delete"_s, {}});
    }
    if ((level == u"default"_s || level == u"mute"_s) && hasRoomRule) {
        steps.append({u"room"_s, u"delete"_s, {}});
    }
    if (level == u"all"_s) {
        steps.append({u"room"_s,
                      u"put"_s,
                      QJsonObject{{u"actions"_s, QJsonArray{u"notify"_s, QJsonObject{{u"set_tweak"_s, u"sound"_s}, {u"value"_s, u"default"_s}}}}}});
    } else if (level == u"mentions"_s) {
        steps.append({u"room"_s, u"put"_s, QJsonObject{{u"actions"_s, QJsonArray()}}});
    } else if (level == u"mute"_s) {
        steps.append({u"override"_s,
                      u"put"_s,
                      QJsonObject{
                          {u"actions"_s, QJsonArray()},
                          {u"conditions"_s, QJsonArray{QJsonObject{{u"kind"_s, u"event_match"_s}, {u"key"_s, u"room_id"_s}, {u"pattern"_s, m_roomId}}}},
                      }});
    }
    // One after another: the homeserver applies them in order.
    auto run = std::make_shared<std::function<void(int)>>();
    // The function refers to itself weakly; the request in flight keeps it alive.
    *run = [this, steps, done, weak = std::weak_ptr(run)](int i) {
        if (i >= steps.size()) {
            reply(done, {});
            return;
        }
        const Step &step = steps.at(i);
        QJsonObject params{{u"kind"_s, step.kind}, {u"rule_id"_s, m_roomId}, {u"action"_s, step.action}};
        if (!step.content.isEmpty()) {
            params.insert(u"new_content"_s, step.content);
        }
        m_account->exec()->exec(u"update_push_rule"_s, params, ExecMode::Write, this, [done, next = weak.lock(), i](const ExecResult &result) {
            if (!result.ok()) {
                reply(done, errorOf(result));
                return;
            }
            (*next)(i + 1);
        });
    };
    (*run)(0);
}

void RoomSettings::setUserPowerLevel(const QString &userId, int level, const QJSValue &done)
{
    QJsonObject content = stateContent(u"m.room.power_levels"_s);
    QJsonObject users = content.value(u"users"_s).toObject();
    if (level == content.value(u"users_default"_s).toInt()) {
        users.remove(userId);
    } else {
        users.insert(userId, level);
    }
    content.insert(u"users"_s, users);
    setState(u"m.room.power_levels"_s, content, done);
}

void RoomSettings::setPowerLevels(const QVariantMap &content, const QJSValue &done)
{
    setState(u"m.room.power_levels"_s, QJsonObject::fromVariantMap(content), done);
}

QVariantMap RoomSettings::powerLevels() const
{
    return stateContent(u"m.room.power_levels"_s).toVariantMap();
}

QString RoomSettings::memberName(const QString &userId) const
{
    if (!m_account) {
        return userId;
    }
    const QString name = m_account->store()->memberDisplayName(m_roomId, userId);
    return name.isEmpty() ? userId : name;
}

QVariantList RoomSettings::stateEvents() const
{
    const RoomData *data = room();
    QVariantList out;
    if (!data) {
        return out;
    }
    QStringList types = data->state.keys();
    std::sort(types.begin(), types.end());
    for (const QString &type : std::as_const(types)) {
        const QHash<QString, qint64> &byKey = data->state.value(type);
        QStringList keys = byKey.keys();
        std::sort(keys.begin(), keys.end());
        for (const QString &key : std::as_const(keys)) {
            const EventPtr event = data->events.value(byKey.value(key));
            if (!event) {
                continue;
            }
            out << QVariantMap{{u"type"_s, type},
                               {u"stateKey"_s, key},
                               {u"eventId"_s, event->eventId},
                               {u"sender"_s, event->sender},
                               {u"timestamp"_s, event->timestamp}};
        }
    }
    return out;
}

void RoomSettings::invite(const QString &userId, const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    m_account->exec()->exec(u"set_membership"_s,
                            QJsonObject{{u"room_id"_s, m_roomId}, {u"user_id"_s, userId.trimmed()}, {u"action"_s, u"invite"_s}},
                            ExecMode::Write,
                            this,
                            [done](const ExecResult &result) {
                                reply(done, errorOf(result));
                            });
}
}

namespace kmuks
{
bool RoomSettings::canManageChildren() const
{
    return may(u"m.space.child"_s);
}

QVariantList RoomSettings::children() const
{
    QVariantList out;
    const RoomData *data = room();
    if (!data) {
        return out;
    }
    const auto byKey = data->state.value(u"m.space.child"_s);
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        const EventPtr event = data->event(it.value());
        if (!event || event->content.value(u"via"_s).toArray().isEmpty()) {
            continue;
        }
        out << QVariantMap{
            {u"roomId"_s, it.key()},
            {u"suggested"_s, event->content.value(u"suggested"_s).toBool()},
            {u"order"_s, event->content.value(u"order"_s).toString()},
        };
    }
    return out;
}

void RoomSettings::addChild(const QString &roomId, const QJSValue &done)
{
    if (!m_account) {
        return;
    }
    // Servers to join through: ours, which is in the room.
    const QString userId = m_account->userId();
    const QJsonArray via{userId.mid(userId.indexOf(u':') + 1)};
    setState(u"m.space.child"_s, QJsonObject{{u"via"_s, via}}, done, roomId);
    // And the other way, so the room shows its space (only if allowed there; quietly otherwise).
    const RoomData *child = m_account->store()->room(roomId);
    if (child && canSendState(*child, userId, u"m.space.parent"_s)) {
        const QJsonObject params{
            {u"room_id"_s, roomId},
            {u"type"_s, u"m.space.parent"_s},
            {u"state_key"_s, m_roomId},
            {u"content"_s, QJsonObject{{u"via"_s, via}, {u"canonical"_s, true}}},
        };
        m_account->exec()->exec(u"set_state"_s, params, ExecMode::Write, this, [](const ExecResult &) { });
    }
}

void RoomSettings::removeChild(const QString &roomId, const QJSValue &done)
{
    setState(u"m.space.child"_s, QJsonObject(), done, roomId);
}

void RoomSettings::setChildSuggested(const QString &roomId, bool suggested, const QJSValue &done)
{
    QJsonObject content = stateContent(u"m.space.child"_s, roomId);
    if (content.value(u"via"_s).toArray().isEmpty()) {
        return;
    }
    if (suggested) {
        content.insert(u"suggested"_s, true);
    } else {
        content.remove(u"suggested"_s);
    }
    setState(u"m.space.child"_s, content, done, roomId);
}
}
