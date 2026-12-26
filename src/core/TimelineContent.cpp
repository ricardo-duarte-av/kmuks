// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimelineContent.h"

#include <QJsonArray>
#include <QSet>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
const QSet<QString> &shownStateTypes()
{
    static const QSet<QString> types{
        u"m.room.member"_s,
        u"m.room.name"_s,
        u"m.room.topic"_s,
        u"m.room.avatar"_s,
        u"m.room.create"_s,
        u"m.room.encryption"_s,
        u"m.room.tombstone"_s,
        u"m.room.pinned_events"_s,
    };
    return types;
}

void readWarning(const QJsonObject &content, MediaInfo &media)
{
    const QJsonObject warning = content.value(u"town.robin.msc3725.content_warning"_s).toObject();
    if (!warning.isEmpty()) {
        const QString type = warning.value(u"type"_s).toString().section(u'.', -1);
        media.warning = type == u"nsfw"_s || type == u"graphic"_s || type == u"medical"_s ? type : u"spoiler"_s;
        media.warningText = warning.value(u"description"_s).toString();
    }
    for (const QString &key : {u"m.spoiler"_s, u"page.codeberg.everypizza.msc4193.spoiler"_s}) {
        if (content.value(key).toBool()) {
            if (media.warning.isEmpty()) {
                media.warning = u"spoiler"_s;
            }
            if (const QString reason = content.value(key + u".reason"_s).toString(); !reason.isEmpty()) {
                media.warningText = reason;
            }
        }
    }
    media.warningText = media.warningText.simplified();
    if (media.warningText.size() > 80) {
        media.warningText = media.warningText.left(79) + u'…';
    }
}

void readMedia(const QJsonObject &content, MediaInfo &media)
{
    if (content.contains(u"file"_s)) {
        media.mxc = content.value(u"file"_s).toObject().value(u"url"_s).toString();
        media.encrypted = true;
    } else {
        media.mxc = content.value(u"url"_s).toString();
    }
    readWarning(content, media);
    const QJsonObject info = content.value(u"info"_s).toObject();
    media.width = info.value(u"w"_s).toInt();
    media.height = info.value(u"h"_s).toInt();
    media.mimeType = info.value(u"mimetype"_s).toString();
    media.size = info.value(u"size"_s).toInteger();
    media.durationMs = info.value(u"duration"_s).toInteger();
    if (info.contains(u"thumbnail_file"_s)) {
        media.thumbnailMxc = info.value(u"thumbnail_file"_s).toObject().value(u"url"_s).toString();
        media.thumbnailEncrypted = true;
    } else {
        media.thumbnailMxc = info.value(u"thumbnail_url"_s).toString();
    }
    media.blurhash = info.value(u"xyz.amorgan.blurhash"_s).toString();
    if (media.blurhash.isEmpty()) {
        media.blurhash = info.value(u"thumbnail_info"_s).toObject().value(u"xyz.amorgan.blurhash"_s).toString();
    }
    media.fileName = content.value(u"filename"_s).toString();
    if (media.fileName.isEmpty()) {
        media.fileName = content.value(u"body"_s).toString();
    }
    media.voice = content.contains(u"org.matrix.msc3245.voice"_s) || content.contains(u"m.voice"_s);
    QJsonObject audio = content.value(u"org.matrix.msc1767.audio"_s).toObject();
    if (audio.isEmpty()) {
        audio = content.value(u"m.audio"_s).toObject();
    }
    for (const QJsonValue &sample : audio.value(u"waveform"_s).toArray()) {
        media.waveform << sample.toInt();
    }
    if (media.durationMs <= 0) {
        media.durationMs = audio.value(u"duration"_s).toInteger();
    }
    media.gifLike = info.value(u"fi.mau.gif"_s).toBool() || (info.value(u"fi.mau.loop"_s).toBool() && info.value(u"fi.mau.no_audio"_s).toBool());
}
}

void markAsSpoiler(QJsonObject &content)
{
    content.insert(u"page.codeberg.everypizza.msc4193.spoiler"_s, true);
    content.insert(u"town.robin.msc3725.content_warning"_s, QJsonObject{{u"type"_s, u"town.robin.msc3725.spoiler"_s}});
}

QJsonObject spoilerExtra(const QJsonObject &content)
{
    const auto marked = [](const QJsonObject &object) {
        return object.contains(u"page.codeberg.everypizza.msc4193.spoiler"_s);
    };
    QJsonObject extra;
    const QJsonArray items = content.value(u"items"_s).toArray();
    const bool inItems = std::any_of(items.begin(), items.end(), [&marked](const QJsonValue &item) {
        return marked(item.toObject());
    });
    if (inItems) {
        extra.insert(u"items"_s, items);
        extra.insert(u"itemtypes"_s, content.value(u"itemtypes"_s));
    }
    if (inItems || marked(content)) {
        markAsSpoiler(extra);
    }
    return extra;
}

ItemKind kindOf(const QString &eventType, const QString &msgtype)
{
    if (eventType == u"m.sticker"_s) {
        return ItemKind::Sticker;
    }
    if (eventType == u"m.room.encrypted"_s) {
        return ItemKind::Encrypted;
    }
    if (eventType == u"m.poll.start"_s || eventType == u"org.matrix.msc3381.poll.start"_s) {
        return ItemKind::Poll;
    }
    if (eventType != u"m.room.message"_s) {
        return shownStateTypes().contains(eventType) ? ItemKind::State : ItemKind::Unknown;
    }
    if (msgtype == u"m.emote"_s) {
        return ItemKind::Emote;
    }
    if (msgtype == u"m.notice"_s) {
        return ItemKind::Notice;
    }
    if (msgtype == u"m.image"_s) {
        return ItemKind::Image;
    }
    if (msgtype == u"m.video"_s) {
        return ItemKind::Video;
    }
    if (msgtype == u"m.audio"_s) {
        return ItemKind::Audio;
    }
    if (msgtype == u"m.file"_s) {
        return ItemKind::File;
    }
    if (msgtype == u"m.location"_s) {
        return ItemKind::Location;
    }
    if (msgtype == u"dm.filament.gallery"_s) {
        return ItemKind::Gallery;
    }
    return ItemKind::Text;
}

bool isProfileChange(const Event &event)
{
    if (event.effectiveType() != u"m.room.member"_s) {
        return false;
    }
    const QJsonObject prev = event.unsignedData.value(u"prev_content"_s).toObject();
    return event.content.value(u"membership"_s).toString() == u"join"_s && prev.value(u"membership"_s).toString() == u"join"_s;
}

bool isShownInTimeline(const Event &event, const TimelineFilter &filter)
{
    if (!filter.redacted && !event.redactedBy.isEmpty()) {
        return false;
    }
    if (event.effectiveType() == u"m.room.member"_s && event.hasStateKey) {
        if (!filter.membership) {
            return false;
        }
        if (!filter.profileChanges && isProfileChange(event)) {
            return false;
        }
    }
    return filter.hidden || hasOwnDisplay(event);
}

bool hasOwnDisplay(const Event &event)
{
    if (event.effectiveType() == u"m.room.member"_s && event.hasStateKey && event.redactedBy.isEmpty()) {
        // A member event that changes nothing shown (like gomuks web).
        const QJsonObject prev = event.unsignedData.value(u"prev_content"_s).toObject();
        if (!prev.isEmpty()) {
            bool same = true;
            for (const QString &key : {u"membership"_s, u"displayname"_s, u"avatar_url"_s}) {
                same = same && prev.value(key) == event.content.value(key);
            }
            if (same) {
                return false;
            }
        }
    }
    if (event.relationType == u"m.replace"_s && event.redactedBy.isEmpty()) {
        return false;
    }
    const QString type = event.effectiveType();
    if (type == u"m.reaction"_s || type == u"m.room.redaction"_s) {
        return false;
    }
    if (event.hasStateKey) {
        return shownStateTypes().contains(type);
    }
    if (!event.redactedBy.isEmpty()) {
        return true;
    }
    const ItemKind kind = kindOf(type, event.effectiveContent().value(u"msgtype"_s).toString());
    return kind != ItemKind::Unknown;
}

DisplayContent resolveContent(const RoomData &room, const Event &event)
{
    DisplayContent out;
    if (!hasOwnDisplay(event)) {
        out.kind = ItemKind::Hidden;
        return out;
    }
    if (!event.redactedBy.isEmpty()) {
        // Unless asked to see it, and there's something to see.
        if (!room.viewingRedacted.contains(event.rowId) || (event.content.isEmpty() && event.decrypted.isEmpty())) {
            out.kind = ItemKind::Redacted;
            return out;
        }
        out.redacted = true;
    }
    const QString type = event.effectiveType();
    QJsonObject content = event.effectiveContent();
    QJsonObject localContent = event.localContent;

    // Edits: gomuks points the original at its newest edit; show the edit's new content.
    if (event.lastEditRowId != 0) {
        if (const EventPtr edit = room.event(event.lastEditRowId); edit && edit->redactedBy.isEmpty()) {
            const QJsonObject newContent = edit->effectiveContent().value(u"m.new_content"_s).toObject();
            if (!newContent.isEmpty()) {
                // The relation (reply, thread) stays the original's.
                const QJsonValue relatesTo = content.value(u"m.relates_to"_s);
                content = newContent;
                if (!relatesTo.isUndefined()) {
                    content.insert(u"m.relates_to"_s, relatesTo);
                }
                localContent = edit->localContent;
                out.edited = true;
            }
        }
    }

    out.content = content;
    out.msgtype = content.value(u"msgtype"_s).toString();
    out.kind = event.hasStateKey ? ItemKind::State : kindOf(type, out.msgtype);
    if (out.kind == ItemKind::Encrypted && !event.decryptedType.isEmpty()) {
        out.kind = kindOf(event.decryptedType, out.msgtype);
    }
    out.body = content.value(u"body"_s).toString();
    out.html = localContent.value(u"sanitized_html"_s).toString();
    if (localContent.value(u"was_plaintext"_s).toBool()) {
        // Plain text gomuks only linkified: its line breaks are still plain "\n" (gomuks web keeps
        // them with white-space: pre-wrap), which rich text would show as spaces.
        out.html.replace(u'\n', u"<br>"_s);
    }
    out.bigEmoji = localContent.value(u"big_emoji"_s).toBool();

    switch (out.kind) {
    case ItemKind::Image:
    case ItemKind::Sticker:
    case ItemKind::Video:
    case ItemKind::Audio:
    case ItemKind::File:
        readMedia(content, out.media);
        // MSC2530: with a separate file name, the body is a caption.
        if (content.contains(u"filename"_s) && out.body != content.value(u"filename"_s).toString()) {
            out.caption = out.body;
        } else {
            out.html.clear();
        }
        break;
    case ItemKind::Gallery:
        for (const QJsonValue &value : content.value(u"items"_s).toArray()) {
            const QJsonObject item = value.toObject();
            const ItemKind itemKind = kindOf(u"m.room.message"_s, item.value(u"msgtype"_s).toString());
            if (itemKind != ItemKind::Image && itemKind != ItemKind::Video) {
                continue;
            }
            MediaInfo media;
            readMedia(item, media);
            if (media.mxc.isEmpty()) {
                continue;
            }
            out.galleryItems << media;
            out.galleryKinds << itemKind;
        }
        // The caption is the message's own text (gomuks sends it as the body).
        out.caption = out.body;
        {
            // A warning on the message is one for all in it.
            MediaInfo whole;
            readWarning(content, whole);
            for (MediaInfo &media : out.galleryItems) {
                if (media.warning.isEmpty()) {
                    media.warning = whole.warning;
                    media.warningText = whole.warningText;
                }
            }
        }
        if (out.galleryItems.isEmpty()) {
            out.kind = ItemKind::Text;
        } else {
            out.media = out.galleryItems.first();
        }
        break;
    default:
        break;
    }

    const QJsonObject relatesTo = content.value(u"m.relates_to"_s).toObject();
    out.replyToEventId = relatesTo.value(u"m.in_reply_to"_s).toObject().value(u"event_id"_s).toString();
    if (relatesTo.value(u"rel_type"_s).toString() == u"m.thread"_s) {
        out.threadRootEventId = relatesTo.value(u"event_id"_s).toString();
        // Thread fallbacks reply to the previous thread message; that is not a real reply.
        if (relatesTo.value(u"is_falling_back"_s).toBool()) {
            out.replyToEventId.clear();
        }
    }
    return out;
}
}
