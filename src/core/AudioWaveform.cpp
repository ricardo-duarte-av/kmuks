// SPDX-License-Identifier: GPL-3.0-or-later
#include "AudioWaveform.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QAudioFormat>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <memory>

namespace kmuks::AudioWaveform
{
QList<int> resample(const QList<double> &loudness, int samples)
{
    QList<int> levels;
    if (loudness.isEmpty() || samples <= 0) {
        return levels;
    }
    QList<double> buckets(samples, 0.0);
    for (int i = 0; i < samples; ++i) {
        const qsizetype from = qsizetype(double(i) * loudness.size() / samples);
        const qsizetype to = std::max(from + 1, qsizetype(double(i + 1) * loudness.size() / samples));
        double peak = 0;
        for (qsizetype j = from; j < to && j < loudness.size(); ++j) {
            peak = std::max(peak, loudness[j]);
        }
        buckets[i] = peak;
    }
    const double max = *std::max_element(buckets.cbegin(), buckets.cend());
    for (double value : std::as_const(buckets)) {
        levels << (max > 0 ? int(std::lround(value / max * 1024)) : 0);
    }
    return levels;
}

void compute(const QUrl &file, int samples, QObject *context, std::function<void(const QList<int> &, qint64)> done)
{
    struct State {
        QList<double> loudness;
        qint64 durationUs = 0;
        bool finished = false;
    };
    auto state = std::make_shared<State>();
    auto *decoder = new QAudioDecoder(context);
    // Plain 16-bit mono: the levels don't need more.
    QAudioFormat format;
    format.setSampleFormat(QAudioFormat::Int16);
    format.setChannelCount(1);
    format.setSampleRate(16000);
    decoder->setAudioFormat(format);
    decoder->setSource(file);

    auto finish = [decoder, state, samples, done, context]() {
        if (state->finished) {
            return;
        }
        state->finished = true;
        decoder->stop();
        decoder->deleteLater();
        const QList<int> levels = resample(state->loudness, samples);
        const qint64 durationMs = state->durationUs / 1000;
        QMetaObject::invokeMethod(
            context,
            [done, levels, durationMs] {
                done(levels, durationMs);
            },
            Qt::QueuedConnection);
    };

    QObject::connect(decoder, &QAudioDecoder::bufferReady, context, [decoder, state] {
        const QAudioBuffer buffer = decoder->read();
        if (!buffer.isValid()) {
            return;
        }
        // One loudness value (RMS) per buffer, whatever its format turned out to be.
        const QAudioFormat f = buffer.format();
        const qsizetype frames = buffer.frameCount();
        const int channels = std::max(1, f.channelCount());
        double sum = 0;
        if (f.sampleFormat() == QAudioFormat::Int16) {
            const qint16 *data = buffer.constData<qint16>();
            for (qsizetype i = 0; i < frames * channels; ++i) {
                const double v = data[i] / 32768.0;
                sum += v * v;
            }
        } else if (f.sampleFormat() == QAudioFormat::Float) {
            const float *data = buffer.constData<float>();
            for (qsizetype i = 0; i < frames * channels; ++i) {
                sum += double(data[i]) * data[i];
            }
        } else if (f.sampleFormat() == QAudioFormat::Int32) {
            const qint32 *data = buffer.constData<qint32>();
            for (qsizetype i = 0; i < frames * channels; ++i) {
                const double v = data[i] / 2147483648.0;
                sum += v * v;
            }
        } else if (f.sampleFormat() == QAudioFormat::UInt8) {
            const quint8 *data = buffer.constData<quint8>();
            for (qsizetype i = 0; i < frames * channels; ++i) {
                const double v = (data[i] - 128) / 128.0;
                sum += v * v;
            }
        }
        state->loudness << (frames > 0 ? std::sqrt(sum / double(frames * channels)) : 0.0);
        state->durationUs = std::max(state->durationUs, buffer.startTime() + buffer.duration());
    });
    QObject::connect(decoder, &QAudioDecoder::finished, context, finish);
    QObject::connect(decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), context, [state, finish] {
        state->loudness.clear();
        finish();
    });
    // Never wait for ever.
    QTimer::singleShot(30000, context, finish);
    decoder->start();
}
}
