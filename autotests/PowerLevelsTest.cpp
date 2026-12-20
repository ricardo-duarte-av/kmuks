// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AccountStore.h"
#include "core/PowerLevels.h"

#include <QJsonArray>
#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

class PowerLevelsTest : public QObject
{
    Q_OBJECT

    static void addState(RoomData &room, const QString &type, const QString &sender, const QJsonObject &content)
    {
        auto event = std::make_shared<Event>();
        event->rowId = room.events.size() + 1;
        event->type = type;
        event->sender = sender;
        event->hasStateKey = true;
        event->content = content;
        room.events.insert(event->rowId, event);
        room.state[type].insert(QString(), event->rowId);
    }

private Q_SLOTS:
    void creatorWithoutPowerLevels()
    {
        RoomData room;
        addState(room, u"m.room.create"_s, u"@a:x"_s, {{u"room_version"_s, u"10"_s}});
        QCOMPARE(userPowerLevel(room, u"@a:x"_s), 100);
        QCOMPARE(userPowerLevel(room, u"@b:x"_s), 0);
        QVERIFY(canSendState(room, u"@a:x"_s, u"m.room.name"_s));
        QVERIFY(!canSendState(room, u"@b:x"_s, u"m.room.name"_s));
    }

    void levels()
    {
        RoomData room;
        addState(room, u"m.room.create"_s, u"@a:x"_s, {{u"room_version"_s, u"10"_s}});
        addState(room,
                 u"m.room.power_levels"_s,
                 u"@a:x"_s,
                 {{u"users"_s, QJsonObject{{u"@a:x"_s, 100}, {u"@m:x"_s, 50}}},
                  {u"users_default"_s, 0},
                  {u"state_default"_s, 50},
                  {u"events"_s, QJsonObject{{u"m.room.pinned_events"_s, 0}, {u"m.room.name"_s, 75}}},
                  {u"kick"_s, 40}});
        QCOMPARE(userPowerLevel(room, u"@m:x"_s), 50);
        QVERIFY(canSendState(room, u"@b:x"_s, u"m.room.pinned_events"_s));
        QVERIFY(!canSendState(room, u"@m:x"_s, u"m.room.name"_s));
        QVERIFY(canSendState(room, u"@m:x"_s, u"m.room.topic"_s));
        QCOMPARE(actionLevel(room, u"kick"_s), 40);
        QCOMPARE(actionLevel(room, u"ban"_s), 50);
        QCOMPARE(actionLevel(room, u"invite"_s), 0);
    }

    void roomV12Creators()
    {
        RoomData room;
        addState(room, u"m.room.create"_s, u"@a:x"_s, {{u"room_version"_s, u"12"_s}, {u"additional_creators"_s, QJsonArray{u"@c:x"_s}}});
        addState(room, u"m.room.power_levels"_s, u"@a:x"_s, {{u"users"_s, QJsonObject{{u"@m:x"_s, 100}}}});
        QCOMPARE(userPowerLevel(room, u"@a:x"_s), 150);
        QCOMPARE(userPowerLevel(room, u"@c:x"_s), 150);
        QCOMPARE(userPowerLevel(room, u"@m:x"_s), 100);
    }
};

QTEST_GUILESS_MAIN(PowerLevelsTest)
#include "PowerLevelsTest.moc"
