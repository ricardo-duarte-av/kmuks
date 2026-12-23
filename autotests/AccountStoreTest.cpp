// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AccountStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
Frame frame(const char *json)
{
    const auto f = decodeFrame(json);
    Q_ASSERT(f);
    return *f;
}

const char *const InitialSync = R"({"command":"sync_complete","request_id":0,"data":{
  "server_timestamp":1000,"clear_state":true,
  "account_data":{"m.direct":{"type":"m.direct","content":{"@bob:x":["!dm:x"]}}},
  "rooms":{
    "!a:x":{"meta":{"room_id":"!a:x","name":"General","preview_event_rowid":2,"sorting_timestamp":50,"unread_messages":1},
            "state":{"m.room.member":{"@bob:x":1}},
            "events":[
              {"rowid":1,"room_id":"!a:x","event_id":"$m","sender":"@bob:x","type":"m.room.member","state_key":"@bob:x","content":{"membership":"join","displayname":"Bob"}},
              {"rowid":2,"room_id":"!a:x","event_id":"$p","sender":"@bob:x","type":"m.room.message","content":{"body":"hi"},"local_content":{"preview_text":"hi!"}}]},
    "!dm:x":{"meta":{"room_id":"!dm:x","lazy_load_summary":{"m.heroes":["@bob:x"]}}}
  },
  "invited_rooms":[{"room_id":"!inv:x","created_at":5,"invite_state":[
     {"type":"m.room.name","state_key":"","sender":"@bob:x","content":{"name":"Secret"}},
     {"type":"m.room.member","state_key":"@alice:x","sender":"@bob:x","content":{"membership":"invite"}}]}],
  "space_edges":{"!s:x":[{"child_id":"!a:x","order":"a"}]},
  "top_level_spaces":["!s:x"]
}})";

// (No "//" inside: moc would take it for a comment.)
const char *const LeftMembers = R"([
          {"rowid":90,"timeline_rowid":-1,"room_id":"!a:x","event_id":"$l","sender":"@tmp:x","type":"m.room.member","state_key":"@tmp:x",
           "timestamp":1,"content":{"membership":"leave"},
           "unsigned":{"prev_content":{"avatar_url":"mxc:\/\/x\/a","displayname":"temporare.acc","membership":"join"}}},
          {"rowid":91,"timeline_rowid":-1,"room_id":"!a:x","event_id":"$k","sender":"@mod:x","type":"m.room.member","state_key":"@gone:x",
           "timestamp":1,"content":{"membership":"leave","displayname":"Kicked Name"},
           "unsigned":{"prev_content":{"displayname":"Old Name","membership":"join"}}}
        ])";
}

class AccountStoreTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initialSync()
    {
        AccountStore store;
        QSignalSpy changed(&store, &AccountStore::roomsChanged);
        QSignalSpy catchup(&store, &AccountStore::catchupPointChanged);
        store.apply({frame(R"({"command":"client_state","data":{"is_logged_in":true,"is_verified":true,"user_id":"@alice:x"}})"),
                     frame(R"({"command":"run_id","data":{"run_id":"1","listener_id":1}})"),
                     frame(InitialSync)});

        QCOMPARE(changed.count(), 1);
        QCOMPARE(store.roomIds().size(), 2);
        QCOMPARE(store.roomDisplayName(u"!a:x"_s), u"General"_s);
        QCOMPARE(store.memberDisplayName(u"!a:x"_s, u"@bob:x"_s), u"Bob"_s);
        // Unnamed DM: named after the partner from m.direct (member unknown → user ID).
        QCOMPARE(store.directChatPartner(u"!dm:x"_s), u"@bob:x"_s);
        QCOMPARE(store.roomDisplayName(u"!dm:x"_s), u"@bob:x"_s);
        QCOMPARE(store.room(u"!a:x"_s)->event(2)->previewText(), u"hi!"_s);
        QCOMPARE(store.invites().value(u"!inv:x"_s).name, u"Secret"_s);
        QCOMPARE(store.invites().value(u"!inv:x"_s).inviter, u"@bob:x"_s);
        QCOMPARE(store.topLevelSpaces(), QStringList{u"!s:x"_s});
        QCOMPARE(store.spaceEdges().value(u"!s:x"_s).first().childId, u"!a:x"_s);

        // Not resumable as a catch-up until the whole initial payload is in.
        QCOMPARE(catchup.count(), 0);
        store.apply({frame(R"({"command":"init_complete","data":{}})")});
        QCOMPARE(catchup.count(), 1);
        QCOMPARE(catchup.first().first().toLongLong(), 1000);
        QVERIFY(store.isInitialSyncDone());
    }

    // Someone who left: their leave event has no name or picture; what they had before is shown
    // (the event as webmuks' gomuks gave it).
    void leftMemberKeepsProfile()
    {
        AccountStore store;
        store.apply({frame(R"({"command":"run_id","data":{"run_id":"1"}})"), frame(InitialSync), frame(R"({"command":"init_complete","data":{}})")});
        store.applySpecificState(QJsonDocument::fromJson(LeftMembers).array());
        QCOMPARE(store.memberDisplayName(u"!a:x"_s, u"@tmp:x"_s), u"temporare.acc"_s);
        QCOMPARE(store.room(u"!a:x"_s)->memberProfile(u"@tmp:x"_s).value(u"avatar_url"_s).toString(), u"mxc://x/a"_s);
        // A leave that names them keeps its own name.
        QCOMPARE(store.memberDisplayName(u"!a:x"_s, u"@gone:x"_s), u"Kicked Name"_s);
    }

    void liveUpdates()
    {
        AccountStore store;
        store.apply({frame(R"({"command":"run_id","data":{"run_id":"1"}})"), frame(InitialSync), frame(R"({"command":"init_complete","data":{}})")});

        QSignalSpy appended(&store, &AccountStore::timelineAppended);
        QSignalSpy updated(&store, &AccountStore::eventsUpdated);
        QSignalSpy catchup(&store, &AccountStore::catchupPointChanged);
        QSignalSpy notifications(&store, &AccountStore::notificationsReceived);
        store.apply({frame(R"({"command":"sync_complete","request_id":-3,"data":{"server_timestamp":2000,"rooms":{"!a:x":{
            "timeline":[{"timeline_rowid":10,"event_rowid":3}],
            "events":[{"rowid":3,"room_id":"!a:x","event_id":"$n","sender":"@bob:x","type":"m.room.message","content":{"body":"new"}},
                      {"rowid":2,"room_id":"!a:x","event_id":"$p","sender":"@bob:x","type":"m.room.message","content":{"body":"hi"},"reactions":{"👍":1}}],
            "notifications":[{"event_rowid":3,"sound":true,"highlight":false}]}}}})")});
        QCOMPARE(appended.count(), 1);
        QCOMPARE(store.room(u"!a:x"_s)->timeline.size(), 1);
        QCOMPARE(updated.count(), 1);
        QCOMPARE(updated.first().at(1).value<QList<qint64>>(), QList<qint64>{2});
        QCOMPARE(store.room(u"!a:x"_s)->event(2)->reactions.value(u"👍"_s).toInt(), 1);
        QCOMPARE(catchup.count(), 1);
        QCOMPARE(catchup.first().first().toLongLong(), 2000);
        QCOMPARE(notifications.count(), 1);

        // A replayed row is not appended twice.
        store.apply({frame(R"({"command":"sync_complete","data":{"rooms":{"!a:x":{"timeline":[{"timeline_rowid":10,"event_rowid":3}]}}}})")});
        QCOMPARE(store.room(u"!a:x"_s)->timeline.size(), 1);
    }

    void joinAndLeave()
    {
        AccountStore store;
        store.apply({frame(InitialSync)});
        QSignalSpy invites(&store, &AccountStore::invitesChanged);
        QSignalSpy removed(&store, &AccountStore::roomsRemoved);
        // Joining the invited room: it becomes a room, the invite goes away.
        store.apply({frame(R"({"command":"sync_complete","data":{"rooms":{"!inv:x":{"meta":{"room_id":"!inv:x","name":"Secret"}}}}})")});
        QVERIFY(store.room(u"!inv:x"_s));
        QVERIFY(!store.invites().contains(u"!inv:x"_s));
        QCOMPARE(invites.count(), 1);
        store.apply({frame(R"({"command":"sync_complete","data":{"left_rooms":["!a:x"]}})")});
        QVERIFY(!store.room(u"!a:x"_s));
        QCOMPARE(removed.count(), 1);
    }

    void otherUserClears()
    {
        AccountStore store;
        store.apply({frame(R"({"command":"client_state","data":{"user_id":"@alice:x"}})"), frame(InitialSync)});
        QSignalSpy resync(&store, &AccountStore::resyncRequired);
        store.apply({frame(R"({"command":"client_state","data":{"user_id":"@mallory:x"}})")});
        QCOMPARE(resync.count(), 1);
        QVERIFY(store.roomIds().isEmpty());
    }
};

QTEST_GUILESS_MAIN(AccountStoreTest)
#include "AccountStoreTest.moc"
