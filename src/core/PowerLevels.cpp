// SPDX-License-Identifier: GPL-3.0-or-later
#include "PowerLevels.h"

#include "AccountStore.h"

#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
bool isCreator(const RoomData &room, const QString &userId)
{
    const EventPtr create = room.stateEvent(u"m.room.create"_s);
    return create && (create->sender == userId || create->content.value(u"additional_creators"_s).toArray().contains(userId));
}

bool privilegedCreators(const RoomData &room)
{
    const EventPtr create = room.stateEvent(u"m.room.create"_s);
    return create && create->content.value(u"room_version"_s).toString().toInt() >= 12;
}
}

int userPowerLevel(const RoomData &room, const QString &userId)
{
    if (privilegedCreators(room) && isCreator(room, userId)) {
        return 150;
    }
    const EventPtr levels = room.stateEvent(u"m.room.power_levels"_s);
    if (!levels) {
        // Without power levels, the creator is the admin.
        return isCreator(room, userId) ? 100 : 0;
    }
    const QJsonObject users = levels->content.value(u"users"_s).toObject();
    if (users.contains(userId)) {
        return users.value(userId).toInt();
    }
    return levels->content.value(u"users_default"_s).toInt();
}

int requiredLevel(const RoomData &room, const QString &type, bool state)
{
    const EventPtr levels = room.stateEvent(u"m.room.power_levels"_s);
    if (!levels) {
        return state ? 50 : 0;
    }
    const QJsonObject content = levels->content;
    const QJsonObject events = content.value(u"events"_s).toObject();
    if (events.contains(type)) {
        return events.value(type).toInt();
    }
    return state ? content.value(u"state_default"_s).toInt(50) : content.value(u"events_default"_s).toInt(0);
}

int actionLevel(const RoomData &room, const QString &action)
{
    const EventPtr levels = room.stateEvent(u"m.room.power_levels"_s);
    const int fallback = action == u"invite"_s ? 0 : 50;
    if (!levels) {
        return fallback;
    }
    return levels->content.value(action).toInt(fallback);
}

bool canSendState(const RoomData &room, const QString &userId, const QString &type)
{
    return userPowerLevel(room, userId) >= requiredLevel(room, type, true);
}
}
