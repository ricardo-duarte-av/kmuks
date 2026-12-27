// SPDX-License-Identifier: GPL-3.0-or-later
#include "Pills.h"

#include <QRegularExpression>
#include <QTextBoundaryFinder>
#include <QTextDocumentFragment>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
constexpr int MaxNameLength = 40;

/** An <a> gomuks marked as a Matrix link: its attributes and content. */
const QRegularExpression &matrixLink()
{
    static const QRegularExpression re(uR"re(<a\b([^>]*\bclass="hicli-matrix-uri[ "][^>]*)>(.*?)</a>)re"_s, QRegularExpression::DotMatchesEverythingOption);
    return re;
}

struct Link {
    QString href; // still escaped
    std::optional<MatrixUri> uri;
    /** The link's text, without tags. */
    QString label;
    /** The text is only an ID or a link, not a name. */
    bool unnamed = false;
};

Link readLink(const QRegularExpressionMatch &match)
{
    static const QRegularExpression href(uR"re(\bhref="([^"]*)")re"_s);
    Link link;
    link.href = href.match(match.captured(1)).captured(1);
    link.uri = MatrixUri::parse(QTextDocumentFragment::fromHtml(link.href).toPlainText());
    link.label = QTextDocumentFragment::fromHtml(match.captured(2)).toPlainText().simplified();
    link.unnamed = link.label.isEmpty() || link.label.contains(u"matrix.to/#/"_s) || MatrixUri::parseAny(link.label).has_value();
    return link;
}

/** @p name escaped, on one line, not too long, and with its last character marked. */
QString pillText(QString name)
{
    if (name.size() > MaxNameLength) {
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, name);
        finder.setPosition(MaxNameLength);
        const qsizetype end = finder.isAtBoundary() ? MaxNameLength : finder.toPreviousBoundary();
        name = name.left(end).trimmed() + u'…';
    }
    name.replace(u' ', QChar::Nbsp);
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, name);
    finder.toEnd();
    const qsizetype last = std::max<qsizetype>(0, finder.toPreviousBoundary());
    // Letters that join the one before (Arabic…) would be drawn apart from it.
    const QChar::JoiningType joining = name.isEmpty() ? QChar::Joining_None : name.at(last).joiningType();
    if (joining == QChar::Joining_Dual || joining == QChar::Joining_Right) {
        return name.toHtmlEscaped();
    }
    return name.left(last).toHtmlEscaped() + u"<span class=\"kmuks-pill-end\">"_s + name.mid(last).toHtmlEscaped() + u"</span>"_s;
}

/** Marks the last character of @p html, if it ends in text. */
void markBefore(QString &html)
{
    static const QRegularExpression last(uR"re((&[#A-Za-z0-9]+;|[\x{10000}-\x{10FFFF}]|[^<>&;])\z)re"_s);
    if (const QRegularExpressionMatch match = last.match(html, std::max<qsizetype>(0, html.size() - 12)); match.hasMatch()) {
        html = html.left(match.capturedStart()) + u"<span class=\"kmuks-pill-before\">"_s + match.captured() + u"</span>"_s;
    }
}
}

QString markPills(const QString &html, const std::function<QString(const MatrixUri &)> &name)
{
    if (!html.contains(u"hicli-matrix-uri"_s)) {
        return html;
    }
    QString out;
    qsizetype at = 0;
    auto it = matrixLink().globalMatch(html);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const Link link = readLink(match);
        if (!link.uri || (!link.unnamed && !link.uri->eventId.isEmpty())) {
            continue;
        }
        QString text = link.label;
        if (link.unnamed) {
            text = name(*link.uri).simplified();
            if (text.isEmpty()) {
                if (!link.uri->eventId.isEmpty()) {
                    continue;
                }
                text = link.uri->identifier;
            }
        }
        out += QStringView(html).mid(at, match.capturedStart() - at);
        at = match.capturedEnd();
        markBefore(out);
        // A name with formatting or custom emoji in it stays as it is.
        const bool formatted = !link.unnamed && match.captured(2).contains(u'<');
        out += u"<a class=\"kmuks-pill\" href=\""_s + link.href + u"\">"_s + (formatted ? match.captured(2) : pillText(text)) + u"</a>"_s;
    }
    out += QStringView(html).mid(at);
    return out;
}

QString plainToRich(const QString &text, bool matrixLinks)
{
    static const QString urls = uR"((https?://[^\s<>"]+[^\s<>".,;:!?)\]'])|(https?://[^\s<>"]+)|(mxc://[^\s<>"/]+/[A-Za-z0-9_-]+))"_s;
    static const QRegularExpression url(urls);
    // User IDs and room addresses, as gomuks finds them; not in the middle of a word.
    static const QRegularExpression urlOrId(urls + uR"(|(?<![\w@#/.:=+-])[@#][a-zA-Z0-9._=/+-]{1,254}:[a-zA-Z0-9.-]*[a-zA-Z0-9](?::\d{1,5})?)"_s);
    QString out;
    qsizetype last = 0;
    auto it = (matrixLinks ? urlOrId : url).globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        out += text.mid(last, match.capturedStart() - last).toHtmlEscaped();
        last = match.capturedEnd();
        const QString link = match.captured();
        if (const auto uri = matrixLinks ? MatrixUri::parseAny(link) : std::nullopt) {
            const QString kind = uri->isUser() ? u"user"_s : u"room"_s;
            out += u"<a class=\"hicli-matrix-uri hicli-matrix-uri-"_s + kind + u"\" href=\""_s + uri->toMatrixUri().toHtmlEscaped() + u"\">"_s
                + link.toHtmlEscaped() + u"</a>"_s;
        } else if (link.startsWith(u'@') || link.startsWith(u'#')) {
            out += link.toHtmlEscaped();
        } else {
            out += u"<a href=\""_s + link.toHtmlEscaped() + u"\">"_s + link.toHtmlEscaped() + u"</a>"_s;
        }
    }
    out += text.mid(last).toHtmlEscaped();
    out.replace(u'\n', u"<br>"_s);
    return out;
}

QStringList unnamedMentions(const QString &html)
{
    QStringList users;
    if (!html.contains(u"hicli-matrix-uri-user"_s)) {
        return users;
    }
    auto it = matrixLink().globalMatch(html);
    while (it.hasNext()) {
        const Link link = readLink(it.next());
        if (link.uri && link.uri->isUser() && link.unnamed && !users.contains(link.uri->identifier)) {
            users << link.uri->identifier;
        }
    }
    return users;
}
}
