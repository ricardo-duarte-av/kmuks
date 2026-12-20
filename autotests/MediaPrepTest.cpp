// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AudioWaveform.h"
#include "core/Blurhash.h"
#include "core/Thumbnail.h"
#include "core/VideoFrameGrabber.h"

#include <QBuffer>
#include <QImageReader>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>
#include <QtEndian>

#include <cmath>

using namespace kmuks;
using namespace Qt::StringLiterals;

class MediaPrepTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void encodesKnownSolidColour()
    {
        // Pure red with one component: the reference implementation gives "00TI:j".
        QImage red(8, 8, QImage::Format_RGB32);
        red.fill(qRgb(255, 0, 0));
        QCOMPARE(Blurhash::encode(red, 1, 1), QStringLiteral("00TI:j"));
    }

    void decodesReferenceHash()
    {
        // The example from blurha.sh.
        const QString hash = QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMdnj");
        QVERIFY(Blurhash::isValid(hash));
        const QImage image = Blurhash::decode(hash, 32, 24);
        QCOMPARE(image.size(), QSize(32, 24));
        QVERIFY(!Blurhash::isValid(QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMdn")));
        QVERIFY(!Blurhash::isValid(QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMd\"j")));
        QVERIFY(Blurhash::decode(QStringLiteral("garbage"), 32, 24).isNull());
    }

    void roundTripsColours()
    {
        QImage solid(40, 30, QImage::Format_RGB32);
        solid.fill(qRgb(200, 100, 50));
        const QImage decoded = Blurhash::decode(Blurhash::encode(solid), 16, 12);
        const QRgb c = decoded.pixel(8, 6);
        QVERIFY(qAbs(qRed(c) - 200) <= 3);
        QVERIFY(qAbs(qGreen(c) - 100) <= 3);
        QVERIFY(qAbs(qBlue(c) - 50) <= 3);

        QImage gradient(64, 16, QImage::Format_RGB32);
        for (int x = 0; x < 64; ++x) {
            for (int y = 0; y < 16; ++y) {
                gradient.setPixel(x, y, qRgb(x * 4, x * 4, x * 4));
            }
        }
        const QImage g = Blurhash::decode(Blurhash::encode(gradient), 64, 16);
        QVERIFY(qRed(g.pixel(2, 8)) + 60 < qRed(g.pixel(61, 8)));
    }

    void thumbnailsBigPictures()
    {
        QTemporaryDir dir;
        const QString big = dir.filePath(QStringLiteral("big.png"));
        QImage image(2000, 1000, QImage::Format_RGB32);
        image.fill(qRgb(10, 120, 200));
        QVERIFY(image.save(big));

        const Thumbnail t = thumbnailOfImageFile(big);
        QCOMPARE(t.sourceSize, QSize(2000, 1000));
        QCOMPARE(t.size, QSize(800, 400));
        QVERIFY(Blurhash::isValid(t.blurhash));
        QBuffer buffer(const_cast<QByteArray *>(&t.jpeg));
        QImageReader reader(&buffer, "jpeg");
        QCOMPARE(reader.size(), QSize(800, 400));
    }

    void leavesSmallPicturesAlone()
    {
        QTemporaryDir dir;
        const QString small = dir.filePath(QStringLiteral("small.png"));
        QImage image(100, 50, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QVERIFY(image.save(small));
        const Thumbnail t = thumbnailOfImageFile(small);
        QVERIFY(t.jpeg.isEmpty());
        QCOMPARE(t.size, QSize(100, 50));
        QVERIFY(Blurhash::isValid(t.blurhash));

        QVERIFY(thumbnailOfImageFile(dir.filePath(QStringLiteral("missing.png"))).blurhash.isEmpty());
    }

    void thumbnailsFrames()
    {
        QImage frame(1920, 1080, QImage::Format_ARGB32);
        frame.fill(Qt::transparent);
        const Thumbnail t = makeThumbnail(frame);
        QCOMPARE(t.size, QSize(800, 450));
        QVERIFY(!t.jpeg.isEmpty());
        // Transparency becomes white, not black.
        QImage decoded = QImage::fromData(t.jpeg, "JPEG");
        QVERIFY(qRed(decoded.pixel(10, 10)) > 240);
    }

    void grabsRotatedVideoFrame()
    {
        // 64×36, 2 s, tagged to be shown turned 90°: the frame must come out 36×64.
        QImage frame;
        qint64 duration = -1;
        bool done = false;
        VideoFrameGrabber::grab(QUrl::fromLocalFile(QFINDTESTDATA("data/rotated.mp4")), this, [&](const QImage &image, qint64 durationMs) {
            frame = image;
            duration = durationMs;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
        QVERIFY(!frame.isNull());
        QCOMPARE(frame.size(), QSize(36, 64));
        QVERIFY(qAbs(duration - 2000) <= 100);
    }

    void reportsUnreadableVideo()
    {
        QTemporaryDir dir;
        const QString junk = dir.filePath(QStringLiteral("junk.mp4"));
        QFile file(junk);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a video at all");
        file.close();
        bool done = false;
        QImage frame;
        VideoFrameGrabber::grab(QUrl::fromLocalFile(junk), this, [&](const QImage &image, qint64) {
            frame = image;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
        QVERIFY(frame.isNull());
    }

    void waveformOfSound()
    {
        // 1 s of silence, then 1 s of a loud tone: a 16-bit mono WAV.
        QTemporaryDir dir;
        const QString path = dir.filePath(u"tone.wav"_s);
        const int rate = 8000;
        QByteArray pcm;
        for (int i = 0; i < rate * 2; ++i) {
            const qint16 v = i < rate ? 0 : qint16(20000 * std::sin(2 * M_PI * 440 * i / rate));
            pcm.append(reinterpret_cast<const char *>(&v), 2);
        }
        QByteArray wav;
        auto u32 = [&wav](quint32 v) {
            v = qToLittleEndian(v);
            wav.append(reinterpret_cast<const char *>(&v), 4);
        };
        auto u16 = [&wav](quint16 v) {
            v = qToLittleEndian(v);
            wav.append(reinterpret_cast<const char *>(&v), 2);
        };
        wav.append("RIFF");
        u32(36 + pcm.size());
        wav.append("WAVEfmt ");
        u32(16);
        u16(1);
        u16(1);
        u32(rate);
        u32(rate * 2);
        u16(2);
        u16(16);
        wav.append("data");
        u32(pcm.size());
        wav.append(pcm);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wav);
        file.close();

        QObject context;
        bool done = false;
        QList<int> levels;
        qint64 duration = 0;
        AudioWaveform::compute(QUrl::fromLocalFile(path), 20, &context, [&](const QList<int> &l, qint64 d) {
            levels = l;
            duration = d;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
        QCOMPARE(levels.size(), 20);
        QVERIFY2(levels.first() < 100, qPrintable(QString::number(levels.first())));
        QVERIFY2(levels.last() > 900, qPrintable(QString::number(levels.last())));
        QVERIFY2(std::abs(duration - 2000) < 200, qPrintable(QString::number(duration)));
    }

    void resamplesLevels()
    {
        QCOMPARE(AudioWaveform::resample({0.0, 0.5, 1.0, 0.25}, 2), (QList<int>{512, 1024}));
        QCOMPARE(AudioWaveform::resample({}, 5), QList<int>());
        QCOMPARE(AudioWaveform::resample({1.0}, 3), (QList<int>{1024, 1024, 1024}));
    }
};

QTEST_MAIN(MediaPrepTest)
#include "MediaPrepTest.moc"
