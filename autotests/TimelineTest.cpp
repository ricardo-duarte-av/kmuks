// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AccountStore.h"
#include "core/TimelineContent.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

#ifndef Q_MOC_RUN
namespace
{
Frame frame(const char *json)
{
    const auto f = decodeFrame(json);
    Q_ASSERT(f);
    return *f;
}

QJsonObject object(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}

/** A room with timeline rows 10 and 11 (events 20, 21). */
void seed(AccountStore &store)
{
    store.apply({frame(R"({"command":"sync_complete","data":{"clear_state":true,"rooms":{"!r:x":{
        "meta":{"room_id":"!r:x"},
        "timeline":[{"timeline_rowid":10,"event_rowid":20},{"timeline_rowid":11,"event_rowid":21}],
        "events":[
          {"rowid":20,"room_id":"!r:x","event_id":"$a","sender":"@b:x","type":"m.room.message","content":{"msgtype":"m.text","body":"one"}},
          {"rowid":21,"room_id":"!r:x","event_id":"$b","sender":"@b:x","type":"m.room.message","content":{"msgtype":"m.text","body":"two"}}]
    }}}})")});
}
}

#endif

class TimelineTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void paginationPrependsOlderRows();
    void localEchoUntilInTimeline();
    void editsReplacesContentKeepsReply();
    void whatIsShown();
    void encryptedMedia();
    void mediaWarnings();
    void threadFallbackIsNotAReply();
    void plainCaptionKeepsLines();
};

// moc does not understand the multi-line raw strings below.
#ifndef Q_MOC_RUN
void TimelineTest::paginationPrependsOlderRows()
{
    AccountStore store;
    seed(store);
    QSignalSpy prepended(&store, &AccountStore::timelinePrepended);
    // Newest first, as gomuks sends them; row 10 overlaps what is loaded and is ignored.
    const QList<TimelineRow> added = store.applyPagination(u"!r:x"_s, object(R"({
        "events":[
          {"rowid":20,"timeline_rowid":10,"room_id":"!r:x","event_id":"$a","sender":"@b:x","type":"m.room.message","content":{"body":"one"}},
          {"rowid":19,"timeline_rowid":9,"room_id":"!r:x","event_id":"$z","sender":"@b:x","type":"m.room.message","content":{"body":"zero"}},
          {"rowid":18,"timeline_rowid":8,"room_id":"!r:x","event_id":"$y","sender":"@b:x","type":"m.room.message","content":{"body":"minus one"}}],
        "related_events":[{"rowid":5,"room_id":"!r:x","event_id":"$old","sender":"@b:x","type":"m.room.message","content":{"body":"old"}}],
        "receipts":{"$z":[{"user_id":"@c:x","receipt_type":"m.read","event_id":"$z","timestamp":7}]},
        "has_more":false})"));
    QCOMPARE(added.size(), 2);
    QCOMPARE(added[0].timelineRowId, 8);
    QCOMPARE(added[1].timelineRowId, 9);
    QCOMPARE(prepended.count(), 1);
    const RoomData *room = store.room(u"!r:x"_s);
    QCOMPARE(room->timeline.size(), 4);
    QCOMPARE(room->timeline.first().eventRowId, 18);
    QCOMPARE(room->timeline.last().eventRowId, 21);
    QVERIFY(!room->hasMoreHistory);
    QVERIFY(room->eventById(u"$old"_s));
    QCOMPARE(room->receipts.value(u"m.read\n@c:x"_s).eventId, u"$z"_s);
}

void TimelineTest::localEchoUntilInTimeline()
{
    AccountStore store;
    seed(store);
    QSignalSpy pending(&store, &AccountStore::pendingChanged);
    store.addLocalEcho(object(R"({"rowid":30,"room_id":"!r:x","event_id":"~txn","transaction_id":"txn","sender":"@me:x",
                                  "type":"m.room.message","content":{"msgtype":"m.text","body":"hello"}})"));
    QCOMPARE(store.room(u"!r:x"_s)->pendingRowIds, QList<qint64>{30});
    QCOMPARE(pending.count(), 1);
    // The real event arrives in the timeline: the echo is no longer pending.
    store.apply({frame(R"({"command":"sync_complete","data":{"rooms":{"!r:x":{
        "timeline":[{"timeline_rowid":12,"event_rowid":30}],
        "events":[{"rowid":30,"room_id":"!r:x","event_id":"$c","transaction_id":"txn","sender":"@me:x","type":"m.room.message","content":{"msgtype":"m.text","body":"hello"}}]
    }}}})")});
    QVERIFY(store.room(u"!r:x"_s)->pendingRowIds.isEmpty());
    QCOMPARE(pending.count(), 2);
}

void TimelineTest::editsReplacesContentKeepsReply()
{
    AccountStore store;
    store.apply({frame(R"({"command":"sync_complete","data":{"clear_state":true,"rooms":{"!r:x":{
        "meta":{"room_id":"!r:x"},
        "events":[
          {"rowid":1,"room_id":"!r:x","event_id":"$orig","sender":"@b:x","type":"m.room.message","last_edit_rowid":2,
           "content":{"msgtype":"m.text","body":"typo","m.relates_to":{"m.in_reply_to":{"event_id":"$q"}}}},
          {"rowid":2,"room_id":"!r:x","event_id":"$edit","sender":"@b:x","type":"m.room.message","relation_type":"m.replace","relates_to":"$orig",
           "content":{"msgtype":"m.text","body":"* fixed","m.new_content":{"msgtype":"m.text","body":"fixed"},
                      "m.relates_to":{"rel_type":"m.replace","event_id":"$orig"}},
           "local_content":{"sanitized_html":"<b>fixed</b>"}}]
    }}}})")});
    const RoomData *room = store.room(u"!r:x"_s);
    const DisplayContent content = resolveContent(*room, *room->event(1));
    QCOMPARE(content.kind, ItemKind::Text);
    QCOMPARE(content.body, u"fixed"_s);
    QCOMPARE(content.html, u"<b>fixed</b>"_s);
    QVERIFY(content.edited);
    QCOMPARE(content.replyToEventId, u"$q"_s);
    QVERIFY(isShownInTimeline(*room->event(1)));
    QVERIFY(!isShownInTimeline(*room->event(2), TimelineFilter{.hidden = false}));
    QVERIFY(isShownInTimeline(*room->event(2)));
}

void TimelineTest::whatIsShown()
{
    auto event = [](const char *json) {
        return Event::fromJson(object(json));
    };
    QVERIFY(!isShownInTimeline(event(R"({"type":"m.reaction","content":{}})"), TimelineFilter{.hidden = false}));
    QVERIFY(!hasOwnDisplay(event(R"({"type":"m.reaction","content":{}})")));
    QVERIFY(!isShownInTimeline(event(R"({"type":"m.room.redaction","content":{}})"), TimelineFilter{.hidden = false}));
    QVERIFY(!hasOwnDisplay(event(R"({"type":"m.room.redaction","content":{}})")));
    QVERIFY(!isShownInTimeline(event(R"({"type":"m.room.power_levels","state_key":"","content":{}})"), TimelineFilter{.hidden = false}));
    QVERIFY(!hasOwnDisplay(event(R"({"type":"m.room.power_levels","state_key":"","content":{}})")));
    QVERIFY(isShownInTimeline(event(R"({"type":"m.room.member","state_key":"@a:x","content":{"membership":"join"}})")));
    QVERIFY(isShownInTimeline(event(R"({"type":"m.room.encrypted","content":{}})")));
    QVERIFY(isShownInTimeline(event(R"({"type":"m.sticker","content":{"url":"mxc://x/y"}})")));
    QVERIFY(!isShownInTimeline(event(R"({"type":"com.example.custom","content":{}})"), TimelineFilter{.hidden = false}));
    QVERIFY(!hasOwnDisplay(event(R"({"type":"com.example.custom","content":{}})")));
    // A member event that changes nothing shown is hidden; a rename is not.
    QVERIFY(!hasOwnDisplay(event(R"({"type":"m.room.member","state_key":"@a:x","content":{"membership":"join","displayname":"A"},
                                    "unsigned":{"prev_content":{"membership":"join","displayname":"A"}}})")));
    QVERIFY(hasOwnDisplay(event(R"({"type":"m.room.member","state_key":"@a:x","content":{"membership":"join","displayname":"B"},
                                   "unsigned":{"prev_content":{"membership":"join","displayname":"A"}}})")));
}

void TimelineTest::encryptedMedia()
{
    AccountStore store;
    store.apply({frame(R"({"command":"sync_complete","data":{"clear_state":true,"rooms":{"!r:x":{
        "meta":{"room_id":"!r:x"},
        "events":[{"rowid":1,"room_id":"!r:x","event_id":"$i","sender":"@b:x","type":"m.room.encrypted","decrypted_type":"m.room.message",
           "content":{},"decrypted":{"msgtype":"m.image","body":"cat.png","file":{"url":"mxc://x/cat"},
           "info":{"w":640,"h":480,"mimetype":"image/png","size":1234,"thumbnail_file":{"url":"mxc://x/thumb"}}}}]
    }}}})")});
    const RoomData *room = store.room(u"!r:x"_s);
    const DisplayContent content = resolveContent(*room, *room->event(1));
    QCOMPARE(content.kind, ItemKind::Image);
    QCOMPARE(content.media.mxc, u"mxc://x/cat"_s);
    QVERIFY(content.media.encrypted);
    QCOMPARE(content.media.thumbnailMxc, u"mxc://x/thumb"_s);
    QVERIFY(content.media.thumbnailEncrypted);
    QCOMPARE(content.media.width, 640);
    QCOMPARE(content.media.fileName, u"cat.png"_s);
}

void TimelineTest::mediaWarnings()
{
    const auto media = [](QJsonObject content) {
        content.insert(u"msgtype"_s, u"m.image"_s);
        content.insert(u"url"_s, u"mxc://x/cat"_s);
        const Event event = Event::fromJson({{u"rowid"_s, 1}, {u"type"_s, u"m.room.message"_s}, {u"content"_s, content}});
        return resolveContent(RoomData(), event).media;
    };
    const QString spoiler = u"page.codeberg.everypizza.msc4193.spoiler"_s;
    const QString warning = u"town.robin.msc3725.content_warning"_s;
    QCOMPARE(media({}).warning, QString());
    QCOMPARE(media({{spoiler, false}}).warning, QString());
    QCOMPARE(media({{spoiler, true}}).warning, u"spoiler"_s);
    QCOMPARE(media({{spoiler, true}, {spoiler + u".reason"_s, u" the\nending "_s}}).warningText, u"the ending"_s);
    QCOMPARE(media({{warning, QJsonObject{{u"type"_s, u"town.robin.msc3725.spoiler"_s}}}}).warning, u"spoiler"_s);
    const MediaInfo nsfw = media({{warning, QJsonObject{{u"type"_s, u"town.robin.msc3725.nsfw"_s}, {u"description"_s, u"why"_s}}}});
    QCOMPARE(nsfw.warning, u"nsfw"_s);
    QCOMPARE(nsfw.warningText, u"why"_s);
    QJsonObject sent;
    markAsSpoiler(sent);
    QCOMPARE(media(sent).warning, u"spoiler"_s);
    QCOMPARE(spoilerExtra(sent), sent);
    QVERIFY(spoilerExtra({{u"body"_s, u"x"_s}}).isEmpty());
    const QJsonArray items{sent, QJsonObject()};
    const QJsonObject extra = spoilerExtra({{u"items"_s, items}, {u"itemtypes"_s, items}, {u"body"_s, u"x"_s}});
    QCOMPARE(extra.value(u"items"_s).toArray(), items);
    QVERIFY(extra.contains(spoiler) && !extra.contains(u"body"_s));
}

void TimelineTest::threadFallbackIsNotAReply()
{
    const Event event = Event::fromJson(object(R"({"rowid":1,"type":"m.room.message","content":{"msgtype":"m.text","body":"t",
        "m.relates_to":{"rel_type":"m.thread","event_id":"$root","is_falling_back":true,"m.in_reply_to":{"event_id":"$prev"}}}})"));
    RoomData room;
    const DisplayContent content = resolveContent(room, event);
    QCOMPARE(content.threadRootEventId, u"$root"_s);
    QVERIFY(content.replyToEventId.isEmpty());
}

// A caption sent as plain text, linkified by gomuks: its lines stay lines.
void TimelineTest::plainCaptionKeepsLines()
{
    const Event event = Event::fromJson(object(R"({"rowid":1,"type":"m.room.message","content":{"msgtype":"m.image","body":"Link: x\nSize: 3 MB",
        "filename":"w.jpg","url":"mxc:\/\/s\/m"},
        "local_content":{"sanitized_html":"Link: <a href=\"x\">x</a>\nSize: 3 MB","was_plaintext":true}})"));
    RoomData room;
    const DisplayContent content = resolveContent(room, event);
    QCOMPARE(content.caption, u"Link: x\nSize: 3 MB"_s);
    QCOMPARE(content.html, u"Link: <a href=\"x\">x</a><br>Size: 3 MB"_s);
}
#endif

QTEST_GUILESS_MAIN(TimelineTest)
#include "TimelineTest.moc"
