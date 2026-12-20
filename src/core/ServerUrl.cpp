// SPDX-License-Identifier: GPL-3.0-or-later
#include "ServerUrl.h"

#include <QHostAddress>

using namespace Qt::StringLiterals;

namespace kmuks
{
std::optional<QUrl> parseServerUrl(const QString &input)
{
    QString text = input.trimmed();
    while (text.endsWith(u'/')) {
        text.chop(1);
    }
    if (text.isEmpty()) {
        return std::nullopt;
    }
    if (!text.contains(u"://"_s)) {
        text.prepend(u"https://"_s);
    }
    const QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != u"https"_s && url.scheme() != u"http"_s)) {
        return std::nullopt;
    }
    if (url.hasQuery() || url.hasFragment() || !url.userInfo().isEmpty()) {
        return std::nullopt;
    }
    return url;
}

QUrl gomuksUrl(const QUrl &base, const QStringList &segments)
{
    QUrl url = base;
    QString path = base.path(QUrl::FullyEncoded);
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    path += u"/_gomuks"_s;
    for (const QString &segment : segments) {
        path += u'/' + QString::fromLatin1(QUrl::toPercentEncoding(segment));
    }
    url.setPath(path, QUrl::StrictMode);
    return url;
}

bool isLoopback(const QUrl &url)
{
    const QString host = url.host().toLower();
    if (host == u"localhost"_s || host.endsWith(u".localhost"_s)) {
        return true;
    }
    const QHostAddress address(host);
    return !address.isNull() && address.isLoopback();
}

bool mayCarryPassword(const QUrl &url)
{
    return url.scheme() == u"https"_s || isLoopback(url);
}

bool isSameOrigin(const QUrl &url, const QUrl &server)
{
    const int defaultPort = server.scheme() == u"https"_s ? 443 : 80;
    return url.scheme() == server.scheme() && url.host().compare(server.host(), Qt::CaseInsensitive) == 0
        && url.port(defaultPort) == server.port(defaultPort);
}
}
