// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>

namespace kmuks
{
struct RoomData;

/** How one of the user's messages fared on the bridged network. */
struct BridgeDelivery {
    enum State {
        /** The bridge hasn't said (or the room isn't bridged). */
        None,
        /** The network took it. */
        Sent,
        /** It reached someone on the other side. */
        Delivered,
        /** The bridge couldn't get it there. */
        Failed,
    };
    State state = None;
    /** Failed: why, if the bridge gave a reason meant for people. */
    QString reason;

    bool operator==(const BridgeDelivery &) const = default;
};

/**
 * What the bridge's reports (com.beeper.message_send_status) in @p room say of @p ownUserId's
 * messages, by event ID. A message that was delivered, or that someone read, confirms the earlier
 * ones too: bridges don't report on each. Empty in rooms without any report.
 */
QHash<QString, BridgeDelivery> bridgeDeliveries(const RoomData &room, const QString &ownUserId);
}
