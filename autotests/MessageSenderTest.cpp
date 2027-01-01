// SPDX-License-Identifier: GPL-3.0-or-later
#include "MessageSender.h"
#include "core/AccountStore.h"

#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

class MessageSenderTest : public QObject
{
    Q_OBJECT

    static Event sent(const QJsonObject &profile)
    {
        Event event;
        event.sender = u"@bot:x"_s;
        event.type = u"m.room.message"_s;
        event.content = {{u"body"_s, u"hi"_s}, {u"com.beeper.per_message_profile"_s, profile}};
        return event;
    }

private Q_SLOTS:
    void namesTheAccountBehindAProfile()
    {
        const AccountStore store;
        const QString room = u"!r:x"_s;
        QCOMPARE(fullSenderName(store, room, sent({})), u"@bot:x"_s);
        QCOMPARE(fullSenderName(store, room, sent({{u"id"_s, u"@t:y"_s}, {u"displayname"_s, u"Travis"_s}})), u"Travis via @bot:x"_s);
        // No name of its own: still marked as another profile.
        QCOMPARE(fullSenderName(store, room, sent({{u"id"_s, u"@t:y"_s}})), u"@bot:x via @bot:x"_s);
        // Not valid: ignored.
        QCOMPARE(fullSenderName(store, room, sent({{u"id"_s, u"@t:y"_s}, {u"displayname"_s, 5}})), u"@bot:x"_s);
    }

    void profilesAreToldApart()
    {
        const QJsonObject a{{u"id"_s, u"a"_s}, {u"displayname"_s, u"A"_s}};
        QVERIFY(sameProfile(a, a));
        QVERIFY(!sameProfile(a, {}));
        QVERIFY(!sameProfile(a, {{u"id"_s, u"a"_s}, {u"displayname"_s, u"B"_s}}));
        // Without an ID, a profile isn't the account's own.
        QVERIFY(!sameProfile({{u"displayname"_s, u"A"_s}}, {}));
    }
};

QTEST_GUILESS_MAIN(MessageSenderTest)
#include "MessageSenderTest.moc"
