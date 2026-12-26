// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QJsonObject>
#include <QUrl>

#include <functional>
#include <memory>

#include "core/Thumbnail.h"

class QIODevice;
class QNetworkReply;

namespace kmuks
{
class Account;

/**
 * Files going to and from gomuks for one account: attachments opened or saved (gomuks decrypts
 * end-to-end encrypted ones), and files uploaded to be sent. Progress is reported per transfer ID.
 */
class MediaTransfers : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Each Account has one")

    Q_PROPERTY(bool uploading READ uploading NOTIFY uploadsChanged)
    Q_PROPERTY(double uploadProgress READ uploadProgress NOTIFY uploadsChanged)

public:
    explicit MediaTransfers(Account *account);

    /** Downloads an attachment to the cache and opens it with the default application. */
    Q_INVOKABLE QString open(const QString &mxc, bool encrypted, const QString &fileName);
    /**
     * Downloads an attachment to the cache (once: later calls find it there) and announces it with
     * fetched(), for playing it here.
     */
    Q_INVOKABLE QString fetch(const QString &mxc, bool encrypted, const QString &fileName);
    /**
     * Downloads media known only by its URI (an mxc:// link in a message), to see what it is:
     * @p done({kind, mxc, encrypted, fileName, file, source}, error). "kind" is "image" (to show
     * "source" here), "file" (to open the local "file"), or "unknown": not something to open by
     * a click on a link (programs, or who knows what), only to save.
     */
    Q_INVOKABLE void inspect(const QString &mxc, const QJSValue &done);
    /**
     * Uploads @p file unencrypted (an avatar), pictures over 1024 px scaled down first:
     * @p done(mxc, error).
     */
    Q_INVOKABLE void uploadPublic(const QUrl &file, const QJSValue &done);
    /** Downloads an attachment to @p target (a local file URL). */
    Q_INVOKABLE QString save(const QString &mxc, bool encrypted, const QUrl &target);
    /** Uploads @p file and sends it to @p roomId, with an optional caption. */
    Q_INVOKABLE QString sendFile(const QString &roomId, const QUrl &file, const QString &caption = {}, const QString &replyToEventId = {});
    /**
     * Sends @p files to @p roomId: as one gallery message (dm.filament.gallery, as gomuks web
     * does) if @p gallery, or one message each. The caption goes with the gallery, or the first.
     * With @p spoiler, pictures and videos are hidden until asked for, and go one message each:
     * gomuks drops the mark from a gallery's items, and other clients would show them.
     */
    Q_INVOKABLE void sendFiles(const QString &roomId, const QList<QUrl> &files, const QString &caption, bool gallery, const QString &replyToEventId = {}, bool spoiler = false);
    /**
     * Sends a recorded voice message: as audio marked as voice (MSC3245), with its duration and
     * waveform (gomuks adds them itself only if it has ffmpeg).
     */
    Q_INVOKABLE void sendVoice(const QString &roomId, const QUrl &file, qint64 durationMs, const QString &mimeType, const QString &replyToEventId = {});
    /** Whether every file is a picture or a video (what a gallery may hold). */
    Q_INVOKABLE static bool canBeGallery(const QList<QUrl> &files);
    /** The MIME type of a local file. */
    Q_INVOKABLE static QString mimeType(const QUrl &file);
    /**
     * Files in the clipboard, to send: copied files, or a copied picture saved to a temporary
     * PNG. Empty if the clipboard holds neither.
     */
    Q_INVOKABLE static QList<QUrl> clipboardFiles();
    Q_INVOKABLE void cancel(const QString &transferId);

    bool uploading() const;
    double uploadProgress() const;

Q_SIGNALS:
    void progress(const QString &transferId, qint64 done, qint64 total);
    /** @p error is empty on success. */
    void finished(const QString &transferId, const QString &error);
    void uploadsChanged();
    /** A file could not be sent. */
    void sendFailed(const QString &error);
    /** A fetch() is done: @p file is the local copy, or empty with @p error. */
    void fetched(const QString &transferId, const QUrl &file, const QString &error);

private:
    struct Transfer {
        QPointer<QNetworkReply> reply;
        bool upload = false;
        qint64 done = 0;
        qint64 total = 0;
    };
    /** A file on its way: sent once it's uploaded and its thumbnail is made (and uploaded). */
    /** Files sent together as one gallery: each fills its slot, the last one sends. */
    struct Gallery {
        QString roomId;
        QString caption;
        QString replyTo;
        QList<QJsonObject> items;
        int remaining = 0;
        bool failed = false;
    };
    struct PendingSend {
        QString roomId;
        QString caption;
        QString replyTo;
        std::shared_ptr<Gallery> gallery;
        int galleryIndex = 0;
        bool encrypt = false;
        bool video = false;
        /** What gomuks made of the upload; empty until then. */
        QJsonObject content;
        bool prepared = false;
        Thumbnail thumbnail;
        qint64 durationMs = 0;
        bool voice = false;
        bool spoiler = false;
        QList<int> waveform;
    };
    /** Uploads @p device through gomuks; @p done gets gomuks' content, or an error (empty if cancelled). */
    void upload(const QString &id,
                std::shared_ptr<QIODevice> device,
                const QString &mime,
                const QString &fileName,
                bool encrypt,
                bool trackProgress,
                std::function<void(const QJsonObject &, const QString &)> done,
                bool voice = false);
    void sendWhenReady(const QString &id, const std::shared_ptr<PendingSend> &send);
    void enqueueSend(const QString &id, const std::shared_ptr<PendingSend> &send);
    QString cachePath(const QString &mxc, const QString &fileName) const;
    /** Fetches in progress: transfer ID → cache path, and the reverse. */
    QHash<QString, QString> m_fetchPaths;
    QHash<QString, QString> m_fetchIds;
    QString startSend(const QString &roomId,
                      const QUrl &file,
                      const QString &caption,
                      const QString &replyToEventId,
                      const std::shared_ptr<Gallery> &gallery,
                      int galleryIndex,
                      bool spoiler = false);
    void galleryItemDone(const std::shared_ptr<Gallery> &gallery);
    void sendMessage(const QString &roomId, const QJsonObject &content, const QString &caption, const QString &replyTo);
    QString download(const QString &mxc, bool encrypted, const QString &path, bool openWhenDone);
    QUrl mediaUrl(const QString &mxc, bool encrypted) const;
    void finish(const QString &id, const QString &error);

    Account *m_account;
    QHash<QString, Transfer> m_transfers;
};
}
