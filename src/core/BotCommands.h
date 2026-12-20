// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace kmuks
{
/**
 * A slash command (MSC4391): gomuks' own (source "@gomuks", run by gomuks), one of gomuks'
 * formatting prefixes (/me, /plain…: plain text that gomuks reads), or a bot's, announced in the
 * room with an `org.matrix.msc4391.command_description` state event.
 *
 * The parsing and formatting follow gomuks web (web/src/api/types/commands.ts), so a command
 * typed in kmuks reaches the bot as it would from gomuks web.
 */
struct BotCommand {
    /** The bot's user ID, or "@gomuks". */
    QString source;
    QString command;
    QStringList aliases;
    /** The parameters: [{key, schema, optional, description, "fi.mau.default_value"}]. */
    QJsonArray parameters;
    QString description;
    /** A parameter that takes the rest of the input, even if it is optional. */
    QString tailParameter;
    /** gomuks' formatting prefixes: the text is sent as it is, gomuks reads the prefix. */
    bool formatting = false;

    /** A command from its description event (or gomuks' list); nullopt if malformed. */
    static std::optional<BotCommand> fromContent(const QString &source, const QJsonObject &content);
    /** gomuks' formatting prefixes (/me, /notice, /plain, /html, …), as commands. */
    static QList<BotCommand> formattingCommands();

    /**
     * The arguments in @p input ("/command[@bot] arg…"), by parameter key, or nullopt if the input
     * is not this command. Missing arguments get their default.
     */
    std::optional<QJsonObject> parse(const QString &input) const;
    /** The command as text with these arguments: what parse() reads back. */
    QString format(const QJsonObject &arguments) const;
    /** "/command <param> [--option]" for the completion list. */
    QString usage() const;
};

/** The longest command that @p input is an invocation of, from @p commands; -1 if none. */
qsizetype findCommand(const QList<BotCommand> &commands, const QString &input);

/** Splits off the first word, or quoted string, of @p input: (value, rest, quoted). */
struct QuotedSplit {
    QString value;
    QString rest;
    bool quoted = false;
    bool isNull = false;
};
QuotedSplit parseQuoted(const QString &input);
QString quoteArgument(const QString &value);
}
