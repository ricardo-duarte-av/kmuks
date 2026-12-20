// SPDX-License-Identifier: GPL-3.0-or-later
#include "Outbox.h"

#include "ExecClient.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <limits>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcOutbox, "kmuks.outbox", QtInfoMsg)

namespace kmuks
{
namespace
{
constexpr qint64 FirstRetryMs = 1000;
constexpr qint64 MaxRetryMs = 30000;
constexpr int MaxShift = 5;
const QString RequestExpired = u"FI.MAU.GOMUKS.REQUEST_EXPIRED"_s;
const QString TimeDesync = u"FI.MAU.GOMUKS.TIME_DESYNC"_s;

QString stateName(OutboxEntry::State state)
{
    switch (state) {
    case OutboxEntry::Queued:
        return u"queued"_s;
    case OutboxEntry::Failed:
        return u"failed"_s;
    case OutboxEntry::Unknown:
        return u"unknown"_s;
    }
    return {};
}
}

QJsonObject OutboxEntry::toJson() const
{
    return {
        {u"local_id"_s, localId},
        {u"room_id"_s, roomId},
        {u"created_at"_s, createdAt},
        {u"command"_s, command},
        {u"params"_s, params},
        {u"txn_id"_s, txnId},
        {u"start_ts"_s, startTs},
        {u"state"_s, stateName(state)},
        {u"maybe_delivered"_s, maybeDelivered},
        {u"error"_s, error},
    };
}

OutboxEntry OutboxEntry::fromJson(const QJsonObject &json)
{
    OutboxEntry entry;
    entry.localId = json.value(u"local_id"_s).toString();
    entry.roomId = json.value(u"room_id"_s).toString();
    entry.createdAt = json.value(u"created_at"_s).toInteger();
    entry.command = json.value(u"command"_s).toString();
    entry.params = json.value(u"params"_s).toObject();
    entry.txnId = json.value(u"txn_id"_s).toString();
    entry.startTs = json.value(u"start_ts"_s).toInteger();
    const QString state = json.value(u"state"_s).toString();
    entry.state = state == u"failed"_s ? Failed : state == u"unknown"_s ? Unknown : Queued;
    entry.maybeDelivered = json.value(u"maybe_delivered"_s).toBool();
    entry.error = json.value(u"error"_s).toString();
    return entry;
}

Outbox::Outbox(const QString &filePath, Transport transport, QObject *parent)
    : QObject(parent)
    , m_filePath(filePath)
    , m_transport(std::move(transport))
    , m_clock([] {
        return QDateTime::currentMSecsSinceEpoch();
    })
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &Outbox::sendPass);
    load();
}

void Outbox::setClock(std::function<qint64()> clock)
{
    m_clock = std::move(clock);
}

void Outbox::start()
{
    m_started = true;
    poke();
}

void Outbox::poke()
{
    m_notBefore.clear();
    schedule(0);
}

void Outbox::schedule(qint64 delayMs)
{
    if (!m_started) {
        return;
    }
    if (!m_timer.isActive() || m_timer.remainingTime() > delayMs) {
        m_timer.start(int(delayMs));
    }
}

QString Outbox::newTxnId() const
{
    return u"kmuks-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString Outbox::enqueue(const QString &roomId, const QString &command, const QJsonObject &params)
{
    const qint64 now = m_clock();
    OutboxEntry entry;
    entry.localId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.roomId = roomId;
    entry.createdAt = now;
    entry.command = command;
    entry.params = params;
    entry.txnId = newTxnId();
    entry.startTs = now;
    m_entries.append(entry);
    save();
    Q_EMIT changed(roomId);
    schedule(0);
    return entry.localId;
}

void Outbox::resend(const QString &localId)
{
    OutboxEntry *entry = find(localId);
    if (!entry || entry->state == OutboxEntry::Queued) {
        return;
    }
    entry->state = OutboxEntry::Queued;
    entry->txnId = newTxnId();
    entry->startTs = m_clock();
    entry->maybeDelivered = false;
    entry->error.clear();
    m_attempts.remove(localId);
    m_notBefore.remove(localId);
    save();
    Q_EMIT changed(entry->roomId);
    schedule(0);
}

void Outbox::discard(const QString &localId)
{
    const OutboxEntry *entry = find(localId);
    if (!entry) {
        return;
    }
    const QString roomId = entry->roomId;
    m_entries.removeIf([&](const OutboxEntry &e) {
        return e.localId == localId;
    });
    m_attempts.remove(localId);
    m_notBefore.remove(localId);
    save();
    Q_EMIT changed(roomId);
}

void Outbox::clear()
{
    QSet<QString> rooms;
    for (const OutboxEntry &entry : std::as_const(m_entries)) {
        rooms.insert(entry.roomId);
    }
    m_entries.clear();
    m_attempts.clear();
    m_notBefore.clear();
    save();
    for (const QString &roomId : std::as_const(rooms)) {
        Q_EMIT changed(roomId);
    }
}

QList<OutboxEntry> Outbox::entries(const QString &roomId) const
{
    QList<OutboxEntry> out;
    for (const OutboxEntry &entry : m_entries) {
        if (entry.roomId == roomId) {
            out.append(entry);
        }
    }
    return out;
}

OutboxEntry *Outbox::find(const QString &localId)
{
    for (OutboxEntry &entry : m_entries) {
        if (entry.localId == localId) {
            return &entry;
        }
    }
    return nullptr;
}

void Outbox::update(const OutboxEntry &entry)
{
    if (OutboxEntry *existing = find(entry.localId)) {
        *existing = entry;
        save();
    }
}

void Outbox::sendPass()
{
    // One try at the oldest queued entry of each idle room.
    const qint64 now = m_clock();
    qint64 wait = std::numeric_limits<qint64>::max();
    QSet<QString> seenRooms;
    QList<OutboxEntry> due;
    for (const OutboxEntry &entry : std::as_const(m_entries)) {
        if (entry.state != OutboxEntry::Queued || seenRooms.contains(entry.roomId)) {
            continue;
        }
        seenRooms.insert(entry.roomId);
        if (m_busyRooms.contains(entry.roomId)) {
            continue;
        }
        const qint64 notBefore = m_notBefore.value(entry.localId);
        if (notBefore > now) {
            wait = std::min(wait, notBefore - now);
            continue;
        }
        due.append(entry);
    }
    for (const OutboxEntry &entry : std::as_const(due)) {
        attempt(entry);
    }
    if (wait != std::numeric_limits<qint64>::max()) {
        schedule(wait);
    }
}

void Outbox::attempt(OutboxEntry entry)
{
    const qint64 now = m_clock();
    if (now - entry.startTs > SafeWindowMs) {
        if (entry.maybeDelivered) {
            entry.state = OutboxEntry::Unknown;
            update(entry);
            Q_EMIT changed(entry.roomId);
            schedule(0);
            return;
        }
        // Nothing ever reached gomuks: a fresh envelope is safe.
        entry.txnId = newTxnId();
        entry.startTs = now;
    }
    const bool before = entry.maybeDelivered;
    // Record the risk before the request leaves: if kmuks dies mid-request, the entry counts as
    // possibly sent.
    entry.maybeDelivered = true;
    update(entry);
    m_busyRooms.insert(entry.roomId);
    qCDebug(lcOutbox) << "Sending" << entry.localId << entry.command << "txn" << entry.txnId;
    m_transport(entry, this, [this, localId = entry.localId, txnId = entry.txnId, before](const ExecResult &result) {
        finished(localId, txnId, before, result);
    });
}

void Outbox::finished(const QString &localId, const QString &txnId, bool reachedBefore, const ExecResult &result)
{
    OutboxEntry *entry = find(localId);
    if (!entry) {
        // Discarded meanwhile: nothing else to do.
        schedule(0);
        return;
    }
    const QString roomId = entry->roomId;
    m_busyRooms.remove(roomId);
    if (entry->txnId != txnId) {
        schedule(0);
        return;
    }

    switch (result.kind) {
    case ExecResult::Ok: {
        m_entries.removeIf([&](const OutboxEntry &e) {
            return e.localId == localId;
        });
        m_attempts.remove(localId);
        m_notBefore.remove(localId);
        save();
        Q_EMIT accepted(roomId, localId, result.data.toObject());
        Q_EMIT changed(roomId);
        break;
    }
    case ExecResult::NetworkError:
        entry->maybeDelivered = reachedBefore || !result.neverReached;
        save();
        backoff(localId);
        break;
    case ExecResult::CommandError:
        if (result.errcode == RequestExpired) {
            // gomuks refused the envelope before running anything.
            if (reachedBefore) {
                entry->state = OutboxEntry::Unknown;
                Q_EMIT changed(roomId);
            } else {
                entry->txnId = newTxnId();
                entry->startTs = m_clock();
                entry->maybeDelivered = false;
            }
            save();
        } else if (result.errcode == TimeDesync) {
            fail(localId, tr("This computer's clock is ahead of the server's"));
        } else if (result.status == 502 || result.status == 503) {
            // The proxy never reached gomuks.
            entry->maybeDelivered = reachedBefore;
            save();
            backoff(localId);
        } else if (result.status == 504) {
            // The proxy gave up waiting: gomuks may be running it.
            backoff(localId);
        } else {
            // gomuks ran the command and it failed: nothing was sent.
            fail(localId, result.message.isEmpty() ? result.errcode : result.message);
        }
        break;
    }
    schedule(0);
}

void Outbox::backoff(const QString &localId)
{
    const int n = ++m_attempts[localId];
    const qint64 delay = std::min(FirstRetryMs << std::min(n - 1, MaxShift), MaxRetryMs);
    m_notBefore.insert(localId, m_clock() + delay);
}

void Outbox::fail(const QString &localId, const QString &message)
{
    OutboxEntry *entry = find(localId);
    if (!entry) {
        return;
    }
    entry->state = OutboxEntry::Failed;
    entry->error = message;
    entry->maybeDelivered = false;
    m_attempts.remove(localId);
    m_notBefore.remove(localId);
    save();
    Q_EMIT changed(entry->roomId);
}

void Outbox::load()
{
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonArray array = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue &value : array) {
        OutboxEntry entry = OutboxEntry::fromJson(value.toObject());
        if (!entry.localId.isEmpty() && !entry.roomId.isEmpty()) {
            m_entries.append(entry);
        }
    }
}

void Outbox::save() const
{
    if (m_filePath.isEmpty()) {
        return;
    }
    if (m_entries.isEmpty()) {
        QFile::remove(m_filePath);
        return;
    }
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QJsonArray array;
    for (const OutboxEntry &entry : m_entries) {
        array.append(entry.toJson());
    }
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcOutbox) << "Cannot save the outbox to" << m_filePath << file.errorString();
        return;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        qCWarning(lcOutbox) << "Cannot save the outbox to" << m_filePath << file.errorString();
    }
}
}
