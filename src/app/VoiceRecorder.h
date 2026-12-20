// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAudioInput>
#include <QElapsedTimer>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>

namespace kmuks
{
/**
 * Records a voice message from the default microphone, in Ogg Opus where Qt can write it (what
 * other clients play best). stop() hands over the file with finished().
 */
class VoiceRecorder : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    /** Whether there is a microphone at all. */
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit VoiceRecorder(QObject *parent = nullptr);
    ~VoiceRecorder() override;

    bool recording() const;
    qint64 durationMs() const;
    QString error() const
    {
        return m_error;
    }
    bool available() const;

    Q_INVOKABLE void start();
    /** Stops; finished() follows with the file (if anything was recorded). */
    Q_INVOKABLE void stop();
    /** Stops and throws the recording away. */
    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void recordingChanged();
    void durationChanged();
    void errorChanged();
    void finished(const QUrl &file, qint64 durationMs, const QString &mimeType);

private:
    void setError(const QString &error);

    QMediaCaptureSession m_session;
    QAudioInput *m_input = nullptr;
    QMediaRecorder *m_recorder = nullptr;
    QTimer m_tick;
    QString m_error;
    QString m_path;
    QString m_mime;
    bool m_cancelled = false;
};
}
