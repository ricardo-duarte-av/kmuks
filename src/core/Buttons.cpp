// SPDX-License-Identifier: GPL-3.0-or-later
#include "Buttons.h"

#include <QSet>
#include <QTextBoundaryFinder>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
constexpr int MaxLabel = 80;

QString firstGrapheme(const QString &text)
{
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    const qsizetype end = finder.toNextBoundary();
    return end <= 0 ? text : text.left(end);
}

/** Icons are emoji: plain letters, digits or punctuation are not. */
bool looksLikeEmoji(const QString &grapheme)
{
    const char32_t first = grapheme.toUcs4().value(0);
    return first >= 0x2000 && !grapheme.trimmed().isEmpty();
}
}

QString MessageButton::name() const
{
    if (!label.isEmpty()) {
        return label;
    }
    return emoji.isEmpty() ? id : emoji;
}

QList<MessageButton> buttonsOf(const QJsonObject &content, const QString &me)
{
    const bool stable = content.value(QLatin1StringView(ButtonKeys::ButtonsStable)).isArray();
    const QJsonArray list = content.value(QLatin1StringView(stable ? ButtonKeys::ButtonsStable : ButtonKeys::Buttons)).toArray();
    QList<MessageButton> buttons;
    QSet<QString> ids;
    bool rowsValid = true;
    int lastRow = 0;
    for (const QJsonValue &value : list) {
        const QJsonObject json = value.toObject();
        MessageButton button;
        button.id = json.value(u"id"_s).toString();
        if (button.id.isEmpty() || ids.contains(button.id)) {
            continue;
        }
        button.label = json.value(u"label"_s).toString().trimmed().left(MaxLabel);
        const QJsonObject icon = json.value(u"icon"_s).toObject();
        const QString emoji = firstGrapheme(icon.value(u"emoji"_s).toString().trimmed());
        if (looksLikeEmoji(emoji)) {
            button.emoji = emoji;
        }
        const QJsonObject file = icon.value(u"file"_s).toObject();
        const QString mxc = file.isEmpty() ? icon.value(u"url"_s).toString() : file.value(u"url"_s).toString();
        if (mxc.startsWith(u"mxc://"_s)) {
            button.imageMxc = mxc;
            button.imageEncrypted = !file.isEmpty();
        }
        if (button.label.isEmpty() && button.emoji.isEmpty() && button.imageMxc.isEmpty()) {
            continue;
        }
        static const QSet<QString> styles{u"primary"_s, u"secondary"_s, u"success"_s, u"warning"_s, u"danger"_s};
        if (const QString style = json.value(u"style"_s).toString(); styles.contains(style)) {
            button.style = style;
        }
        // Row hints count only when every button has one, starting at 1, then the same or +1.
        const QJsonValue row = json.value(u"row"_s);
        button.row = row.isDouble() ? row.toInt() : 0;
        if (button.row <= 0 || (lastRow == 0 ? button.row != 1 : (button.row != lastRow && button.row != lastRow + 1))) {
            rowsValid = false;
        }
        lastRow = button.row;

        const QJsonObject action = json.value(u"action"_s).toObject();
        const QString type = action.value(u"type"_s).toString();
        if (type == u"link"_s && action.value(u"url"_s).isString()) {
            button.action = MessageButton::Action::Link;
            button.target = action.value(u"url"_s).toString();
        } else if (type == u"copy"_s && action.value(u"text"_s).isString()) {
            button.action = MessageButton::Action::Copy;
            button.target = action.value(u"text"_s).toString();
        } else if (type == u"command"_s && !action.value(u"command"_s).toString().trimmed().isEmpty()) {
            button.action = MessageButton::Action::Command;
            button.target = action.value(u"command"_s).toString();
            button.parameters = action.value(u"parameters"_s).toArray();
            button.hidden = action.value(u"hide_invocation"_s).toBool();
        }
        button.stable = stable;
        if (const QJsonValue targets = json.value(u"target_users"_s); targets.isArray()) {
            button.forMe = targets.toArray().contains(me);
        }
        ids.insert(button.id);
        buttons.append(button);
    }
    if (!rowsValid) {
        for (MessageButton &button : buttons) {
            button.row = 0;
        }
    }
    return buttons;
}

ButtonPress buttonPress(const QString &roomId,
                        const QString &eventId,
                        const QString &sender,
                        const MessageButton &button,
                        const QJsonObject &arguments,
                        const QString &threadRootId)
{
    QJsonObject command{{u"command"_s, button.target}};
    if (!arguments.isEmpty()) {
        command.insert(u"arguments"_s, arguments);
    }
    const QJsonObject fields{
        {QLatin1StringView(button.stable ? ButtonKeys::PressStable : ButtonKeys::Press),
         QJsonObject{{u"event_id"_s, eventId}, {u"button_id"_s, button.id}}},
        {QLatin1StringView(button.stable ? ButtonKeys::CommandStable : ButtonKeys::Command), command},
    };
    // In a thread, the press joins it, falling back to a reply to the button's message.
    const QJsonObject thread = threadRootId.isEmpty() ? QJsonObject()
                                                      : QJsonObject{{u"rel_type"_s, u"m.thread"_s},
                                                                    {u"event_id"_s, threadRootId},
                                                                    {u"is_falling_back"_s, true},
                                                                    {u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, eventId}}}};
    if (button.hidden) {
        QJsonObject content = fields;
        content.insert(u"m.mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray{sender}}});
        if (!thread.isEmpty()) {
            content.insert(u"m.relates_to"_s, thread);
        }
        return {u"send_event"_s,
                QJsonObject{{u"room_id"_s, roomId},
                            {u"type"_s, QLatin1StringView(button.stable ? ButtonKeys::InvocationStable : ButtonKeys::Invocation)},
                            {u"content"_s, content}}};
    }
    // A visible press: a message saying what was pressed, with the press beside it (base_content
    // drops keys gomuks doesn't know, so they go in extra).
    QStringList shown;
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
        if (!it->isNull()) {
            shown.append(it.key() + u'=' + (it->isString() ? it->toString() : it->toVariant().toString()));
        }
    }
    QString body = u"Clicked \"%1\""_s.arg(button.name());
    if (!shown.isEmpty()) {
        body += u" with "_s + shown.join(u", "_s);
    }
    QJsonObject params{
        {u"room_id"_s, roomId},
        {u"text"_s, QString()},
        {u"base_content"_s, QJsonObject{{u"msgtype"_s, u"m.text"_s}, {u"body"_s, body}}},
        {u"extra"_s, fields},
        {u"mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray{sender}}, {u"room"_s, false}}},
    };
    if (!thread.isEmpty()) {
        params.insert(u"relates_to"_s, thread);
    }
    return {u"send_message"_s, params};
}
}
