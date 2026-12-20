// SPDX-License-Identifier: GPL-3.0-or-later
#include "VideoFrameGrabber.h"

#include <QLoggingCategory>
#include <QMediaPlayer>
#include <QPointer>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>

Q_LOGGING_CATEGORY(lcFrames, "kmuks.media.frames", QtInfoMsg)

namespace kmuks
{
void VideoFrameGrabber::grab(const QUrl &file, QObject *context, Done done)
{
    new VideoFrameGrabber(file, context, std::move(done));
}

VideoFrameGrabber::VideoFrameGrabber(const QUrl &file, QObject *context, Done done)
    : QObject(context)
    , m_player(new QMediaPlayer(this))
    , m_sink(new QVideoSink(this))
    , m_timeout(new QTimer(this))
    , m_done(std::move(done))
{
    // No audio output is set, so nothing is heard.
    m_player->setVideoSink(m_sink);
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(15000);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        qCWarning(lcFrames) << "No video frame in time";
        finish({});
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &error) {
        qCWarning(lcFrames) << "Cannot read the video:" << error;
        finish({});
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::InvalidMedia) {
            finish({});
        } else if (status == QMediaPlayer::LoadedMedia && m_target < 0) {
            m_target = m_player->duration() > 0 ? m_player->duration() / 4 : 0;
            if (m_target > 0 && m_player->isSeekable()) {
                m_player->setPosition(m_target);
            } else {
                m_target = 0;
            }
            m_player->play();
        }
    });
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (m_finished || m_target < 0 || !frame.isValid()) {
            return;
        }
        // Frames from before the seek may still come through; don't wait for ever if it never lands.
        ++m_framesSeen;
        if (frame.startTime() >= 0 && frame.startTime() / 1000 + 1000 < m_target && m_framesSeen < 30) {
            return;
        }
        // toImage() applies the video's rotation.
        const QImage image = frame.toImage();
        if (!image.isNull()) {
            finish(image);
        }
    });
    m_timeout->start();
    m_player->setSource(file);
}

void VideoFrameGrabber::finish(const QImage &frame)
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    m_timeout->stop();
    const qint64 duration = m_player->duration();
    m_player->stop();
    // Called later: the player must not be destroyed inside its own signal.
    QMetaObject::invokeMethod(
        this,
        [this, frame, duration] {
            m_done(frame, duration);
            deleteLater();
        },
        Qt::QueuedConnection);
}
}
