// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArrayView>
#include <QJsonValue>
#include <QList>
#include <QMetaType>
#include <QString>

#include <optional>

namespace kmuks
{
/** One message from gomuks: `{"command": …, "request_id": …, "data": …}`. */
struct Frame {
    QString command;
    /** Negative for buffered events (resumable); 0 for connection-scoped messages. */
    qint64 requestId = 0;
    QJsonValue data;
};

/**
 * Decodes one `application/jsonl` line. Returns nullopt for keepalive pings (`null`), blank lines
 * and lines that are not a JSON object with a command; @p malformed is set for the latter.
 */
std::optional<Frame> decodeFrame(QByteArrayView line, bool *malformed = nullptr);
}

Q_DECLARE_METATYPE(kmuks::Frame)
