// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickAsyncImageProvider>

namespace kmuks
{
class AccountManager;

/**
 * Serves `image://kmuks/<account>/<server>/<media>[?thumbnail=avatar]` from that account's gomuks
 * (`/_gomuks/media/...`), authenticated with the session cookie. Responses go through the account's
 * disk cache, keyed by URL without credentials, so they survive token rotation and restarts.
 */
class MediaImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit MediaImageProvider(AccountManager *accounts);

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    AccountManager *m_accounts;
};
}
