// SPDX-License-Identifier: GPL-3.0-or-later
#include "MessageSender.h"

#include "core/AccountStore.h"

#include <KLocalizedString>

using namespace Qt::StringLiterals;

namespace kmuks
{
int userColor(const QString &id)
{
    int sum = 0;
    for (const QChar c : id) {
        sum += c.unicode();
    }
    return sum % 10;
}

bool sameProfile(const QJsonObject &a, const QJsonObject &b)
{
    return a.isEmpty() == b.isEmpty() && a.value(u"id"_s) == b.value(u"id"_s) && a.value(u"displayname"_s) == b.value(u"displayname"_s);
}

QString fullSenderName(const AccountStore &store, const QString &roomId, const Event &event)
{
    const QString account = store.memberDisplayName(roomId, event.sender);
    const QJsonObject profile = event.perMessageProfile();
    if (profile.isEmpty()) {
        return account.isEmpty() ? event.sender : account;
    }
    const QString name = profile.value(u"displayname"_s).toString();
    return i18nc("@info a message sent under another profile: its name, the sending account", "%1 via %2", name.isEmpty() ? account : name, event.sender);
}
}
