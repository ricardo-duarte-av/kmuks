// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/BotCommands.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QQuickTextDocument>
#include <QQmlEngine>
#include <QUrl>

namespace kmuks
{
class Account;

/**
 * What the composer can complete at the cursor: people after "@", rooms after "#", commands
 * when the message starts with "/", emoji (and the custom emoji of image packs) after ":" and
 * two letters. update() reads the text; accept() says what replaces the word being typed.
 *
 * Also reads a whole message as a command when it is sent (commandFor()).
 */
class CompletionModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(kmuks::Account *account READ account WRITE setAccount NOTIFY accountChanged)
    Q_PROPERTY(QString roomId READ roomId WRITE setRoomId NOTIFY roomIdChanged)
    /** gomuks' show_room_emoji_packs for the room. */
    Q_PROPERTY(bool roomPacks MEMBER m_roomPacks NOTIFY roomPacksChanged)
    /** "", "user", "room", "command" or "emoji". */
    Q_PROPERTY(QString kind READ kind NOTIFY kindChanged)

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        SubtitleRole,
        /** An avatar or custom emoji picture. */
        ImageRole,
        /** A Unicode emoji, shown as text. */
        EmojiRole,
        /** For people: their user ID (for m.mentions). */
        UserIdRole,
    };
    Q_ENUM(Roles)

    explicit CompletionModel(QObject *parent = nullptr);

    Account *account() const
    {
        return m_account;
    }
    void setAccount(Account *account);
    QString roomId() const
    {
        return m_roomId;
    }
    void setRoomId(const QString &roomId);
    QString kind() const
    {
        return m_kind;
    }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** Looks for something to complete at @p cursor in @p text. */
    Q_INVOKABLE void update(const QString &text, int cursor);
    Q_INVOKABLE void clear();
    /**
     * What choosing @p row does: {start, end, text, userId}: the text from start to end is
     * replaced by text (which ends with a space); userId is set for a mention.
     */
    Q_INVOKABLE QVariantMap accept(int row) const;

    /**
     * The command @p text is, if it is one gomuks or a bot runs: {source, command, arguments}.
     * Empty for ordinary messages and gomuks' formatting prefixes (/me, /plain…), which are sent
     * as text.
     */
    Q_INVOKABLE QVariantMap commandFor(const QString &text) const;

    /**
     * Turns the emoticon (":)") ending at @p end in @p document into its emoji, as one step to
     * undo; not one of @p declined, nor, while still @p typing, one that may become something
     * longer. Returns what was there, {start, text}, or nothing if nothing was done.
     */
    Q_INVOKABLE QVariantMap replaceEmoticon(QQuickTextDocument *document, int end, bool typing, const QStringList &declined) const;

Q_SIGNALS:
    void accountChanged();
    void roomIdChanged();
    void roomPacksChanged();
    void kindChanged();

private:
    struct Item {
        QString title;
        QString subtitle;
        QUrl image;
        QString emoji;
        QString userId;
        QString replacement;
    };

    /** Every command usable in the room: gomuks', the formatting prefixes, the room's bots. */
    QList<BotCommand> commands() const;
    void setItems(const QString &kind, qsizetype start, qsizetype end, QList<Item> items);
    void completeUsers(const QString &query, qsizetype start, qsizetype end);
    void completeRooms(const QString &query, qsizetype start, qsizetype end);
    void completeCommands(const QString &query, qsizetype end);
    void completeEmoji(const QString &query, qsizetype start, qsizetype end);

    QPointer<Account> m_account;
    QString m_roomId;
    /** The last text completed, to complete again once the member list is in. */
    QString m_lastText;
    int m_lastCursor = -1;
    QMetaObject::Connection m_stateConnection;
    bool m_roomPacks = true;
    QString m_kind;
    qsizetype m_start = 0;
    qsizetype m_end = 0;
    QList<Item> m_items;
};
}
