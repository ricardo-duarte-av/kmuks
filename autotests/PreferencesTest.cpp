// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AccountStore.h"
#include "core/Preferences.h"

#include <QSignalSpy>
#include <QTemporaryDir>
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

const char *const Sync = R"({"command":"sync_complete","request_id":0,"data":{
  "server_timestamp":1000,"clear_state":true,
  "account_data":{"fi.mau.gomuks.preferences":{"type":"fi.mau.gomuks.preferences","content":{
      "send_typing_notifications":false,"pin_favorites":true,"max_image_width":"wide","custom_css":"body{}"}}},
  "rooms":{
    "!a:x":{"meta":{"room_id":"!a:x","name":"A"},
            "account_data":{"fi.mau.gomuks.preferences":{"type":"fi.mau.gomuks.preferences","content":{
                "send_typing_notifications":true,"pin_favorites":false}}}},
    "!b:x":{"meta":{"room_id":"!b:x","name":"B"}}
  }
}})";
}

class PreferencesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void layers()
    {
        QTemporaryDir dir;
        AccountStore store;
        QList<std::pair<QString, QJsonObject>> written;
        Preferences prefs(&store, dir.filePath(u"prefs.json"_s), [&written](const QString &roomId, const QJsonObject &content, auto done) {
            written.append({roomId, content});
            done(QString());
        });
        QSignalSpy changed(&prefs, &Preferences::changed);
        store.apply({frame(Sync)});
        QVERIFY(changed.count() >= 2);

        // Defaults, the account's values, and a room's own.
        QCOMPARE(prefs.value(u"show_date_separators"_s), QJsonValue(true));
        QCOMPARE(prefs.value(u"send_typing_notifications"_s), QJsonValue(false));
        QCOMPARE(prefs.value(u"send_typing_notifications"_s, u"!b:x"_s), QJsonValue(false));
        QCOMPARE(prefs.value(u"send_typing_notifications"_s, u"!a:x"_s), QJsonValue(true));
        QCOMPARE(prefs.source(u"send_typing_notifications"_s, u"!a:x"_s), int(Preferences::Scope::RoomAccount));
        QCOMPARE(prefs.source(u"show_date_separators"_s), -1);
        // A global-only preference ignores a room's value; a wrong type counts as unset.
        QCOMPARE(prefs.value(u"pin_favorites"_s, u"!a:x"_s), QJsonValue(true));
        QCOMPARE(prefs.value(u"max_image_width"_s), QJsonValue(320));

        // This device beats the account; this room on this device beats everything.
        prefs.set(u"send_typing_notifications"_s, Preferences::Scope::Device, true);
        QCOMPARE(prefs.value(u"send_typing_notifications"_s, u"!b:x"_s), QJsonValue(true));
        prefs.set(u"send_typing_notifications"_s, Preferences::Scope::RoomDevice, false, u"!a:x"_s);
        QCOMPARE(prefs.value(u"send_typing_notifications"_s, u"!a:x"_s), QJsonValue(false));
        QVERIFY(written.isEmpty());

        // Device values survive a restart.
        Preferences again(&store, dir.filePath(u"prefs.json"_s), {});
        QCOMPARE(again.value(u"send_typing_notifications"_s, u"!a:x"_s), QJsonValue(false));
        QCOMPARE(again.value(u"send_typing_notifications"_s, u"!b:x"_s), QJsonValue(true));

        // Account data keeps keys kmuks doesn't know (gomuks web's custom CSS).
        prefs.set(u"show_date_separators"_s, Preferences::Scope::Account, false);
        QCOMPARE(written.size(), 1);
        QCOMPARE(written[0].first, QString());
        QCOMPARE(written[0].second.value(u"custom_css"_s).toString(), u"body{}"_s);
        QCOMPARE(written[0].second.value(u"show_date_separators"_s), QJsonValue(false));
        // Clearing removes the key.
        prefs.set(u"pin_favorites"_s, Preferences::Scope::RoomAccount, QJsonValue::Undefined, u"!a:x"_s);
        QCOMPARE(written.size(), 1); // pin_favorites isn't allowed per room
        prefs.set(u"send_typing_notifications"_s, Preferences::Scope::RoomAccount, QJsonValue::Undefined, u"!a:x"_s);
        QCOMPARE(written.size(), 2);
        QCOMPARE(written[1].first, u"!a:x"_s);
        QVERIFY(!written[1].second.contains(u"send_typing_notifications"_s));
        QVERIFY(written[1].second.contains(u"pin_favorites"_s));
    }
};

QTEST_GUILESS_MAIN(PreferencesTest)
#include "PreferencesTest.moc"
