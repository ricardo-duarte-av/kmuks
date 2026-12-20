// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Buttons.h"

#include <QJsonDocument>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
QJsonObject parse(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}
}

class ButtonsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesIcons();
    void rowsAndActions();
    void hiddenPress();
    void visiblePressInThread();
};

#ifndef Q_MOC_RUN
// Multi-line raw strings confuse moc: the tests are out of its sight.
// From the MSC4606 test bot's "icons" message.
void ButtonsTest::parsesIcons()
{
    const QJsonObject content = parse(R"({"com.beeper.msc4604.buttons": [
        {"id": "label-only", "label": "Label only", "action": {"type": "command", "command": "ping", "hide_invocation": true}},
        {"id": "emoji-only", "icon": {"emoji": "\ud83d\udc4d"}, "action": {"type": "command", "command": "ping"}},
        {"id": "emoji-multi", "label": "Two", "icon": {"emoji": "\ud83d\udc4d\ud83d\udc4e"}, "action": {"type": "command", "command": "ping"}},
        {"id": "emoji-invalid", "label": "Non-emoji", "icon": {"emoji": "AB"}, "action": {"type": "command", "command": "ping"}},
        {"id": "image-only", "icon": {"url": "mxc://example.org/abc"}, "action": {"type": "command", "command": "ping"}},
        {"id": "no-face", "action": {"type": "command", "command": "ping"}},
        {"id": "label-only", "label": "Duplicate"},
        {"id": "", "label": "No ID"}
    ]})");
    const QList<MessageButton> buttons = buttonsOf(content, u"@me:example.org"_s);
    QCOMPARE(buttons.size(), 5);
    QCOMPARE(buttons[0].label, u"Label only"_s);
    QVERIFY(buttons[0].hidden);
    QCOMPARE(buttons[0].action, MessageButton::Action::Command);
    QCOMPARE(buttons[0].target, u"ping"_s);
    QCOMPARE(buttons[1].emoji, u"\U0001F44D"_s);
    QCOMPARE(buttons[1].name(), u"\U0001F44D"_s);
    QCOMPARE(buttons[2].emoji, u"\U0001F44D"_s); // only the first emoji
    QVERIFY(buttons[3].emoji.isEmpty()); // letters are not an icon
    QCOMPARE(buttons[4].imageMxc, u"mxc://example.org/abc"_s);
    QCOMPARE(buttons[4].name(), u"image-only"_s);
}

void ButtonsTest::rowsAndActions()
{
    const QJsonObject content = parse(R"({"m.buttons": [
        {"id": "a", "label": "A", "row": 1, "style": "danger", "action": {"type": "link", "url": "https://example.org"}},
        {"id": "b", "label": "B", "row": 2, "style": "weird", "action": {"type": "copy", "text": "hello"}},
        {"id": "c", "label": "C", "row": 2, "target_users": ["@other:example.org"], "action": {"type": "dance"}}
    ]})");
    const QList<MessageButton> buttons = buttonsOf(content, u"@me:example.org"_s);
    QCOMPARE(buttons.size(), 3);
    QVERIFY(buttons[0].stable);
    QCOMPARE(buttons[0].row, 1);
    QCOMPARE(buttons[2].row, 2);
    QCOMPARE(buttons[0].style, u"danger"_s);
    QCOMPARE(buttons[1].style, u"neutral"_s);
    QCOMPARE(buttons[0].action, MessageButton::Action::Link);
    QCOMPARE(buttons[1].action, MessageButton::Action::Copy);
    QCOMPARE(buttons[1].target, u"hello"_s);
    QCOMPARE(buttons[2].action, MessageButton::Action::Unsupported);
    QVERIFY(!buttons[2].forMe);

    // A row hint that skips (1, 3) makes them all count for nothing.
    const QList<MessageButton> skipping = buttonsOf(parse(R"({"m.buttons": [
        {"id": "a", "label": "A", "row": 1}, {"id": "b", "label": "B", "row": 3}]})"), {});
    QCOMPARE(skipping[0].row, 0);
    QCOMPARE(skipping[1].row, 0);
}

void ButtonsTest::hiddenPress()
{
    const MessageButton button = buttonsOf(parse(R"({"com.beeper.msc4604.buttons": [
        {"id": "go", "label": "Go", "action": {"type": "command", "command": "ping", "hide_invocation": true}}]})"), {})
                                     .first();
    const ButtonPress press = buttonPress(u"!r:x"_s, u"$e"_s, u"@bot:x"_s, button, {}, {});
    QCOMPARE(press.command, u"send_event"_s);
    QCOMPARE(press.params.value(u"type"_s).toString(), u"org.matrix.msc4391.command_invocation"_s);
    const QJsonObject content = press.params.value(u"content"_s).toObject();
    QCOMPARE(content.value(u"com.beeper.msc4604.button_press"_s).toObject().value(u"button_id"_s).toString(), u"go"_s);
    QCOMPARE(content.value(u"org.matrix.msc4391.command"_s).toObject().value(u"command"_s).toString(), u"ping"_s);
    QCOMPARE(content.value(u"m.mentions"_s).toObject().value(u"user_ids"_s).toArray().first().toString(), u"@bot:x"_s);
    QVERIFY(!content.contains(u"m.relates_to"_s));
}

void ButtonsTest::visiblePressInThread()
{
    const MessageButton button = buttonsOf(parse(R"({"m.buttons": [
        {"id": "go", "label": "Go", "action": {"type": "command", "command": "roll"}}]})"), {})
                                     .first();
    const ButtonPress press = buttonPress(u"!r:x"_s, u"$e"_s, u"@bot:x"_s, button, QJsonObject{{u"sides"_s, 6}}, u"$root"_s);
    QCOMPARE(press.command, u"send_message"_s);
    QCOMPARE(press.params.value(u"base_content"_s).toObject().value(u"body"_s).toString(), u"Clicked \"Go\" with sides=6"_s);
    const QJsonObject extra = press.params.value(u"extra"_s).toObject();
    QCOMPARE(extra.value(u"m.bot.command"_s).toObject().value(u"arguments"_s).toObject().value(u"sides"_s).toInt(), 6);
    QVERIFY(extra.contains(u"m.button_press"_s));
    const QJsonObject relatesTo = press.params.value(u"relates_to"_s).toObject();
    QCOMPARE(relatesTo.value(u"rel_type"_s).toString(), u"m.thread"_s);
    QCOMPARE(relatesTo.value(u"event_id"_s).toString(), u"$root"_s);
}
#endif

QTEST_GUILESS_MAIN(ButtonsTest)
#include "ButtonsTest.moc"
