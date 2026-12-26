// SPDX-License-Identifier: GPL-3.0-or-later
#include "SearchQuery.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kmuks::SearchQuery
{
namespace
{
struct Term {
    QString text;
    bool quoted = false;
};

/** What the index's tokenizer (unicode61) keeps: letters, digits, private use, marks after them. */
bool indexed(const QString &text)
{
    static const QRegularExpression pattern(u"[\\p{L}\\p{N}\\p{Co}]"_s);
    return text.contains(pattern);
}

/** The words, and the phrases in quotes; a quote never closed runs to the end. */
QList<Term> split(const QString &query)
{
    QList<Term> terms;
    Term current;
    const auto finish = [&] {
        if (!current.text.trimmed().isEmpty()) {
            current.text = current.text.trimmed();
            terms.append(current);
        }
        current = {};
    };
    for (const QChar c : query) {
        // Inside a word it's just a character (5"3).
        if (c == u'"' && (current.quoted || current.text.isEmpty())) {
            const bool opening = !current.quoted;
            finish();
            current.quoted = opening;
        } else if (c.isSpace() && !current.quoted) {
            finish();
        } else {
            // FTS5 takes its query as a C string.
            if (!c.isNull()) {
                current.text += c;
            }
        }
    }
    finish();
    return terms;
}

/** The pattern for @p text in an event's JSON, where other than ASCII may be escaped (@p ascii). */
QString likePattern(QString text, bool ascii)
{
    text.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s);
    if (ascii) {
        QString escaped;
        for (const QChar c : std::as_const(text)) {
            escaped += c.unicode() < 0x80 ? QString(c) : u"\\u%1"_s.arg(uint(c.unicode()), 4, 16, u'0');
        }
        text = escaped;
    }
    // For LIKE ... ESCAPE '\'.
    return u"\"body\":%"_s + text.replace(u'\\', u"\\\\"_s).replace(u'%', u"\\%"_s).replace(u'_', u"\\_"_s);
}
}

bool isLiteral(const QString &query)
{
    return !query.trimmed().isEmpty() && !indexed(query);
}

QList<QJsonObject> localParams(const QString &query)
{
    if (isLiteral(query)) {
        QList<QJsonObject> requests;
        const QString plain = likePattern(query.trimmed(), false);
        const QString escaped = likePattern(query.trimmed(), true);
        requests << QJsonObject{{u"raw_like"_s, plain}};
        if (escaped != plain) {
            requests << QJsonObject{{u"raw_like"_s, escaped}};
        }
        return requests;
    }
    QStringList phrases;
    bool lastIsPrefix = false;
    for (const Term &term : split(query)) {
        // Nothing of it is in the index: it can't be asked for along with the rest.
        if (!indexed(term.text)) {
            continue;
        }
        phrases << u'"' + QString(term.text).replace(u'"', u"\"\""_s) + u'"';
        lastIsPrefix = !term.quoted;
    }
    if (phrases.isEmpty()) {
        return {};
    }
    // Only the text: the index has the sender too, and "matrix" is in most user IDs.
    return {QJsonObject{{u"search_term"_s, QString(u"body : ("_s + phrases.join(u' ') + (lastIsPrefix ? u"*)"_s : u")"_s))}}};
}

bool matchesLiterally(const QString &query, const QJsonObject &content)
{
    return content.value(u"body"_s).toString().contains(query.trimmed(), Qt::CaseInsensitive);
}

QString marked(const QString &text, const QString &query)
{
    QStringList needles;
    if (isLiteral(query)) {
        needles << query.trimmed();
    } else {
        // Each term as typed, or the words in it: "/robots.txt" also finds "robots.txt".
        static const QRegularExpression separators(u"[^\\p{L}\\p{N}\\p{M}\\p{Co}]+"_s);
        for (const Term &term : split(query)) {
            if (!indexed(term.text)) {
                continue;
            }
            needles << term.text;
            needles << term.text.split(separators, Qt::SkipEmptyParts);
        }
        // Single letters would be marked all over; but not every script needs more for a word.
        needles.removeIf([](const QString &needle) {
            return needle.size() < 2 && needle.at(0).unicode() < 0x2e80;
        });
    }
    const auto escaped = [](QStringView part) {
        return part.toString().toHtmlEscaped().replace(u'\n', u"<br>"_s);
    };
    if (needles.isEmpty()) {
        return escaped(text);
    }
    std::stable_sort(needles.begin(), needles.end(), [](const QString &a, const QString &b) {
        return a.size() > b.size();
    });
    for (QString &needle : needles) {
        needle = QRegularExpression::escape(needle);
    }
    const QRegularExpression pattern(needles.join(u'|'), QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    QString html;
    qsizetype done = 0;
    for (auto it = pattern.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        html += escaped(QStringView(text).sliced(done, match.capturedStart() - done));
        html += u"<b>"_s + escaped(match.capturedView()) + u"</b>"_s;
        done = match.capturedEnd();
    }
    return html + escaped(QStringView(text).sliced(done));
}
}
