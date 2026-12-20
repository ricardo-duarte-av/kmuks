// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>
#include <QUrl>

#include <optional>

namespace kmuks
{
/**
 * Parses what a user types into the server field: the scheme is optional (https is assumed), and a
 * trailing path is kept so gomuks can live under a prefix behind a reverse proxy.
 */
std::optional<QUrl> parseServerUrl(const QString &input);

/** Everything under `/_gomuks/` on @p base, e.g. gomuksUrl(base, {"exec", "ping"}). */
QUrl gomuksUrl(const QUrl &base, const QStringList &segments);

/** Whether @p url points at this machine (localhost, 127.0.0.0/8, ::1). */
bool isLoopback(const QUrl &url);

/**
 * Whether a password may be sent to @p url: HTTP Basic is cleartext, so only over TLS, or to this
 * machine, where nothing crosses the network.
 */
bool mayCarryPassword(const QUrl &url);

/** Whether @p url is on the same server (scheme, host and port) as @p server. */
bool isSameOrigin(const QUrl &url, const QUrl &server);
}
