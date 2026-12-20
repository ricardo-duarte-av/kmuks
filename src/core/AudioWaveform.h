// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QUrl>

#include <functional>

namespace kmuks
{
/**
 * The waveform of a sound file, for a voice message (MSC1767/MSC3246): @p samples loudness
 * levels from 0 to 1024, and the duration. Decoded with Qt Multimedia, asynchronously; @p done is
 * called once (with an empty list if the file can't be decoded), never from within compute().
 */
namespace AudioWaveform
{
void compute(const QUrl &file, int samples, QObject *context, std::function<void(const QList<int> &levels, qint64 durationMs)> done);
/** Shrinks (or stretches) per-chunk loudness to @p samples levels from 0 to 1024. */
QList<int> resample(const QList<double> &loudness, int samples);
}
}
