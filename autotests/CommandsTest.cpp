// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/BotCommands.h"
#include "core/Emoji.h"
#include "core/MatrixUri.h"

#include <QJsonDocument>
#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

namespace
{
QJsonObject json(const char *text)
{
    return QJsonDocument::fromJson(QByteArray(text)).object();
}

BotCommand command(const char *content, const QString &source = u"@bot:example.org"_s)
{
    const auto parsed = BotCommand::fromContent(source, json(content));
    Q_ASSERT(parsed);
    return *parsed;
}
}

class CommandsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void matrixUris()
    {
        auto uri = MatrixUri::parse(u"matrix:roomid/abc:example.org/e/def?via=example.org&via=other.net&action=join"_s);
        QVERIFY(uri);
        QCOMPARE(uri->identifier, u"!abc:example.org"_s);
        QCOMPARE(uri->eventId, u"$def"_s);
        QCOMPARE(uri->via, (QStringList{u"example.org"_s, u"other.net"_s}));
        QCOMPARE(uri->action, u"join"_s);
        QCOMPARE(uri->toMatrixUri(), u"matrix:roomid/abc:example.org/e/def?via=example.org&via=other.net&action=join"_s);

        uri = MatrixUri::parse(u"https://matrix.to/#/%23room%3Aexample.org"_s);
        QVERIFY(uri);
        QCOMPARE(uri->identifier, u"#room:example.org"_s);
        uri = MatrixUri::parse(u"https://matrix.to/#/!r:example.org/$e?via=a.org"_s);
        QVERIFY(uri);
        QCOMPARE(uri->eventId, u"$e"_s);
        QCOMPARE(uri->via, QStringList{u"a.org"_s});
        QVERIFY(MatrixUri::parse(u"matrix:u/alice:example.org"_s)->isUser());

        QVERIFY(!MatrixUri::parse(u"matrix:x/foo:bar"_s));
        QVERIFY(!MatrixUri::parse(u"https://example.org/#/@a:b"_s));
        QVERIFY(!MatrixUri::parseAny(u"hello"_s));
        QCOMPARE(MatrixUri::parseAny(u"@alice:example.org"_s)->identifier, u"@alice:example.org"_s);
        QVERIFY(isServerName(u"example.org:8448"_s));
        QVERIFY(isServerName(u"[::1]:8448"_s));
        QVERIFY(!isServerName(u"exa mple"_s));
    }

    void mxcLinks()
    {
        const QString mxc = u"mxc://example.org:8448/Abc_d-1"_s;
        QCOMPARE(mxcFromLink(mxc), mxc);
        QCOMPARE(mxcFromLink(mxc + u"#x"_s), mxc);
        QCOMPARE(mxcFromLink(u"_gomuks/media/example.org:8448/Abc_d-1?encrypted=false"_s), mxc);
        QCOMPARE(mxcFromLink(u"mxc://example.org"_s), QString());
        QCOMPARE(mxcFromLink(u"mxc://example.org/a/b"_s), QString());
        QCOMPARE(mxcFromLink(u"mxc://example.org/%2E%2E"_s), QString());
        QCOMPARE(mxcFromLink(u"mxc://example.org/a%2Fb"_s), QString());
        QCOMPARE(mxcFromLink(u"https://example.org/_gomuks/media/a/b"_s), QString());
    }

    void quoting()
    {
        QuotedSplit split = parseQuoted(u"one two"_s);
        QCOMPARE(split.value, u"one"_s);
        QCOMPARE(split.rest, u"two"_s);
        QVERIFY(!split.quoted);
        split = parseQuoted(u"\"a \\\"b\\\" c\"  rest"_s);
        QCOMPARE(split.value, u"a \"b\" c"_s);
        QCOMPARE(split.rest, u"rest"_s);
        QVERIFY(split.quoted);
        split = parseQuoted(u"\"unterminated"_s);
        QCOMPARE(split.value, u"unterminated"_s);
        QCOMPARE(quoteArgument(u"a b"_s), u"\"a b\""_s);
        QCOMPARE(quoteArgument(u""_s), u"\"\""_s);
        QCOMPARE(quoteArgument(u"plain"_s), u"plain"_s);
    }

    void invalidDefinitions()
    {
        QVERIFY(!BotCommand::fromContent(u"@b:x"_s, json(R"({"parameters": []})")));
        QVERIFY(!BotCommand::fromContent(u"@b:x"_s, json(R"({"command": "x", "parameters": {}})")));
        QVERIFY(!BotCommand::fromContent(u"@b:x"_s, json(R"({"command": "x", "parameters": [{"key": "a", "schema": {"schema_type": "primitive", "type": "float"}}]})")));
        // A union only at the top or inside an array; an array only at the top.
        QVERIFY(!BotCommand::fromContent(u"@b:x"_s, json(R"({"command": "x", "parameters": [{"key": "a", "schema": {"schema_type": "array", "items": {"schema_type": "array", "items": {"schema_type": "primitive", "type": "string"}}}}]})")));
        QVERIFY(BotCommand::fromContent(u"@b:x"_s, json(R"({"command": "x"})")));
    }

    void parsing()
    {
        const BotCommand ban = command(R"({
            "command": "ban",
            "aliases": ["b"],
            "fi.mau.tail_parameter": "reason",
            "description": {"m.text": [{"body": "Ban someone"}]},
            "parameters": [
                {"key": "user", "schema": {"schema_type": "primitive", "type": "user_id"}},
                {"key": "reason", "schema": {"schema_type": "primitive", "type": "string"}},
                {"key": "silent", "optional": true, "schema": {"schema_type": "primitive", "type": "boolean"}}
            ]
        })");
        QCOMPARE(ban.description, u"Ban someone"_s);
        QCOMPARE(ban.usage(), u"/ban <user> <reason> [--silent]"_s);

        auto args = ban.parse(u"/ban @eve:example.org being rude to everyone"_s);
        QVERIFY(args);
        QCOMPARE(args->value(u"user"_s).toString(), u"@eve:example.org"_s);
        QCOMPARE(args->value(u"reason"_s).toString(), u"being rude to everyone"_s);
        QVERIFY(!args->contains(u"silent"_s));

        // Named option, alias, the bot's own suffix, a matrix.to link for the user.
        args = ban.parse(u"/b@bot:example.org --silent https://matrix.to/#/@eve:example.org \"spam\""_s);
        QVERIFY(args);
        QCOMPARE(args->value(u"silent"_s).toBool(), true);
        QCOMPARE(args->value(u"user"_s).toString(), u"@eve:example.org"_s);
        QCOMPARE(args->value(u"reason"_s).toString(), u"spam"_s);

        // A Markdown link, as a mention pill is in the composer.
        args = ban.parse(u"/ban [Eve](https://matrix.to/#/@eve:example.org) x"_s);
        QCOMPARE(args->value(u"user"_s).toString(), u"@eve:example.org"_s);

        // Not this command: another bot's suffix, or a longer word.
        QVERIFY(!ban.parse(u"/ban@other:example.org x y"_s));
        QVERIFY(!ban.parse(u"/banana x"_s));
        // Missing arguments get defaults.
        args = ban.parse(u"/ban"_s);
        QCOMPARE(args->value(u"user"_s).toString(), u""_s);
        QCOMPARE(args->value(u"reason"_s).toString(), u""_s);

        QCOMPARE(ban.format(*ban.parse(u"/ban @eve:example.org two words"_s)), u"/ban@bot:example.org @eve:example.org \"two words\""_s);
    }

    void arraysAndUnions()
    {
        const BotCommand roll = command(R"({
            "command": "roll",
            "parameters": [
                {"key": "count", "schema": {"schema_type": "union", "variants": [
                    {"schema_type": "literal", "value": "all"},
                    {"schema_type": "primitive", "type": "integer"}
                ]}},
                {"key": "dice", "schema": {"schema_type": "array", "items": {"schema_type": "primitive", "type": "string"}}}
            ]
        })");
        auto args = roll.parse(u"/roll 3 d6 d8 \"d 20\""_s);
        QVERIFY(args);
        QCOMPARE(args->value(u"count"_s).toInteger(), 3);
        QCOMPARE(args->value(u"dice"_s).toArray(), (QJsonArray{u"d6"_s, u"d8"_s, u"d 20"_s}));
        args = roll.parse(u"/roll all <d6 d8>"_s);
        QCOMPARE(args->value(u"count"_s).toString(), u"all"_s);
        QCOMPARE(args->value(u"dice"_s).toArray(), (QJsonArray{u"d6"_s, u"d8"_s}));
        QCOMPARE(roll.format(*args), u"/roll@bot:example.org all d6 d8"_s);

        const BotCommand open = command(R"({
            "command": "open",
            "parameters": [{"key": "room", "schema": {"schema_type": "primitive", "type": "room_id"}}]
        })");
        args = open.parse(u"/open matrix:roomid/abc:example.org?via=example.org"_s);
        QCOMPARE(args->value(u"room"_s).toObject(),
                 (QJsonObject{{u"type"_s, u"room_id"_s}, {u"id"_s, u"!abc:example.org"_s}, {u"via"_s, QJsonArray{u"example.org"_s}}}));
        QCOMPARE(open.format(*args), u"/open@bot:example.org matrix:roomid/abc:example.org?via=example.org"_s);
    }

    void tailParameter()
    {
        const BotCommand note = command(R"({
            "command": "note",
            "fi.mau.tail_parameter": "text",
            "parameters": [
                {"key": "pin", "optional": true, "schema": {"schema_type": "primitive", "type": "boolean"}},
                {"key": "text", "optional": true, "schema": {"schema_type": "primitive", "type": "string"}}
            ]
        })");
        const auto args = note.parse(u"/note --pin=yes remember the milk"_s);
        QVERIFY(args);
        QCOMPARE(args->value(u"pin"_s).toBool(), true);
        QCOMPARE(args->value(u"text"_s).toString(), u"remember the milk"_s);
    }

    void emoticons_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("replaced");
        // What the message becomes when its last word is looked at; unchanged if it is no emoticon.
        QTest::newRow("alone") << u":)"_s << u"🙂"_s;
        QTest::newRow("after text") << u"hello :("_s << u"hello 🙁"_s;
        QTest::newRow("crying") << u"no :'("_s << u"no 😢"_s;
        QTest::newRow("new line") << u"hello\n<3"_s << u"hello\n❤️"_s;
        QTest::newRow("after closed code") << u"`a` :D"_s << u"`a` 😄"_s;
        QTest::newRow("/me") << u"/me waves :)"_s << u"/me waves 🙂"_s;
        for (const QString &same : {u"hello:)"_s, u"http:/"_s, u"(see :))"_s, u"at 16:3"_s, u"`a :)"_s, u"```\nx = :)"_s, u"``a ` :)"_s,
                                    u"/topic :)"_s, u":) "_s, u""_s}) {
            QTest::newRow(qPrintable(u"not: "_s + same)) << same << same;
        }
    }

    void emoticons()
    {
        QFETCH(QString, text);
        QFETCH(QString, replaced);
        if (const auto found = emoticonBefore(text, text.size())) {
            text.replace(found->start, found->end - found->start, found->emoji);
        }
        QCOMPARE(text, replaced);
    }

    void emoticonsThatMayContinue()
    {
        QVERIFY(emoticonBefore(u":p"_s, 2)->mayContinue);
        QVERIFY(emoticonBefore(u"XD"_s, 2)->mayContinue);
        QVERIFY(!emoticonBefore(u":)"_s, 2)->mayContinue);
        QVERIFY(!emoticonBefore(u":P"_s, 2)->mayContinue);
    }

    void emojiSearch()
    {
        const EmojiData &data = EmojiData::instance();
        QVERIFY(data.emoji.size() > 1500);
        QCOMPARE(data.categories.first(), u"Smileys & Emotion"_s);
        const QList<int> found = data.search(u"thumbsup"_s, 5);
        QVERIFY(!found.isEmpty());
        QCOMPARE(data.emoji[found.first()].text, u"\U0001F44D"_s);
        // Shortcode prefixes before mere mentions in names.
        const QList<int> smile = data.search(u"smile"_s, 50);
        QCOMPARE(data.emoji[smile.first()].shortcodes.first(), u"smile"_s);
        QVERIFY(data.search(u"zzzzzz"_s, 5).isEmpty());
    }

    void imagePacks()
    {
        const ImagePack pack = ImagePack::parse(u"user"_s, json(R"({
            "pack": {"usage": ["emoticon"]},
            "images": {
                "b_cat": {"url": "mxc:\/\/x/cat", "body": "A cat", "fi.mau.msc4389.order": 2},
                "a_dog": {"url": "mxc:\/\/x/dog", "fi.mau.msc4389.order": 1},
                "dog2": {"url": "mxc:\/\/x/dog"},
                "both": {"url": "mxc:\/\/x/both", "usage": ["emoticon", "sticker"], "fi.mau.msc4389.order": 3},
                "broken": {"url": "https:\/\/example.org/x.png"}
            }
        })"), u"Personal"_s);
        QCOMPARE(pack.name, u"Personal"_s);
        QCOMPARE(pack.emoticons.size(), 3);
        QCOMPARE(pack.emoticons[0].shortcode, u"a_dog"_s);
        QCOMPARE(pack.emoticons[0].body, u"a_dog"_s);
        QCOMPARE(pack.emoticons[1].body, u"A cat"_s);
        QCOMPARE(pack.stickers.size(), 1);
        QCOMPARE(pack.stickers[0].mxc, u"mxc://x/both"_s);
        QCOMPARE(customEmojiMarkdown(pack.emoticons[1]), u"![:b_cat:](mxc://x/cat \"Emoji: A cat\")"_s);
        QCOMPARE(customEmojiMarkdown(pack.emoticons[0]), u"![:a_dog:](mxc://x/dog \"Emoji: :a_dog:\")"_s);
    }

    void longestMatch()
    {
        const QList<BotCommand> commands{command(R"({"command": "room"})"), command(R"({"command": "roomname"})")};
        QCOMPARE(findCommand(commands, u"/roomname x"_s), 1);
        QCOMPARE(findCommand(commands, u"/room"_s), 0);
        QCOMPARE(findCommand(commands, u"/rooms"_s), -1);
        QCOMPARE(findCommand(BotCommand::formattingCommands(), u"/me waves"_s), 4);
    }
};

QTEST_GUILESS_MAIN(CommandsTest)
#include "CommandsTest.moc"
