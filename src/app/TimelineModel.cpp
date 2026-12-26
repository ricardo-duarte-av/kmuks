// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimelineModel.h"

#include "Account.h"
#include "core/Blurhash.h"
#include "core/Buttons.h"
#include "core/Pills.h"
#include "core/PowerLevels.h"
#include "core/Preferences.h"
#include "core/ExecClient.h"

#include <KFormat>
#include <KLocalizedString>

#include <QDateTime>
#include <QFontMetrics>
#include <QGuiApplication>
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
    case ItemKind::Gallery:
        return u"gallery"_s;
    case ItemKind::Hidden:
        return u"hidden"_s;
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

/** Plain text as rich text: escaped, links (mxc:// too) made clickable, line breaks kept. */
QString plainToRich(const QString &text)
{
    static const QRegularExpression url(uR"((https?://[^\s<>"]+[^\s<>".,;:!?)\]'])|(https?://[^\s<>"]+)|(mxc://[^\s<>"/]+/[A-Za-z0-9_-]+))"_s);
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

void TimelineModel::setThreadRootId(const QString &rootId)
{
    if (m_threadRootId != rootId) {
        m_threadRootId = rootId;
        Q_EMIT threadRootIdChanged();
        if (m_completed) {
            reload();
        }
    }
}

void TimelineModel::setEventIds(const QStringList &eventIds)
{
    if (m_eventIds != eventIds) {
        m_eventIds = eventIds;
        Q_EMIT eventIdsChanged();
        if (m_completed) {
            reload();
        }
    }
}

void TimelineModel::setContextEventId(const QString &eventId)
{
    if (m_contextEventId != eventId) {
        m_contextEventId = eventId;
        m_contextIds.clear();
        Q_EMIT contextEventIdChanged();
        if (m_completed) {
            reload();
        }
    }
}

QList<TimelineModel::Item> TimelineModel::listItems() const
{
    QList<Item> items;
    const RoomData *data = room();
    if (!data) {
        return items;
    }
    QList<EventPtr> events;
    QSet<QString> seen;
    const QStringList ids = m_contextEventId.isEmpty() ? m_eventIds : m_contextIds;
    for (const QString &id : ids) {
        const EventPtr event = data->eventById(id);
        if (!event || seen.contains(id)) {
            continue;
        }
        // Around an event: what the timeline would show (and the event itself, always).
        if (!m_contextEventId.isEmpty() && id != m_contextEventId && !isShownInTimeline(*event, m_filter)) {
            continue;
        }
        seen.insert(id);
        events.append(event);
    }
    std::sort(events.begin(), events.end(), [](const EventPtr &a, const EventPtr &b) {
        return a->timestamp != b->timestamp ? a->timestamp > b->timestamp : a->rowId > b->rowId;
    });
    for (const EventPtr &event : events) {
        items.append({Item::Timeline, event->rowId, {}});
    }
    return items;
}

void TimelineModel::refreshList()
{
    beginResetModel();
    m_items = listItems();
    m_frontCount = 0;
    endResetModel();
    fetchReplyTargets(0, int(m_items.size()));
}

void TimelineModel::loadContext()
{
    if (!m_account || m_contextEventId.isEmpty()) {
        return;
    }
    m_paginating = true;
    Q_EMIT loadingChanged();
    const QString roomId = m_roomId;
    const QString eventId = m_contextEventId;
    m_account->exec()->exec(u"get_event_context"_s,
                            QJsonObject{{u"room_id"_s, roomId}, {u"event_id"_s, eventId}, {u"limit"_s, 20}},
                            ExecMode::Read,
                            this,
                            [this, roomId, eventId](const ExecResult &result) {
                                if (roomId != m_roomId || eventId != m_contextEventId || !store()) {
                                    return;
                                }
                                m_paginating = false;
                                Q_EMIT loadingChanged();
                                if (!result.ok()) {
                                    setError(i18nc("@info", "Could not load the messages around it: %1", result.message));
                                    return;
                                }
                                const QJsonObject context = result.data.toObject();
                                QList<Event> related;
                                for (const QJsonValue &value : context.value(u"related_events"_s).toArray()) {
                                    related.append(Event::fromJson(value.toObject()));
                                }
                                store()->mergeEvents(roomId, related);
                                QList<Event> events;
                                for (const char *key : {"before", "after"}) {
                                    for (const QJsonValue &value : context.value(QLatin1String(key)).toArray()) {
                                        events.append(Event::fromJson(value.toObject()));
                                    }
                                }
                                if (context.value(u"event"_s).isObject()) {
                                    events.append(Event::fromJson(context.value(u"event"_s).toObject()));
                                }
                                store()->mergeEvents(roomId, events);
                                m_contextIds.clear();
                                for (const Event &event : std::as_const(events)) {
                                    m_contextIds.append(event.eventId);
                                }
                                refreshList();
                            });
}

bool TimelineModel::inThread(const Event &event) const
{
    if (event.eventId == m_threadRootId) {
        return false;
    }
    const QJsonObject content = event.decryptedType.isEmpty() ? event.content : event.decrypted;
    const QJsonObject relatesTo = content.value(u"m.relates_to"_s).toObject();
    return relatesTo.value(u"rel_type"_s).toString() == u"m.thread"_s && relatesTo.value(u"event_id"_s).toString() == m_threadRootId;
}

QList<TimelineModel::Item> TimelineModel::threadItems() const
{
    QList<Item> items;
    const RoomData *data = room();
    if (!data) {
        return items;
    }
    // Fetched pages and the live timeline overlap: one row per event, the timeline's if both.
    QHash<QString, qint64> byEventId;
    QList<EventPtr> events;
    auto add = [&](qint64 rowId) {
        const EventPtr event = data->event(rowId);
        if (!event || !inThread(*event) || !isShownInTimeline(*event, m_filter)) {
            return;
        }
        const auto existing = byEventId.constFind(event->eventId);
        if (existing != byEventId.constEnd() && (*existing > 0 || rowId < 0)) {
            return;
        }
        byEventId.insert(event->eventId, rowId);
        events.append(event);
    };
    for (const TimelineRow &row : data->timeline) {
        add(row.eventRowId);
    }
    for (qint64 rowId : m_threadRowIds) {
        add(rowId);
    }
    events.removeIf([&](const EventPtr &event) {
        return byEventId.value(event->eventId) != event->rowId;
    });
    std::sort(events.begin(), events.end(), [](const EventPtr &a, const EventPtr &b) {
        return a->timestamp != b->timestamp ? a->timestamp > b->timestamp : a->rowId > b->rowId;
    });
    for (const EventPtr &event : events) {
        items.append({Item::Timeline, event->rowId, {}});
    }
    if (const EventPtr root = data->eventById(m_threadRootId)) {
        items.append({Item::Timeline, root->rowId, {}});
    }
    return items;
}

void TimelineModel::refreshThread()
{
    const QList<Item> fresh = threadItems();
    const QList<Item> current = m_items.mid(m_frontCount);
    auto same = [](const QList<Item> &a, const QList<Item> &b) {
        if (a.size() != b.size()) {
            return false;
        }
        for (qsizetype i = 0; i < a.size(); ++i) {
            if (a[i].rowId != b[i].rowId) {
                return false;
            }
        }
        return true;
    };
    if (fresh.size() >= current.size() && same(fresh.mid(fresh.size() - current.size()), current)) {
        // Newer messages.
        const int added = int(fresh.size() - current.size());
        if (added > 0) {
            markFresh(fresh.mid(0, added));
            beginInsertRows({}, m_frontCount, m_frontCount + added - 1);
            for (int i = 0; i < added; ++i) {
                m_items.insert(m_frontCount + i, fresh[i]);
            }
            endInsertRows();
            fetchReplyTargets(m_frontCount, added);
        }
    } else if (fresh.size() > current.size() && same(fresh.mid(0, current.size()), current)) {
        // Older messages (or the root arriving).
        const int at = int(m_items.size());
        const QList<Item> older = fresh.mid(current.size());
        beginInsertRows({}, at, at + int(older.size()) - 1);
        m_items += older;
        endInsertRows();
        if (at > 0) {
            Q_EMIT dataChanged(index(at - 1), index(at - 1), {ShowHeaderRole, DayLabelRole});
        }
        fetchReplyTargets(at, int(older.size()));
    } else {
        beginResetModel();
        m_items = m_items.mid(0, m_frontCount) + fresh;
        endResetModel();
        fetchReplyTargets(0, int(m_items.size()));
    }
    updateReceipts();
}

void TimelineModel::loadThreadPage()
{
    if (!m_account || m_paginating || !m_threadHasMore || !room()) {
        return;
    }
    m_paginating = true;
    Q_EMIT loadingChanged();
    QJsonObject params{{u"room_id"_s, m_roomId}, {u"thread_root"_s, m_threadRootId}, {u"direction"_s, u"b"_s}, {u"limit"_s, PageSize}};
    if (!m_threadNextBatch.isEmpty()) {
        params.insert(u"since"_s, m_threadNextBatch);
    }
    const QString roomId = m_roomId;
    const QString rootId = m_threadRootId;
    m_account->exec()->exec(u"paginate_manual"_s, params, ExecMode::Read, this, [this, roomId, rootId](const ExecResult &result) {
        if (roomId != m_roomId || rootId != m_threadRootId) {
            return;
        }
        m_paginating = false;
        if (!result.ok()) {
            setError(i18nc("@info", "Could not load the thread: %1", result.message));
            m_threadHasMore = false;
            Q_EMIT loadingChanged();
            return;
        }
        setError({});
        const QJsonObject page = result.data.toObject();
        QList<Event> related;
        for (const QJsonValue &value : page.value(u"related_events"_s).toArray()) {
            related.append(Event::fromJson(value.toObject()));
        }
        store()->mergeEvents(roomId, related);
        QList<Event> events;
        for (const QJsonValue &value : page.value(u"events"_s).toArray()) {
            events.append(Event::fromJson(value.toObject()));
        }
        for (qint64 rowId : store()->mergeEvents(roomId, events)) {
            m_threadRowIds.insert(rowId);
        }
        m_threadNextBatch = page.value(u"next_batch"_s).toString();
        m_threadHasMore = !m_threadNextBatch.isEmpty();
        refreshThread();
        Q_EMIT loadingChanged();
    });
}

void TimelineModel::countThreads()
{
    m_threadCounts.clear();
    const RoomData *data = room();
    if (!data || isThreadMode()) {
        return;
    }
    for (const TimelineRow &row : data->timeline) {
        const EventPtr event = data->event(row.eventRowId);
        if (!event || !event->redactedBy.isEmpty()) {
            continue;
        }
        const QJsonObject content = event->decryptedType.isEmpty() ? event->content : event->decrypted;
        const QJsonObject relatesTo = content.value(u"m.relates_to"_s).toObject();
        if (relatesTo.value(u"rel_type"_s).toString() == u"m.thread"_s) {
            m_threadCounts[relatesTo.value(u"event_id"_s).toString()]++;
        }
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
    if (isListMode()) {
        return false;
    }
    if (isThreadMode()) {
        return m_threadHasMore;
    }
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
    m_connections << connect(m_account->preferences(), &Preferences::changed, this, [this](const QString &roomId) {
        if (roomId.isEmpty() || roomId == m_roomId) {
            updatePreferences(true);
        }
    });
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
            // Edited or deleted messages shown outside the timeline (pins) may have changed.
            ++m_fetchRevision;
            Q_EMIT eventFetched();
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
        if (roomId != m_roomId) {
            return;
        }
        // Power levels and pins may only now be known.
        Q_EMIT roomChanged();
    });
    m_connections << connect(s, &AccountStore::membersChanged, this, [this](const QString &roomId, const QStringList &userIds) {
        if (roomId == m_roomId) {
            refreshMembers(QSet<QString>(userIds.cbegin(), userIds.cend()));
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

QStringList TimelineModel::pinnedEventIds() const
{
    QStringList ids;
    if (const RoomData *data = room()) {
        if (const EventPtr pins = data->stateEvent(u"m.room.pinned_events"_s)) {
            for (const QJsonValue &id : pins->content.value(u"pinned"_s).toArray()) {
                if (id.isString() && !ids.contains(id.toString())) {
                    ids << id.toString();
                }
            }
        }
    }
    return ids;
}

bool TimelineModel::canPin() const
{
    const RoomData *data = room();
    return data && m_account && canSendState(*data, m_account->userId(), u"m.room.pinned_events"_s);
}

void TimelineModel::setPinned(const QString &eventId, bool pinned)
{
    if (!m_account || eventId.isEmpty()) {
        return;
    }
    QStringList ids = pinnedEventIds();
    if (pinned == ids.contains(eventId)) {
        return;
    }
    if (pinned) {
        ids << eventId;
    } else {
        ids.removeAll(eventId);
    }
    QJsonObject content;
    if (const RoomData *data = room()) {
        if (const EventPtr pins = data->stateEvent(u"m.room.pinned_events"_s)) {
            content = pins->content;
        }
    }
    content.insert(u"pinned"_s, QJsonArray::fromStringList(ids));
    const QJsonObject params{
        {u"room_id"_s, m_roomId},
        {u"type"_s, u"m.room.pinned_events"_s},
        {u"state_key"_s, QString()},
        {u"content"_s, content},
    };
    m_account->exec()->exec(u"set_state"_s, params, ExecMode::Write, this, [this](const ExecResult &result) {
        if (!result.ok()) {
            Q_EMIT commandReply(result.message.isEmpty() ? result.errcode : result.message, true);
        }
    });
}

QString TimelineModel::messagePreview(const QString &eventId)
{
    const RoomData *data = room();
    if (data && !data->eventById(eventId)) {
        requestEvent(eventId);
    }
    return replyText(eventId);
}

QString TimelineModel::originalText(const QString &eventId) const
{
    const RoomData *data = room();
    const EventPtr event = data ? data->eventById(eventId) : nullptr;
    return event ? event->effectiveContent().value(u"body"_s).toString() : QString();
}

QString TimelineModel::messageSender(const QString &eventId) const
{
    const RoomData *data = room();
    const EventPtr event = data ? data->eventById(eventId) : nullptr;
    return event ? senderName(event->sender) : QString();
}

QString TimelineModel::inlineImages(const QString &html) const
{
    return m_account->inlineImages(html, m_prefs.value(u"show_inline_images"_s, true).toBool());
}

QString TimelineModel::richText(const QString &html) const
{
    return inlineImages(markPills(html, [this](const MatrixUri &uri) -> QString {
        if (uri.isUser()) {
            return senderName(uri.identifier);
        }
        const QString roomId = m_account->resolveLink(uri.identifier).value(u"joinedRoomId"_s).toString();
        const QString name = roomId.isEmpty() ? uri.isRoomAlias() ? uri.identifier : QString() : store()->roomDisplayName(roomId);
        if (uri.eventId.isEmpty() || name.isEmpty()) {
            return name;
        }
        return i18nc("@info a link to a message; %1 is a room's name", "Message in %1", name);
    }));
}

void TimelineModel::updatePreferences(bool reloadIfNeeded)
{
    Preferences *prefs = m_account ? m_account->preferences() : nullptr;
    if (!prefs) {
        return;
    }
    const TimelineFilter filter{
        prefs->boolValue(u"show_redacted_events"_s, m_roomId),
        prefs->boolValue(u"show_membership_events"_s, m_roomId),
        prefs->boolValue(u"show_profile_changes"_s, m_roomId),
        prefs->boolValue(u"show_hidden_events"_s, m_roomId),
    };
    const bool filterChanged = filter.redacted != m_filter.redacted || filter.membership != m_filter.membership
        || filter.profileChanges != m_filter.profileChanges || filter.hidden != m_filter.hidden;
    m_filter = filter;
    QVariantMap values;
    for (const char *key : {"display_read_receipts", "show_media_previews", "autoplay_gifs", "show_inline_images", "render_url_previews",
                            "show_date_separators", "max_image_width", "ctrl_enter_send", "show_room_emoji_packs",
                            "send_bundled_url_previews", "map_provider", "leaflet_tile_template"}) {
        values.insert(QLatin1String(key), prefs->get(QLatin1String(key), m_roomId));
    }
    if (values != m_prefs) {
        const bool rowsChange = values.value(u"display_read_receipts"_s) != m_prefs.value(u"display_read_receipts"_s)
            || values.value(u"show_date_separators"_s) != m_prefs.value(u"show_date_separators"_s)
            || values.value(u"show_inline_images"_s) != m_prefs.value(u"show_inline_images"_s);
        m_prefs = values;
        Q_EMIT prefsChanged();
        if (rowsChange && !m_items.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1), {ReadByRole, DayLabelRole, TextRole});
        }
    }
    if (filterChanged && reloadIfNeeded) {
        reload();
    }
}

void TimelineModel::reload()
{
    updatePreferences(false);
    beginResetModel();
    m_items.clear();
    m_frontCount = 0;
    m_contentCache.clear();
    m_requestedEvents.clear();
    m_error.clear();
    m_lastMarkedRead = 0;
    connectStore();
    m_roomLoaded = room() != nullptr;
    m_threadRowIds.clear();
    m_threadNextBatch.clear();
    m_threadHasMore = true;
    if (const RoomData *data = room()) {
        QList<Item> timeline;
        if (isListMode()) {
            timeline = listItems();
        } else if (isThreadMode()) {
            timeline = threadItems();
        } else {
            timeline = timelineItems(data->timeline);
            std::reverse(timeline.begin(), timeline.end());
        }
        m_items = isListMode() ? QList<Item>() : frontItems();
        m_frontCount = int(m_items.size());
        m_items += timeline;
    }
    countThreads();
    m_readBy.clear();
    m_readAt.clear();
    m_freshRowIds.clear();
    m_unreadMarkerRowId = 0;
    m_unreadAtOpen = room() && !isThreadMode() && !isListMode() ? room()->meta.unreadMessages : 0;
    m_unreadCount = qMax(0, m_unreadAtOpen);
    endResetModel();
    Q_EMIT unreadMarkerChanged();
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
    if (isListMode()) {
        if (!m_contextEventId.isEmpty()) {
            loadContext();
        }
        for (const QString &id : std::as_const(m_eventIds)) {
            if (!room()->eventById(id)) {
                requestEvent(id);
            }
        }
    } else if (isThreadMode()) {
        if (!room()->eventById(m_threadRootId)) {
            requestEvent(m_threadRootId);
        }
        loadThreadPage();
    } else if (m_items.size() - m_frontCount < MinimumItems) {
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
        if (event && isShownInTimeline(*event, m_filter)) {
            items.append({Item::Timeline, row.eventRowId, {}});
        }
    }
    return items;
}

QList<TimelineModel::Item> TimelineModel::frontItems() const
{
    QList<Item> items;
    const RoomData *data = room();
    if (!data || !m_account || isListMode()) {
        return items;
    }
    // Newest first: messages gomuks has not accepted yet are the newest of all.
    const QList<OutboxEntry> queued = m_account->outbox()->entries(m_roomId);
    for (auto it = queued.crbegin(); it != queued.crend(); ++it) {
        const QJsonObject relatesTo = it->params.value(u"relates_to"_s).toObject();
        const bool edit = relatesTo.value(u"rel_type"_s).toString() == u"m.replace"_s;
        const bool ofThisThread = relatesTo.value(u"rel_type"_s).toString() == u"m.thread"_s && relatesTo.value(u"event_id"_s).toString() == m_threadRootId;
        if (it->command == u"send_message"_s && !edit && (!isThreadMode() || ofThisThread)) {
            items.append({Item::Queued, 0, it->localId});
        }
    }
    for (auto it = data->pendingRowIds.crbegin(); it != data->pendingRowIds.crend(); ++it) {
        const EventPtr event = data->event(*it);
        if (event && isShownInTimeline(*event, m_filter) && (!isThreadMode() || inThread(*event))) {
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

bool TimelineModel::takeFresh(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return false;
    }
    return m_freshRowIds.remove(m_items[row].rowId);
}

void TimelineModel::markFresh(const QList<Item> &items)
{
    for (const Item &item : items) {
        const EventPtr event = eventFor(item);
        if (event && m_account && event->sender != m_account->userId()) {
            m_freshRowIds.insert(item.rowId);
        }
    }
}

void TimelineModel::appendNewer(const QList<TimelineRow> &rows)
{
    if (isListMode()) {
        return;
    }
    if (isThreadMode()) {
        refreshThread();
        return;
    }
    if (const RoomData *data = room()) {
        QSet<QString> roots;
        for (const TimelineRow &row : rows) {
            const EventPtr event = data->event(row.eventRowId);
            const QJsonObject content = event ? (event->decryptedType.isEmpty() ? event->content : event->decrypted) : QJsonObject();
            const QJsonObject relatesTo = content.value(u"m.relates_to"_s).toObject();
            if (relatesTo.value(u"rel_type"_s).toString() == u"m.thread"_s) {
                roots.insert(relatesTo.value(u"event_id"_s).toString());
            }
        }
        if (!roots.isEmpty()) {
            countThreads();
            for (int i = 0; i < m_items.size(); ++i) {
                const EventPtr event = eventFor(m_items[i]);
                if (event && roots.contains(event->eventId)) {
                    Q_EMIT dataChanged(index(i), index(i), {ThreadRepliesRole});
                }
            }
        }
    }
    QList<Item> items = timelineItems(rows);
    if (items.isEmpty()) {
        return;
    }
    std::reverse(items.begin(), items.end());
    markFresh(items);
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
    if (isThreadMode() || isListMode()) {
        return;
    }
    countThreads();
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
            // A reply target or thread root that has just arrived.
            const DisplayContent &display = content(item);
            for (const QString &target : {display.replyToEventId, display.threadRootEventId}) {
                if (!target.isEmpty()) {
                    const qint64 targetRow = data->rowIdByEventId.value(target);
                    changed = changed || (targetRow != 0 && updated.contains(targetRow));
                }
            }
        }
        if (!changed) {
            continue;
        }
        const EventPtr event = data->event(item.rowId);
        if (item.source == Item::Timeline && event && !isShownInTimeline(*event, m_filter)) {
            // e.g. decrypted into a reaction or an edit.
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
            continue;
        }
        Q_EMIT dataChanged(index(i), index(i));
        // Decrypted or edited: it may show others now.
        fetchReplyTargets(i, 1);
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
    QHash<QString, qint64> readAt;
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
                    readAt.insert(receipt.userId, receipt.timestamp);
                }
                break;
            }
        }
    }
    QSet<qint64> changed;
    for (auto it = readBy.cbegin(); it != readBy.cend(); ++it) {
        if (m_readBy.value(it.key()) != it.value()) {
            changed.insert(it.key());
        } else {
            for (const QString &userId : it.value()) {
                if (m_readAt.value(userId) != readAt.value(userId)) {
                    changed.insert(it.key());
                    break;
                }
            }
        }
    }
    for (auto it = m_readBy.cbegin(); it != m_readBy.cend(); ++it) {
        if (!readBy.contains(it.key())) {
            changed.insert(it.key());
        }
    }
    m_readBy = readBy;
    m_readAt = readAt;
    QStringList readers;
    for (const QStringList &users : std::as_const(readBy)) {
        readers += users;
    }
    m_account->requestMembers(m_roomId, readers);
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
            Q_EMIT unreadMarkerChanged();
            return;
        }
        if (event->sender != m_account->userId()) {
            ++counted;
        }
    }
    // Not enough history loaded yet: placed when older messages arrive.
}

int TimelineModel::unreadMarkerRow() const
{
    if (m_unreadMarkerRowId == 0) {
        return -1;
    }
    for (int i = m_frontCount; i < m_items.size(); ++i) {
        if (m_items[i].source == Item::Timeline && m_items[i].rowId == m_unreadMarkerRowId) {
            return i;
        }
    }
    return -1;
}

void TimelineModel::loadMore()
{
    if (isListMode()) {
        return;
    }
    if (isThreadMode()) {
        loadThreadPage();
        return;
    }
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
    // Members aside: those on screen come one by one (requestMembers), the whole list only
    // where it is shown.
    const QJsonObject params{{u"room_id"_s, m_roomId}};
    const QString roomId = m_roomId;
    m_account->exec()->exec(u"get_room_state"_s, params, ExecMode::Read, this, [this, roomId](const ExecResult &result) {
        if (result.ok() && store()) {
            store()->applyRoomState(roomId, result.data.toArray(), false);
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
    QStringList users;
    for (int i = first; i < first + count && i < m_items.size(); ++i) {
        if (m_items[i].source == Item::Queued) {
            continue;
        }
        if (const EventPtr event = eventFor(m_items[i])) {
            users << event->sender;
            if (event->type == u"m.room.member"_s && event->hasStateKey) {
                users << event->stateKey;
            }
        }
        const DisplayContent &display = content(m_items[i]);
        users << unnamedMentions(display.html);
        for (const QString &target : {display.replyToEventId, isThreadMode() ? QString() : display.threadRootEventId}) {
            if (target.isEmpty()) {
                continue;
            }
            if (const EventPtr targetEvent = data->eventById(target)) {
                users << targetEvent->sender;
            } else {
                requestEvent(target);
            }
        }
    }
    // Their names and avatars in this room.
    m_account->requestMembers(m_roomId, users);
}

void TimelineModel::refreshMembers(const QSet<QString> &userIds)
{
    const RoomData *data = room();
    if (!data) {
        return;
    }
    // Only the rows that show one of them: as sender, member event target, replied-to sender,
    // mentioned or reader.
    for (int i = 0; i < m_items.size(); ++i) {
        const Item &item = m_items[i];
        if (item.source == Item::Queued) {
            continue;
        }
        QList<int> roles;
        if (const EventPtr event = eventFor(item)) {
            if (userIds.contains(event->sender) || (event->hasStateKey && userIds.contains(event->stateKey))) {
                roles << SenderNameRole << SenderAvatarRole << TextRole;
            }
        }
        const QStringList mentioned = unnamedMentions(content(item).html);
        if (!roles.contains(TextRole) && std::any_of(mentioned.cbegin(), mentioned.cend(), [&](const QString &user) {
                return userIds.contains(user);
            })) {
            roles << TextRole;
        }
        const QString replyTo = content(item).replyToEventId;
        if (!replyTo.isEmpty()) {
            if (const EventPtr target = data->eventById(replyTo); target && userIds.contains(target->sender)) {
                roles << ReplySenderNameRole;
            }
        }
        if (item.source == Item::Timeline) {
            for (const QString &reader : m_readBy.value(item.rowId)) {
                if (userIds.contains(reader)) {
                    roles << ReadByRole;
                    break;
                }
            }
        }
        if (!roles.isEmpty()) {
            Q_EMIT dataChanged(index(i), index(i), roles);
        }
    }
}

void TimelineModel::requestEvent(const QString &eventId)
{
    if (!m_account || m_requestedEvents.contains(eventId)) {
        return;
    }
    m_requestedEvents.insert(eventId);
    const QString roomId = m_roomId;
    m_account->exec()->exec(u"get_event"_s,
                            QJsonObject{{u"room_id"_s, roomId}, {u"event_id"_s, eventId}},
                            ExecMode::Read,
                            this,
                            [this, roomId, eventId](const ExecResult &result) {
                                if (!result.ok() || !store() || roomId != m_roomId) {
                                    return;
                                }
                                store()->mergeEvents(roomId, {Event::fromJson(result.data.toObject())});
                                if (isThreadMode() && eventId == m_threadRootId) {
                                    refreshThread();
                                } else if (isListMode() && m_eventIds.contains(eventId)) {
                                    refreshList();
                                }
                                ++m_fetchRevision;
                                Q_EMIT eventFetched();
                            });
}

void TimelineModel::sendText(const QString &text, const QString &replyToEventId, const QStringList &mentions, const QVariantList &previews)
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
    if (isThreadMode()) {
        // In a thread, a reply to its latest message is only a fallback for clients without threads.
        QString latest = m_threadRootId;
        for (int i = m_frontCount; i < m_items.size(); ++i) {
            if (const EventPtr event = eventFor(m_items[i]); event && event->eventId.startsWith(u'$')) {
                latest = event->eventId;
                break;
            }
        }
        params.insert(u"relates_to"_s,
                      QJsonObject{{u"rel_type"_s, u"m.thread"_s},
                                  {u"event_id"_s, m_threadRootId},
                                  {u"is_falling_back"_s, replyToEventId.isEmpty()},
                                  {u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId.isEmpty() ? latest : replyToEventId}}}});
    }
    if (!replyToEventId.isEmpty() && !isThreadMode()) {
        params.insert(u"relates_to"_s, QJsonObject{{u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId}}}});
    }
    if (!replyToEventId.isEmpty()) {
        // Mention the author of the message being replied to, as other clients do.
        if (const RoomData *data = room()) {
            if (const EventPtr target = data->eventById(replyToEventId); target && target->sender != m_account->userId() && !userIds.contains(target->sender)) {
                userIds.append(target->sender);
                params.insert(u"mentions"_s, QJsonObject{{u"user_ids"_s, userIds}, {u"room"_s, mentionsRoom}});
            }
        }
    }
    if (!previews.isEmpty()) {
        params.insert(u"url_previews"_s, QJsonArray::fromVariantList(previews));
    }
    m_account->outbox()->enqueue(m_roomId, u"send_message"_s, params);
}

void TimelineModel::sendCommand(const QString &text, const QVariantMap &command, const QString &replyToEventId)
{
    if (!m_account) {
        return;
    }
    const QString source = command.value(u"source"_s).toString();
    QJsonObject params{
        {u"room_id"_s, m_roomId},
        {u"text"_s, QString()},
        {u"base_content"_s,
         QJsonObject{
             {u"msgtype"_s, u"m.text"_s},
             {u"body"_s, text},
             {u"org.matrix.msc4391.command"_s,
              QJsonObject{{u"command"_s, command.value(u"command"_s).toString()},
                          {u"arguments"_s, QJsonObject::fromVariantMap(command.value(u"arguments"_s).toMap())}}},
         }},
        // The command goes to its bot alone.
        {u"mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray{source}}, {u"room"_s, false}}},
    };
    if (!replyToEventId.isEmpty()) {
        params.insert(u"relates_to"_s, QJsonObject{{u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId}}}});
    } else if (isThreadMode()) {
        params.insert(u"relates_to"_s,
                      QJsonObject{{u"rel_type"_s, u"m.thread"_s},
                                  {u"event_id"_s, m_threadRootId},
                                  {u"is_falling_back"_s, true},
                                  {u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, m_threadRootId}}}});
    }
    if (source != u"@gomuks"_s) {
        m_account->outbox()->enqueue(m_roomId, u"send_message"_s, params);
        return;
    }
    // gomuks runs it and answers with a made-up event that only exists in this answer.
    m_account->exec()->exec(u"send_message"_s, params, ExecMode::Write, this, [this](const ExecResult &result) {
        if (!result.ok()) {
            Q_EMIT commandReply(result.message.isEmpty() ? result.errcode : result.message, true);
            return;
        }
        const QJsonObject event = result.data.toObject();
        const QString html = event.value(u"local_content"_s).toObject().value(u"sanitized_html"_s).toString();
        if (!html.isEmpty()) {
            Q_EMIT commandReply(html, false);
        }
    });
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

void TimelineModel::react(const QString &eventId, const QString &key, const QString &shortcode)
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
    QJsonObject content{
        {u"m.relates_to"_s, QJsonObject{{u"rel_type"_s, u"m.annotation"_s}, {u"event_id"_s, eventId}, {u"key"_s, key}}},
    };
    if (key.startsWith(u"mxc://"_s) && !shortcode.isEmpty()) {
        content.insert(u"com.beeper.reaction.shortcode"_s, QString(u':' + shortcode + u':'));
    }
    m_account->outbox()->enqueue(m_roomId, u"send_event"_s, QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"m.reaction"_s}, {u"content"_s, content}});
}

void TimelineModel::votePoll(const QString &pollEventId, const QStringList &answerIds)
{
    if (!m_account || pollEventId.isEmpty()) {
        return;
    }
    const QJsonObject content{
        {u"m.relates_to"_s, QJsonObject{{u"rel_type"_s, u"m.reference"_s}, {u"event_id"_s, pollEventId}}},
        {u"org.matrix.msc3381.poll.response"_s, QJsonObject{{u"answers"_s, QJsonArray::fromStringList(answerIds)}}},
    };
    m_account->outbox()->enqueue(m_roomId,
                                 u"send_event"_s,
                                 QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"org.matrix.msc3381.poll.response"_s}, {u"content"_s, content}});
}

void TimelineModel::sendPoll(const QString &question, const QStringList &answers, int maxSelections, bool disclosed)
{
    if (!m_account || question.trimmed().isEmpty() || answers.size() < 2) {
        return;
    }
    QJsonArray answerList;
    QString fallback = question.trimmed();
    for (qsizetype i = 0; i < answers.size(); ++i) {
        const QString text = answers.at(i).trimmed();
        answerList.append(QJsonObject{{u"id"_s, QString::number(i + 1)}, {u"org.matrix.msc1767.text"_s, text}});
        fallback += u"\n"_s + QString::number(i + 1) + u". "_s + text;
    }
    const QJsonObject content{
        {u"org.matrix.msc3381.poll.start"_s,
         QJsonObject{
             {u"kind"_s, disclosed ? u"org.matrix.msc3381.poll.disclosed"_s : u"org.matrix.msc3381.poll.undisclosed"_s},
             {u"max_selections"_s, qBound(1, maxSelections, int(answers.size()))},
             {u"question"_s, QJsonObject{{u"org.matrix.msc1767.text"_s, question.trimmed()}}},
             {u"answers"_s, answerList},
         }},
        {u"org.matrix.msc1767.text"_s, fallback},
    };
    m_account->outbox()->enqueue(m_roomId,
                                 u"send_event"_s,
                                 QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"org.matrix.msc3381.poll.start"_s}, {u"content"_s, content}});
}

void TimelineModel::endPoll(const QString &pollEventId)
{
    if (!m_account || pollEventId.isEmpty()) {
        return;
    }
    const QJsonObject content{
        {u"m.relates_to"_s, QJsonObject{{u"rel_type"_s, u"m.reference"_s}, {u"event_id"_s, pollEventId}}},
        {u"org.matrix.msc3381.poll.end"_s, QJsonObject()},
        {u"org.matrix.msc1767.text"_s, u"Ended the poll"_s},
    };
    m_account->outbox()->enqueue(m_roomId,
                                 u"send_event"_s,
                                 QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"org.matrix.msc3381.poll.end"_s}, {u"content"_s, content}});
}

void TimelineModel::sendSticker(const QVariantMap &sticker, const QString &replyToEventId)
{
    const QString mxc = sticker.value(u"mxc"_s).toString();
    if (!m_account || !mxc.startsWith(u"mxc://"_s)) {
        return;
    }
    QJsonObject content{
        {u"body"_s, sticker.value(u"body"_s).toString()},
        {u"url"_s, mxc},
        {u"info"_s, QJsonObject::fromVariantMap(sticker.value(u"info"_s).toMap())},
    };
    QJsonObject relatesTo;
    if (isThreadMode()) {
        relatesTo = QJsonObject{{u"rel_type"_s, u"m.thread"_s},
                                {u"event_id"_s, m_threadRootId},
                                {u"is_falling_back"_s, replyToEventId.isEmpty()},
                                {u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId.isEmpty() ? m_threadRootId : replyToEventId}}}};
    } else if (!replyToEventId.isEmpty()) {
        relatesTo = QJsonObject{{u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyToEventId}}}};
    }
    if (!relatesTo.isEmpty()) {
        content.insert(u"m.relates_to"_s, relatesTo);
    }
    m_account->outbox()->enqueue(m_roomId, u"send_event"_s, QJsonObject{{u"room_id"_s, m_roomId}, {u"type"_s, u"m.sticker"_s}, {u"content"_s, content}});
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

void TimelineModel::viewRedacted(const QString &eventId, bool view)
{
    const RoomData *data = room();
    const EventPtr event = data ? data->eventById(eventId) : nullptr;
    if (!event || !m_account) {
        return;
    }
    if (!view || !event->content.isEmpty() || !event->decrypted.isEmpty()) {
        store()->setViewingRedacted(m_roomId, event->rowId, view);
        return;
    }
    const QString roomId = m_roomId;
    m_account->exec()->exec(u"get_event"_s,
                            QJsonObject{{u"room_id"_s, roomId}, {u"event_id"_s, eventId}, {u"unredact"_s, true}},
                            ExecMode::Read,
                            this,
                            [this, roomId](const ExecResult &result) {
                                if (!store()) {
                                    return;
                                }
                                if (!result.ok()) {
                                    setError(i18nc("@info", "Could not get the deleted content: %1", result.message));
                                } else if (!store()->restoreRedactedContent(roomId, Event::fromJson(result.data.toObject()))) {
                                    setError(i18nc("@info", "The deleted content is no longer available."));
                                }
                            });
}

void TimelineModel::markRead()
{
    const RoomData *data = room();
    // Thread receipts are for later; the room is marked read from its main timeline.
    if (!data || !m_account || isThreadMode() || isListMode()) {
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

void TimelineModel::pressButton(const QString &eventId, const QString &buttonId, const QVariantMap &arguments)
{
    const RoomData *data = room();
    const EventPtr event = data ? data->eventById(eventId) : nullptr;
    if (!event || !m_account) {
        return;
    }
    const DisplayContent display = resolveContent(*data, *event);
    for (const MessageButton &button : buttonsOf(display.content, m_account->userId())) {
        if (button.id != buttonId || button.action != MessageButton::Action::Command) {
            continue;
        }
        const QString thread = isThreadMode() ? m_threadRootId : display.threadRootEventId;
        const ButtonPress press = buttonPress(m_roomId, eventId, event->sender, button, QJsonObject::fromVariantMap(arguments), thread);
        if (press.command == u"send_message"_s) {
            // Like any message: through the outbox, shown while it's on its way.
            m_account->outbox()->enqueue(m_roomId, press.command, press.params);
        } else {
            m_account->exec()->exec(press.command, press.params, ExecMode::Write, this, [this](const ExecResult &result) {
                if (!result.ok()) {
                    Q_EMIT buttonPressFailed(result.message.isEmpty() ? result.errcode : result.message);
                }
            });
        }
        return;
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

QString TimelineModel::hiddenText(const Event &event) const
{
    // Like gomuks web: just the type (and what it relates to, for edits and reactions).
    QString type = event.effectiveType();
    if (event.relationType == u"m.replace"_s) {
        type += u" (edit)"_s;
    } else if (type == u"m.reaction"_s) {
        const QString key = event.effectiveContent().value(u"m.relates_to"_s).toObject().value(u"key"_s).toString();
        if (!key.isEmpty()) {
            type += u" "_s + key;
        }
    }
    return i18nc("@info hidden event: sender, its type", "%1: %2", senderName(event.sender), type);
}

QUrl TimelineModel::senderAvatar(const QString &userId) const
{
    const RoomData *data = room();
    if (!data || !m_account) {
        return {};
    }
    const QString mxc = data->memberProfile(userId).value(u"avatar_url"_s).toString();
    return mxc.isEmpty() ? QUrl() : m_account->mediaImageUrl(mxc);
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
    case ItemKind::Gallery:
        return display.caption.isEmpty() ? i18ncp("@info", "%1 picture", "%1 pictures", display.galleryItems.size()) : display.caption;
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

namespace
{
/** MSC4144: the profile a message is sent as (bridges, bots speaking for others), if valid. */
QJsonObject perMessageProfile(const Event *event)
{
    if (!event) {
        return {};
    }
    const QString type = event->effectiveType();
    if (type != u"m.room.message"_s && type != u"m.sticker"_s) {
        return {};
    }
    const QJsonValue value = event->effectiveContent().value(u"com.beeper.per_message_profile"_s);
    const QJsonObject profile = value.toObject();
    for (const char *key : {"id", "displayname", "avatar_url"}) {
        const QJsonValue field = profile.value(QLatin1String(key));
        if (!field.isUndefined() && !field.isString()) {
            return {};
        }
    }
    return profile;
}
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
    case SenderNameRole: {
        const QString name = perMessageProfile(event.get()).value(u"displayname"_s).toString();
        return name.isEmpty() ? senderName(sender) : name;
    }
    case SenderAvatarRole: {
        const QJsonObject profile = perMessageProfile(event.get());
        if (!profile.isEmpty()) {
            return m_account->mediaUrl(profile.value(u"avatar_url"_s).toString(), false, true);
        }
        return senderAvatar(sender);
    }
    case ViaSenderRole:
        return perMessageProfile(event.get()).isEmpty() ? QString() : senderName(sender);
    case SenderColorRole: {
        int sum = 0;
        const QString profileId = perMessageProfile(event.get()).value(u"id"_s).toString();
        for (const QChar c : profileId.isEmpty() ? sender : profileId) {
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
        if (display.kind == ItemKind::Hidden && event) {
            return hiddenText(*event).toHtmlEscaped();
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
        case ItemKind::Gallery:
        case ItemKind::Poll:
        case ItemKind::Location:
            // Only a caption; the file name is shown with the attachment.
            if (display.caption.isEmpty()) {
                return QString();
            }
            return display.html.isEmpty() ? plainToRich(display.caption) : richText(display.html);
        default:
            break;
        }
        if (!display.html.isEmpty()) {
            return richText(display.html);
        }
        return plainToRich(display.body);
    }
    case PlainTextRole: {
        const DisplayContent &display = content(item);
        if (display.kind == ItemKind::State && event) {
            return stateText(*event);
        }
        if (display.kind == ItemKind::Hidden && event) {
            return hiddenText(*event);
        }
        return display.body;
    }
    case BigEmojiRole:
        return content(item).bigEmoji;
    case EditedRole:
        return content(item).edited;
    case RedactedRole:
        return event && !event->redactedBy.isEmpty();
    case ViewingRedactedRole:
        return content(item).redacted;
    case RedactionInfoRole: {
        if (!event || event->redactedBy.isEmpty()) {
            return QString();
        }
        // The redaction itself, or its copy gomuks puts in the deleted event.
        QString by;
        QString reason;
        if (const RoomData *data = room(); const EventPtr redaction = data ? data->eventById(event->redactedBy) : nullptr) {
            by = redaction->sender;
            reason = redaction->content.value(u"reason"_s).toString();
        } else {
            const QJsonObject because = event->unsignedData.value(u"redacted_because"_s).toObject();
            by = because.value(u"sender"_s).toString();
            reason = because.value(u"content"_s).toObject().value(u"reason"_s).toString();
        }
        if (by.isEmpty()) {
            return reason.isEmpty() ? i18nc("@info", "Deleted") : i18nc("@info", "Deleted: %1", reason);
        }
        const QString name = by == event->sender ? i18nc("@info deleted by the sender", "the sender") : senderName(by);
        return reason.isEmpty() ? i18nc("@info", "Deleted by %1", name) : i18nc("@info", "Deleted by %1: %2", name, reason);
    }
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
            return role == ShowHeaderRole ? QVariant(true)
                                          : QVariant(hasMoreHistory() || !m_prefs.value(u"show_date_separators"_s, true).toBool() ? QString() : dayLabel(date));
        }
        const Item &olderItem = m_items[older];
        const EventPtr olderEvent = eventFor(olderItem);
        const qint64 olderTs = olderEvent ? olderEvent->timestamp : timestamp;
        const QDate olderDate = QDateTime::fromMSecsSinceEpoch(olderTs).date();
        if (role == DayLabelRole) {
            return olderDate != date && m_prefs.value(u"show_date_separators"_s, true).toBool() ? dayLabel(date) : QString();
        }
        const QString olderSender = olderEvent ? olderEvent->sender : m_account->userId();
        const ItemKind olderKind = content(olderItem).kind;
        const bool otherProfile = perMessageProfile(olderEvent.get()).value(u"id"_s) != perMessageProfile(event.get()).value(u"id"_s);
        return olderSender != sender || otherProfile || olderDate != date || timestamp - olderTs > GroupGapMs || olderKind == ItemKind::State
            || olderKind == ItemKind::Hidden || content(item).kind == ItemKind::State || content(item).kind == ItemKind::Hidden;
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
        if (item.source != Item::Timeline || !m_prefs.value(u"display_read_receipts"_s, true).toBool()) {
            return users;
        }
        for (const QString &userId : m_readBy.value(item.rowId)) {
            users.append(QVariantMap{{u"userId"_s, userId},
                                     {u"name"_s, senderName(userId)},
                                     {u"avatar"_s, senderAvatar(userId)},
                                     {u"timestamp"_s, m_readAt.value(userId)}});
        }
        return users;
    }
    case ButtonsRole: {
        QVariantList list;
        if (item.source != Item::Timeline || !m_account) {
            return list;
        }
        static const char *const actions[] = {"link", "copy", "command", "unsupported"};
        for (const MessageButton &button : buttonsOf(content(item).content, m_account->userId())) {
            list.append(QVariantMap{
                {u"id"_s, button.id},
                {u"label"_s, button.label},
                {u"name"_s, button.name()},
                {u"emoji"_s, button.emoji},
                {u"imageUrl"_s, button.imageMxc.isEmpty() ? QUrl() : m_account->mediaUrl(button.imageMxc, button.imageEncrypted)},
                {u"style"_s, button.style},
                {u"row"_s, button.row},
                {u"action"_s, QString::fromLatin1(actions[int(button.action)])},
                {u"target"_s, button.target},
                {u"parameters"_s, button.parameters.toVariantList()},
                {u"forMe"_s, button.forMe},
            });
        }
        return list;
    }
    case ThreadRootRole:
        return isThreadMode() ? QString() : content(item).threadRootEventId;
    case ThreadRootTextRole: {
        const QString root = isThreadMode() ? QString() : content(item).threadRootEventId;
        if (root.isEmpty()) {
            return QString();
        }
        const RoomData *data = room();
        const EventPtr rootEvent = data ? data->eventById(root) : nullptr;
        return rootEvent ? senderName(rootEvent->sender) + u": "_s + replyText(root) : replyText(root);
    }
    case ThreadRepliesRole: {
        const EventPtr event = isThreadMode() ? nullptr : eventFor(item);
        if (!event) {
            return 0;
        }
        const int bundled = event->unsignedData.value(u"m.relations"_s).toObject().value(u"m.thread"_s).toObject().value(u"count"_s).toInt();
        return std::max(bundled, m_threadCounts.value(event->eventId));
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
    case MediaWarningRole:
        return content(item).media.warning;
    case MediaWarningTextRole:
        return content(item).media.warningText;
    case BlurhashUrlRole: {
        const QString &hash = content(item).media.blurhash;
        return Blurhash::isValid(hash) ? QUrl(u"image://blurhash/"_s + QString::fromLatin1(hash.toLatin1().toHex())) : QUrl();
    }
    case ThumbnailUrlRole: {
        const MediaInfo &media = content(item).media;
        return media.thumbnailMxc.isEmpty() ? QUrl() : m_account->mediaUrl(media.thumbnailMxc, media.thumbnailEncrypted);
    }
    case DurationRole: {
        const qint64 seconds = content(item).media.durationMs / 1000;
        return seconds > 0 ? QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')) : QString();
    }
    case IsVoiceRole:
        return content(item).media.voice;
    case WaveformRole: {
        const QList<int> &samples = content(item).media.waveform;
        const int peak = samples.isEmpty() ? 0 : *std::max_element(samples.cbegin(), samples.cend());
        QVariantList levels;
        for (int sample : samples) {
            levels << (peak > 0 ? double(std::max(sample, 0)) / peak : 0.0);
        }
        return levels;
    }
    case IsGifRole: {
        const MediaInfo &media = content(item).media;
        return media.gifLike || media.mimeType == u"image/gif"_s;
    }
    case MimeTypeRole:
        return content(item).media.mimeType;
    case PreviewsRole: {
        const QJsonObject previewContent = content(item).content;
        QJsonValue list = previewContent.value(u"com.beeper.linkpreviews"_s);
        if (!list.isArray()) {
            list = previewContent.value(u"m.url_previews"_s);
        }
        QVariantList previews;
        for (const QJsonValue &value : list.toArray()) {
            const QVariantMap preview = m_account->displayPreview(value.toObject());
            if (!preview.value(u"title"_s).toString().isEmpty() || !preview.value(u"imageUrl"_s).toUrl().isEmpty()) {
                previews << preview;
            }
        }
        return previews;
    }
    case LocationRole: {
        const QJsonObject locationContent = content(item).content;
        QString uri = locationContent.value(u"geo_uri"_s).toString();
        const QJsonObject location = locationContent.value(u"org.matrix.msc3488.location"_s).toObject();
        if (uri.isEmpty()) {
            uri = location.value(u"uri"_s).toString();
        }
        // geo:<latitude>,<longitude>[,<altitude>][;u=<uncertainty>]
        static const QRegularExpression geo(uR"re(^geo:(-?[0-9.]+),(-?[0-9.]+))re"_s);
        const QRegularExpressionMatch match = geo.match(uri);
        if (!match.hasMatch()) {
            return QVariant();
        }
        QString description = location.value(u"description"_s).toString();
        if (description.isEmpty()) {
            const QString body = locationContent.value(u"body"_s).toString();
            // Clients often put the URI in the body; that's no description.
            if (!body.contains(u"geo:"_s)) {
                description = body;
            }
        }
        return QVariantMap{
            {u"latitude"_s, match.captured(1).toDouble()},
            {u"longitude"_s, match.captured(2).toDouble()},
            {u"description"_s, description},
            {u"uri"_s, uri},
        };
    }
    case PollRole: {
        const QJsonObject pollContent = content(item).content;
        QJsonObject start = pollContent.value(u"org.matrix.msc3381.poll.start"_s).toObject();
        if (start.isEmpty()) {
            start = pollContent.value(u"m.poll"_s).toObject();
        }
        // Text in either the unstable form ("org.matrix.msc1767.text") or the stable one.
        auto text = [](const QJsonObject &object) {
            const QString unstable = object.value(u"org.matrix.msc1767.text"_s).toString();
            if (!unstable.isEmpty()) {
                return unstable;
            }
            for (const QJsonValue &part : object.value(u"m.text"_s).toArray()) {
                const QString body = part.toObject().value(u"body"_s).toString();
                if (!body.isEmpty()) {
                    return body;
                }
            }
            return object.value(u"body"_s).toString();
        };
        QVariantList answers;
        for (const QJsonValue &value : start.value(u"answers"_s).toArray()) {
            const QJsonObject answer = value.toObject();
            const QString id = answer.value(u"id"_s).toString(answer.value(u"m.id"_s).toString());
            if (!id.isEmpty()) {
                answers << QVariantMap{{u"id"_s, id}, {u"text"_s, text(answer)}};
            }
        }
        int maxSelections = start.value(u"max_selections"_s).toInt();
        if (maxSelections <= 0 || maxSelections > answers.size()) {
            maxSelections = int(answers.size());
        }
        const QString kind = start.value(u"kind"_s).toString();
        return QVariantMap{
            {u"question"_s, text(start.value(u"question"_s).toObject())},
            {u"answers"_s, answers},
            {u"maxSelections"_s, maxSelections},
            {u"disclosed"_s, !kind.endsWith(u"undisclosed"_s)},
        };
    }
    case GalleryRole: {
        const DisplayContent &display = content(item);
        QVariantList list;
        for (qsizetype i = 0; i < display.galleryItems.size(); ++i) {
            const MediaInfo &media = display.galleryItems[i];
            const qint64 seconds = media.durationMs / 1000;
            list << QVariantMap{
                {u"kind"_s, display.galleryKinds[i] == ItemKind::Video ? u"video"_s : u"image"_s},
                {u"url"_s, m_account->mediaUrl(media.mxc, media.encrypted)},
                {u"thumbnailUrl"_s, media.thumbnailMxc.isEmpty() ? QUrl() : m_account->mediaUrl(media.thumbnailMxc, media.thumbnailEncrypted)},
                {u"blurhashUrl"_s,
                 Blurhash::isValid(media.blurhash) ? QUrl(u"image://blurhash/"_s + QString::fromLatin1(media.blurhash.toLatin1().toHex())) : QUrl()},
                {u"width"_s, media.width},
                {u"height"_s, media.height},
                {u"mxc"_s, media.mxc},
                {u"encrypted"_s, media.encrypted},
                {u"fileName"_s, media.fileName},
                {u"warning"_s, media.warning},
                {u"warningText"_s, media.warningText},
                {u"duration"_s, seconds > 0 ? QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')) : QString()},
            };
        }
        return list;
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
        {RedactedRole, "redacted"},
        {ViewingRedactedRole, "viewingRedacted"},
        {RedactionInfoRole, "redactionInfo"},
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
        {BlurhashUrlRole, "blurhashUrl"},
        {DurationRole, "duration"},
        {GalleryRole, "gallery"},
        {MediaWarningRole, "mediaWarning"},
        {MediaWarningTextRole, "mediaWarningText"},
        {IsVoiceRole, "isVoice"},
        {WaveformRole, "waveform"},
        {IsGifRole, "isGif"},
        {MimeTypeRole, "mimeType"},
        {PollRole, "poll"},
        {LocationRole, "location"},
        {PreviewsRole, "previews"},
        {ViaSenderRole, "viaSender"},
        {CanEditRole, "canEdit"},
        {ReadByRole, "readBy"},
        {UnreadMarkerRole, "unreadMarker"},
        {ThreadRootRole, "threadRoot"},
        {ThreadRootTextRole, "threadRootText"},
        {ThreadRepliesRole, "threadReplies"},
        {ButtonsRole, "buttons"},
    };
}
}
