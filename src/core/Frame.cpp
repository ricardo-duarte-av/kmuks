// SPDX-License-Identifier: GPL-3.0-or-later
#include "Frame.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

using namespace Qt::StringLiterals;

namespace kmuks
{
std::optional<Frame> decodeFrame(QByteArrayView line, bool *malformed)
{
    if (malformed) {
        *malformed = false;
    }
    const QByteArrayView trimmed = line.trimmed();
    if (trimmed.isEmpty() || trimmed == "null") {
        return std::nullopt;
    }
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed.toByteArray(), &error);
    const QJsonObject obj = doc.object();
    const QString command = obj.value(u"command"_s).toString();
    if (error.error != QJsonParseError::NoError || command.isEmpty()) {
        if (malformed) {
            *malformed = true;
        }
        return std::nullopt;
    }
    return Frame{command, obj.value(u"request_id"_s).toInteger(), obj.value(u"data"_s)};
}
}
