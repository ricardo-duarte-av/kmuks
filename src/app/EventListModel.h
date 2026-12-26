// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Protocol.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>

namespace kmuks
{
class Account;

/**
 * Messages from any room, as a list: past mentions or notifications (get_mentions), or search
 * results (search_local / search_server). Newest first; more load on request.
 */
class EventListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY paramsChanged)
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY paramsChanged)
    /** Search: the words to look for. */
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY paramsChanged)
    /** Only this room, if set. */
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY paramsChanged)
    /** Mentions: highlights only (mentions, keywords), or every notifying message. */
    Q_PROPERTY(bool allNotifications READ allNotifications WRITE setAllNotifications NOTIFY paramsChanged)
    /** Search: ask the homeserver instead of gomuks' own database (which can't read encrypted rooms it hasn't decrypted). */
    Q_PROPERTY(bool serverSearch READ serverSearch WRITE setServerSearch NOTIFY paramsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool hasMore READ hasMore NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Mode {
        Mentions,
        Search,
    };
    Q_ENUM(Mode)

    enum Roles {
        RoomIdRole = Qt::UserRole + 1,
        RoomNameRole,
        RoomAvatarRole,
        EventIdRole,
        SenderRole,
        SenderNameRole,
        SenderAvatarRole,
        SenderColorRole,
        TextRole,
        TimestampRole,
        TimeTextRole,
    };
    Q_ENUM(Roles)

    explicit EventListModel(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    Mode mode() const
    {
        return m_mode;
    }
    void setMode(Mode mode);
    QString query() const
    {
        return m_query;
    }
    void setQuery(const QString &query);
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);
    bool allNotifications() const
    {
        return m_allNotifications;
    }
    void setAllNotifications(bool all);
    bool serverSearch() const
    {
        return m_serverSearch;
    }
    void setServerSearch(bool server);
    bool loading() const
    {
        return m_loading;
    }
    bool hasMore() const
    {
        return m_hasMore;
    }
    QString error() const
    {
        return m_error;
    }

    /** Starts over (the parameters also do, when they change). */
    Q_INVOKABLE void reload();
    Q_INVOKABLE void loadMore();
    /** @p text as HTML, with what is searched for in bold. */
    Q_INVOKABLE QString marked(const QString &text) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void paramsChanged();
    void stateChanged();
    void countChanged();

private:
    struct Row {
        QString roomId;
        QString eventId;
    };
    void paramChanged();
    void receive(const QJsonObject &response, int generation);
    /** The next page of a search for symbols, which may take several requests. */
    void loadLiteral(const QList<QJsonObject> &terms);
    EventPtr eventFor(const Row &row) const;

    QPointer<Account> m_account;
    Mode m_mode = Mentions;
    QString m_query;
    QString m_roomId;
    bool m_allNotifications = false;
    bool m_serverSearch = false;
    QList<Row> m_rows;
    bool m_loading = false;
    bool m_hasMore = false;
    QString m_error;
    QString m_nextBatch;
    qint64 m_oldest = 0;
    /** Search for symbols: the next page's newest time, 0 for the first. */
    qint64 m_literalBefore = 0;
    /** Answers to a request made before the latest reload are dropped. */
    int m_generation = 0;
    bool m_reloadQueued = false;
};
}
