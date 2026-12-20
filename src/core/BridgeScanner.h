// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <optional>

namespace kmuks
{
class AccountStore;
class ExecClient;

/** What a bridged room is bridged to (its m.bridge state). */
struct BridgeInfo {
    /** The network ("WhatsApp"). */
    QString network;
    QString networkAvatar;
    /** The chat there, if the bridge names it. */
    QString channel;

    /** From one m.bridge / uk.half-shot.bridge content; none if it names no network. */
    static std::optional<BridgeInfo> fromContent(const QJsonObject &content);
    bool operator==(const BridgeInfo &) const = default;
};

/**
 * Learns which rooms are bridged, for the room list's network badges. gomuks syncs no m.bridge
 * state (only changes to it), so each room's state is asked for once and the answer kept on disk;
 * changes that do arrive by sync are taken as they come. Gentle: only while the stream is live, one
 * room at a time with a pause between, most recently active rooms first.
 */
class BridgeScanner : public QObject
{
    Q_OBJECT
public:
    BridgeScanner(AccountStore *store, ExecClient *exec, const QString &cacheFile, QObject *parent = nullptr);

    /** Scans only while live. */
    void setLive(bool live);
    /** The room's bridge, if it has one (as far as known). */
    std::optional<BridgeInfo> bridge(const QString &roomId) const;

Q_SIGNALS:
    void bridgesChanged(const QStringList &roomIds);

private:
    void onRoomsChanged(const QSet<QString> &roomIds);
    void scanNext();
    void remember(const QString &roomId, const std::optional<BridgeInfo> &bridge);
    void load();
    void save();
    static std::optional<BridgeInfo> fromState(const QJsonArray &state);

    AccountStore *m_store;
    ExecClient *m_exec;
    QString m_cacheFile;
    /** Room ID → its bridge, or none: rooms checked. */
    QHash<QString, std::optional<BridgeInfo>> m_known;
    /** Rooms whose state couldn't be had: not asked again this run. */
    QSet<QString> m_failed;
    QTimer m_pause;
    QTimer m_saveTimer;
    bool m_live = false;
    bool m_busy = false;
};
}
