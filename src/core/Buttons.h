// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace kmuks
{
/** MSC4604 (message buttons) and MSC4391 (bot commands) keys, unstable and stable. */
namespace ButtonKeys
{
inline constexpr auto Buttons = "com.beeper.msc4604.buttons";
inline constexpr auto ButtonsStable = "m.buttons";
inline constexpr auto Press = "com.beeper.msc4604.button_press";
inline constexpr auto PressStable = "m.button_press";
inline constexpr auto Command = "org.matrix.msc4391.command";
inline constexpr auto CommandStable = "m.bot.command";
inline constexpr auto Invocation = "org.matrix.msc4391.command_invocation";
inline constexpr auto InvocationStable = "m.bot.command_invocation";
}

/** A button under a message: what it says, how it looks, where it sits and what it does. */
struct MessageButton {
    enum class Action {
        Link,
        Copy,
        Command,
        /** An action this client doesn't know (or a malformed one): it can't be pressed. */
        Unsupported,
    };

    QString id;
    QString label;
    /** A single emoji, if any. */
    QString emoji;
    /** An mxc:// image (preferred over the emoji once loaded), and whether it is encrypted. */
    QString imageMxc;
    bool imageEncrypted = false;
    /** neutral, primary, secondary, success, warning or danger. */
    QString style = QStringLiteral("neutral");
    /** 1-based row; 0 when the message gives no (valid) row hints. */
    int row = 0;
    Action action = Action::Unsupported;
    /** Link: the URL; Copy: the text; Command: the command name. */
    QString target;
    /** Command: its MSC4391 parameters, as sent. */
    QJsonArray parameters;
    /** Command: send a command invocation event rather than a visible message. */
    bool hidden = false;
    /** The buttons came under the stable keys: a press uses them too. */
    bool stable = false;
    /** Its target_users (if any) include the viewer: anyone else sees it dimmed. */
    bool forMe = true;

    /** What it's called where only text will do: its label, else its emoji, else its ID. */
    QString name() const;
};

/** The buttons in a message's (latest) content, as @p me sees them. */
QList<MessageButton> buttonsOf(const QJsonObject &content, const QString &me);

/** What a button press sends, for the message @p eventId by @p sender. */
struct ButtonPress {
    /** send_event (hidden) or send_message (visible). */
    QString command;
    QJsonObject params;
};
ButtonPress buttonPress(const QString &roomId,
                        const QString &eventId,
                        const QString &sender,
                        const MessageButton &button,
                        const QJsonObject &arguments,
                        const QString &threadRootId);
}
