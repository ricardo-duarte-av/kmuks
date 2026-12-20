// SPDX-License-Identifier: GPL-3.0-or-later
#include "BotCommands.h"

#include "MatrixUri.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
const QChar ArrayOpener = u'<';
const QChar ArrayCloser = u'>';

bool isPrimitiveType(const QString &type)
{
    static const QStringList types{u"string"_s,  u"integer"_s, u"boolean"_s,    u"server_name"_s,
                                   u"user_id"_s, u"room_id"_s, u"room_alias"_s, u"event_id"_s};
    return types.contains(type);
}

bool isValidSchema(const QJsonValue &value, const QString &parent = {})
{
    if (!value.isObject()) {
        return false;
    }
    const QJsonObject schema = value.toObject();
    const QString type = schema.value(u"schema_type"_s).toString();
    if (type == u"primitive"_s) {
        return isPrimitiveType(schema.value(u"type"_s).toString());
    }
    if (type == u"literal"_s) {
        const QJsonValue literal = schema.value(u"value"_s);
        if (literal.isString() || literal.isDouble() || literal.isBool()) {
            return true;
        }
        const QString literalType = literal.toObject().value(u"type"_s).toString();
        return literalType == u"room_id"_s || literalType == u"event_id"_s;
    }
    if (type == u"union"_s) {
        if (!parent.isEmpty() && parent != u"array"_s) {
            return false;
        }
        const QJsonValue variants = schema.value(u"variants"_s);
        if (!variants.isArray()) {
            return false;
        }
        for (const QJsonValue &variant : variants.toArray()) {
            if (!isValidSchema(variant, type)) {
                return false;
            }
        }
        return true;
    }
    if (type == u"array"_s) {
        return parent.isEmpty() && isValidSchema(schema.value(u"items"_s), type);
    }
    return false;
}

/** The plain text of an extensible text container ({"m.text": [{body, mimetype}]}). */
QString unpackText(const QJsonValue &value)
{
    if (value.isString()) {
        return value.toString();
    }
    for (const QJsonValue &item : value.toObject().value(u"m.text"_s).toArray()) {
        const QString mime = item.toObject().value(u"mimetype"_s).toString();
        if (mime.isEmpty() || mime == u"text/plain"_s) {
            return item.toObject().value(u"body"_s).toString();
        }
    }
    return {};
}

std::optional<bool> parseBoolean(const QString &value)
{
    const QString lower = value.toLower();
    if (lower == u"t"_s || lower == u"true"_s || lower == u"y"_s || lower == u"yes"_s || lower == u"1"_s) {
        return true;
    }
    if (lower == u"f"_s || lower == u"false"_s || lower == u"n"_s || lower == u"no"_s || lower == u"0"_s) {
        return false;
    }
    return std::nullopt;
}

/** JavaScript's parseInt: leading digits (with a sign), the rest ignored. */
std::optional<qint64> parseInteger(const QString &value)
{
    static const QRegularExpression re(uR"re(^\s*([+-]?[0-9]+))re"_s);
    const QRegularExpressionMatch match = re.match(value);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const qint64 parsed = match.captured(1).toLongLong(&ok);
    return ok ? std::optional(parsed) : std::nullopt;
}

QJsonValue identifierArgument(const QString &type, QString value)
{
    if (value.isEmpty()) {
        return QJsonValue(QJsonValue::Null);
    }
    if (value.startsWith(u'[') && value.contains(u"]("_s) && value.endsWith(u')')) {
        static const QRegularExpression link(uR"re(^\[.+]\(([^)]+)\)$)re"_s);
        value = link.match(value).captured(1);
        if (value.isEmpty()) {
            return QJsonValue(QJsonValue::Null);
        }
    }
    MatrixUri parsed;
    if (!value.startsWith(u"matrix:"_s) && !value.startsWith(u"https://matrix.to/"_s)) {
        parsed.identifier = value;
    } else if (const auto uri = MatrixUri::parse(value)) {
        parsed = *uri;
    } else {
        return QJsonValue(QJsonValue::Null);
    }
    auto via = [&parsed](QJsonObject object) {
        if (!parsed.via.isEmpty()) {
            object.insert(u"via"_s, QJsonArray::fromStringList(parsed.via));
        }
        return object;
    };
    if (type == u"room_id"_s) {
        return isMatrixId(parsed.identifier, u'!') ? QJsonValue(via({{u"type"_s, type}, {u"id"_s, parsed.identifier}})) : QJsonValue(QJsonValue::Null);
    }
    if (type == u"event_id"_s) {
        return isMatrixId(parsed.identifier, u'!') && isMatrixId(parsed.eventId, u'$')
            ? QJsonValue(via({{u"type"_s, type}, {u"id"_s, parsed.identifier}, {u"event_id"_s, parsed.eventId}}))
            : QJsonValue(QJsonValue::Null);
    }
    if (type == u"user_id"_s) {
        return isMatrixId(parsed.identifier, u'@') ? QJsonValue(parsed.identifier) : QJsonValue(QJsonValue::Null);
    }
    if (type == u"room_alias"_s) {
        return isMatrixId(parsed.identifier, u'#') ? QJsonValue(parsed.identifier) : QJsonValue(QJsonValue::Null);
    }
    return QJsonValue(QJsonValue::Null);
}

QJsonValue primitiveArgument(const QString &type, const QString &value)
{
    if (type == u"string"_s) {
        return value;
    }
    if (type == u"boolean"_s) {
        const auto parsed = parseBoolean(value);
        return parsed ? QJsonValue(*parsed) : QJsonValue(QJsonValue::Null);
    }
    if (type == u"integer"_s) {
        const auto parsed = parseInteger(value);
        return parsed ? QJsonValue(*parsed) : QJsonValue(QJsonValue::Null);
    }
    if (type == u"server_name"_s) {
        return isServerName(value) ? QJsonValue(value) : QJsonValue(QJsonValue::Null);
    }
    return identifierArgument(type, value);
}

bool roomArgumentsEqual(const QJsonValue &a, const QJsonValue &b)
{
    if (!a.isObject() || !b.isObject()) {
        return a == b;
    }
    const QJsonObject x = a.toObject();
    const QJsonObject y = b.toObject();
    return x.value(u"type"_s) == y.value(u"type"_s) && x.value(u"id"_s) == y.value(u"id"_s)
        && (x.value(u"type"_s).toString() != u"event_id"_s || x.value(u"event_id"_s) == y.value(u"event_id"_s))
        && x.value(u"via"_s).toArray() == y.value(u"via"_s).toArray();
}

bool literalEqual(const QJsonValue &expected, const QString &value)
{
    if (expected.isString()) {
        return expected.toString() == value;
    }
    if (expected.isDouble()) {
        const auto parsed = parseInteger(value);
        return parsed && double(*parsed) == expected.toDouble();
    }
    if (expected.isBool()) {
        const auto parsed = parseBoolean(value);
        return parsed && *parsed == expected.toBool();
    }
    if (expected.isObject()) {
        const QString type = expected.toObject().value(u"type"_s).toString();
        if (type == u"room_id"_s || type == u"event_id"_s) {
            return roomArgumentsEqual(identifierArgument(type, value), expected);
        }
    }
    return false;
}

/** @p value read as @p schema; Null if it doesn't fit. */
QJsonValue stringToArgument(const QJsonObject &schema, const std::optional<QString> &value)
{
    if (!value) {
        return QJsonValue(QJsonValue::Null);
    }
    const QString type = schema.value(u"schema_type"_s).toString();
    if (type == u"literal"_s) {
        return literalEqual(schema.value(u"value"_s), *value) ? schema.value(u"value"_s) : QJsonValue(QJsonValue::Null);
    }
    if (type == u"primitive"_s) {
        return primitiveArgument(schema.value(u"type"_s).toString(), *value);
    }
    if (type == u"union"_s) {
        for (const QJsonValue &variant : schema.value(u"variants"_s).toArray()) {
            const QJsonValue cast = stringToArgument(variant.toObject(), value);
            if (!cast.isNull()) {
                return cast;
            }
        }
        return QJsonValue(QJsonValue::Null);
    }
    if (type == u"array"_s) {
        return stringToArgument(schema.value(u"items"_s).toObject(), value);
    }
    return QJsonValue(QJsonValue::Null);
}

QJsonValue defaultForSchema(const QJsonObject &schema)
{
    const QString type = schema.value(u"schema_type"_s).toString();
    if (type == u"literal"_s) {
        return schema.value(u"value"_s);
    }
    if (type == u"primitive"_s) {
        const QString primitive = schema.value(u"type"_s).toString();
        if (primitive == u"boolean"_s) {
            return false;
        }
        if (primitive == u"integer"_s) {
            return 0;
        }
        return u""_s;
    }
    if (type == u"union"_s) {
        return defaultForSchema(schema.value(u"variants"_s).toArray().first().toObject());
    }
    if (type == u"array"_s) {
        return QJsonArray();
    }
    return QJsonValue(QJsonValue::Null);
}

QJsonValue defaultArgument(const QJsonObject &param)
{
    if (param.contains(u"fi.mau.default_value"_s) && !param.value(u"fi.mau.default_value"_s).isNull()) {
        return param.value(u"fi.mau.default_value"_s);
    }
    if (param.value(u"optional"_s).toBool()) {
        return QJsonValue(QJsonValue::Null);
    }
    return defaultForSchema(param.value(u"schema"_s).toObject());
}

bool schemaAllowsPrimitive(const QJsonObject &schema, const QString &primitive)
{
    const QString type = schema.value(u"schema_type"_s).toString();
    if (type == u"primitive"_s) {
        return schema.value(u"type"_s).toString() == primitive;
    }
    if (type == u"union"_s) {
        for (const QJsonValue &variant : schema.value(u"variants"_s).toArray()) {
            if (schemaAllowsPrimitive(variant.toObject(), primitive)) {
                return true;
            }
        }
        return false;
    }
    if (type == u"array"_s) {
        return schemaAllowsPrimitive(schema.value(u"items"_s).toObject(), primitive);
    }
    return false;
}

std::optional<QString> singleArgumentToString(const QJsonValue &arg)
{
    if (arg.isNull() || arg.isUndefined() || arg.isArray()) {
        return std::nullopt;
    }
    if (arg.isObject()) {
        const QJsonObject object = arg.toObject();
        const QString type = object.value(u"type"_s).toString();
        if (type != u"room_id"_s && type != u"event_id"_s) {
            return std::nullopt;
        }
        MatrixUri uri;
        uri.identifier = object.value(u"id"_s).toString();
        if (type == u"event_id"_s) {
            uri.eventId = object.value(u"event_id"_s).toString();
        }
        for (const QJsonValue &server : object.value(u"via"_s).toArray()) {
            uri.via << server.toString();
        }
        return uri.toMatrixUri();
    }
    if (arg.isBool()) {
        return arg.toBool() ? u"true"_s : u"false"_s;
    }
    if (arg.isDouble()) {
        return QString::number(qint64(arg.toDouble()));
    }
    if (arg.isString()) {
        return arg.toString();
    }
    return std::nullopt;
}

std::optional<QString> arrayArgumentToString(const QJsonValue &arg, bool isLast)
{
    if (!arg.isArray()) {
        return std::nullopt;
    }
    QStringList parts;
    for (const QJsonValue &part : arg.toArray()) {
        if (const auto text = singleArgumentToString(part)) {
            parts << quoteArgument(*text);
        }
    }
    if (isLast && !parts.isEmpty()) {
        return parts.join(u' ');
    }
    return ArrayOpener + parts.join(u' ') + ArrayCloser;
}

/** What @p input starts with, if it is "/command" (or "/command@bot") and a space or its end. */
std::optional<QString> commandPrefix(const BotCommand &command, const QString &input, const QString &name)
{
    const QString prefix = u'/' + name;
    if (!input.startsWith(prefix)) {
        return std::nullopt;
    }
    if (input.size() == prefix.size()) {
        return prefix;
    }
    const QString rest = input.mid(prefix.size());
    if (rest.startsWith(u' ')) {
        return prefix + u' ';
    }
    if (rest == command.source) {
        return prefix + command.source;
    }
    if (rest.startsWith(command.source + u' ')) {
        return prefix + command.source + u' ';
    }
    return std::nullopt;
}

QString trimStart(const QString &s)
{
    qsizetype i = 0;
    while (i < s.size() && s.at(i).isSpace()) {
        ++i;
    }
    return s.mid(i);
}
}

QuotedSplit parseQuoted(const QString &input)
{
    if (input.isEmpty()) {
        return {u""_s, u""_s, false};
    }
    if (!input.startsWith(u'"')) {
        const qsizetype space = input.indexOf(u' ');
        if (space < 0) {
            return {input, u""_s, false};
        }
        return {input.left(space), trimStart(input.mid(space)), false};
    }
    QString value = input.mid(1);
    QString out;
    bool any = false;
    while (true) {
        const qsizetype quote = value.indexOf(u'"');
        const qsizetype escape = value.left(quote < 0 ? value.size() : quote).indexOf(u'\\');
        if (escape >= 0) {
            out += value.left(escape);
            out += value.mid(escape + 1, 1);
            value = value.mid(escape + 2);
            any = true;
        } else if (quote >= 0) {
            out += value.left(quote);
            value = value.mid(quote + 1);
            break;
        } else if (!any) {
            // Unterminated, without escapes: the whole input.
            return {value, u""_s, true};
        } else {
            out += value;
            value.clear();
            break;
        }
    }
    return {out, trimStart(value), true};
}

QString quoteArgument(const QString &value)
{
    if (value.isEmpty()) {
        return u"\"\""_s;
    }
    QString out = value;
    out.replace(u"\\"_s, u"\\\\"_s).replace(u"\""_s, u"\\\""_s);
    if (out.contains(u' ') || out.contains(u'\\') || out.startsWith(ArrayOpener) || out.contains(ArrayCloser)) {
        out = u'"' + out + u'"';
    }
    return out;
}

std::optional<BotCommand> BotCommand::fromContent(const QString &source, const QJsonObject &content)
{
    if (!content.value(u"command"_s).isString()) {
        return std::nullopt;
    }
    const QJsonValue parameters = content.value(u"parameters"_s);
    if (!parameters.isUndefined() && !parameters.isNull() && !parameters.isArray()) {
        return std::nullopt;
    }
    for (const QJsonValue &param : parameters.toArray()) {
        if (!isValidSchema(param.toObject().value(u"schema"_s))) {
            return std::nullopt;
        }
    }
    BotCommand command;
    command.source = source;
    command.command = content.value(u"command"_s).toString();
    for (const QJsonValue &alias : content.value(u"aliases"_s).toArray()) {
        if (alias.isString()) {
            command.aliases << alias.toString();
        }
    }
    command.parameters = parameters.toArray();
    command.description = unpackText(content.value(u"description"_s));
    command.tailParameter = content.value(u"fi.mau.tail_parameter"_s).toString();
    return command;
}

QList<BotCommand> BotCommand::formattingCommands()
{
    auto make = [](const QString &name, const QString &description, const QString &key = u"message"_s, const QString &type = u"string"_s) {
        BotCommand command;
        command.source = u"@gomuks"_s;
        command.command = name;
        command.description = description;
        command.formatting = true;
        command.parameters = QJsonArray{QJsonObject{
            {u"key"_s, key},
            {u"schema"_s, QJsonObject{{u"schema_type"_s, u"primitive"_s}, {u"type"_s, type}}},
        }};
        return command;
    };
    // Descriptions as gomuks web has them (translated by the caller if wanted).
    return {
        make(u"plain"_s, u"Send a plain text message without any formatting"_s),
        make(u"html"_s, u"Send a formatted message with only HTML (no markdown)"_s),
        make(u"rainbow"_s, u"Send a message with rainbow colors (markdown allowed)"_s),
        make(u"htmlmd"_s, u"Send a formatted message that allows both HTML and markdown"_s),
        make(u"me"_s, u"Send an m.emote message"_s),
        make(u"notice"_s, u"Send an m.notice message"_s),
        make(u"unencrypted"_s, u"Send an unencrypted message even if the room is encrypted"_s),
        make(u"rawinputbody"_s, u"Use the input text as the body field as-is, rather than re-parsing generated HTML"_s),
        make(u"timestamp"_s, u"Send a message with a custom timestamp"_s, u"timestamp"_s, u"integer"_s),
    };
}

std::optional<QJsonObject> BotCommand::parse(const QString &text) const
{
    std::optional<QString> prefix = commandPrefix(*this, text, command);
    for (qsizetype i = 0; !prefix && i < aliases.size(); ++i) {
        prefix = commandPrefix(*this, text, aliases[i]);
    }
    if (!prefix) {
        return std::nullopt;
    }
    QString input = text.mid(prefix->size());
    QJsonObject args;

    auto processParam = [&](const QJsonObject &param, bool isLast, bool isTail, bool isNamed) {
        const QString key = param.value(u"key"_s).toString();
        const QJsonObject schema = param.value(u"schema"_s).toObject();
        const QString origInput = input;
        if (schema.value(u"schema_type"_s).toString() == u"array"_s) {
            const bool hasOpener = input.startsWith(ArrayOpener);
            bool closed = false;
            if (hasOpener) {
                input = input.mid(1);
                if (input.startsWith(ArrayCloser)) {
                    input = trimStart(input.mid(1));
                    closed = true;
                }
            }
            QJsonArray collector;
            while (!input.isEmpty() && !closed) {
                QuotedSplit next = parseQuoted(input);
                input = next.rest;
                if (!next.quoted && hasOpener && next.value.endsWith(ArrayCloser)) {
                    next.value.chop(1);
                    closed = true;
                } else if (hasOpener && input.startsWith(ArrayCloser)) {
                    input = trimStart(input.mid(1));
                    closed = true;
                } else if (!hasOpener && !isLast) {
                    closed = true;
                }
                const QJsonValue arg = stringToArgument(schema, next.value);
                if (!arg.isNull()) {
                    collector.append(arg);
                }
            }
            args.insert(key, !collector.isEmpty() ? QJsonValue(collector) : defaultArgument(param));
            return;
        }
        QuotedSplit next = parseQuoted(input);
        input = next.rest;
        if ((isLast || isTail) && !next.quoted && !input.isEmpty()) {
            // An unquoted last argument takes the rest of the input as it is.
            next.value += u' ' + input;
            input.clear();
        }
        if (next.value.isEmpty() && !next.quoted && isNamed && schemaAllowsPrimitive(schema, u"boolean"_s)) {
            // A named boolean without a value: true.
            args.insert(key, true);
            return;
        }
        const QJsonValue parsed = stringToArgument(schema, next.value);
        args.insert(key, !parsed.isNull() ? parsed : defaultArgument(param));
        // An optional parameter that doesn't fit leaves the input for the next one.
        if (parsed.isNull() && param.value(u"optional"_s).toBool() && !isLast && !isNamed) {
            input = trimStart(origInput);
        }
    };

    QList<bool> skip(parameters.size(), false);
    qsizetype i = 0;
    for (const QJsonValue &value : parameters) {
        const QJsonObject param = value.toObject();
        while (input.startsWith(u"--"_s)) {
            const qsizetype equals = input.indexOf(u'=');
            const qsizetype space = input.indexOf(u' ');
            qsizetype nameEnd;
            if (equals < 0 && space < 0) {
                nameEnd = input.size();
            } else if (equals < 0) {
                nameEnd = space;
            } else if (space < 0) {
                nameEnd = equals;
            } else {
                nameEnd = std::min(equals, space);
            }
            const QString name = input.mid(2, nameEnd - 2);
            qsizetype overrideIndex = -1;
            for (qsizetype j = 0; j < parameters.size(); ++j) {
                if (parameters[j].toObject().value(u"key"_s).toString() == name) {
                    overrideIndex = j;
                    break;
                }
            }
            if (overrideIndex < 0) {
                break;
            }
            input = input.mid(nameEnd);
            // The equals sign goes; a space stays, to read as an empty value.
            if (input.startsWith(u'=')) {
                input = input.mid(1);
            }
            skip[overrideIndex] = true;
            processParam(parameters[overrideIndex].toObject(), false, false, true);
        }
        const bool isTail = param.value(u"key"_s).toString() == tailParameter;
        if (skip[i] || (param.value(u"optional"_s).toBool() && !isTail)) {
            ++i;
            continue;
        }
        ++i;
        processParam(param, i == parameters.size(), isTail, false);
    }
    return args;
}

QString BotCommand::format(const QJsonObject &arguments) const
{
    QStringList parts{u'/' + command + (source == u"@gomuks"_s ? QString() : source)};
    qsizetype i = 0;
    for (const QJsonValue &value : parameters) {
        const QJsonObject param = value.toObject();
        const bool isLast = ++i == parameters.size();
        const QJsonValue arg = arguments.value(param.value(u"key"_s).toString());
        std::optional<QString> text;
        if (param.value(u"schema"_s).toObject().value(u"schema_type"_s).toString() == u"array"_s) {
            text = arrayArgumentToString(arg, isLast);
            if (!text) {
                text = arrayArgumentToString(defaultArgument(param), isLast);
            }
        } else {
            std::optional<QString> single = singleArgumentToString(arg);
            if (!single) {
                single = singleArgumentToString(defaultArgument(param));
            }
            if (single) {
                text = quoteArgument(*single);
            }
        }
        if (text && !text->isEmpty()) {
            parts << *text;
        }
    }
    return parts.join(u' ');
}

QString BotCommand::usage() const
{
    QStringList parts{u'/' + command};
    for (const QJsonValue &value : parameters) {
        const QJsonObject param = value.toObject();
        const QString key = param.value(u"key"_s).toString();
        if (param.value(u"optional"_s).toBool() && key != tailParameter) {
            parts << u"[--"_s + key + u']';
        } else {
            parts << u'<' + key + u'>';
        }
    }
    return parts.join(u' ');
}

qsizetype findCommand(const QList<BotCommand> &commands, const QString &input)
{
    qsizetype best = -1;
    qsizetype longest = 0;
    for (qsizetype i = 0; i < commands.size(); ++i) {
        if (commands[i].parse(input) && commands[i].command.size() > longest) {
            longest = commands[i].command.size();
            best = i;
        }
    }
    return best;
}
}
