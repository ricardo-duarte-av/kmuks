// SPDX-License-Identifier: GPL-3.0-or-later
#include "MatrixUri.h"

#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

using namespace Qt::StringLiterals;

namespace kmuks
{
bool isServerName(const QString &name)
{
    static const QRegularExpression re(uR"re(^(?:[a-zA-Z0-9.-]+|\[[0-9a-fA-F:.]+\])(?::[0-9]{1,5})?$)re"_s);
    return !name.isEmpty() && re.match(name).hasMatch();
}

QString mxcFromLink(const QString &link)
{
    static const QRegularExpression re(uR"re(^(?:mxc://|/?_gomuks/media/)([^/?#]+)/([^/?#]+)(?:[?#].*)?$)re"_s);
    const QRegularExpressionMatch match = re.match(link.trimmed());
    if (!match.hasMatch()) {
        return {};
    }
    const QString server = QUrl::fromPercentEncoding(match.captured(1).toUtf8());
    const QString id = QUrl::fromPercentEncoding(match.captured(2).toUtf8());
    if (!isServerName(server) || id.contains(u'/') || id == u"."_s || id == u".."_s) {
        return {};
    }
    return u"mxc://"_s + server + u'/' + id;
}

bool isMatrixId(const QString &id, QChar sigil)
{
    if (id.size() < 4 || id.front() != sigil) {
        return false;
    }
    const qsizetype colon = id.indexOf(u':');
    // Room IDs of room version 12 have no server part.
    if (colon < 0) {
        return sigil == u'!' || sigil == u'$' ? id.size() > 1 && !id.contains(u' ') : false;
    }
    return colon > 1 && isServerName(id.mid(colon + 1));
}

namespace
{
QString decode(const QString &part)
{
    return QUrl::fromPercentEncoding(part.toUtf8());
}

std::optional<MatrixUri> parseMatrixScheme(const QString &uri)
{
    // matrix:u/user:server, matrix:r/alias:server, matrix:roomid/id:server[/e/event][?via=…&action=…]
    QString rest = uri.mid(7);
    QString query;
    if (const qsizetype q = rest.indexOf(u'?'); q >= 0) {
        query = rest.mid(q + 1);
        rest.truncate(q);
    }
    if (const qsizetype hash = rest.indexOf(u'#'); hash >= 0) {
        rest.truncate(hash);
    }
    const QStringList parts = rest.split(u'/');
    if (parts.size() != 2 && parts.size() != 4) {
        return std::nullopt;
    }
    MatrixUri result;
    const QString kind = parts[0];
    const QString id = decode(parts[1]);
    if (kind == u"u"_s || kind == u"user"_s) {
        result.identifier = u'@' + id;
    } else if (kind == u"r"_s || kind == u"room"_s) {
        result.identifier = u'#' + id;
    } else if (kind == u"roomid"_s) {
        result.identifier = u'!' + id;
    } else {
        return std::nullopt;
    }
    if (parts.size() == 4) {
        if ((parts[2] != u"e"_s && parts[2] != u"event"_s) || result.isUser()) {
            return std::nullopt;
        }
        result.eventId = u'$' + decode(parts[3]);
    }
    const QUrlQuery q(query);
    for (const QString &server : q.allQueryItemValues(u"via"_s, QUrl::FullyDecoded)) {
        result.via << server;
    }
    result.action = q.queryItemValue(u"action"_s, QUrl::FullyDecoded);
    return result;
}

std::optional<MatrixUri> parseMatrixTo(const QString &uri)
{
    // https://matrix.to/#/<id>[/<event>][?via=…]
    QString rest = uri.mid(uri.indexOf(u"#/"_s) + 2);
    QString query;
    if (const qsizetype q = rest.indexOf(u'?'); q >= 0) {
        query = rest.mid(q + 1);
        rest.truncate(q);
    }
    const QStringList parts = rest.split(u'/');
    if (parts.isEmpty() || parts.size() > 2) {
        return std::nullopt;
    }
    MatrixUri result;
    result.identifier = decode(parts[0]);
    if (parts.size() == 2) {
        result.eventId = decode(parts[1]);
        if (!result.eventId.startsWith(u'$')) {
            return std::nullopt;
        }
    }
    const QChar sigil = result.identifier.isEmpty() ? QChar() : result.identifier.front();
    if (sigil != u'@' && sigil != u'#' && sigil != u'!') {
        return std::nullopt;
    }
    const QUrlQuery q(query);
    for (const QString &server : q.allQueryItemValues(u"via"_s, QUrl::FullyDecoded)) {
        result.via << server;
    }
    return result;
}
}

std::optional<MatrixUri> MatrixUri::parse(const QString &uri)
{
    std::optional<MatrixUri> result;
    if (uri.startsWith(u"matrix:"_s)) {
        result = parseMatrixScheme(uri);
    } else if (uri.startsWith(u"https://matrix.to/#/"_s) || uri.startsWith(u"http://matrix.to/#/"_s)) {
        result = parseMatrixTo(uri);
    }
    if (!result || !isMatrixId(result->identifier, result->identifier.front())) {
        return std::nullopt;
    }
    return result;
}

std::optional<MatrixUri> MatrixUri::parseAny(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }
    if (trimmed.startsWith(u"matrix:"_s) || trimmed.contains(u"matrix.to/#/"_s)) {
        return parse(trimmed);
    }
    const QChar sigil = trimmed.front();
    if ((sigil == u'@' || sigil == u'#' || sigil == u'!') && isMatrixId(trimmed, sigil)) {
        return MatrixUri{trimmed, {}, {}, {}};
    }
    return std::nullopt;
}

QString MatrixUri::toMatrixUri() const
{
    auto encode = [](const QString &s) {
        return QString::fromUtf8(QUrl::toPercentEncoding(s, ":@"));
    };
    QString uri = u"matrix:"_s;
    const QString id = identifier.mid(1);
    if (isUser()) {
        uri += u"u/"_s + encode(id);
    } else if (isRoomAlias()) {
        uri += u"r/"_s + encode(id);
    } else {
        uri += u"roomid/"_s + encode(id);
    }
    if (!eventId.isEmpty()) {
        uri += u"/e/"_s + encode(eventId.mid(1));
    }
    QStringList query;
    for (const QString &server : via) {
        query << u"via="_s + encode(server);
    }
    if (!action.isEmpty()) {
        query << u"action="_s + encode(action);
    }
    if (!query.isEmpty()) {
        uri += u'?' + query.join(u'&');
    }
    return uri;
}
}
