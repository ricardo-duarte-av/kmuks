// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AccountStore.h"
#include "core/BridgeDelivery.h"

#include <QJsonArray>
#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

class BridgeDeliveryTest : public QObject
{
    Q_OBJECT

    const QString me = u"@me:x"_s;
    const QJsonObject success{{u"status"_s, u"SUCCESS"_s}};
    const QJsonObject delivered{{u"status"_s, u"SUCCESS"_s}, {u"delivered_to_users"_s, QJsonArray{u"@them:x"_s}}};

    static void add(RoomData &room, Event event)
    {
        event.rowId = room.events.size() + 1;
        event.timestamp = event.rowId;
        room.rowIdByEventId.insert(event.eventId, event.rowId);
        room.timeline.append({event.rowId, event.rowId});
        room.events.insert(event.rowId, std::make_shared<Event>(event));
    }
    static void message(RoomData &room, const QString &id, const QString &sender = u"@me:x"_s)
    {
        Event event;
        event.eventId = id;
        event.sender = sender;
        event.type = u"m.room.message"_s;
        add(room, event);
    }
    static void report(RoomData &room, const QString &about, const QJsonObject &content)
    {
        Event event;
        event.eventId = u"$report%1"_s.arg(room.events.size());
        event.sender = u"@bot:x"_s;
        event.type = u"com.beeper.message_send_status"_s;
        event.content = content;
        event.relatesTo = about;
        event.relationType = u"m.reference"_s;
        add(room, event);
    }
    static void read(RoomData &room, const QString &user, const QString &eventId)
    {
        room.receipts.insert(u"m.read\n"_s + user, Receipt{user, u"m.read"_s, {}, eventId, 1});
    }
    BridgeDelivery::State state(const RoomData &room, const QString &id) const
    {
        return bridgeDeliveries(room, me).value(id).state;
    }

private Q_SLOTS:
    void followsTheReports()
    {
        RoomData room;
        message(room, u"$a"_s);
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::None);
        report(room, u"$a"_s, {{u"status"_s, u"PENDING"_s}});
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::None);
        report(room, u"$a"_s, {{u"status"_s, u"FAIL_RETRIABLE"_s}, {u"message"_s, u"Not connected"_s}, {u"error"_s, u"internal"_s}});
        QCOMPARE(bridgeDeliveries(room, me).value(u"$a"_s), (BridgeDelivery{BridgeDelivery::Failed, u"Not connected"_s}));
        // A later try made it.
        report(room, u"$a"_s, success);
        QCOMPARE(bridgeDeliveries(room, me).value(u"$a"_s), (BridgeDelivery{BridgeDelivery::Sent, {}}));
        report(room, u"$a"_s, delivered);
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Delivered);
    }

    void emptyDeliveredListIsOnlySent()
    {
        RoomData room;
        message(room, u"$a"_s);
        report(room, u"$a"_s, {{u"status"_s, u"SUCCESS"_s}, {u"delivered_to_users"_s, QJsonArray()}});
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Sent);
    }

    void deliveryConfirmsEarlierMessages()
    {
        RoomData room;
        message(room, u"$a"_s);
        message(room, u"$failed"_s);
        message(room, u"$theirs"_s, u"@them:x"_s);
        message(room, u"$c"_s);
        message(room, u"$d"_s);
        report(room, u"$failed"_s, {{u"status"_s, u"FAIL_PERMANENT"_s}});
        report(room, u"$c"_s, delivered);
        report(room, u"$d"_s, success);
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Delivered);
        QCOMPARE(state(room, u"$failed"_s), BridgeDelivery::Failed);
        QCOMPARE(state(room, u"$theirs"_s), BridgeDelivery::None);
        QCOMPARE(state(room, u"$c"_s), BridgeDelivery::Delivered);
        QCOMPARE(state(room, u"$d"_s), BridgeDelivery::Sent);
    }

    void readReceiptsConfirmUnlessTheBridges()
    {
        RoomData room;
        message(room, u"$a"_s);
        message(room, u"$b"_s);
        read(room, u"@them:x"_s, u"$a"_s);
        // Not a bridge that reports: nothing to say.
        QVERIFY(bridgeDeliveries(room, me).isEmpty());
        report(room, u"$a"_s, success);
        report(room, u"$b"_s, success);
        read(room, u"@bot:x"_s, u"$b"_s);
        read(room, me, u"$b"_s);
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Delivered);
        QCOMPARE(state(room, u"$b"_s), BridgeDelivery::Sent);
    }

    void serviceMembersReceiptsDontConfirm()
    {
        RoomData room;
        message(room, u"$a"_s);
        report(room, u"$a"_s, success);
        read(room, u"@other:x"_s, u"$a"_s);
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Delivered);

        auto hints = [&room](const QString &type, const QJsonArray &members) {
            Event event;
            event.eventId = u"$"_s + type;
            event.type = type;
            event.hasStateKey = true;
            event.content = {{u"service_members"_s, members}};
            add(room, event);
            room.state[type].insert(QString(), room.rowIdByEventId.value(event.eventId));
        };
        hints(u"io.element.functional_members"_s, {u"@other:x"_s, 3});
        hints(u"m.member_hints"_s, {u"@third:x"_s});
        QCOMPARE(room.serviceMembers(), (QSet<QString>{u"@other:x"_s, u"@third:x"_s}));
        QCOMPARE(state(room, u"$a"_s), BridgeDelivery::Sent);
    }
};

QTEST_GUILESS_MAIN(BridgeDeliveryTest)
#include "BridgeDeliveryTest.moc"
