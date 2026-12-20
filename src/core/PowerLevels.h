// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace kmuks
{
struct RoomData;

/** A user's power level in the room (room v12 creators: above everyone, 150). */
int userPowerLevel(const RoomData &room, const QString &userId);
/** The level needed to send an event of @p type (a state event if @p state). */
int requiredLevel(const RoomData &room, const QString &type, bool state);
/** The level needed for "invite", "kick", "ban" or "redact" (others' events). */
int actionLevel(const RoomData &room, const QString &action);
/** Whether @p userId may send the state event @p type. */
bool canSendState(const RoomData &room, const QString &userId, const QString &type);
}
