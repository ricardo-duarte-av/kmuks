// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

namespace kmuks
{
struct ExecResult;

struct OutboxEntry {
    enum State {
        Queued,
        /** gomuks refused it; nothing was sent. The user may retry or discard. */
        Failed,
        /** It may or may not have reached gomuks; never re-sent automatically. */
        Unknown,
    };
    QString localId;
    QString roomId;
    qint64 createdAt = 0;
    QString command;
    QJsonObject params;
    QString txnId;
    qint64 startTs = 0;
    State state = Queued;
    /** An attempt may have reached gomuks: past the de-duplication window, don't send again. */
    bool maybeDelivered = false;
    QString error;

    QJsonObject toJson() const;
    static OutboxEntry fromJson(const QJsonObject &json);
};

/**
 * Everything the user sends goes here first, then to gomuks over /exec — never twice.
 *
 * gomuks collapses repeats of one txn_id while its start_ts is recent (about 2.5 minutes), so:
 * within SafeWindowMs an entry is retried under the same envelope; past it, an entry no attempt can
 * have reached gomuks with gets a fresh envelope; one that may have reached gomuks becomes Unknown and
 * waits for the user. Once gomuks accepts an entry it is gone: gomuks' local echo takes over.
 * Rooms are independent; within a room, order is kept. Entries are saved to a JSON file and survive
 * restarts.
 */
class Outbox : public QObject
{
    Q_OBJECT
public:
    using Transport = std::function<void(const OutboxEntry &entry, QObject *context, std::function<void(const ExecResult &)> done)>;

    Outbox(const QString &filePath, Transport transport, QObject *parent = nullptr);

    /** Starts sending (idempotent). Unsent entries from a previous run go out first. */
    void start();
    /** Try now instead of at the next backoff tick (e.g. the connection came back). */
    void poke();

    QString enqueue(const QString &roomId, const QString &command, const QJsonObject &params);
    /** Send a Failed or Unknown entry again, as a new, independent attempt. */
    void resend(const QString &localId);
    void discard(const QString &localId);
    void clear();

    QList<OutboxEntry> entries(const QString &roomId) const;

    /** For tests. */
    void setClock(std::function<qint64()> clock);

    static constexpr qint64 SafeWindowMs = 120000;

Q_SIGNALS:
    void changed(const QString &roomId);
    /** gomuks accepted the entry; @p event is its local echo. */
    void accepted(const QString &roomId, const QString &localId, const QJsonObject &event);

private:
    void schedule(qint64 delayMs);
    void sendPass();
    void attempt(OutboxEntry entry);
    void finished(const QString &localId, const QString &txnId, bool reachedBefore, const ExecResult &result);
    void backoff(const QString &localId);
    void fail(const QString &localId, const QString &message);
    OutboxEntry *find(const QString &localId);
    void update(const OutboxEntry &entry);
    void load();
    void save() const;
    QString newTxnId() const;

    QString m_filePath;
    Transport m_transport;
    std::function<qint64()> m_clock;
    QList<OutboxEntry> m_entries;
    /** Rooms with a request in flight. */
    QSet<QString> m_busyRooms;
    QHash<QString, int> m_attempts;
    QHash<QString, qint64> m_notBefore;
    QTimer m_timer;
    bool m_started = false;
};
}
