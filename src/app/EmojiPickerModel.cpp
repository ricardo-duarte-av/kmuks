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
        m_category = 0;
        rebuild();
        Q_EMIT stickersChanged();
        Q_EMIT categoryChanged();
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

void EmojiPickerModel::setCategory(int category)
{
    if (m_category != category) {
        m_category = category;
        refill();
        Q_EMIT categoryChanged();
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
    if (m_category >= m_categories.size()) {
        m_category = 0;
        Q_EMIT categoryChanged();
    }
    // Nothing used yet: start on the first real category.
    if (!m_stickers && m_category == 0 && m_categories.size() > 1 && m_categories.first().items.isEmpty()) {
        m_category = 1;
        Q_EMIT categoryChanged();
    }
    Q_EMIT categoriesChanged();
    refill();
}

void EmojiPickerModel::refill()
{
    beginResetModel();
    m_items.clear();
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
    } else if (m_category >= 0 && m_category < m_categories.size()) {
        m_items = m_categories[m_category].items;
    }
    endResetModel();
}

int EmojiPickerModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant EmojiPickerModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Item &item = m_items[index.row()];
    switch (role) {
    case EmojiRole:
        return item.emoji;
    case ImageRole:
        return item.mxc.isEmpty() || !m_account ? QUrl() : m_account->mediaImageUrl(item.mxc, !m_stickers);
    case ShortcodeRole:
        return item.shortcode;
    case NameRole:
        return item.name;
    default:
        return {};
    }
}

QHash<int, QByteArray> EmojiPickerModel::roleNames() const
{
    return {
        {EmojiRole, "emoji"},
        {ImageRole, "image"},
        {ShortcodeRole, "shortcode"},
        {NameRole, "name"},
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
