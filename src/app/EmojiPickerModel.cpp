// SPDX-License-Identifier: GPL-3.0-or-later
#include "EmojiPickerModel.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/Emoji.h"

#include <KLocalizedString>

#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
const QString RecentType = u"io.element.recent_emoji"_s;

QString searchable(const QString &text)
{
    QString out = text.toLower();
    out.remove(u' ').remove(u'_');
    return out;
}

/** An icon for each Unicode category, in EmojiData's order. */
const char *const CategoryIcons[] = {"😀", "👋", "🐱", "🍔", "✈️", "⚽", "💡", "❤️", "🏳️"};
}

EmojiPickerModel::EmojiPickerModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void EmojiPickerModel::setAccount(Account *account)
{
    if (m_account == account) {
        return;
    }
    if (m_account) {
        disconnect(m_account, nullptr, this, nullptr);
    }
    m_account = account;
    if (m_account) {
        connect(m_account, &Account::accountDataChanged, this, [this](const QStringList &types) {
            for (const QString &type : types) {
                if (type == RecentType || type.contains(u"image_pack"_s) || type.contains(u"emote"_s)) {
                    rebuild();
                    return;
                }
            }
        });
        connect(m_account, &Account::emojiPacksChanged, this, &EmojiPickerModel::rebuild);
    }
    rebuild();
    Q_EMIT accountChanged();
}

void EmojiPickerModel::setRoomId(const QString &roomId)
{
    if (m_roomId != roomId) {
        m_roomId = roomId;
        rebuild();
        Q_EMIT roomIdChanged();
    }
}

void EmojiPickerModel::setRoomPacks(bool on)
{
    if (m_roomPacks != on) {
        m_roomPacks = on;
        rebuild();
        Q_EMIT roomPacksChanged();
    }
}

void EmojiPickerModel::setStickers(bool on)
{
    if (m_stickers != on) {
        m_stickers = on;
        rebuild();
        Q_EMIT stickersChanged();
    }
}

void EmojiPickerModel::setFilter(const QString &filter)
{
    if (m_filter != filter) {
        m_filter = filter;
        refill();
        Q_EMIT filterChanged();
    }
}

void EmojiPickerModel::setColumns(int columns)
{
    columns = std::max(1, columns);
    if (m_columns != columns) {
        m_columns = columns;
        refill();
        Q_EMIT columnsChanged();
    }
}

void EmojiPickerModel::reload()
{
    m_wanted = true;
    rebuild();
}

QVariantList EmojiPickerModel::categories() const
{
    QVariantList list;
    for (const Category &category : m_categories) {
        list << QVariantMap{
            {u"name"_s, category.name},
            {u"emoji"_s, category.emoji},
            {u"image"_s, category.imageMxc.isEmpty() || !m_account ? QUrl() : m_account->mediaImageUrl(category.imageMxc)},
        };
    }
    return list;
}

void EmojiPickerModel::rebuild()
{
    if (!m_wanted) {
        return;
    }
    m_categories.clear();
    if (m_account) {
        const QList<ImagePack> packs = availableImagePacks(*m_account->store(), m_roomId, m_roomPacks);
        if (!m_stickers) {
            const EmojiData &data = EmojiData::instance();
            // Frequently used: Unicode emoji and custom emoji (by mxc URI) alike.
            Category recent{i18nc("@title emoji category", "Frequently Used"), u"🕘"_s, {}, {}};
            const QJsonArray used = m_account->store()->accountData(RecentType).value(u"recent_emoji"_s).toArray();
            QList<std::pair<QString, int>> counted;
            for (const QJsonValue &entry : used) {
                const QJsonArray pair = entry.toArray();
                if (pair.size() == 2 && pair[0].isString()) {
                    counted.append({pair[0].toString(), pair[1].toInt()});
                }
            }
            std::stable_sort(counted.begin(), counted.end(), [](const auto &a, const auto &b) {
                return a.second > b.second;
            });
            for (const auto &[key, count] : std::as_const(counted)) {
                Q_UNUSED(count)
                if (key.startsWith(u"mxc://"_s)) {
                    for (const ImagePack &pack : packs) {
                        const auto it = std::find_if(pack.emoticons.cbegin(), pack.emoticons.cend(), [&key](const PackImage &image) {
                            return image.mxc == key;
                        });
                        if (it != pack.emoticons.cend()) {
                            recent.items << Item{{}, it->mxc, it->shortcode, it->body, it->info};
                            break;
                        }
                    }
                    continue;
                }
                // Emoji only: other clients keep text reactions ("lol", "+1") in the same list.
                // Matched without variation selectors, which clients add or leave out.
                QString bare = key;
                bare.remove(QChar(0xFE0F));
                const auto it = std::find_if(data.emoji.cbegin(), data.emoji.cend(), [&key, &bare](const Emoji &emoji) {
                    return emoji.text == key || QString(emoji.text).remove(QChar(0xFE0F)) == bare;
                });
                if (it == data.emoji.cend()) {
                    continue;
                }
                recent.items << Item{it->text, {}, it->shortcodes.value(0), it->name, {}};
                if (recent.items.size() >= 48) {
                    break;
                }
            }
            m_categories << recent;
            for (int c = 0; c < data.categories.size(); ++c) {
                Category category{data.categories[c], c < 9 ? QString::fromUtf8(CategoryIcons[c]) : QString(), {}, {}};
                m_categories << category;
            }
            for (const Emoji &emoji : data.emoji) {
                if (emoji.category + 1 < m_categories.size()) {
                    m_categories[emoji.category + 1].items << Item{emoji.text, {}, emoji.shortcodes.value(0), emoji.name, {}};
                }
            }
        }
        for (const ImagePack &pack : packs) {
            const QList<PackImage> &images = m_stickers ? pack.stickers : pack.emoticons;
            if (images.isEmpty()) {
                continue;
            }
            Category category{pack.name, {}, pack.avatarMxc.isEmpty() ? images.first().mxc : pack.avatarMxc, {}};
            for (const PackImage &image : images) {
                category.items << Item{{}, image.mxc, image.shortcode, image.body, image.info};
            }
            m_categories << category;
        }
    }
    Q_EMIT categoriesChanged();
    refill();
}

void EmojiPickerModel::refill()
{
    beginResetModel();
    m_items.clear();
    m_lines.clear();
    const auto addLines = [this](int category, int first) {
        for (int at = first; at < m_items.size(); at += m_columns) {
            m_lines << Line{category, {}, at, int(std::min<qsizetype>(m_columns, m_items.size() - at))};
        }
    };
    const QString needle = searchable(m_filter.trimmed());
    if (!needle.isEmpty()) {
        // Everything matching, without the frequently used duplicates.
        for (int c = m_stickers ? 0 : 1; c < m_categories.size(); ++c) {
            for (const Item &item : std::as_const(m_categories[c].items)) {
                if (searchable(item.shortcode).contains(needle) || searchable(item.name).contains(needle)) {
                    m_items << item;
                }
            }
        }
        if (!m_items.isEmpty()) {
            m_lines << Line{-1, i18nc("@title", "Search results"), 0, 0};
            addLines(-1, 0);
        }
    } else {
        for (int c = 0; c < m_categories.size(); ++c) {
            const Category &category = m_categories[c];
            if (category.items.isEmpty()) {
                continue; // nothing used yet
            }
            const int first = int(m_items.size());
            m_items << category.items;
            m_lines << Line{c, category.name, first, 0};
            addLines(c, first);
        }
    }
    endResetModel();
}

int EmojiPickerModel::headerLine(int category) const
{
    for (int i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].category == category && m_lines[i].count == 0) {
            return i;
        }
    }
    return -1;
}

int EmojiPickerModel::categoryOfLine(int line) const
{
    return line >= 0 && line < m_lines.size() ? m_lines[line].category : -1;
}

int EmojiPickerModel::lineOfItem(int item) const
{
    for (int i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].count > 0 && item >= m_lines[i].first && item < m_lines[i].first + m_lines[i].count) {
            return i;
        }
    }
    return -1;
}

int EmojiPickerModel::move(int item, int dx, int dy) const
{
    if (m_items.isEmpty()) {
        return -1;
    }
    if (item < 0 || item >= m_items.size()) {
        return 0;
    }
    if (dx != 0) {
        return std::clamp(item + dx, 0, int(m_items.size()) - 1);
    }
    int line = lineOfItem(item);
    const int column = item - m_lines[line].first;
    // The next line with items that way (headers skipped), at the same column or its last item.
    do {
        line += dy > 0 ? 1 : -1;
    } while (line >= 0 && line < m_lines.size() && m_lines[line].count == 0);
    if (line < 0 || line >= m_lines.size()) {
        return item;
    }
    return m_lines[line].first + std::min(column, m_lines[line].count - 1);
}

int EmojiPickerModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_lines.size());
}

QVariant EmojiPickerModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Line &line = m_lines[index.row()];
    switch (role) {
    case HeaderRole:
        return line.header;
    case FirstRole:
        return line.first;
    case CellsRole: {
        QVariantList cells;
        for (int i = line.first; i < line.first + line.count; ++i) {
            const Item &item = m_items[i];
            cells << QVariantMap{
                {u"index"_s, i},
                {u"emoji"_s, item.emoji},
                {u"image"_s, item.mxc.isEmpty() || !m_account ? QUrl() : m_account->mediaImageUrl(item.mxc, !m_stickers)},
                {u"shortcode"_s, item.shortcode},
                {u"name"_s, item.name},
            };
        }
        return cells;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> EmojiPickerModel::roleNames() const
{
    return {
        {HeaderRole, "header"},
        {CellsRole, "cells"},
        {FirstRole, "first"},
    };
}

QVariantMap EmojiPickerModel::chooseText(const QString &text)
{
    if (text.isEmpty()) {
        return {};
    }
    // Into the shared recent list as gomuks web does (shown here only if it is an emoji).
    countUse(text);
    return {{u"emoji"_s, text}, {u"text"_s, true}};
}

QVariantMap EmojiPickerModel::choose(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    const Item item = m_items[row];
    if (!item.emoji.isEmpty()) {
        countUse(item.emoji);
        return {{u"emoji"_s, item.emoji}};
    }
    if (!m_stickers) {
        countUse(item.mxc);
    }
    const PackImage image{item.shortcode, item.mxc, item.name, item.info};
    return {
        {u"mxc"_s, item.mxc},
        {u"shortcode"_s, item.shortcode},
        {u"body"_s, item.name},
        {u"info"_s, item.info.toVariantMap()},
        {u"markdown"_s, customEmojiMarkdown(image)},
    };
}

void EmojiPickerModel::countUse(const QString &key)
{
    if (!m_account) {
        return;
    }
    // As gomuks web does: most recent first, at most 100.
    QJsonObject content = m_account->store()->accountData(RecentType);
    QJsonArray list = content.value(u"recent_emoji"_s).toArray();
    int count = 1;
    for (qsizetype i = 0; i < list.size(); ++i) {
        const QJsonArray pair = list[i].toArray();
        if (pair.size() == 2 && pair[0].toString() == key) {
            count = pair[1].toInt() + 1;
            list.removeAt(i);
            break;
        }
    }
    list.prepend(QJsonArray{key, count});
    while (list.size() > 100) {
        list.removeLast();
    }
    content.insert(u"recent_emoji"_s, list);
    m_account->setAccountData(RecentType, content.toVariantMap(), QJSValue());
}
}
