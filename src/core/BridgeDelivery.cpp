// SPDX-License-Identifier: GPL-3.0-or-later
#include "BridgeDelivery.h"

#include "AccountStore.h"

#include <QJsonArray>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
/** From the reports on one message, oldest first. */
BridgeDelivery fromReports(const QList<EventPtr> &reports)
{
    bool sent = false;
    for (const EventPtr &report : reports) {
        const QJsonObject content = report->effectiveContent();
        if (!content.value(u"delivered_to_users"_s).toArray().isEmpty()) {
            return {BridgeDelivery::Delivered, {}};
        }
        sent = sent || content.value(u"status"_s).toString() == u"SUCCESS"_s;
    }
    // Only the newest failure counts: the bridge may have managed on a later try. Its `error` is
    // not for showing to people; `message` is.
    const QJsonObject newest = reports.last()->effectiveContent();
    if (newest.value(u"status"_s).toString().startsWith(u"FAIL"_s)) {
        return {BridgeDelivery::Failed, newest.value(u"message"_s).toString().trimmed()};
    }
    return {sent ? BridgeDelivery::Sent : BridgeDelivery::None, {}};
}
}

QHash<QString, BridgeDelivery> bridgeDeliveries(const RoomData &room, const QString &ownUserId)
{
    QHash<QString, QList<EventPtr>> reports;
    QSet<QString> bridges;
    for (const EventPtr &event : room.events) {
        if (event->relationType == u"m.reference"_s && event->effectiveType() == u"com.beeper.message_send_status"_s && event->redactedBy.isEmpty()) {
            reports[event->relatesTo].append(event);
            bridges.insert(event->sender);
        }
    }
    QHash<QString, BridgeDelivery> out;
    if (reports.isEmpty() || ownUserId.isEmpty()) {
        return out;
    }
    for (auto it = reports.begin(); it != reports.end(); ++it) {
        const EventPtr target = room.eventById(it.key());
        if (!target || target->sender != ownUserId) {
            continue;
        }
        std::sort(it->begin(), it->end(), [](const EventPtr &a, const EventPtr &b) {
            return std::pair(a->timestamp, a->rowId) < std::pair(b->timestamp, b->rowId);
        });
        const BridgeDelivery delivery = fromReports(*it);
        if (delivery.state != BridgeDelivery::None) {
            out.insert(it.key(), delivery);
        }
    }

    // The bridge's own receipts (and other bots') say nothing of the other side.
    bridges += room.serviceMembers();
    QSet<QString> readEvents;
    for (const Receipt &receipt : room.receipts) {
        if (receipt.userId != ownUserId && !bridges.contains(receipt.userId)) {
            readEvents.insert(receipt.eventId);
        }
    }
    bool confirmed = false;
    for (auto row = room.timeline.crbegin(); row != room.timeline.crend(); ++row) {
        const EventPtr event = room.event(row->eventRowId);
        if (!event) {
            continue;
        }
        const bool own = event->sender == ownUserId;
        confirmed = confirmed || readEvents.contains(event->eventId) || (own && out.value(event->eventId).state == BridgeDelivery::Delivered);
        if (confirmed && own && out.value(event->eventId).state != BridgeDelivery::Failed) {
            out.insert(event->eventId, {BridgeDelivery::Delivered, {}});
        }
    }
    return out;
}
}
