// SPDX-License-Identifier: GPL-3.0-or-later
#include "BridgeScanner.h"

#include "AccountStore.h"
#include "ExecClient.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
const QStringList bridgeTypes{u"m.bridge"_s, u"uk.half-shot.bridge"_s};
constexpr int PauseMs = 250;
constexpr int IdleMs = 60'000;
}

std::optional<BridgeInfo> BridgeInfo::fromContent(const QJsonObject &content)
{
    const QJsonObject protocol = content.value(u"protocol"_s).toObject();
    BridgeInfo info;
    info.network = protocol.value(u"displayname"_s).toString();
    if (info.network.isEmpty()) {
        info.network = protocol.value(u"id"_s).toString();
    }
    if (info.network.isEmpty()) {
        return std::nullopt;
    }
    const QString avatar = protocol.value(u"avatar_url"_s).toString();
    if (avatar.startsWith(u"mxc://"_s)) {
        info.networkAvatar = avatar;
    }
    info.channel = content.value(u"channel"_s).toObject().value(u"displayname"_s).toString();
    return info;
}

BridgeScanner::BridgeScanner(AccountStore *store, ExecClient *exec, const QString &cacheFile, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_exec(exec)
    , m_cacheFile(cacheFile)
{
    m_pause.setSingleShot(true);
    connect(&m_pause, &QTimer::timeout, this, &BridgeScanner::scanNext);
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, &BridgeScanner::save);
    connect(store, &AccountStore::roomsChanged, this, &BridgeScanner::onRoomsChanged);
    connect(store, &AccountStore::roomsRemoved, this, [this](const QStringList &roomIds) {
        for (const QString &id : roomIds) {
            m_known.remove(id);
        }
        m_saveTimer.start();
    });
    load();
}

void BridgeScanner::setLive(bool live)
{
    if (m_live == live) {
        return;
    }
    m_live = live;
    if (live) {
        m_failed.clear();
        if (!m_busy) {
            m_pause.start(PauseMs);
        }
    } else {
        m_pause.stop();
    }
}

std::optional<BridgeInfo> BridgeScanner::bridge(const QString &roomId) const
{
    return m_known.value(roomId);
}

void BridgeScanner::onRoomsChanged(const QSet<QString> &roomIds)
{
    // Bridge state that came by sync (a bridge added or changed): taken as it is.
    for (const QString &id : roomIds) {
        const RoomData *room = m_store->room(id);
        if (!room) {
            continue;
        }
        for (const QString &type : bridgeTypes) {
            const auto byKey = room->state.value(type);
            for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
                if (const EventPtr event = room->event(it.value()); event && event->redactedBy.isEmpty()) {
                    if (const auto info = BridgeInfo::fromContent(event->content)) {
                        remember(id, info);
                    }
                }
            }
        }
    }
    if (m_live && !m_busy && !m_pause.isActive()) {
        m_pause.start(PauseMs);
    }
}

void BridgeScanner::scanNext()
{
    if (!m_live || m_busy) {
        return;
    }
    // The most recently active room not checked yet.
    QString next;
    qint64 newest = -1;
    for (const QString &id : m_store->roomIds()) {
        if (m_known.contains(id) || m_failed.contains(id)) {
            continue;
        }
        const RoomData *room = m_store->room(id);
        if (room && room->meta.sortingTimestamp > newest) {
            newest = room->meta.sortingTimestamp;
            next = id;
        }
    }
    if (next.isEmpty()) {
        m_pause.start(IdleMs);
        return;
    }
    m_busy = true;
    m_exec->exec(u"get_room_state"_s,
                 QJsonObject{{u"room_id"_s, next}, {u"include_members"_s, false}},
                 ExecMode::Read,
                 this,
                 [this, next](const ExecResult &result) {
                     m_busy = false;
                     if (!result.ok() || !result.data.isArray()) {
                         m_failed.insert(next);
                     } else {
                         remember(next, fromState(result.data.toArray()));
                     }
                     if (m_live) {
                         m_pause.start(PauseMs);
                     }
                 });
}

std::optional<BridgeInfo> BridgeScanner::fromState(const QJsonArray &state)
{
    for (const QJsonValue &value : state) {
        const QJsonObject event = value.toObject();
        if (!bridgeTypes.contains(event.value(u"type"_s).toString()) || event.contains(u"redacted_by"_s)) {
            continue;
        }
        if (const auto info = BridgeInfo::fromContent(event.value(u"content"_s).toObject())) {
            return info;
        }
    }
    return std::nullopt;
}

void BridgeScanner::remember(const QString &roomId, const std::optional<BridgeInfo> &bridge)
{
    const auto known = m_known.constFind(roomId);
    if (known != m_known.constEnd() && *known == bridge) {
        return;
    }
    m_known.insert(roomId, bridge);
    m_saveTimer.start();
    Q_EMIT bridgesChanged({roomId});
}

void BridgeScanner::load()
{
    QFile file(m_cacheFile);
    if (m_cacheFile.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject rooms = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = rooms.begin(); it != rooms.end(); ++it) {
        const QJsonObject entry = it.value().toObject();
        if (entry.isEmpty()) {
            m_known.insert(it.key(), std::nullopt);
        } else {
            m_known.insert(it.key(),
                           BridgeInfo{entry.value(u"network"_s).toString(), entry.value(u"avatar"_s).toString(), entry.value(u"channel"_s).toString()});
        }
    }
}

void BridgeScanner::save()
{
    if (m_cacheFile.isEmpty()) {
        return;
    }
    QJsonObject rooms;
    for (auto it = m_known.cbegin(); it != m_known.cend(); ++it) {
        rooms.insert(it.key(),
                     it.value() ? QJsonObject{{u"network"_s, it.value()->network}, {u"avatar"_s, it.value()->networkAvatar}, {u"channel"_s, it.value()->channel}}
                                : QJsonObject());
    }
    QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
    QSaveFile file(m_cacheFile);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(rooms).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
}
