// SPDX-License-Identifier: GPL-3.0-or-later
#include "VoiceRecorder.h"

#include <KLocalizedString>

#include <QAudioDevice>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace kmuks
{
VoiceRecorder::VoiceRecorder(QObject *parent)
    : QObject(parent)
{
    m_tick.setInterval(200);
    connect(&m_tick, &QTimer::timeout, this, &VoiceRecorder::durationChanged);
}

VoiceRecorder::~VoiceRecorder()
{
    if (recording()) {
        cancel();
    }
}

bool VoiceRecorder::available() const
{
    return !QMediaDevices::audioInputs().isEmpty();
}

bool VoiceRecorder::recording() const
{
    return m_recorder && m_recorder->recorderState() != QMediaRecorder::StoppedState;
}

qint64 VoiceRecorder::durationMs() const
{
    return m_recorder ? m_recorder->duration() : 0;
}

void VoiceRecorder::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorChanged();
    }
}

void VoiceRecorder::start()
{
    if (recording()) {
        return;
    }
    setError({});
    if (!available()) {
        setError(i18nc("@info", "No microphone found"));
        return;
    }
    delete m_recorder;
    delete m_input;
    m_input = new QAudioInput(QMediaDevices::defaultAudioInput(), this);
    m_recorder = new QMediaRecorder(this);
    m_session.setAudioInput(m_input);
    m_session.setRecorder(m_recorder);

    // Ogg Opus if this Qt can write it, as other clients send; else whatever it can.
    struct Choice {
        QMediaFormat::FileFormat container;
        QMediaFormat::AudioCodec codec;
        const char *suffix;
        const char *mime;
    };
    const Choice choices[] = {
        {QMediaFormat::Ogg, QMediaFormat::AudioCodec::Opus, "ogg", "audio/ogg"},
        {QMediaFormat::WebM, QMediaFormat::AudioCodec::Opus, "webm", "audio/webm"},
        {QMediaFormat::Mpeg4Audio, QMediaFormat::AudioCodec::AAC, "m4a", "audio/mp4"},
    };
    QMediaFormat format;
    QString suffix = u"ogg"_s;
    m_mime = u"audio/ogg"_s;
    for (const Choice &choice : choices) {
        QMediaFormat candidate(choice.container);
        candidate.setAudioCodec(choice.codec);
        if (candidate.isSupported(QMediaFormat::Encode)) {
            format = candidate;
            suffix = QString::fromLatin1(choice.suffix);
            m_mime = QString::fromLatin1(choice.mime);
            break;
        }
    }
    m_recorder->setMediaFormat(format);
    m_recorder->setAudioChannelCount(1);
    m_recorder->setAudioSampleRate(48000);
    m_recorder->setAudioBitRate(32000);
    m_recorder->setQuality(QMediaRecorder::NormalQuality);

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/voice"_s;
    QDir().mkpath(dir);
    m_path = dir + u"/Voice message "_s + QDateTime::currentDateTime().toString(u"yyyy-MM-dd hh.mm.ss"_s) + u'.' + suffix;
    m_recorder->setOutputLocation(QUrl::fromLocalFile(m_path));
    m_cancelled = false;

    connect(m_recorder, &QMediaRecorder::recorderStateChanged, this, [this](QMediaRecorder::RecorderState state) {
        Q_EMIT recordingChanged();
        if (state != QMediaRecorder::StoppedState) {
            m_tick.start();
            return;
        }
        m_tick.stop();
        const qint64 duration = m_recorder->duration();
        const QString path = m_recorder->actualLocation().isLocalFile() ? m_recorder->actualLocation().toLocalFile() : m_path;
        if (m_cancelled || duration < 300) {
            QFile::remove(path);
            return;
        }
        Q_EMIT finished(QUrl::fromLocalFile(path), duration, m_mime);
    });
    connect(m_recorder, &QMediaRecorder::errorOccurred, this, [this](QMediaRecorder::Error, const QString &message) {
        setError(message);
    });
    connect(m_recorder, &QMediaRecorder::durationChanged, this, &VoiceRecorder::durationChanged);
    m_recorder->record();
}

void VoiceRecorder::stop()
{
    if (m_recorder) {
        m_recorder->stop();
    }
}

void VoiceRecorder::cancel()
{
    m_cancelled = true;
    stop();
}
}
