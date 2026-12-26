// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace kmuks
{
/**
 * A Matrix identifier, from a `matrix:` URI (MSC2312), a https://matrix.to/#/ link or bare.
 * `identifier` keeps its sigil: @user:server, #alias:server, !room:server.
 */
struct MatrixUri {
    QString identifier;
    /** For a link to an event: $event. */
    QString eventId;
    QStringList via;
    /** `action=` of a matrix: URI ("join", "chat"), if any. */
    QString action;

    bool isUser() const
    {
        return identifier.startsWith(u'@');
    }
    bool isRoomAlias() const
    {
        return identifier.startsWith(u'#');
    }
    bool isRoomId() const
    {
        return identifier.startsWith(u'!');
    }

    /** Parses a matrix: URI or a matrix.to link; nullopt if it is neither, or broken. */
    static std::optional<MatrixUri> parse(const QString &uri);
    /** A matrix: URI or matrix.to link, or a bare identifier (@, #, ! or $). */
    static std::optional<MatrixUri> parseAny(const QString &text);
    /** The matrix: URI for this identifier. */
    QString toMatrixUri() const;
};

/**
 * The mxc:// URI a link leads to: itself one, or gomuks' own address for it, which it puts in
 * the messages it formats ("_gomuks/media/server/id?encrypted=false"). Empty for other links.
 */
QString mxcFromLink(const QString &link);

/** Whether @p id looks like an ID with @p sigil: sigil, localpart, ':' and a server name. */
bool isMatrixId(const QString &id, QChar sigil);
/** Whether @p name is a server name (host, IPv4 or [IPv6], optional port). */
bool isServerName(const QString &name);
}
