// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimelineModel.h"

#include "Account.h"
#include "core/ExecClient.h"

#include <KFormat>
#include <KLocalizedString>

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>
#include <QLoggingCategory>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTimeline, "kmuks.timeline", QtInfoMsg)

namespace kmuks
{
namespace
{
/** How much history to have loaded before the user scrolls. */
constexpr int MinimumItems = 30;
constexpr int PageSize = 50;
/** Messages from one sender closer than this are grouped under one header. */
constexpr qint64 GroupGapMs = 5 * 60 * 1000;

QString kindName(ItemKind kind)
{
    switch (kind) {
    case ItemKind::Text:
        return u"text"_s;
    case ItemKind::Emote:
        return u"emote"_s;
    case ItemKind::Notice:
        return u"notice"_s;
    case ItemKind::Image:
        return u"image"_s;
    case ItemKind::Sticker:
        return u"sticker"_s;
    case ItemKind::Video:
        return u"video"_s;
    case ItemKind::Audio:
        return u"audio"_s;
    case ItemKind::File:
        return u"file"_s;
    case ItemKind::Location:
        return u"location"_s;
    case ItemKind::Poll:
        return u"poll"_s;
    case ItemKind::State:
        return u"state"_s;
    case ItemKind::Redacted:
        return u"redacted"_s;
    case ItemKind::Encrypted:
        return u"encrypted"_s;
    case ItemKind::Unknown:
        break;
    }
    return u"unknown"_s;
}

/** Plain text as rich text: escaped, links made clickable, line breaks kept. */
QString plainToRich(const QString &text)
{
    static const QRegularExpression url(uR"((https?://[^\s<>"]+[^\s<>".,;:!?)\]'])|(https?://[^\s<>"]+))"_s);
    QString out;
    qsizetype last = 0;
    auto it = url.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        out += text.mid(last, match.capturedStart() - last).toHtmlEscaped();
        const QString link = match.captured();
        out += u"<a href=\""_s + link.toHtmlEscaped() + u"\">"_s + link.toHtmlEscaped() + u"</a>"_s;
        last = match.capturedEnd();
    }
    out += text.mid(last).toHtmlEscaped();
    out.replace(u'\n', u"<br>"_s);
    return out;
}

QString dayLabel(const QDate &date)
{
    const QDate today = QDate::currentDate();
    if (date == today) {
        return i18nc("@title:group day separator", "Today");
    }
    if (date == today.addDays(-1)) {
        return i18nc("@title:group day separator", "Yesterday");
    }
    if (date.year() == today.year()) {
        return QLocale().toString(date, u"dddd, d MMMM"_s);
    }
    return QLocale().toString(date, QLocale::LongFormat);
}
}

TimelineModel::TimelineModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void TimelineModel::setAccount(Account *account)
{
    if (m_account == account) {
        return;
    }
    m_account = account;
    Q_EMIT accountChanged();
    if (m_completed) {
        reload();
    }
}

void TimelineModel::setRoomId(const QString &roomId)
{
    if (m_roomId == roomId) {
        return;
    }
    m_roomId = roomId;
    Q_EMIT roomIdChanged();
    if (m_completed) {
        reload();
    }
}

void TimelineModel::classBegin()
{
}

void TimelineModel::componentComplete()
{
    m_completed = true;
    reload();
}

AccountStore *TimelineModel::store() const
{
    return m_account ? m_account->store() : nullptr;
}

const RoomData *TimelineModel::room() const
{
    AccountStore *s = store();
    return s ? s->room(m_roomId) : nullptr;
}

bool TimelineModel::hasMoreHistory() const
{
    const RoomData *data = room();
    return data && data->hasMoreHistory;
}

QString TimelineModel::roomName() const
{
    AccountStore *s = store();
    return s ? s->roomDisplayName(m_roomId) : QString();
}

QString TimelineModel::topic() const
{
    const RoomData *data = room();
    return data ? data->meta.topic : QString();
}

QUrl TimelineModel::roomAvatar() const
{
    const RoomData *data = room();
    return data && m_account ? m_account->mediaImageUrl(data->meta.avatar) : QUrl();
}

bool TimelineModel::encrypted() const
{
    const RoomData *data = room();
    return data && data->meta.encrypted;
}

QString TimelineModel::typingText() const
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return {};
    }
    QStringList names;
    for (const QString &userId : data->typing) {
        if (userId != m_account->userId()) {
            names.append(senderName(userId));
        }
    }
    switch (names.size()) {
    case 0:
        return {};
    case 1:
        return i18nc("@info", "%1 is typing…", names[0]);
    case 2:
        return i18nc("@info", "%1 and %2 are typing…", names[0], names[1]);
    default:
        return i18nc("@info", "Several people are typing…");
    }
}

void TimelineModel::connectStore()
{
    for (const auto &connection : std::as_const(m_connections)) {
        disconnect(connection);
    }
    m_connections.clear();
    AccountStore *s = store();
    if (!s) {
        return;
    }
    m_connections << connect(s, &AccountStore::timelineAppended, this, [this](const QString &roomId, const QList<TimelineRow> &rows) {
        if (roomId == m_roomId) {
            appendNewer(rows);
        }
    });
    m_connections << connect(s, &AccountStore::timelinePrepended, this, [this](const QString &roomId, const QList<TimelineRow> &rows) {
        if (roomId == m_roomId) {
            prependOlder(rows);
        }
    });
    m_connections << connect(s, &AccountStore::timelineReset, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            reload();
        }
    });
    m_connections << connect(s, &AccountStore::eventsUpdated, this, [this](const QString &roomId, const QList<qint64> &rowIds) {
        if (roomId == m_roomId) {
            eventsUpdated(rowIds);
        }
    });
    m_connections << connect(s, &AccountStore::pendingChanged, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            refreshFront();
        }
    });
    m_connections << connect(s, &AccountStore::typingChanged, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            Q_EMIT typingChanged();
        }
    });
    m_connections << connect(s, &AccountStore::receiptsChanged, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            updateReceipts();
        }
    });
    m_connections << connect(s, &AccountStore::roomStateLoaded, this, [this](const QString &roomId) {
        if (roomId == m_roomId && !m_items.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1), {SenderNameRole, SenderAvatarRole, TextRole});
        }
    });
    m_connections << connect(s, &AccountStore::roomsChanged, this, [this](const QSet<QString> &roomIds) {
        if (!roomIds.contains(m_roomId)) {
            return;
        }
        if (!m_roomLoaded && room()) {
            // Just joined: the room arrived after the page opened.
            reload();
            return;
        }
        Q_EMIT roomChanged();
    });
    m_connections << connect(m_account->outbox(), &Outbox::changed, this, [this](const QString &roomId) {
        if (roomId == m_roomId) {
            refreshFront();
        }
    });
    // The store is replaced wholesale on a resync (another user, cleared state).
    m_connections << connect(s, &AccountStore::cleared, this, [this] {
        reload();
    });
}

void TimelineModel::reload()
{
    beginResetModel();
    m_items.clear();
    m_frontCount = 0;
    m_contentCache.clear();
    m_requestedEvents.clear();
    m_error.clear();
    m_lastMarkedRead = 0;
    connectStore();
    m_roomLoaded = room() != nullptr;
    if (const RoomData *data = room()) {
        QList<Item> timeline = timelineItems(data->timeline);
        std::reverse(timeline.begin(), timeline.end());
        m_items = frontItems();
        m_frontCount = int(m_items.size());
        m_items += timeline;
    }
    m_readBy.clear();
    m_unreadMarkerRowId = 0;
    m_unreadAtOpen = room() ? room()->meta.unreadMessages : 0;
    endResetModel();
    updateReceipts();
    updateUnreadMarker();
    Q_EMIT roomChanged();
    Q_EMIT typingChanged();
    Q_EMIT loadingChanged();
    Q_EMIT errorChanged();

    if (!room()) {
        return;
    }
    fetchReplyTargets(0, int(m_items.size()));
    loadRoomState();
    if (m_items.size() - m_frontCount < MinimumItems) {
        loadMore();
    }
}

QList<TimelineModel::Item> TimelineModel::timelineItems(const QList<TimelineRow> &rows) const
{
    const RoomData *data = room();
    QList<Item> items;
    if (!data) {
        return items;
    }
    for (const TimelineRow &row : rows) {
        const EventPtr event = data->event(row.eventRowId);
        if (event && isShownInTimeline(*event)) {
            items.append({Item::Timeline, row.eventRowId, {}});
        }
    }
    return items;
}

QList<TimelineModel::Item> TimelineModel::frontItems() const
{
    QList<Item> items;
    const RoomData *data = room();
    if (!data || !m_account) {
        return items;
    }
    // Newest first: messages gomuks has not accepted yet are the newest of all.
    const QList<OutboxEntry> queued = m_account->outbox()->entries(m_roomId);
    for (auto it = queued.crbegin(); it != queued.crend(); ++it) {
        const bool edit = it->params.value(u"relates_to"_s).toObject().value(u"rel_type"_s).toString() == u"m.replace"_s;
        if (it->command == u"send_message"_s && !edit) {
            items.append({Item::Queued, 0, it->localId});
        }
    }
    for (auto it = data->pendingRowIds.crbegin(); it != data->pendingRowIds.crend(); ++it) {
        const EventPtr event = data->event(*it);
        if (event && isShownInTimeline(*event)) {
            items.append({Item::Echo, *it, {}});
        }
    }
    return items;
}

void TimelineModel::refreshFront()
{
    const QList<Item> front = frontItems();
    if (m_frontCount > 0) {
        beginRemoveRows({}, 0, m_frontCount - 1);
        m_items.remove(0, m_frontCount);
        m_frontCount = 0;
        endRemoveRows();
    }
    if (!front.isEmpty()) {
        beginInsertRows({}, 0, int(front.size()) - 1);
        m_items = front + m_items;
        m_frontCount = int(front.size());
        endInsertRows();
    }
    // The row just below may now start a new group (or not).
    if (m_frontCount < m_items.size()) {
        Q_EMIT dataChanged(index(m_frontCount), index(m_frontCount), {ShowHeaderRole, DayLabelRole});
    }
}

void TimelineModel::appendNewer(const QList<TimelineRow> &rows)
{
    QList<Item> items = timelineItems(rows);
    if (items.isEmpty()) {
        return;
    }
    std::reverse(items.begin(), items.end());
    const int at = m_frontCount;
    beginInsertRows({}, at, at + int(items.size()) - 1);
    for (qsizetype i = 0; i < items.size(); ++i) {
        m_items.insert(at + i, items[i]);
    }
    endInsertRows();
    fetchReplyTargets(at, int(items.size()));
    updateReceipts();
}

void TimelineModel::prependOlder(const QList<TimelineRow> &rows)
{
    QList<Item> items = timelineItems(rows);
    if (items.isEmpty()) {
        return;
    }
    std::reverse(items.begin(), items.end());
    const int at = int(m_items.size());
    beginInsertRows({}, at, at + int(items.size()) - 1);
    m_items += items;
    endInsertRows();
    if (at > 0) {
        // The previously oldest row now has an older neighbour.
        Q_EMIT dataChanged(index(at - 1), index(at - 1), {ShowHeaderRole, DayLabelRole});
    }
    updateReceipts();
    updateUnreadMarker();
    fetchReplyTargets(at, int(items.size()));
}

void TimelineModel::eventsUpdated(const QList<qint64> &rowIds)
{
    const QSet<qint64> updated(rowIds.cbegin(), rowIds.cend());
    for (qint64 rowId : rowIds) {
        m_contentCache.remove(rowId);
    }
    const RoomData *data = room();
    if (!data) {
        return;
    }
    for (int i = int(m_items.size()) - 1; i >= 0; --i) {
        const Item &item = m_items[i];
        if (item.source == Item::Queued) {
            continue;
        }
        bool changed = updated.contains(item.rowId);
        if (!changed) {
            const QString replyTo = content(item).replyToEventId;
            if (!replyTo.isEmpty()) {
                const qint64 target = data->rowIdByEventId.value(replyTo);
                changed = target != 0 && updated.contains(target);
            }
        }
        if (!changed) {
            continue;
        }
        const EventPtr event = data->event(item.rowId);
        if (item.source == Item::Timeline && event && !isShownInTimeline(*event)) {
            // e.g. decrypted into a reaction or an edit.
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
            continue;
        }
        Q_EMIT dataChanged(index(i), index(i));
    }
}

void TimelineModel::updateReceipts()
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return;
    }
    // Receipts may point at hidden events (reactions, edits): move them to the newest shown event
    // at or before that point of the timeline.
    QHash<qint64, int> position;
    for (int i = 0; i < data->timeline.size(); ++i) {
        position.insert(data->timeline[i].eventRowId, i);
    }
    QSet<qint64> shown;
    for (const Item &item : std::as_const(m_items)) {
        if (item.source == Item::Timeline) {
            shown.insert(item.rowId);
        }
    }
    QHash<qint64, QStringList> readBy;
    QSet<QString> seenUsers;
    for (const Receipt &receipt : data->receipts) {
        if (receipt.userId == m_account->userId() || (receipt.receiptType != u"m.read"_s && receipt.receiptType != u"m.read.private"_s)
            || (!receipt.threadId.isEmpty() && receipt.threadId != u"main"_s)) {
            continue;
        }
        const qint64 rowId = data->rowIdByEventId.value(receipt.eventId);
        auto pos = position.constFind(rowId);
        if (pos == position.constEnd()) {
            continue;
        }
        for (int i = *pos; i >= 0; --i) {
            const qint64 candidate = data->timeline[i].eventRowId;
            if (shown.contains(candidate)) {
                if (!seenUsers.contains(receipt.userId)) {
                    readBy[candidate].append(receipt.userId);
                    seenUsers.insert(receipt.userId);
                }
                break;
            }
        }
    }
    QSet<qint64> changed;
    for (auto it = readBy.cbegin(); it != readBy.cend(); ++it) {
        if (m_readBy.value(it.key()) != it.value()) {
            changed.insert(it.key());
        }
    }
    for (auto it = m_readBy.cbegin(); it != m_readBy.cend(); ++it) {
        if (!readBy.contains(it.key())) {
            changed.insert(it.key());
        }
    }
    m_readBy = readBy;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].source == Item::Timeline && changed.contains(m_items[i].rowId)) {
            Q_EMIT dataChanged(index(i), index(i), {ReadByRole});
        }
    }
}

void TimelineModel::updateUnreadMarker()
{
    if (m_unreadAtOpen <= 0 || !m_account) {
        return;
    }
    // Count messages from others back from the newest; the marker sits on the message before them.
    int counted = 0;
    for (int i = m_frontCount; i < m_items.size(); ++i) {
        if (m_items[i].source != Item::Timeline) {
            continue;
        }
        const EventPtr event = eventFor(m_items[i]);
        if (!event || event->hasStateKey) {
            continue;
        }
        if (counted == m_unreadAtOpen) {
            m_unreadMarkerRowId = m_items[i].rowId;
            m_unreadAtOpen = -1;
            Q_EMIT dataChanged(index(i), index(i), {UnreadMarkerRole});
            return;
        }
        if (event->sender != m_account->userId()) {
            ++counted;
        }
    }
    // Not enough history loaded yet: placed when older messages arrive.
}

void TimelineModel::loadMore()
{
    const RoomData *data = room();
    if (!data || !m_account || m_paginating || !data->hasMoreHistory) {
        return;
    }
    m_paginating = true;
    Q_EMIT loadingChanged();
    const qint64 oldest = data->timeline.isEmpty() ? 0 : data->timeline.first().timelineRowId;
    QJsonObject params{{u"room_id"_s, m_roomId}, {u"limit"_s, PageSize}};
    if (oldest != 0) {
        params.insert(u"max_timeline_id"_s, oldest);
    }
    const QString roomId = m_roomId;
    qCDebug(lcTimeline) << "Paginating" << roomId << "before" << oldest;
    m_account->exec()->exec(u"paginate"_s, params, ExecMode::Read, this, [this, roomId](const ExecResult &result) {
        if (roomId != m_roomId) {
            return;
        }
        m_paginating = false;
        if (result.ok()) {
            setError({});
            store()->applyPagination(roomId, result.data.toObject());
        } else {
            setError(i18nc("@info", "Could not load history: %1", result.message));
        }
        Q_EMIT loadingChanged();
        if (result.ok() && m_items.size() - m_frontCount < MinimumItems) {
            loadMore();
        }
    });
}

void TimelineModel::loadRoomState()
{
    const RoomData *data = room();
    if (!data || data->stateLoaded || !m_account) {
        return;
    }
    const QJsonObject params{
        {u"room_id"_s, m_roomId},
        {u"fetch_members"_s, !data->meta.hasMemberList},
        {u"include_members"_s, true},
    };
    const QString roomId = m_roomId;
    m_account->exec()->exec(u"get_room_state"_s, params, ExecMode::Read, this, [this, roomId](const ExecResult &result) {
        if (result.ok() && store()) {
            store()->applyRoomState(roomId, result.data.toArray());
        } else if (!result.ok()) {
            qCWarning(lcTimeline) << "get_room_state failed for" << roomId << result.message;
        }
    });
}

void TimelineModel::fetchReplyTargets(int first, int count)
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return;
    }
    for (int i = first; i < first + count && i < m_items.size(); ++i) {
        if (m_items[i].source == Item::Queued) {
            continue;
        }
        const QString target = content(m_items[i]).replyToEventId;
        if (target.isEmpty() || data->eventById(target) || m_requestedEvents.contains(target)) {
            continue;
        }
        m_requestedEvents.insert(target);
        const QString roomId = m_roomId;
        m_account->exec()->exec(u"get_event"_s,
                                QJsonObject{{u"room_id"_s, roomId}, {u"event_id"_s, target}},
                                ExecMode::Read,
                                this,
                                [this, roomId](const ExecResult &result) {
                                    if (result.ok() && store()) {
                                        store()->mergeEvents(roomId, {Event::fromJson(result.data.toObject())});
                                    }
                                });
    }
}

void TimelineModel::sendText(const QString &text, const QString &replyToEventId, const QStringList &mentions)
{
    const QString trimmed = text.trimmed();
    if (!m_account || trimmed.isEmpty()) {
        return;
    }
    // Only people still mentioned in the text that is sent.
    QJsonArray userIds;
    for (const QString &userId : mentions) {
        if (trimmed.contains(userId) && !userIds.contains(userId)) {
            userIds.append(userId);
        }
    }
    const bool mentionsRoom = trimmed.contains(u"@room"_s);
    QJsonObject params{
        {u"room_id"_s, m_roomId},
        {u"text"_s, trimmed},
        {u"mentions"_s, QJsonObject{{u"user_ids"_s, userIds}, {u"room"_s, mentionsRoom}}},
    };
    if (!replyToEventId.isEmpty()) {
        params.insert(u"relates_to"_s, QJsonObject{{u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId}}}});
        // Mention the author of the message being replied to, as other clients do.
        if (const RoomData *data = room()) {
            if (const EventPtr target = data->eventById(replyToEventId); target && target->sender != m_account->userId() && !userIds.contains(target->sender)) {
                userIds.append(target->sender);
                params.insert(u"mentions"_s, QJsonObject{{u"user_ids"_s, userIds}, {u"room"_s, mentionsRoom}});
            }
        }
    }
    m_account->outbox()->enqueue(m_roomId, u"send_message"_s, params);
}

void TimelineModel::editMessage(const QString &eventId, const QString &text)
{
    const QString trimmed = text.trimmed();
    if (!m_account || eventId.isEmpty() || trimmed.isEmpty() || trimmed == editableText(eventId)) {
        return;
    }
    m_account->outbox()->enqueue(m_roomId,
                                 u"send_message"_s,
                                 QJsonObject{
                                     {u"room_id"_s, m_roomId},
                                     {u"text"_s, trimmed},
                                     {u"relates_to"_s, QJsonObject{{u"rel_type"_s, u"m.replace"_s}, {u"event_id"_s, eventId}}},
                                     {u"mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray()}, {u"room"_s, false}}},
                                 });
}

QString TimelineModel::editableText(const QString &eventId) const
{
    const RoomData *data = room();
    const EventPtr event = data ? data->eventById(eventId) : nullptr;
    return event ? resolveContent(*data, *event).body : QString();
}

QVariantMap TimelineModel::lastEditable() const
{
    if (!m_account) {
        return {};
    }
    for (int i = m_frontCount; i < m_items.size(); ++i) {
        const EventPtr event = eventFor(m_items[i]);
        if (!event || event->sender != m_account->userId() || !event->eventId.startsWith(u'$')) {
            continue;
        }
        const DisplayContent &display = content(m_items[i]);
        if (display.kind == ItemKind::Text || display.kind == ItemKind::Emote || display.kind == ItemKind::Notice) {
            return {{u"eventId"_s, event->eventId}, {u"text"_s, display.body}};
        }
    }
    return {};
}

QString TimelineModel::ownReaction(const QString &eventId, const QString &key) const
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return {};
    }
    const QString own = m_account->userId();
    for (const EventPtr &event : data->events) {
        if (event->relatesTo == eventId && event->relationType == u"m.annotation"_s && event->sender == own && event->redactedBy.isEmpty()
            && event->effectiveContent().value(u"m.relates_to"_s).toObject().value(u"key"_s).toString() == key) {
            return event->eventId;
        }
    }
    return {};
}

void TimelineModel::react(const QString &eventId, const QString &key)
{
    if (!m_account || eventId.isEmpty() || key.isEmpty()) {
        return;
    }
    // Reacting again with the same key takes the reaction back.
    if (const QString existing = ownReaction(eventId, key); !existing.isEmpty()) {
        if (existing.startsWith(u'$')) {
            redact(existing);
        }
        return;
    }
    const QJsonObject content{
        {u"m.relates_to"_s, QJsonObject{{u"rel_type"_s, u"m.annotation"_s}, {u"event_id"_s, eventId}, {u"key"_s, key}}},
    };
    m_account->outbox()->enqueue(m_roomId, u"send_event"_s, QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"m.reaction"_s}, {u"content"_s, content}});
}

void TimelineModel::redact(const QString &eventId, const QString &reason)
{
    if (!m_account || eventId.isEmpty()) {
        return;
    }
    QJsonObject params{{u"room_id"_s, m_roomId}, {u"event_id"_s, eventId}};
    if (!reason.isEmpty()) {
        params.insert(u"reason"_s, reason);
    }
    m_account->exec()->exec(u"redact_event"_s, params, ExecMode::Write, this, [this](const ExecResult &result) {
        if (!result.ok()) {
            setError(i18nc("@info", "Could not delete the message: %1", result.message));
        }
    });
}

void TimelineModel::markRead()
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return;
    }
    // The newest event that made it to the server.
    for (auto it = data->timeline.crbegin(); it != data->timeline.crend(); ++it) {
        const EventPtr event = data->event(it->eventRowId);
        if (!event || event->eventId.isEmpty() || !event->eventId.startsWith(u'$')) {
            continue;
        }
        if (event->rowId == m_lastMarkedRead) {
            return;
        }
        const bool unread = data->meta.unreadMessages > 0 || data->meta.unreadNotifications > 0 || data->meta.markedUnread;
        const Receipt own = data->receipts.value(u"m.read\n"_s + m_account->userId());
        if (!unread && own.eventId == event->eventId) {
            m_lastMarkedRead = event->rowId;
            return;
        }
        m_lastMarkedRead = event->rowId;
        m_account->exec()->exec(u"mark_read"_s,
                                QJsonObject{{u"room_id"_s, m_roomId}, {u"event_id"_s, event->eventId}, {u"receipt_type"_s, u"m.read"_s}},
                                ExecMode::Write,
                                this,
                                [](const ExecResult &result) {
                                    if (!result.ok()) {
                                        qCWarning(lcTimeline) << "mark_read failed:" << result.message;
                                    }
                                });
        return;
    }
}

void TimelineModel::resend(const QString &localId)
{
    if (m_account) {
        m_account->outbox()->resend(localId);
    }
}

void TimelineModel::discard(const QString &localId)
{
    if (m_account) {
        m_account->outbox()->discard(localId);
    }
}

int TimelineModel::indexOfEvent(const QString &eventId) const
{
    const RoomData *data = room();
    if (!data) {
        return -1;
    }
    const qint64 rowId = data->rowIdByEventId.value(eventId);
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].source != Item::Queued && m_items[i].rowId == rowId) {
            return i;
        }
    }
    return -1;
}

void TimelineModel::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorChanged();
    }
}

EventPtr TimelineModel::eventFor(const Item &item) const
{
    const RoomData *data = room();
    return data && item.source != Item::Queued ? data->event(item.rowId) : nullptr;
}

const DisplayContent &TimelineModel::content(const Item &item) const
{
    if (item.source == Item::Queued) {
        m_scratchContent = {};
        m_scratchContent.kind = ItemKind::Text;
        if (m_account) {
            for (const OutboxEntry &entry : m_account->outbox()->entries(m_roomId)) {
                if (entry.localId == item.localId) {
                    m_scratchContent.body = entry.params.value(u"text"_s).toString();
                    // An uploaded file waiting to be sent: show what it is.
                    const QJsonObject base = entry.params.value(u"base_content"_s).toObject();
                    if (!base.isEmpty()) {
                        m_scratchContent.kind = ItemKind::File;
                        m_scratchContent.media.fileName = base.value(u"filename"_s).toString(base.value(u"body"_s).toString());
                        m_scratchContent.media.size = base.value(u"info"_s).toObject().value(u"size"_s).toInteger();
                    }
                    m_scratchContent.replyToEventId =
                        entry.params.value(u"relates_to"_s).toObject().value(u"m.in_reply_to"_s).toObject().value(u"event_id"_s).toString();
                    break;
                }
            }
        }
        return m_scratchContent;
    }
    auto it = m_contentCache.find(item.rowId);
    if (it == m_contentCache.end()) {
        const RoomData *data = room();
        const EventPtr event = eventFor(item);
        it = m_contentCache.insert(item.rowId, data && event ? resolveContent(*data, *event) : DisplayContent());
    }
    return *it;
}

QString TimelineModel::senderName(const QString &userId) const
{
    AccountStore *s = store();
    return s ? s->memberDisplayName(m_roomId, userId) : userId;
}

QUrl TimelineModel::senderAvatar(const QString &userId) const
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return {};
    }
    if (const EventPtr member = data->stateEvent(u"m.room.member"_s, userId)) {
        return m_account->mediaImageUrl(member->content.value(u"avatar_url"_s).toString());
    }
    return {};
}

QString TimelineModel::replyText(const QString &eventId) const
{
    const RoomData *data = room();
    const EventPtr target = data ? data->eventById(eventId) : nullptr;
    if (!target) {
        return i18nc("@info reply to a message not loaded", "Loading…");
    }
    if (!target->redactedBy.isEmpty()) {
        return i18nc("@info", "Message deleted");
    }
    const DisplayContent display = resolveContent(*data, *target);
    switch (display.kind) {
    case ItemKind::Image:
        return i18nc("@info", "Image");
    case ItemKind::Sticker:
        return i18nc("@info", "Sticker");
    case ItemKind::Video:
        return i18nc("@info", "Video");
    case ItemKind::Audio:
        return i18nc("@info", "Audio");
    case ItemKind::File:
        return i18nc("@info", "File: %1", display.media.fileName);
    case ItemKind::Encrypted:
        return i18nc("@info", "Encrypted message");
    default:
        break;
    }
    // Strip the fallback quote some clients put before the reply text.
    QStringList lines = display.body.split(u'\n');
    while (!lines.isEmpty() && lines.first().startsWith(u"> "_s)) {
        lines.removeFirst();
    }
    while (!lines.isEmpty() && lines.first().isEmpty()) {
        lines.removeFirst();
    }
    return lines.join(u' ');
}

QString TimelineModel::stateText(const Event &event) const
{
    const QString sender = senderName(event.sender);
    const QString type = event.effectiveType();
    const QJsonObject content = event.effectiveContent();
    const QJsonObject prev = event.unsignedData.value(u"prev_content"_s).toObject();
    if (type == u"m.room.member"_s) {
        const QString target = content.value(u"displayname"_s).toString().isEmpty() ? senderName(event.stateKey) : content.value(u"displayname"_s).toString();
        const QString membership = content.value(u"membership"_s).toString();
        const QString prevMembership = prev.value(u"membership"_s).toString();
        const bool self = event.sender == event.stateKey;
        if (membership == u"join"_s) {
            if (prevMembership != u"join"_s) {
                return i18nc("@info", "%1 joined the room", target);
            }
            const QString oldName = prev.value(u"displayname"_s).toString();
            const QString newName = content.value(u"displayname"_s).toString();
            if (oldName != newName) {
                if (newName.isEmpty()) {
                    return i18nc("@info", "%1 removed their display name", oldName);
                }
                if (oldName.isEmpty()) {
                    return i18nc("@info", "%1 set their display name to %2", event.stateKey, newName);
                }
                return i18nc("@info", "%1 changed their display name to %2", oldName, newName);
            }
            if (prev.value(u"avatar_url"_s) != content.value(u"avatar_url"_s)) {
                return i18nc("@info", "%1 changed their avatar", target);
            }
            return i18nc("@info", "%1 updated their profile", target);
        }
        if (membership == u"invite"_s) {
            return i18nc("@info", "%1 invited %2", sender, target);
        }
        if (membership == u"leave"_s) {
            const QString name = prev.value(u"displayname"_s).toString().isEmpty() ? senderName(event.stateKey) : prev.value(u"displayname"_s).toString();
            if (self) {
                return prevMembership == u"invite"_s ? i18nc("@info", "%1 rejected the invitation", name) : i18nc("@info", "%1 left the room", name);
            }
            if (prevMembership == u"ban"_s) {
                return i18nc("@info", "%1 unbanned %2", sender, name);
            }
            if (prevMembership == u"invite"_s) {
                return i18nc("@info", "%1 withdrew the invitation for %2", sender, name);
            }
            return i18nc("@info", "%1 removed %2", sender, name);
        }
        if (membership == u"ban"_s) {
            return i18nc("@info", "%1 banned %2", sender, senderName(event.stateKey));
        }
        if (membership == u"knock"_s) {
            return i18nc("@info", "%1 asked to join", target);
        }
        return i18nc("@info", "%1 changed membership", target);
    }
    if (type == u"m.room.name"_s) {
        const QString name = content.value(u"name"_s).toString();
        return name.isEmpty() ? i18nc("@info", "%1 removed the room name", sender) : i18nc("@info", "%1 changed the room name to %2", sender, name);
    }
    if (type == u"m.room.topic"_s) {
        const QString topic = content.value(u"topic"_s).toString();
        return topic.isEmpty() ? i18nc("@info", "%1 removed the topic", sender) : i18nc("@info", "%1 changed the topic to: %2", sender, topic);
    }
    if (type == u"m.room.avatar"_s) {
        return i18nc("@info", "%1 changed the room avatar", sender);
    }
    if (type == u"m.room.create"_s) {
        return i18nc("@info", "%1 created the room", sender);
    }
    if (type == u"m.room.encryption"_s) {
        return i18nc("@info", "%1 turned on end-to-end encryption", sender);
    }
    if (type == u"m.room.tombstone"_s) {
        return i18nc("@info", "%1 upgraded the room", sender);
    }
    if (type == u"m.room.pinned_events"_s) {
        return i18nc("@info", "%1 changed the pinned messages", sender);
    }
    return i18nc("@info", "%1 changed %2", sender, type);
}

QVariantList TimelineModel::reactions(const Event &event) const
{
    struct Reaction {
        QString key;
        int count;
    };
    QList<Reaction> list;
    for (auto it = event.reactions.begin(); it != event.reactions.end(); ++it) {
        const int count = it.value().toInt();
        if (count > 0) {
            list.append({it.key(), count});
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Reaction &a, const Reaction &b) {
        return a.count > b.count;
    });
    QVariantList out;
    for (const Reaction &reaction : list) {
        const bool image = reaction.key.startsWith(u"mxc://"_s);
        out.append(QVariantMap{
            {u"key"_s, reaction.key},
            {u"count"_s, reaction.count},
            {u"own"_s, !ownReaction(event.eventId, reaction.key).isEmpty()},
            {u"imageUrl"_s, image && m_account ? m_account->mediaUrl(reaction.key, false) : QUrl()},
        });
    }
    return out;
}

int TimelineModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant TimelineModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid) || !m_account) {
        return {};
    }
    const Item &item = m_items[index.row()];
    const EventPtr event = eventFor(item);
    const QString sender = event ? event->sender : m_account->userId();
    const qint64 timestamp = event ? event->timestamp : QDateTime::currentMSecsSinceEpoch();

    switch (role) {
    case KeyRole:
        return item.source == Item::Queued ? QString(u"q:"_s + item.localId) : QString(u"e:"_s + QString::number(item.rowId));
    case EventIdRole:
        return event ? event->eventId : QString();
    case SenderRole:
        return sender;
    case SenderNameRole:
        return senderName(sender);
    case SenderAvatarRole:
        return senderAvatar(sender);
    case SenderColorRole: {
        int sum = 0;
        for (const QChar c : sender) {
            sum += c.unicode();
        }
        return sum % 10;
    }
    case IsOwnRole:
        return sender == m_account->userId();
    case KindRole:
        return kindName(content(item).kind);
    case TextRole: {
        const DisplayContent &display = content(item);
        if (display.kind == ItemKind::State && event) {
            return stateText(*event).toHtmlEscaped();
        }
        if (display.kind == ItemKind::Redacted) {
            return i18nc("@info", "Message deleted").toHtmlEscaped();
        }
        if (display.kind == ItemKind::Encrypted) {
            return i18nc("@info", "Waiting for the key to decrypt this message").toHtmlEscaped();
        }
        switch (display.kind) {
        case ItemKind::Image:
        case ItemKind::Sticker:
        case ItemKind::Video:
        case ItemKind::Audio:
        case ItemKind::File:
            // Only a caption; the file name is shown with the attachment.
            if (display.caption.isEmpty()) {
                return QString();
            }
            return display.html.isEmpty() ? plainToRich(display.caption) : display.html;
        default:
            break;
        }
        if (!display.html.isEmpty()) {
            return display.html;
        }
        return plainToRich(display.body);
    }
    case PlainTextRole: {
        const DisplayContent &display = content(item);
        if (display.kind == ItemKind::State && event) {
            return stateText(*event);
        }
        return display.body;
    }
    case BigEmojiRole:
        return content(item).bigEmoji;
    case EditedRole:
        return content(item).edited;
    case TimestampRole:
        return QDateTime::fromMSecsSinceEpoch(timestamp);
    case TimeTextRole:
        return QLocale().toString(QDateTime::fromMSecsSinceEpoch(timestamp).time(), QLocale::ShortFormat);
    case ShowHeaderRole:
    case DayLabelRole: {
        // Compared with the next older row.
        const int older = index.row() + 1;
        const QDate date = QDateTime::fromMSecsSinceEpoch(timestamp).date();
        if (older >= m_items.size()) {
            return role == ShowHeaderRole ? QVariant(true) : QVariant(hasMoreHistory() ? QString() : dayLabel(date));
        }
        const Item &olderItem = m_items[older];
        const EventPtr olderEvent = eventFor(olderItem);
        const qint64 olderTs = olderEvent ? olderEvent->timestamp : timestamp;
        const QDate olderDate = QDateTime::fromMSecsSinceEpoch(olderTs).date();
        if (role == DayLabelRole) {
            return olderDate != date ? dayLabel(date) : QString();
        }
        const QString olderSender = olderEvent ? olderEvent->sender : m_account->userId();
        const ItemKind olderKind = content(olderItem).kind;
        return olderSender != sender || olderDate != date || timestamp - olderTs > GroupGapMs || olderKind == ItemKind::State
            || content(item).kind == ItemKind::State;
    }
    case MediaUrlRole: {
        const MediaInfo &media = content(item).media;
        // gomuks only makes avatar-sized thumbnails; the image itself is scaled down on decode.
        return media.mxc.isEmpty() ? QUrl() : m_account->mediaUrl(media.mxc, media.encrypted);
    }
    case MediaWidthRole:
        return content(item).media.width;
    case MediaHeightRole:
        return content(item).media.height;
    case FileNameRole:
        return content(item).media.fileName;
    case FileSizeRole: {
        const qint64 size = content(item).media.size;
        return size > 0 ? KFormat().formatByteSize(double(size)) : QString();
    }
    case ReactionsRole:
        return event ? reactions(*event) : QVariantList();
    case ReplyToEventIdRole:
        return content(item).replyToEventId;
    case ReplySenderNameRole: {
        const QString target = content(item).replyToEventId;
        const RoomData *data = room();
        const EventPtr targetEvent = data && !target.isEmpty() ? data->eventById(target) : nullptr;
        return targetEvent ? senderName(targetEvent->sender) : QString();
    }
    case ReplyTextRole: {
        const QString target = content(item).replyToEventId;
        return target.isEmpty() ? QString() : replyText(target);
    }
    case SendStateRole:
        if (item.source == Item::Queued) {
            for (const OutboxEntry &entry : m_account->outbox()->entries(m_roomId)) {
                if (entry.localId == item.localId) {
                    switch (entry.state) {
                    case OutboxEntry::Queued:
                        return u"sending"_s;
                    case OutboxEntry::Failed:
                        return u"failed"_s;
                    case OutboxEntry::Unknown:
                        return u"unknown"_s;
                    }
                }
            }
            return u"sending"_s;
        }
        if (event && !event->sendError.isEmpty() && event->sendError != u"not sent"_s) {
            return u"failed"_s;
        }
        if (event && (event->pending || !event->eventId.startsWith(u'$'))) {
            return u"sending"_s;
        }
        return QString();
    case SendErrorRole:
        if (item.source == Item::Queued) {
            for (const OutboxEntry &entry : m_account->outbox()->entries(m_roomId)) {
                if (entry.localId == item.localId) {
                    return entry.error;
                }
            }
            return QString();
        }
        return event ? event->sendError : QString();
    case LocalIdRole:
        return item.localId;
    case DecryptionErrorRole:
        return event ? event->decryptionError : QString();
    case ReadByRole: {
        QVariantList users;
        if (item.source != Item::Timeline) {
            return users;
        }
        for (const QString &userId : m_readBy.value(item.rowId)) {
            users.append(QVariantMap{{u"userId"_s, userId}, {u"name"_s, senderName(userId)}, {u"avatar"_s, senderAvatar(userId)}});
        }
        return users;
    }
    case UnreadMarkerRole:
        return item.source == Item::Timeline && item.rowId == m_unreadMarkerRowId && index.row() > m_frontCount;
    case CanEditRole: {
        if (!event || event->sender != m_account->userId() || !event->eventId.startsWith(u'$')) {
            return false;
        }
        const ItemKind kind = content(item).kind;
        return kind == ItemKind::Text || kind == ItemKind::Emote || kind == ItemKind::Notice;
    }
    case MediaMxcRole:
        return content(item).media.mxc;
    case MediaEncryptedRole:
        return content(item).media.encrypted;
    case ThumbnailUrlRole: {
        const MediaInfo &media = content(item).media;
        return media.thumbnailMxc.isEmpty() ? QUrl() : m_account->mediaUrl(media.thumbnailMxc, media.thumbnailEncrypted);
    }
    case DurationRole: {
        const qint64 seconds = content(item).media.durationMs / 1000;
        return seconds > 0 ? QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')) : QString();
    }
    }
    return {};
}

QHash<int, QByteArray> TimelineModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {EventIdRole, "eventId"},
        {SenderRole, "sender"},
        {SenderNameRole, "senderName"},
        {SenderAvatarRole, "senderAvatar"},
        {SenderColorRole, "senderColor"},
        {IsOwnRole, "isOwn"},
        {KindRole, "kind"},
        {TextRole, "text"},
        {PlainTextRole, "plainText"},
        {BigEmojiRole, "bigEmoji"},
        {EditedRole, "edited"},
        {TimestampRole, "timestamp"},
        {TimeTextRole, "timeText"},
        {ShowHeaderRole, "showHeader"},
        {DayLabelRole, "dayLabel"},
        {MediaUrlRole, "mediaUrl"},
        {MediaWidthRole, "mediaWidth"},
        {MediaHeightRole, "mediaHeight"},
        {FileNameRole, "fileName"},
        {FileSizeRole, "fileSize"},
        {ReactionsRole, "reactions"},
        {ReplyToEventIdRole, "replyToEventId"},
        {ReplySenderNameRole, "replySenderName"},
        {ReplyTextRole, "replyText"},
        {SendStateRole, "sendState"},
        {SendErrorRole, "sendError"},
        {LocalIdRole, "localId"},
        {DecryptionErrorRole, "decryptionError"},
        {MediaMxcRole, "mediaMxc"},
        {MediaEncryptedRole, "mediaEncrypted"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {DurationRole, "duration"},
        {CanEditRole, "canEdit"},
        {ReadByRole, "readBy"},
        {UnreadMarkerRole, "unreadMarker"},
    };
}
}
