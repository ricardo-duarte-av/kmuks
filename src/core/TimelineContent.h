// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AccountStore.h"

namespace kmuks
{
/** What a timeline event shows as. */
enum class ItemKind {
    Text,
    Emote,
    Notice,
    Image,
    Sticker,
    Video,
    Audio,
    File,
    Location,
    Poll,
    /** Several pictures and videos in one message (dm.filament.gallery). */
    Gallery,
    /** A state change shown as a one-line notice (joins, renames…). */
    State,
    Redacted,
    /** Encrypted and not (yet) decrypted. */
    Encrypted,
    /** Not shown otherwise (reactions, edits, unknown events): a line naming its type, if wanted. */
    Hidden,
    Unknown,
};

struct MediaInfo {
    QString mxc;
    bool encrypted = false;
    QString thumbnailMxc;
    bool thumbnailEncrypted = false;
    /** MSC2448 blurhash of the media (or of its thumbnail). */
    QString blurhash;
    int width = 0;
    int height = 0;
    QString mimeType;
    QString fileName;
    qint64 size = 0;
    qint64 durationMs = 0;
    /** A voice message (MSC3245). */
    bool voice = false;
    /** The audio's waveform (MSC1767/MSC3246), as sent: any scale. */
    QList<int> waveform;
    /** A video meant to play like a GIF: looping, without sound (fi.mau.gif, from bridges). */
    bool gifLike = false;
    /**
     * Hidden until asked for: "spoiler" (MSC4193 or MSC3725), "nsfw", "graphic" or "medical"
     * (MSC3725's other warnings), and the sender's words for why, if any. Empty if not hidden.
     */
    QString warning;
    QString warningText;
};

/** Marks a media message's @p content as a spoiler, as gomuks web does. */
void markAsSpoiler(QJsonObject &content);
/**
 * What of media @p content must also go as send_message's "extra": gomuks drops from
 * "base_content" the fields it doesn't know, a spoiler's among them, in a gallery's items too.
 */
QJsonObject spoilerExtra(const QJsonObject &content);

/** An event resolved for display: edits applied, media and relations pulled out. */
struct DisplayContent {
    ItemKind kind = ItemKind::Unknown;
    QString msgtype;
    /** Plain text body (after edits). */
    QString body;
    /** For media: the text sent with it (the body when it isn't just the file name). */
    QString caption;
    /** gomuks' sanitized HTML, when the message was formatted. */
    QString html;
    bool edited = false;
    /** Deleted, and shown anyway (RoomData::viewingRedacted). */
    bool redacted = false;
    bool bigEmoji = false;
    MediaInfo media;
    /** For a gallery: its pictures and videos (msgtype in each one's mimeType is not enough). */
    QList<MediaInfo> galleryItems;
    QList<ItemKind> galleryKinds;
    QString replyToEventId;
    QString threadRootEventId;
    /** The effective content after edits. */
    QJsonObject content;
};

/**
 * Whether an event is drawn as its own timeline row. Edits, reactions and redactions only change
 * other rows; most state events (power levels, join rules…) are noise in a chat view.
 */
/** What the user's preferences hide from the timeline (gomuks' show_* preferences). */
struct TimelineFilter {
    bool redacted = true;
    bool membership = true;
    bool profileChanges = true;
    /** gomuks' show_hidden_events: a line for each event not shown otherwise. */
    bool hidden = true;
};
bool isShownInTimeline(const Event &event, const TimelineFilter &filter = {});
/** Whether an event has a display of its own; if not, it is a hidden event. */
bool hasOwnDisplay(const Event &event);
/** A member event that only changes a joined member's name or avatar. */
bool isProfileChange(const Event &event);

DisplayContent resolveContent(const RoomData &room, const Event &event);

ItemKind kindOf(const QString &eventType, const QString &msgtype);
}
