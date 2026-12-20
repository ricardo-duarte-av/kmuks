// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QUrl>

#include <functional>

class QMediaPlayer;
class QVideoSink;
class QTimer;

namespace kmuks
{
/**
 * Takes one frame of a video file, a quarter of the way in (past black intros), with Qt
 * Multimedia: played silently into a video sink until the first frame after the seek. Deletes
 * itself after calling back once; a null image if the video can't be read in time.
 */
class VideoFrameGrabber : public QObject
{
    Q_OBJECT

public:
    using Done = std::function<void(const QImage &frame, qint64 durationMs)>;
    static void grab(const QUrl &file, QObject *context, Done done);

private:
    VideoFrameGrabber(const QUrl &file, QObject *context, Done done);
    void finish(const QImage &frame);

    QMediaPlayer *m_player;
    QVideoSink *m_sink;
    QTimer *m_timeout;
    Done m_done;
    qint64 m_target = -1;
    int m_framesSeen = 0;
    bool m_finished = false;
};
}
