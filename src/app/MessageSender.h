// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>

namespace kmuks
{
class AccountStore;
struct Event;

/** Index into Style.senderColors for a user or profile ID. */
int userColor(const QString &id);

/** Whether messages sent under @p a and @p b (Event::perMessageProfile) look like the same person's. */
bool sameProfile(const QJsonObject &a, const QJsonObject &b);

/**
 * Who sent @p event, on one line. A message sent under another profile names the account too, by
 * its Matrix ID: the profile is whatever the sender wrote, and so is a display name.
 */
QString fullSenderName(const AccountStore &store, const QString &roomId, const Event &event);
}
