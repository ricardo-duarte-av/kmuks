// SPDX-License-Identifier: GPL-3.0-or-later
#include "MediaTransfers.h"

#include "Account.h"
#include "core/AccountStore.h"
#include "core/GomuksHttp.h"
#include "core/Outbox.h"
#include "core/ServerUrl.h"
#include "core/Thumbnail.h"
#include "core/TimelineContent.h"
#include "core/AudioWaveform.h"
#include "core/VideoFrameGrabber.h"

#include <KLocalizedString>

#include <QBuffer>
#include <QImage>
#include <QDateTime>
#include <QMimeData>
#include <QGuiApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrlQuery>
#include <QUuid>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTransfers, "kmuks.media", QtInfoMsg)

namespace kmuks
{
namespace
{
/** A name safe to use as a file name: no directories, never empty. */
QString safeFileName(const QString &name)
{
    QString out = QFileInfo(name).fileName();
    out.replace(u'/', u'_');
    out.replace(QChar(0), u'_');
    if (out.isEmpty() || out == u"."_s || out == u".."_s) {
        out = u"attachment"_s;
    }
    return out;
}
}

MediaTransfers::MediaTransfers(Account *account)
    : QObject(account)
    , m_account(account)
{
}

QUrl MediaTransfers::mediaUrl(const QString &mxc, bool encrypted) const
{
    if (!mxc.startsWith(u"mxc://"_s)) {
        return {};
    }
    const QStringList parts = mxc.mid(6).split(u'/');
    if (parts.size() != 2 || parts[0].isEmpty() || parts[1].isEmpty()) {
        return {};
    }
    QUrl url = gomuksUrl(m_account->server(), {u"media"_s, parts[0], parts[1]});
    url.setQuery(encrypted ? u"encrypted=true"_s : u"encrypted=false"_s);
    return url;
}

QString MediaTransfers::cachePath(const QString &mxc, const QString &fileName) const
{
    // One folder per media ID, so two files with the same name don't collide.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/files/"_s + m_account->id() + u'/'
        + QString::fromLatin1(QUrl::toPercentEncoding(mxc.mid(6), {}, "/").replace('/', '_'));
    return dir + u'/' + safeFileName(fileName);
}

QString MediaTransfers::fetch(const QString &mxc, bool encrypted, const QString &fileName)
{
    const QString path = cachePath(mxc, fileName.isEmpty() ? u"media"_s : fileName);
    if (const auto it = m_fetchIds.constFind(path); it != m_fetchIds.constEnd()) {
        return *it; // Already on its way.
    }
    if (QFileInfo::exists(path)) {
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QMetaObject::invokeMethod(
            this,
            [this, id, path] {
                Q_EMIT fetched(id, QUrl::fromLocalFile(path), {});
            },
            Qt::QueuedConnection);
        return id;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    qCDebug(lcTransfers) << "Fetching" << mxc << "to" << path;
    const QString id = download(mxc, encrypted, path, false);
    m_fetchPaths.insert(id, path);
    m_fetchIds.insert(path, id);
    return id;
}

void MediaTransfers::inspect(const QString &mxc, const QJSValue &done)
{
    const auto answer = [this, mxc, done](const QString &path, bool encrypted, const QString &error) {
        QVariantMap result;
        if (error.isEmpty()) {
            // The link says nothing of what it is, so go by the content.
            const QMimeType mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchContent);
            const auto is = [&mime](const QString &type) {
                return mime.inherits(type);
            };
            const bool safe = !mime.isDefault() && !is(u"application/x-executable"_s) && !is(u"application/x-desktop"_s)
                && !is(u"application/x-msdownload"_s) && !is(u"application/x-ms-dos-executable"_s)
                && !is(u"application/vnd.microsoft.portable-executable"_s) && !is(u"application/x-java-archive"_s)
                && !is(u"application/x-msi"_s);
            QString file = path;
            const QString suffix = mime.preferredSuffix();
            // With its suffix, other programs know what it is.
            if (safe && !suffix.isEmpty() && !path.endsWith(u'.' + suffix) && QFile::rename(path, path + u'.' + suffix)) {
                file += u'.' + suffix;
            }
            result = {
                {u"kind"_s, !safe ? u"unknown"_s : mime.name().startsWith(u"image/"_s) ? u"image"_s : u"file"_s},
                {u"mxc"_s, mxc},
                {u"encrypted"_s, encrypted},
                {u"fileName"_s, QFileInfo(file).fileName()},
                {u"file"_s, QUrl::fromLocalFile(file)},
                {u"source"_s, m_account->mediaUrl(mxc, encrypted)},
            };
        }
        QJSValue callback = done;
        QJSEngine *engine = qjsEngine(m_account);
        if (callback.isCallable() && engine) {
            // Qt's message starts with gomuks' address: the server's reason is enough.
            const QString reply = u" - server replied: "_s;
            const qsizetype at = error.lastIndexOf(reply);
            callback.call({engine->toScriptValue(result), QJSValue(at < 0 ? error : error.mid(at + reply.size()))});
        }
    };

    // In a folder of its own: not to be mistaken for an attachment, whose name its sender chose.
    const QString path = cachePath(mxc, mxc.section(u'/', -1));
    const QDir dir(QFileInfo(path).absolutePath() + u"/link"_s);
    const QString target = dir.filePath(QFileInfo(path).fileName());
    // Here since an earlier click: whether encrypted is in the folder's name.
    for (const bool encrypted : {false, true}) {
        const QFileInfoList files = QDir(dir.path() + (encrypted ? u"-e2ee"_s : QString())).entryInfoList(QDir::Files);
        if (!files.isEmpty()) {
            answer(files.first().absoluteFilePath(), encrypted, {});
            return;
        }
    }
    const auto get = [this](const QString &mxc, bool encrypted, const QString &path, std::function<void(const QString &)> then) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        const QString id = download(mxc, encrypted, path, false);
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = connect(this, &MediaTransfers::finished, this, [id, connection, then](const QString &transfer, const QString &error) {
            if (transfer == id) {
                const auto next = then;
                const QString why = error;
                disconnect(*connection);
                next(why);
            }
        });
    };
    get(mxc, false, target, [get, answer, mxc, target, dir](const QString &error) {
        if (error.isEmpty()) {
            answer(target, false, {});
            return;
        }
        // Media sent encrypted: gomuks has the key if it has seen the message, but wants to be told.
        const QString decrypted = dir.path() + u"-e2ee/"_s + QFileInfo(target).fileName();
        get(mxc, true, decrypted, [answer, decrypted, error](const QString &second) {
            answer(decrypted, true, second.isEmpty() ? QString() : error);
        });
    });
}

QString MediaTransfers::open(const QString &mxc, bool encrypted, const QString &fileName)
{
    const QString path = cachePath(mxc, fileName);
    const QString dir = QFileInfo(path).absolutePath();
    if (QFileInfo::exists(path)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QMetaObject::invokeMethod(
            this,
            [this, id] {
                Q_EMIT finished(id, {});
            },
            Qt::QueuedConnection);
        return id;
    }
    QDir().mkpath(dir);
    return download(mxc, encrypted, path, true);
}

QString MediaTransfers::save(const QString &mxc, bool encrypted, const QUrl &target)
{
    if (!target.isLocalFile()) {
        return {};
    }
    return download(mxc, encrypted, target.toLocalFile(), false);
}

void MediaTransfers::uploadPublic(const QUrl &file, const QJSValue &done)
{
    const QString path = file.toLocalFile();
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    std::shared_ptr<QIODevice> device;
    QString uploadMime = mime;
    QString name = QFileInfo(path).fileName();
    QImage image;
    if (mime.startsWith(u"image/"_s) && mime != u"image/gif"_s && image.load(path) && qMax(image.width(), image.height()) > 1024) {
        // Avatars are shown small: no need to send a camera's full picture.
        auto buffer = std::make_shared<QBuffer>();
        buffer->open(QIODevice::WriteOnly);
        image.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(buffer.get(), "PNG");
        buffer->close();
        buffer->open(QIODevice::ReadOnly);
        device = buffer;
        uploadMime = u"image/png"_s;
        name = QFileInfo(path).completeBaseName() + u".png"_s;
    } else {
        auto f = std::make_shared<QFile>(path);
        if (!f->open(QIODevice::ReadOnly)) {
            QJSValue callback = done;
            if (callback.isCallable()) {
                callback.call({QJSValue(QString()), QJSValue(f->errorString())});
            }
            return;
        }
        device = f;
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_transfers.insert(id, {});
    upload(id, device, uploadMime, name, false, false, [this, id, done](const QJsonObject &content, const QString &error) {
        m_transfers.remove(id);
        QJSValue callback = done;
        if (callback.isCallable()) {
            callback.call({QJSValue(content.value(u"url"_s).toString()), QJSValue(error)});
        }
    });
}

QString MediaTransfers::download(const QString &mxc, bool encrypted, const QString &path, bool openWhenDone)
{
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QUrl url = mediaUrl(mxc, encrypted);
    m_transfers.insert(id, {});
    if (url.isEmpty()) {
        QMetaObject::invokeMethod(
            this,
            [this, id] {
                finish(id, i18nc("@info", "Not a valid attachment"));
            },
            Qt::QueuedConnection);
        return id;
    }
    GomuksHttp *http = m_account->http();
    http->ensureToken([this, http, id, url, path, openWhenDone](const AuthResult &auth) {
        if (!m_transfers.contains(id)) {
            return;
        }
        if (auth.outcome != AuthResult::Success) {
            finish(id, i18nc("@info", "Not logged in to gomuks"));
            return;
        }
        auto file = std::make_shared<QSaveFile>(path);
        if (!file->open(QIODevice::WriteOnly)) {
            finish(id, file->errorString());
            return;
        }
        QNetworkRequest request = http->authorizedRequest(url);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferNetwork);
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        QNetworkReply *reply = http->nam()->get(request);
        m_transfers[id].reply = reply;
        connect(reply, &QNetworkReply::readyRead, this, [reply, file] {
            file->write(reply->readAll());
        });
        connect(reply, &QNetworkReply::downloadProgress, this, [this, id](qint64 done, qint64 total) {
            Q_EMIT progress(id, done, total);
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, file, id, path, openWhenDone] {
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
                file->cancelWriting();
                finish(id, reply->error() == QNetworkReply::OperationCanceledError ? QString() : reply->errorString());
                return;
            }
            file->write(reply->readAll());
            if (!file->commit()) {
                finish(id, file->errorString());
                return;
            }
            if (openWhenDone) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            }
            finish(id, {});
        });
    });
    return id;
}

void MediaTransfers::sendVoice(const QString &roomId, const QUrl &fileUrl, qint64 durationMs, const QString &mimeType, const QString &replyToEventId)
{
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto file = std::make_shared<QFile>(fileUrl.toLocalFile());
    if (!fileUrl.isLocalFile() || !file->open(QIODevice::ReadOnly)) {
        QMetaObject::invokeMethod(
            this,
            [this, id, error = file->errorString()] {
                Q_EMIT finished(id, i18nc("@info", "Cannot read the recording: %1", error));
            },
            Qt::QueuedConnection);
        return;
    }
    const RoomData *room = m_account->store()->room(roomId);
    auto send = std::make_shared<PendingSend>();
    send->roomId = roomId;
    send->replyTo = replyToEventId;
    send->encrypt = room && room->meta.encrypted;
    send->voice = true;
    send->durationMs = durationMs;
    m_transfers.insert(id, {nullptr, true, 0, file->size()});
    Q_EMIT uploadsChanged();

    AudioWaveform::compute(fileUrl, 100, this, [this, id, send](const QList<int> &levels, qint64 decodedMs) {
        send->waveform = levels;
        if (send->durationMs <= 0) {
            send->durationMs = decodedMs;
        }
        send->prepared = true;
        sendWhenReady(id, send);
    });
    upload(
        id,
        file,
        mimeType,
        QFileInfo(*file).fileName(),
        send->encrypt,
        true,
        [this, id, send](const QJsonObject &content, const QString &error) {
            if (content.isEmpty()) {
                finish(id, error);
                return;
            }
            send->content = content;
            sendWhenReady(id, send);
        },
        true);
}

bool MediaTransfers::canBeGallery(const QList<QUrl> &files)
{
    return !files.isEmpty() && std::all_of(files.cbegin(), files.cend(), [](const QUrl &file) {
        const QString mime = mimeType(file);
        return (mime.startsWith(u"image/"_s) && mime != u"image/svg+xml"_s) || mime.startsWith(u"video/"_s);
    });
}

QString MediaTransfers::mimeType(const QUrl &file)
{
    return QMimeDatabase().mimeTypeForFile(file.toLocalFile()).name();
}

QList<QUrl> MediaTransfers::clipboardFiles()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data) {
        return {};
    }
    QList<QUrl> files;
    if (data->hasUrls()) {
        for (const QUrl &url : data->urls()) {
            if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
                files << url;
            }
        }
        if (!files.isEmpty()) {
            return files;
        }
    }
    if (data->hasImage()) {
        const QImage image = qvariant_cast<QImage>(data->imageData());
        if (image.isNull()) {
            return {};
        }
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/pasted"_s;
        QDir().mkpath(dir);
        const QString path = dir + u"/Pasted picture "_s + QDateTime::currentDateTime().toString(u"yyyy-MM-dd hh.mm.ss"_s) + u".png"_s;
        if (image.save(path, "PNG")) {
            files << QUrl::fromLocalFile(path);
        }
    }
    return files;
}

void MediaTransfers::sendFiles(const QString &roomId, const QList<QUrl> &files, const QString &caption, bool gallery, const QString &replyToEventId, bool spoiler)
{
    if (files.isEmpty()) {
        return;
    }
    if (!gallery || spoiler || files.size() == 1 || !canBeGallery(files)) {
        for (qsizetype i = 0; i < files.size(); ++i) {
            startSend(roomId, files[i], i == 0 ? caption : QString(), i == 0 ? replyToEventId : QString(), nullptr, 0, spoiler);
        }
        return;
    }
    auto batch = std::make_shared<Gallery>();
    batch->roomId = roomId;
    batch->caption = caption;
    batch->replyTo = replyToEventId;
    batch->items.resize(files.size());
    batch->remaining = int(files.size());
    for (qsizetype i = 0; i < files.size(); ++i) {
        startSend(roomId, files[i], {}, {}, batch, int(i), spoiler);
    }
}

QString MediaTransfers::sendFile(const QString &roomId, const QUrl &fileUrl, const QString &caption, const QString &replyToEventId)
{
    return startSend(roomId, fileUrl, caption, replyToEventId, nullptr, 0);
}

QString MediaTransfers::startSend(const QString &roomId,
                                  const QUrl &fileUrl,
                                  const QString &caption,
                                  const QString &replyToEventId,
                                  const std::shared_ptr<Gallery> &gallery,
                                  int galleryIndex,
                                  bool spoiler)
{
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto file = std::make_shared<QFile>(fileUrl.toLocalFile());
    if (!fileUrl.isLocalFile() || !file->open(QIODevice::ReadOnly)) {
        if (gallery) {
            gallery->failed = true;
        }
        QMetaObject::invokeMethod(
            this,
            [this, id, error = file->errorString()] {
                Q_EMIT finished(id, i18nc("@info", "Cannot read the file: %1", error));
            },
            Qt::QueuedConnection);
        return id;
    }
    const RoomData *room = m_account->store()->room(roomId);
    auto send = std::make_shared<PendingSend>();
    send->roomId = roomId;
    send->caption = caption;
    send->replyTo = replyToEventId;
    send->gallery = gallery;
    send->galleryIndex = galleryIndex;
    send->encrypt = room && room->meta.encrypted;
    const QString path = file->fileName();
    const QString mime = QMimeDatabase().mimeTypeForFile(QFileInfo(*file)).name();
    send->video = mime.startsWith(u"video/"_s);
    send->spoiler = spoiler && (send->video || mime.startsWith(u"image/"_s));

    m_transfers.insert(id, {nullptr, true, 0, file->size()});
    Q_EMIT uploadsChanged();

    // The thumbnail and blurhash are made while the file goes up: gomuks makes no thumbnail for
    // pictures, and one for videos only if its machine has ffmpeg.
    if (mime.startsWith(u"image/"_s) && mime != u"image/svg+xml"_s) {
        auto *watcher = new QFutureWatcher<Thumbnail>(this);
        connect(watcher, &QFutureWatcher<Thumbnail>::finished, this, [this, watcher, id, send] {
            send->thumbnail = watcher->result();
            send->prepared = true;
            watcher->deleteLater();
            sendWhenReady(id, send);
        });
        watcher->setFuture(QtConcurrent::run([path] {
            return thumbnailOfImageFile(path);
        }));
    } else if (send->video) {
        VideoFrameGrabber::grab(fileUrl, this, [this, id, send](const QImage &frame, qint64 durationMs) {
            if (!frame.isNull()) {
                send->thumbnail = makeThumbnail(frame);
            }
            send->durationMs = durationMs;
            send->prepared = true;
            sendWhenReady(id, send);
        });
    } else {
        send->prepared = true;
    }

    upload(id, file, mime, QFileInfo(*file).fileName(), send->encrypt, true, [this, id, send](const QJsonObject &content, const QString &error) {
        if (content.isEmpty()) {
            if (send->gallery) {
                // One file missing: the others still go, as a smaller gallery.
                send->gallery->failed = true;
                galleryItemDone(send->gallery);
            }
            finish(id, error);
            return;
        }
        send->content = content;
        sendWhenReady(id, send);
    });
    return id;
}

void MediaTransfers::upload(const QString &id,
                            std::shared_ptr<QIODevice> device,
                            const QString &mime,
                            const QString &fileName,
                            bool encrypt,
                            bool trackProgress,
                            std::function<void(const QJsonObject &, const QString &)> done,
                            bool voice)
{
    QUrl url = gomuksUrl(m_account->server(), {u"upload"_s});
    QUrlQuery query;
    query.addQueryItem(u"encrypt"_s, encrypt ? u"true"_s : u"false"_s);
    query.addQueryItem(u"filename"_s, fileName);
    if (voice) {
        query.addQueryItem(u"voice_message"_s, u"true"_s);
    }
    url.setQuery(query);

    GomuksHttp *http = m_account->http();
    http->ensureToken([this, http, id, url, device, mime, trackProgress, done](const AuthResult &auth) {
        if (!m_transfers.contains(id)) {
            return;
        }
        if (auth.outcome != AuthResult::Success) {
            done({}, i18nc("@info", "Not logged in to gomuks"));
            return;
        }
        QNetworkRequest request = http->authorizedRequest(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, mime);
        // Large files take a while, and gomuks answers only once the homeserver has them.
        request.setTransferTimeout(0);
        QNetworkReply *reply = http->nam()->post(request, device.get());
        m_transfers[id].reply = reply;
        if (trackProgress) {
            connect(reply, &QNetworkReply::uploadProgress, this, [this, id](qint64 sent, qint64 total) {
                auto it = m_transfers.find(id);
                if (it != m_transfers.end() && total > 0) {
                    it->done = sent;
                    it->total = total;
                    Q_EMIT progress(id, sent, total);
                    Q_EMIT uploadsChanged();
                }
            });
        }
        connect(reply, &QNetworkReply::finished, this, [reply, device, done] {
            reply->deleteLater();
            device->close();
            const QByteArray body = reply->readAll();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject content = QJsonDocument::fromJson(body).object();
            if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300 || content.isEmpty()) {
                QString error = content.value(u"error"_s).toString();
                if (error.isEmpty()) {
                    error = reply->error() == QNetworkReply::OperationCanceledError ? QString() : reply->errorString();
                }
                qCWarning(lcTransfers) << "Upload failed:" << status << error;
                done({}, error);
                return;
            }
            done(content, {});
        });
    });
}

void MediaTransfers::sendWhenReady(const QString &id, const std::shared_ptr<PendingSend> &send)
{
    if (!send->prepared || send->content.isEmpty() || !m_transfers.contains(id)) {
        return;
    }
    QJsonObject info = send->content.value(u"info"_s).toObject();
    if (send->voice) {
        // What gomuks didn't add (it needs ffmpeg for it): duration, waveform, the voice mark.
        send->content.insert(u"msgtype"_s, u"m.audio"_s);
        send->content.insert(u"body"_s, i18nc("@info message body", "Voice message"));
        if (info.value(u"duration"_s).toInteger() <= 0 && send->durationMs > 0) {
            info.insert(u"duration"_s, send->durationMs);
        }
        QJsonObject audio = send->content.value(u"org.matrix.msc1767.audio"_s).toObject();
        if (audio.value(u"duration"_s).toInteger() <= 0) {
            audio.insert(u"duration"_s, info.value(u"duration"_s).toInteger());
        }
        if (audio.value(u"waveform"_s).toArray().isEmpty() && !send->waveform.isEmpty()) {
            QJsonArray waveform;
            for (int level : std::as_const(send->waveform)) {
                waveform << level;
            }
            audio.insert(u"waveform"_s, waveform);
        }
        send->content.insert(u"org.matrix.msc1767.audio"_s, audio);
        send->content.insert(u"org.matrix.msc3245.voice"_s, QJsonObject());
        send->content.insert(u"info"_s, info);
        enqueueSend(id, send);
        return;
    }
    const Thumbnail &thumbnail = send->thumbnail;
    if (!thumbnail.blurhash.isEmpty() && info.value(u"xyz.amorgan.blurhash"_s).toString().isEmpty()) {
        info.insert(u"xyz.amorgan.blurhash"_s, thumbnail.blurhash);
    }
    if (send->video) {
        if (info.value(u"w"_s).toInt() <= 0 && thumbnail.sourceSize.isValid()) {
            info.insert(u"w"_s, thumbnail.sourceSize.width());
            info.insert(u"h"_s, thumbnail.sourceSize.height());
        }
        if (info.value(u"duration"_s).toInteger() <= 0 && send->durationMs > 0) {
            info.insert(u"duration"_s, send->durationMs);
        }
    }
    const bool hasThumbnail = info.contains(u"thumbnail_url"_s) || info.contains(u"thumbnail_file"_s);
    if (thumbnail.jpeg.isEmpty() || hasThumbnail) {
        send->content.insert(u"info"_s, info);
        enqueueSend(id, send);
        return;
    }
    auto buffer = std::make_shared<QBuffer>();
    buffer->setData(thumbnail.jpeg);
    buffer->open(QIODevice::ReadOnly);
    upload(id, buffer, u"image/jpeg"_s, u"thumbnail.jpg"_s, send->encrypt, false, [this, id, send, info](const QJsonObject &content, const QString &error) mutable {
        if (!m_transfers.contains(id)) {
            return;
        }
        if (content.isEmpty()) {
            if (error.isEmpty()) { // Cancelled.
                if (send->gallery) {
                    galleryItemDone(send->gallery);
                }
                finish(id, {});
                return;
            }
            // The file itself is up: send it without a thumbnail rather than not at all.
            qCWarning(lcTransfers) << "Thumbnail upload failed, sending without:" << error;
        } else {
            if (content.contains(u"file"_s)) {
                info.insert(u"thumbnail_file"_s, content.value(u"file"_s));
            } else {
                info.insert(u"thumbnail_url"_s, content.value(u"url"_s));
            }
            info.insert(u"thumbnail_info"_s,
                        QJsonObject{
                            {u"w"_s, send->thumbnail.size.width()},
                            {u"h"_s, send->thumbnail.size.height()},
                            {u"mimetype"_s, u"image/jpeg"_s},
                            {u"size"_s, send->thumbnail.jpeg.size()},
                        });
        }
        send->content.insert(u"info"_s, info);
        enqueueSend(id, send);
    });
}

void MediaTransfers::enqueueSend(const QString &id, const std::shared_ptr<PendingSend> &send)
{
    if (send->spoiler) {
        markAsSpoiler(send->content);
    }
    if (send->gallery) {
        send->gallery->items[send->galleryIndex] = send->content;
        galleryItemDone(send->gallery);
        finish(id, {});
        return;
    }
    // Uploaded: from here on it's an ordinary message, sent through the outbox.
    sendMessage(send->roomId, send->content, send->caption, send->replyTo);
    finish(id, {});
}

void MediaTransfers::galleryItemDone(const std::shared_ptr<Gallery> &gallery)
{
    if (--gallery->remaining > 0) {
        return;
    }
    QJsonArray items;
    QJsonArray itemTypes;
    for (const QJsonObject &item : std::as_const(gallery->items)) {
        if (item.isEmpty()) {
            continue;
        }
        items << item;
        QJsonObject typed = item;
        typed.insert(u"itemtype"_s, item.value(u"msgtype"_s));
        itemTypes << typed;
    }
    if (items.isEmpty()) {
        return;
    }
    if (items.size() == 1) {
        sendMessage(gallery->roomId, items.first().toObject(), gallery->caption, gallery->replyTo);
        return;
    }
    const QJsonObject content{
        {u"msgtype"_s, u"dm.filament.gallery"_s},
        {u"body"_s, QString()},
        {u"items"_s, items},
        {u"itemtypes"_s, itemTypes},
    };
    sendMessage(gallery->roomId, content, gallery->caption, gallery->replyTo);
}

void MediaTransfers::sendMessage(const QString &roomId, const QJsonObject &content, const QString &caption, const QString &replyTo)
{
    QJsonObject params{
        {u"room_id"_s, roomId},
        {u"base_content"_s, content},
        {u"text"_s, caption.trimmed()},
        {u"mentions"_s, QJsonObject{{u"user_ids"_s, QJsonArray()}, {u"room"_s, false}}},
    };
    if (const QJsonObject extra = spoilerExtra(content); !extra.isEmpty()) {
        params.insert(u"extra"_s, extra);
    }
    if (!replyTo.isEmpty()) {
        params.insert(u"relates_to"_s, QJsonObject{{u"m.in_reply_to"_s, QJsonObject{{u"event_id"_s, replyTo}}}});
    }
    m_account->outbox()->enqueue(roomId, u"send_message"_s, params);
}

void MediaTransfers::cancel(const QString &transferId)
{
    const auto it = m_transfers.constFind(transferId);
    if (it != m_transfers.constEnd() && it->reply) {
        it->reply->abort();
    }
}

bool MediaTransfers::uploading() const
{
    return std::any_of(m_transfers.cbegin(), m_transfers.cend(), [](const Transfer &t) {
        return t.upload;
    });
}

double MediaTransfers::uploadProgress() const
{
    qint64 done = 0;
    qint64 total = 0;
    for (const Transfer &transfer : m_transfers) {
        if (transfer.upload) {
            done += transfer.done;
            total += transfer.total;
        }
    }
    return total > 0 ? double(done) / double(total) : 0.0;
}

void MediaTransfers::finish(const QString &id, const QString &error)
{
    const auto it = m_transfers.constFind(id);
    const bool upload = it != m_transfers.constEnd() && it->upload;
    m_transfers.remove(id);
    if (!error.isEmpty()) {
        qCWarning(lcTransfers) << "Transfer" << id << "failed:" << error;
    }
    if (const QString path = m_fetchPaths.take(id); !path.isEmpty()) {
        m_fetchIds.remove(path);
        // A cancelled download ends without an error, and without the file.
        const bool ok = error.isEmpty() && QFileInfo::exists(path);
        Q_EMIT fetched(id, ok ? QUrl::fromLocalFile(path) : QUrl(), ok ? QString() : (error.isEmpty() ? i18nc("@info", "Cancelled") : error));
    }
    Q_EMIT finished(id, error);
    if (upload) {
        if (!error.isEmpty()) {
            Q_EMIT sendFailed(error);
        }
        Q_EMIT uploadsChanged();
    }
}
}
