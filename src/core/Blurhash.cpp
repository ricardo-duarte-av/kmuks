// SPDX-License-Identifier: GPL-3.0-or-later
#include "Blurhash.h"

#include <QList>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace kmuks::Blurhash
{
namespace
{
constexpr char Digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz#$%*+,-.:;=?@[]^_{|}~";

int digitValue(QChar c)
{
    for (int i = 0; i < 83; ++i) {
        if (c == QLatin1Char(Digits[i])) {
            return i;
        }
    }
    return -1;
}

/** -1 if any character isn't a base-83 digit. */
qint64 decode83(QStringView s)
{
    qint64 value = 0;
    for (QChar c : s) {
        const int digit = digitValue(c);
        if (digit < 0) {
            return -1;
        }
        value = value * 83 + digit;
    }
    return value;
}

void encode83(qint64 value, int length, QString &out)
{
    for (int i = 1; i <= length; ++i) {
        qint64 divisor = 1;
        for (int k = 0; k < length - i; ++k) {
            divisor *= 83;
        }
        out += QLatin1Char(Digits[(value / divisor) % 83]);
    }
}

double srgbToLinear(int value)
{
    const double v = value / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

int linearToSrgb(double value)
{
    const double v = std::clamp(value, 0.0, 1.0);
    return v <= 0.0031308 ? int(v * 12.92 * 255 + 0.5) : int((1.055 * std::pow(v, 1 / 2.4) - 0.055) * 255 + 0.5);
}

double signPow(double value, double exp)
{
    return std::copysign(std::pow(std::abs(value), exp), value);
}

using Color = std::array<double, 3>;
}

QString encode(const QImage &source, int xComponents, int yComponents)
{
    if (source.isNull() || xComponents < 1 || xComponents > 9 || yComponents < 1 || yComponents > 9) {
        return {};
    }
    const QImage image = source.convertToFormat(QImage::Format_RGB32);
    const int width = image.width();
    const int height = image.height();

    // Linear values once, not once per component.
    QList<Color> linear(qsizetype(width) * height);
    for (int y = 0; y < height; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < width; ++x) {
            linear[qsizetype(y) * width + x] = {srgbToLinear(qRed(line[x])), srgbToLinear(qGreen(line[x])), srgbToLinear(qBlue(line[x]))};
        }
    }

    QList<Color> factors;
    for (int j = 0; j < yComponents; ++j) {
        for (int i = 0; i < xComponents; ++i) {
            const double normalisation = (i == 0 && j == 0) ? 1.0 : 2.0;
            Color sum{0, 0, 0};
            for (int y = 0; y < height; ++y) {
                const double cy = std::cos(std::numbers::pi * j * y / height);
                for (int x = 0; x < width; ++x) {
                    const double basis = normalisation * std::cos(std::numbers::pi * i * x / width) * cy;
                    const Color &c = linear[qsizetype(y) * width + x];
                    sum[0] += basis * c[0];
                    sum[1] += basis * c[1];
                    sum[2] += basis * c[2];
                }
            }
            const double scale = 1.0 / (double(width) * height);
            factors.append({sum[0] * scale, sum[1] * scale, sum[2] * scale});
        }
    }

    QString hash;
    encode83((xComponents - 1) + (yComponents - 1) * 9, 1, hash);

    double maximumValue = 1;
    if (factors.size() > 1) {
        double actualMax = 0;
        for (qsizetype k = 1; k < factors.size(); ++k) {
            for (double v : factors[k]) {
                actualMax = std::max(actualMax, std::abs(v));
            }
        }
        const int quantisedMax = std::clamp(int(std::floor(actualMax * 166 - 0.5)), 0, 82);
        maximumValue = (quantisedMax + 1) / 166.0;
        encode83(quantisedMax, 1, hash);
    } else {
        encode83(0, 1, hash);
    }

    const Color &dc = factors[0];
    encode83((qint64(linearToSrgb(dc[0])) << 16) + (linearToSrgb(dc[1]) << 8) + linearToSrgb(dc[2]), 4, hash);
    for (qsizetype k = 1; k < factors.size(); ++k) {
        const Color &c = factors[k];
        auto quant = [maximumValue](double v) {
            return std::clamp(int(std::floor(signPow(v / maximumValue, 0.5) * 9 + 9.5)), 0, 18);
        };
        encode83(quant(c[0]) * 19 * 19 + quant(c[1]) * 19 + quant(c[2]), 2, hash);
    }
    return hash;
}

bool isValid(const QString &hash)
{
    if (hash.size() < 6) {
        return false;
    }
    const qint64 sizeFlag = decode83(QStringView(hash).left(1));
    if (sizeFlag < 0) {
        return false;
    }
    const int numY = int(sizeFlag / 9) + 1;
    const int numX = int(sizeFlag % 9) + 1;
    if (hash.size() != 4 + 2 * numX * numY) {
        return false;
    }
    for (QChar c : hash) {
        if (digitValue(c) < 0) {
            return false;
        }
    }
    return true;
}

QImage decode(const QString &hash, int width, int height)
{
    if (width <= 0 || height <= 0 || hash.size() < 6) {
        return {};
    }
    const QStringView h(hash);
    const qint64 sizeFlag = decode83(h.left(1));
    if (sizeFlag < 0) {
        return {};
    }
    const int numY = int(sizeFlag / 9) + 1;
    const int numX = int(sizeFlag % 9) + 1;
    if (hash.size() != 4 + 2 * numX * numY) {
        return {};
    }
    const qint64 quantisedMax = decode83(h.mid(1, 1));
    const qint64 dcValue = decode83(h.mid(2, 4));
    if (quantisedMax < 0 || dcValue < 0) {
        return {};
    }
    const double maximumValue = (quantisedMax + 1) / 166.0;

    QList<Color> colors;
    colors.append({srgbToLinear(int(dcValue >> 16)), srgbToLinear(int((dcValue >> 8) & 255)), srgbToLinear(int(dcValue & 255))});
    for (int k = 1; k < numX * numY; ++k) {
        const qint64 value = decode83(h.mid(4 + k * 2, 2));
        if (value < 0) {
            return {};
        }
        auto unquant = [maximumValue](qint64 q) {
            return signPow((double(q) - 9) / 9, 2.0) * maximumValue;
        };
        colors.append({unquant(value / (19 * 19)), unquant((value / 19) % 19), unquant(value % 19)});
    }

    // The cosines per row and column, not per pixel.
    QList<double> cosX(qsizetype(width) * numX);
    for (int x = 0; x < width; ++x) {
        for (int i = 0; i < numX; ++i) {
            cosX[qsizetype(x) * numX + i] = std::cos(std::numbers::pi * x * i / width);
        }
    }
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        QList<double> cosY(numY);
        for (int j = 0; j < numY; ++j) {
            cosY[j] = std::cos(std::numbers::pi * y * j / height);
        }
        for (int x = 0; x < width; ++x) {
            Color c{0, 0, 0};
            for (int j = 0; j < numY; ++j) {
                for (int i = 0; i < numX; ++i) {
                    const double basis = cosX[qsizetype(x) * numX + i] * cosY[j];
                    const Color &f = colors[j * numX + i];
                    c[0] += f[0] * basis;
                    c[1] += f[1] * basis;
                    c[2] += f[2] * basis;
                }
            }
            line[x] = qRgb(linearToSrgb(c[0]), linearToSrgb(c[1]), linearToSrgb(c[2]));
        }
    }
    return image;
}
}
