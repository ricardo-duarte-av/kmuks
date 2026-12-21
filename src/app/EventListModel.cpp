// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventListModel.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/ExecClient.h"
#include "core/TimelineContent.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
constexpr int PageSize = 30;
// gomuks' database.UnreadType flags.
constexpr int UnreadNotify = 0b0010;
constexpr int UnreadHighlight = 0b0100;
}

EventListModel::EventListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void EventListModel::setAccount(Account *account)
{
    if (m_account == account) {
        return;
    }
    if (m_account) {
        disconnect(m_account->store(), nullptr, this, nullptr);
    }
    m_account = account;
    if (m_account) {
        // Names and pictures of senders whose member events arrive later.
        connect(m_account->store(), &AccountStore::membersChanged, this, [this](const QString &roomId) {
            for (int i = 0; i < m_rows.size(); ++i) {
                if (m_rows[i].roomId == roomId) {
                    Q_EMIT dataChanged(index(i), index(i), {SenderNameRole, SenderAvatarRole});
                }
            }
        });
    }
    paramChanged();
}

void EventListModel::setMode(Mode mode)
{
    if (m_mode != mode) {
        m_mode = mode;
        paramChanged();
    }
}

void EventListModel::setQuery(const QString &query)
{
    if (m_query != query) {
        m_query = query;
        paramChanged();
    }
}

void EventListModel::setRoomId(const QString &roomId)
{
    if (m_roomId != roomId) {
        m_roomId = roomId;
        paramChanged();
    }
}

void EventListModel::setAllNotifications(bool all)
{
    if (m_allNotifications != all) {
        m_allNotifications = all;
        paramChanged();
    }
}

void EventListModel::setServerSearch(bool server)
{
    if (m_serverSearch != server) {
        m_serverSearch = server;
        paramChanged();
    }
}

void EventListModel::paramChanged()
{
    Q_EMIT paramsChanged();
    // Several may change at once (from QML bindings): one reload for all.
    if (!m_reloadQueued) {
        m_reloadQueued = true;
        QTimer::singleShot(0, this, [this] {
            m_reloadQueued = false;
            reload();
        });
    }
}

void EventListModel::reload()
{
    ++m_generation;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    Q_EMIT countChanged();
    m_nextBatch.clear();
    m_oldest = 0;
    m_error.clear();
    m_loading = false;
    m_hasMore = m_account && (m_mode == Mentions || !m_query.trimmed().isEmpty());
    Q_EMIT stateChanged();
    loadMore();
}

void EventListModel::loadMore()
{
    if (!m_account || m_loading || !m_hasMore) {
        return;
    }
    QString command;
    QJsonObject params{{u"limit"_s, PageSize}};
    if (m_mode == Mentions) {
        command = u"get_mentions"_s;
        params.insert(u"max_timestamp"_s, m_oldest > 0 ? m_oldest - 1 : QDateTime::currentMSecsSinceEpoch());
        params.insert(u"type"_s, m_allNotifications ? UnreadNotify : UnreadHighlight);
        if (!m_roomId.isEmpty()) {
            params.insert(u"room_id"_s, m_roomId);
        }
    } else {
        command = m_serverSearch ? u"search_server"_s : u"search_local"_s;
        params.insert(u"search_term"_s, m_query.trimmed());
        params.insert(u"sort_by_time"_s, true);
        if (!m_roomId.isEmpty()) {
            params.insert(u"room_ids"_s, QJsonArray{m_roomId});
        }
        if (!m_nextBatch.isEmpty()) {
            params.insert(u"next_batch"_s, m_nextBatch);
        }
    }
    m_loading = true;
    Q_EMIT stateChanged();
    const int generation = m_generation;
    m_account->exec()->exec(command, params, ExecMode::Read, this, [this, generation](const ExecResult &result) {
        if (generation != m_generation) {
            return;
        }
        m_loading = false;
        if (!result.ok()) {
            m_error = result.message.isEmpty() ? result.errcode : result.message;
            m_hasMore = false;
            Q_EMIT stateChanged();
            return;
        }
        receive(result.data.toObject(), generation);
    });
}

void EventListModel::receive(const QJsonObject &response, int generation)
{
    Q_UNUSED(generation)
    AccountStore *store = m_account->store();
    // Reply targets and such first, then the results, each into its room.
    QHash<QString, QList<Event>> related;
    for (const QJsonValue &value : response.value(u"related_events"_s).toArray()) {
        const Event event = Event::fromJson(value.toObject());
        related[event.roomId].append(event);
    }
    for (auto it = related.cbegin(); it != related.cend(); ++it) {
        if (store->room(it.key())) {
            store->mergeEvents(it.key(), it.value());
        }
    }
    QList<Row> added;
    QHash<QString, QStringList> senders;
    const QJsonArray events = response.value(u"events"_s).toArray();
    for (const QJsonValue &value : events) {
        const Event event = Event::fromJson(value.toObject());
        if (m_oldest == 0 || (event.timestamp > 0 && event.timestamp < m_oldest)) {
            m_oldest = event.timestamp;
        }
        // Rooms left since: nothing to show them with.
        if (!store->room(event.roomId)) {
            continue;
        }
        store->mergeEvents(event.roomId, {event});
        added.append({event.roomId, event.eventId});
        senders[event.roomId].append(event.sender);
    }
    if (m_mode == Mentions) {
        m_hasMore = events.size() >= PageSize;
    } else {
        m_nextBatch = response.value(u"next_batch"_s).toString();
        m_hasMore = !m_nextBatch.isEmpty();
    }
    if (!added.isEmpty()) {
        beginInsertRows({}, int(m_rows.size()), int(m_rows.size() + added.size()) - 1);
        m_rows += added;
        endInsertRows();
        Q_EMIT countChanged();
    }
    for (auto it = senders.cbegin(); it != senders.cend(); ++it) {
        m_account->requestMembers(it.key(), it.value());
    }
    Q_EMIT stateChanged();
}

EventPtr EventListModel::eventFor(const Row &row) const
{
    const RoomData *room = m_account ? m_account->store()->room(row.roomId) : nullptr;
    return room ? room->eventById(row.eventId) : nullptr;
}

int EventListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant EventListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size() || !m_account) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    AccountStore *store = m_account->store();
    switch (role) {
    case RoomIdRole:
        return row.roomId;
    case RoomNameRole:
        return store->roomDisplayName(row.roomId);
    case RoomAvatarRole:
        return m_account->roomAvatar(row.roomId);
    case EventIdRole:
        return row.eventId;
    default:
        break;
    }
    const EventPtr event = eventFor(row);
    const RoomData *room = store->room(row.roomId);
    if (!event || !room) {
        return {};
    }
    switch (role) {
    case SenderRole:
        return event->sender;
    case SenderNameRole: {
        const QString name = store->memberDisplayName(row.roomId, event->sender);
        return name.isEmpty() ? event->sender : name;
    }
    case SenderAvatarRole:
        if (const EventPtr member = room->stateEvent(u"m.room.member"_s, event->sender)) {
            return m_account->mediaImageUrl(member->content.value(u"avatar_url"_s).toString());
        }
        return QUrl();
    case SenderColorRole: {
        int sum = 0;
        for (const QChar c : event->sender) {
            sum += c.unicode();
        }
        return sum % 10;
    }
    case TextRole: {
        QString text = event->previewText();
        if (text.isEmpty()) {
            text = resolveContent(*room, *event).body;
        }
        return text;
    }
    case TimestampRole:
        return event->timestamp;
    case TimeTextRole: {
        const QDateTime when = QDateTime::fromMSecsSinceEpoch(event->timestamp);
        if (when.date() == QDate::currentDate()) {
            return QLocale().toString(when.time(), QLocale::ShortFormat);
        }
        return QLocale().toString(when, QLocale::ShortFormat);
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> EventListModel::roleNames() const
{
    return {
        {RoomIdRole, "roomId"},
        {RoomNameRole, "roomName"},
        {RoomAvatarRole, "roomAvatar"},
        {EventIdRole, "eventId"},
        {SenderRole, "sender"},
        {SenderNameRole, "senderName"},
        {SenderAvatarRole, "senderAvatar"},
        {SenderColorRole, "senderColor"},
        {TextRole, "body"},
        {TimestampRole, "timestamp"},
        {TimeTextRole, "timeText"},
    };
}
}
