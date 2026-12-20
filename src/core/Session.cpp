// SPDX-License-Identifier: GPL-3.0-or-later
#include "Session.h"

#include <QMutexLocker>

namespace kmuks
{
Session::Session(Credentials credentials)
    : m_credentials(std::move(credentials))
{
}

Credentials Session::credentials() const
{
    QMutexLocker lock(&m_mutex);
    return m_credentials;
}

QUrl Session::server() const
{
    QMutexLocker lock(&m_mutex);
    return m_credentials.server;
}

void Session::setPassword(const QString &password)
{
    QMutexLocker lock(&m_mutex);
    m_credentials.password = password;
}

QString Session::token() const
{
    QMutexLocker lock(&m_mutex);
    return m_token;
}

void Session::setToken(const QString &token)
{
    QMutexLocker lock(&m_mutex);
    m_token = token;
}

void Session::dropToken(const QString &rejected)
{
    QMutexLocker lock(&m_mutex);
    if (m_token == rejected) {
        m_token.clear();
    }
}
}
