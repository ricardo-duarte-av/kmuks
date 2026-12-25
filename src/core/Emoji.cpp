// SPDX-License-Identifier: GPL-3.0-or-later
#include "Emoji.h"

#include "AccountStore.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

static void initEmojiResource()
{
    Q_INIT_RESOURCE(kmukscore_data);
}

namespace kmuks
{
EmojiData::EmojiData()
{
    initEmojiResource();
    QFile file(u":/kmuks/data/emoji.json"_s);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("kmuks: emoji list missing from the resources");
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    for (const QJsonValue &category : root.value(u"categories"_s).toArray()) {
        categories << category.toString();
    }
    const QJsonArray list = root.value(u"emoji"_s).toArray();
    emoji.reserve(list.size());
    for (const QJsonValue &value : list) {
        const QJsonObject object = value.toObject();
        Emoji e;
        e.text = object.value(u"u"_s).toString();
        e.name = object.value(u"n"_s).toString();
        for (const QJsonValue &shortcode : object.value(u"s"_s).toArray()) {
            e.shortcodes << shortcode.toString();
        }
        e.category = object.value(u"c"_s).toInt();
        emoji << e;
    }
}

const EmojiData &EmojiData::instance()
{
    static const EmojiData data;
    return data;
}

QList<int> EmojiData::search(const QString &query, int limit) const
{
    const QString needle = query.toLower();
    QList<int> exact;
    QList<int> prefix;
    QList<int> contains;
    for (int i = 0; i < emoji.size(); ++i) {
        const Emoji &e = emoji[i];
        bool isExact = false;
        bool isPrefix = false;
        bool isContained = false;
        for (const QString &shortcode : e.shortcodes) {
            if (shortcode == needle) {
                isExact = true;
            } else if (shortcode.startsWith(needle)) {
                isPrefix = true;
            } else if (shortcode.contains(needle)) {
                isContained = true;
            }
        }
        if (!isExact && !isPrefix && !isContained && e.name.contains(needle, Qt::CaseInsensitive)) {
            isContained = true;
        }
        if (isExact) {
            exact << i;
        } else if (isPrefix) {
            prefix << i;
        } else if (isContained) {
            contains << i;
        }
    }
    QList<int> result = exact + prefix + contains;
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

ImagePack ImagePack::parse(const QString &id, const QJsonObject &content, const QString &fallbackName)
{
    ImagePack pack;
    pack.id = id;
    const QJsonObject meta = content.value(u"pack"_s).toObject();
    pack.name = meta.value(u"display_name"_s).toString();
    if (pack.name.isEmpty()) {
        pack.name = fallbackName;
    }
    pack.avatarMxc = meta.value(u"avatar_url"_s).toString();
    const QJsonArray packUsage = meta.value(u"usage"_s).toArray();
    const bool defaultEmoticon = packUsage.isEmpty() || packUsage.contains(u"emoticon"_s);
    const bool defaultSticker = packUsage.isEmpty() || packUsage.contains(u"sticker"_s);

    struct Ordered {
        PackImage image;
        double order;
        bool emoticon;
        bool sticker;
    };
    QList<Ordered> images;
    QSet<QString> seen;
    const QJsonObject all = content.value(u"images"_s).toObject();
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QJsonObject image = it.value().toObject();
        const QString url = image.value(u"url"_s).toString();
        // The same picture under several shortcodes: once, under the first.
        if (!url.startsWith(u"mxc://"_s) || seen.contains(url)) {
            continue;
        }
        seen.insert(url);
        const QJsonArray usage = image.value(u"usage"_s).toArray();
        const bool hasUsage = image.contains(u"usage"_s);
        PackImage entry;
        entry.shortcode = it.key();
        entry.mxc = url;
        entry.body = image.value(u"body"_s).toString();
        if (entry.body.isEmpty()) {
            entry.body = it.key();
        }
        entry.info = image.value(u"info"_s).toObject();
        images << Ordered{entry,
                          image.value(u"fi.mau.msc4389.order"_s).toDouble(0),
                          hasUsage ? usage.contains(u"emoticon"_s) : defaultEmoticon,
                          hasUsage ? usage.contains(u"sticker"_s) : defaultSticker};
    }
    std::stable_sort(images.begin(), images.end(), [](const Ordered &a, const Ordered &b) {
        return a.order < b.order;
    });
    for (const Ordered &entry : images) {
        if (entry.emoticon) {
            pack.emoticons << entry.image;
        }
        if (entry.sticker) {
            pack.stickers << entry.image;
        }
    }
    return pack;
}

namespace
{
/** A room's pack under @p stateKey: the stable type first, then the unstable one. */
std::optional<ImagePack> roomPack(const RoomData &room, const QString &stateKey)
{
    for (const QString &type : {u"m.room.image_pack"_s, u"im.ponies.room_emotes"_s}) {
        const EventPtr event = room.stateEvent(type, stateKey);
        if (!event || !event->redactedBy.isEmpty() || !event->content.value(u"images"_s).isObject()) {
            continue;
        }
        const QString roomName = room.meta.name.isEmpty() ? room.meta.roomId : room.meta.name;
        return ImagePack::parse(room.meta.roomId + u'/' + type + u'/' + stateKey, event->content,
                                stateKey.isEmpty() ? roomName : roomName + u" - "_s + stateKey);
    }
    return std::nullopt;
}
}

QList<ImagePack> availableImagePacks(const AccountStore &store, const QString &roomId, bool includeRoomPacks)
{
    QList<ImagePack> packs;
    QSet<QString> seen;
    auto add = [&packs, &seen](const ImagePack &pack) {
        if ((pack.emoticons.isEmpty() && pack.stickers.isEmpty()) || seen.contains(pack.id)) {
            return;
        }
        seen.insert(pack.id);
        packs << pack;
    };

    for (const QString &type : {u"m.image_pack"_s, u"im.ponies.user_emotes"_s}) {
        const QJsonObject content = store.accountData(type);
        if (content.value(u"images"_s).isObject()) {
            add(ImagePack::parse(u"user"_s, content, u"Personal"_s));
            break;
        }
    }

    if (includeRoomPacks) {
        if (const RoomData *room = store.room(roomId)) {
            QStringList keys;
            for (const QString &type : {u"m.room.image_pack"_s, u"im.ponies.room_emotes"_s}) {
                for (const QString &key : room->state.value(type).keys()) {
                    if (!keys.contains(key)) {
                        keys << key;
                    }
                }
            }
            std::sort(keys.begin(), keys.end());
            for (const QString &key : keys) {
                if (const auto pack = roomPack(*room, key)) {
                    add(*pack);
                }
            }
        }
    }

    QJsonObject subscriptions = store.accountData(u"m.image_pack.rooms"_s);
    if (subscriptions.isEmpty()) {
        subscriptions = store.accountData(u"im.ponies.emote_rooms"_s);
    }
    struct Subscription {
        QString roomId;
        QString stateKey;
        double order;
    };
    QList<Subscription> subscribed;
    const QJsonObject rooms = subscriptions.value(u"rooms"_s).toObject();
    for (auto room = rooms.begin(); room != rooms.end(); ++room) {
        const QJsonObject keys = room.value().toObject();
        for (auto key = keys.begin(); key != keys.end(); ++key) {
            subscribed << Subscription{room.key(), key.key(), key.value().toObject().value(u"fi.mau.msc4377.order"_s).toDouble(0)};
        }
    }
    std::stable_sort(subscribed.begin(), subscribed.end(), [](const Subscription &a, const Subscription &b) {
        return a.order < b.order;
    });
    for (const Subscription &subscription : subscribed) {
        if (const RoomData *room = store.room(subscription.roomId)) {
            if (const auto pack = roomPack(*room, subscription.stateKey)) {
                add(*pack);
            }
        }
    }
    return packs;
}

QString customEmojiMarkdown(const PackImage &image)
{
    const QString title = image.body != image.shortcode ? image.body : u':' + image.shortcode + u':';
    QString escaped = title;
    escaped.replace(u"\\"_s, u"\\\\"_s).replace(u"\""_s, u"\\\""_s);
    return u"![:"_s + image.shortcode + u":]("_s + image.mxc + u" \"Emoji: "_s + escaped + u"\")"_s;
}

std::optional<Emoticon> emoticonBefore(const QString &text, qsizetype end)
{
    static const QHash<QString, QString> emoticons{
        {u":)"_s, u"🙂"_s},    {u":-)"_s, u"🙂"_s},  {u"=)"_s, u"🙂"_s},
        {u":D"_s, u"😄"_s},    {u":-D"_s, u"😄"_s},  {u"=D"_s, u"😄"_s},
        {u"xD"_s, u"😆"_s},    {u"XD"_s, u"😆"_s},
        {u";)"_s, u"😉"_s},    {u";-)"_s, u"😉"_s},
        {u":("_s, u"🙁"_s},    {u":-("_s, u"🙁"_s},  {u"=("_s, u"🙁"_s},
        {u":'("_s, u"😢"_s},   {u":'-("_s, u"😢"_s},
        {u":')"_s, u"🥲"_s},   {u":'-)"_s, u"🥲"_s},
        {u":P"_s, u"😛"_s},    {u":p"_s, u"😛"_s},   {u":-P"_s, u"😛"_s}, {u":-p"_s, u"😛"_s},
        {u";P"_s, u"😜"_s},    {u";p"_s, u"😜"_s},
        {u":O"_s, u"😮"_s},    {u":o"_s, u"😮"_s},   {u":-O"_s, u"😮"_s}, {u":-o"_s, u"😮"_s},
        {u":/"_s, u"😕"_s},    {u":-/"_s, u"😕"_s},
        {u":|"_s, u"😐"_s},    {u":-|"_s, u"😐"_s},
        {u":*"_s, u"😘"_s},    {u":-*"_s, u"😘"_s},
        {u">:("_s, u"😠"_s},   {u">:-("_s, u"😠"_s},
        {u"O:)"_s, u"😇"_s},   {u"O:-)"_s, u"😇"_s},
        {u"<3"_s, u"❤️"_s},     {u"</3"_s, u"💔"_s},
    };

    if (end <= 0 || end > text.size()) {
        return std::nullopt;
    }
    if (text.startsWith(u'/') && !text.startsWith(u"/me "_s)) {
        return std::nullopt;
    }
    qsizetype start = end;
    while (start > 0 && !text[start - 1].isSpace()) {
        --start;
    }
    const auto found = emoticons.constFind(text.mid(start, end - start));
    if (found == emoticons.cend()) {
        return std::nullopt;
    }
    // In code: after a run of backticks not closed yet by one as long.
    qsizetype open = 0;
    for (qsizetype i = 0; i < start;) {
        qsizetype run = 0;
        while (i + run < start && text[i + run] == u'`') {
            ++run;
        }
        if (run > 0 && open == 0) {
            open = run;
        } else if (run > 0 && run == open) {
            open = 0;
        }
        i += std::max<qsizetype>(run, 1);
    }
    if (open > 0) {
        return std::nullopt;
    }
    static const QSet<QString> prefixes{u":p"_s, u":o"_s, u"xD"_s, u"XD"_s};
    return Emoticon{start, end, *found, prefixes.contains(found.key())};
}
}
