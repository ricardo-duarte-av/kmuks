// SPDX-License-Identifier: GPL-3.0-or-later
#include "CompletionModel.h"

#include "Account.h"
#include "MemberListModel.h"
#include "core/AccountStore.h"
#include "core/Emoji.h"

#include <QTextCursor>
#include <QTextDocument>
#include <QRegularExpression>

#include <algorithm>
#include <numeric>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
constexpr int MaxItems = 30;

/** Lower-case, without spaces and underscores: how shortcodes and names are matched. */
QString searchable(const QString &text)
{
    QString out = text.toLower();
    out.remove(u' ').remove(u'_');
    return out;
}
}

CompletionModel::CompletionModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void CompletionModel::setAccount(Account *account)
{
    if (m_account == account) {
        return;
    }
    m_account = account;
    disconnect(m_stateConnection);
    if (m_account) {
        m_stateConnection = connect(m_account->store(), &AccountStore::roomStateLoaded, this, [this](const QString &roomId) {
            if (roomId == m_roomId && m_kind == u"user"_s && m_lastCursor >= 0) {
                update(m_lastText, m_lastCursor);
            }
        });
    }
    clear();
    Q_EMIT accountChanged();
}

void CompletionModel::setRoomId(const QString &roomId)
{
    if (m_roomId == roomId) {
        return;
    }
    m_roomId = roomId;
    clear();
    Q_EMIT roomIdChanged();
}

int CompletionModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant CompletionModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Item &item = m_items[index.row()];
    switch (role) {
    case TitleRole:
    case Qt::DisplayRole:
        return item.title;
    case SubtitleRole:
        return item.subtitle;
    case ImageRole:
        return item.image;
    case EmojiRole:
        return item.emoji;
    case UserIdRole:
        return item.userId;
    default:
        return {};
    }
}

QHash<int, QByteArray> CompletionModel::roleNames() const
{
    return {
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {ImageRole, "image"},
        {EmojiRole, "emoji"},
        {UserIdRole, "userId"},
    };
}

void CompletionModel::clear()
{
    setItems({}, 0, 0, {});
}

void CompletionModel::setItems(const QString &kind, qsizetype start, qsizetype end, QList<Item> items)
{
    if (items.size() > MaxItems) {
        items.resize(MaxItems);
    }
    if (items.isEmpty() && m_items.isEmpty() && m_kind.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items = items;
    m_start = start;
    m_end = end;
    endResetModel();
    const QString newKind = items.isEmpty() ? QString() : kind;
    if (newKind != m_kind) {
        m_kind = newKind;
        Q_EMIT kindChanged();
    }
}

void CompletionModel::update(const QString &text, int cursor)
{
    m_lastText = text;
    m_lastCursor = cursor;
    if (!m_account || cursor < 0 || cursor > text.size()) {
        clear();
        return;
    }
    const QString before = text.left(cursor);
    // A command: the message starts with "/" and the cursor is still in its first word.
    static const QRegularExpression commandRe(uR"re(^/([^\s/]*)$)re"_s);
    if (const QRegularExpressionMatch m = commandRe.match(before); m.hasMatch()) {
        completeCommands(m.captured(1), cursor);
        return;
    }
    // The word being typed, from a space (or the start) to the cursor.
    static const QRegularExpression wordRe(uR"re((?:^|\s)([@#:])([^\s@#:]*)$)re"_s);
    const QRegularExpressionMatch m = wordRe.match(before);
    if (!m.hasMatch()) {
        clear();
        return;
    }
    const QString sigil = m.captured(1);
    const QString query = m.captured(2);
    const qsizetype start = m.capturedStart(1);
    if (sigil == u"@"_s) {
        completeUsers(query, start, cursor);
    } else if (sigil == u"#"_s) {
        completeRooms(query, start, cursor);
    } else if (query.size() >= 2) {
        completeEmoji(query, start, cursor);
    } else {
        clear();
    }
}

void CompletionModel::completeUsers(const QString &query, qsizetype start, qsizetype end)
{
    const RoomData *room = m_account->store()->room(m_roomId);
    if (!room) {
        clear();
        return;
    }
    // Only the members seen so far until the whole list is in (then completed again).
    m_account->loadMembers(m_roomId);
    const QString needle = searchable(query);
    struct Candidate {
        Item item;
        int rank;
    };
    QList<Candidate> candidates;
    const auto members = room->state.value(u"m.room.member"_s);
    for (auto it = members.cbegin(); it != members.cend(); ++it) {
        const EventPtr event = room->event(it.value());
        if (!event || event->content.value(u"membership"_s).toString() != u"join"_s) {
            continue;
        }
        const QString userId = it.key();
        QString name = event->content.value(u"displayname"_s).toString();
        if (name.isEmpty()) {
            name = userId.mid(1).section(u':', 0, 0);
        }
        const QString localpart = searchable(userId.mid(1).section(u':', 0, 0));
        const QString searchName = searchable(name);
        int rank;
        if (needle.isEmpty() || searchName.startsWith(needle) || localpart.startsWith(needle)) {
            rank = 0;
        } else if (searchName.contains(needle) || searchable(userId).contains(needle)) {
            rank = 1;
        } else {
            continue;
        }
        Item item;
        item.title = name;
        item.subtitle = userId;
        item.userId = userId;
        item.image = m_account->mediaImageUrl(event->content.value(u"avatar_url"_s).toString());
        // A Markdown link: gomuks makes it a mention pill.
        QString label = name;
        label.remove(u'[').remove(u']');
        item.replacement = u'[' + label + u"]("_s + MemberListModel::permalink(userId) + u") "_s;
        candidates << Candidate{item, rank};
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        if (a.rank != b.rank) {
            return a.rank < b.rank;
        }
        return a.item.title.compare(b.item.title, Qt::CaseInsensitive) < 0;
    });
    QList<Item> items;
    if (QStringLiteral("room").startsWith(needle) && !needle.isEmpty()) {
        Item everyone;
        everyone.title = u"@room"_s;
        everyone.subtitle = u"Notify everyone in this room"_s;
        everyone.replacement = u"@room "_s;
        items << everyone;
    }
    for (const Candidate &candidate : std::as_const(candidates)) {
        items << candidate.item;
    }
    setItems(u"user"_s, start, end, items);
}

void CompletionModel::completeRooms(const QString &query, qsizetype start, qsizetype end)
{
    const QString needle = searchable(query);
    struct Candidate {
        Item item;
        int rank;
        qint64 activity;
    };
    QList<Candidate> candidates;
    const AccountStore *store = m_account->store();
    for (const QString &roomId : store->roomIds()) {
        const RoomData *room = store->room(roomId);
        if (!room || room->meta.isSpace()) {
            continue;
        }
        const QString name = room->meta.name.isEmpty() ? room->meta.canonicalAlias : room->meta.name;
        const QString alias = room->meta.canonicalAlias;
        const QString searchName = searchable(name);
        const QString searchAlias = searchable(alias.mid(1).section(u':', 0, 0));
        int rank;
        if (needle.isEmpty() || searchName.startsWith(needle) || searchAlias.startsWith(needle)) {
            rank = 0;
        } else if (searchName.contains(needle) || searchAlias.contains(needle)) {
            rank = 1;
        } else {
            continue;
        }
        Item item;
        item.title = name.isEmpty() ? roomId : name;
        item.subtitle = alias.isEmpty() ? roomId : alias;
        item.image = m_account->mediaImageUrl(room->meta.avatar);
        // A link gomuks turns into a room pill: by alias when there is one.
        const QString target = alias.isEmpty() ? roomId : alias;
        QString label = alias.isEmpty() ? item.title : alias;
        label.remove(u'[').remove(u']');
        item.replacement = u'[' + label + u"](https://matrix.to/#/"_s + QString::fromUtf8(QUrl::toPercentEncoding(target, ":@!#")) + u") "_s;
        candidates << Candidate{item, rank, room->meta.sortingTimestamp};
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        if (a.rank != b.rank) {
            return a.rank < b.rank;
        }
        return a.activity > b.activity;
    });
    QList<Item> items;
    for (const Candidate &candidate : std::as_const(candidates)) {
        items << candidate.item;
    }
    setItems(u"room"_s, start, end, items);
}

QList<BotCommand> CompletionModel::commands() const
{
    QList<BotCommand> all;
    if (!m_account) {
        return all;
    }
    all << m_account->gomuksCommands();
    all << BotCommand::formattingCommands();
    if (const RoomData *room = m_account->store()->room(m_roomId)) {
        const auto descriptions = room->state.value(u"org.matrix.msc4391.command_description"_s);
        for (auto it = descriptions.cbegin(); it != descriptions.cend(); ++it) {
            const EventPtr event = room->event(it.value());
            if (!event || !event->redactedBy.isEmpty()) {
                continue;
            }
            // Only from bots still in the room (when the member list is known).
            if (room->meta.hasMemberList) {
                const EventPtr member = room->stateEvent(u"m.room.member"_s, event->sender);
                if (!member || member->content.value(u"membership"_s).toString() != u"join"_s) {
                    continue;
                }
            }
            if (auto command = BotCommand::fromContent(event->sender, event->content)) {
                all << *command;
            }
        }
    }
    return all;
}

void CompletionModel::completeCommands(const QString &query, qsizetype end)
{
    const QString needle = query.toLower();
    const QList<BotCommand> all = commands();
    QList<Item> items;
    QList<int> ranks;
    for (const BotCommand &command : all) {
        bool match = command.command.toLower().startsWith(needle);
        for (const QString &alias : command.aliases) {
            match = match || alias.toLower().startsWith(needle);
        }
        if (!match) {
            continue;
        }
        // Commands with the same name from several sources need the bot's name after them.
        const bool ambiguous = std::count_if(all.cbegin(), all.cend(), [&command](const BotCommand &other) {
                                   return other.command == command.command;
                               })
            > 1;
        Item item;
        item.title = command.usage();
        item.subtitle = command.description;
        if (command.source != u"@gomuks"_s) {
            item.subtitle = command.description.isEmpty() ? command.source : command.description + u" · "_s + command.source;
            if (const RoomData *room = m_account->store()->room(m_roomId)) {
                if (const EventPtr member = room->stateEvent(u"m.room.member"_s, command.source)) {
                    item.image = m_account->mediaImageUrl(member->content.value(u"avatar_url"_s).toString());
                }
            }
        }
        item.replacement = u'/' + command.command + (ambiguous && command.source != u"@gomuks"_s ? command.source : QString()) + u' ';
        // The command typed in full first, then by name.
        items << item;
        ranks << (command.command.toLower() == needle ? 0 : 1);
    }
    QList<qsizetype> order(items.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](qsizetype a, qsizetype b) {
        if (ranks[a] != ranks[b]) {
            return ranks[a] < ranks[b];
        }
        return items[a].title < items[b].title;
    });
    QList<Item> sorted;
    for (qsizetype i : order) {
        sorted << items[i];
    }
    setItems(u"command"_s, 0, end, sorted);
}

void CompletionModel::completeEmoji(const QString &query, qsizetype start, qsizetype end)
{
    const QString needle = searchable(query);
    QList<Item> items;
    // Custom emoji first: they are what people use the shortcode for.
    const QList<ImagePack> packs = availableImagePacks(*m_account->store(), m_roomId, m_roomPacks);
    QList<Item> partial;
    for (const ImagePack &pack : packs) {
        for (const PackImage &image : pack.emoticons) {
            const QString code = searchable(image.shortcode);
            if (!code.contains(needle)) {
                continue;
            }
            Item item;
            item.title = u':' + image.shortcode + u':';
            item.subtitle = pack.name;
            item.image = m_account->mediaImageUrl(image.mxc);
            item.replacement = customEmojiMarkdown(image) + u' ';
            (code.startsWith(needle) ? items : partial) << item;
        }
    }
    items << partial;
    const EmojiData &data = EmojiData::instance();
    for (int index : data.search(needle, MaxItems)) {
        const Emoji &emoji = data.emoji[index];
        Item item;
        // The shortcode that matched, if one did.
        QString shortcode = emoji.shortcodes.value(0);
        for (const QString &code : emoji.shortcodes) {
            if (searchable(code).contains(needle)) {
                shortcode = code;
                break;
            }
        }
        item.title = u':' + shortcode + u':';
        item.subtitle = emoji.name;
        item.emoji = emoji.text;
        item.replacement = emoji.text;
        items << item;
    }
    setItems(u"emoji"_s, start, end, items);
}

QVariantMap CompletionModel::accept(int row) const
{
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    const Item &item = m_items[row];
    return {
        {u"start"_s, int(m_start)},
        {u"end"_s, int(m_end)},
        {u"text"_s, item.replacement},
        {u"userId"_s, item.userId},
    };
}

QVariantMap CompletionModel::commandFor(const QString &text) const
{
    if (!text.startsWith(u'/')) {
        return {};
    }
    const QList<BotCommand> all = commands();
    const qsizetype index = findCommand(all, text);
    if (index < 0 || all[index].formatting) {
        return {};
    }
    const BotCommand &command = all[index];
    const auto arguments = command.parse(text);
    return {
        {u"source"_s, command.source},
        {u"command"_s, command.command},
        {u"arguments"_s, arguments ? arguments->toVariantMap() : QVariantMap()},
    };
}

QVariantMap CompletionModel::replaceEmoticon(QQuickTextDocument *document, int end, bool typing, const QStringList &declined) const
{
    QTextDocument *doc = document ? document->textDocument() : nullptr;
    if (!doc) {
        return {};
    }
    const QString text = doc->toPlainText();
    const auto found = emoticonBefore(text, end);
    if (!found || (typing && found->mayContinue)) {
        return {};
    }
    const QString typed = text.mid(found->start, found->end - found->start);
    if (declined.contains(typed)) {
        return {};
    }
    QTextCursor cursor(doc);
    cursor.setPosition(int(found->start));
    cursor.setPosition(int(found->end), QTextCursor::KeepAnchor);
    // Before the change: it makes the text area report a new text at once.
    const QVariantMap done{{u"start"_s, found->start}, {u"text"_s, typed}};
    cursor.insertText(found->emoji);
    return done;
}
}
