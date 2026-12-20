// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QString>
#include <QUrl>

namespace kmuks
{
/** Where a gomuks backend lives and how to log in to it (its web username and password). */
struct Credentials {
    QUrl server;
    QString username;
    QString password;
};

/**
 * The credentials and session token one account runs on. Shared between the GUI thread and the
 * connection thread, so every access is locked.
 *
 * The token is what gomuks would otherwise put in its `gomuks_auth` cookie (valid for 7 days); it
 * is kept in memory only and fetched again with the password when missing or rejected.
 */
class Session
{
public:
    explicit Session(Credentials credentials);

    Credentials credentials() const;
    QUrl server() const;
    void setPassword(const QString &password);

    QString token() const;
    void setToken(const QString &token);

    /**
     * Drops @p rejected if it is still the current token. A request that got a 401 with an old
     * token must not throw away a fresh one another request fetched in the meantime.
     */
    void dropToken(const QString &rejected);

private:
    mutable QMutex m_mutex;
    Credentials m_credentials;
    QString m_token;
};
}
