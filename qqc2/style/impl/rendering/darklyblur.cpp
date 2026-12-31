/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "darklyblur.h"

#include <QPainter>
#include <QtMath>

#include <vector>

namespace Darkly
{

namespace
{

// The effect is a recursive filter that runs over every line in both directions. These are the same precisions as in Qt,
// other ones round differently
constexpr int s_weightBits = 12;
constexpr int s_valueBits = 10;

//* part of the difference to the next pixel that is added to the filter in every step
int filterWeight(const qreal radius)
{
    constexpr int one = 1 << s_weightBits;
    if (radius <= 1e-5) {
        return one - 1;
    }

    // at a distance of radius, there is not more than 2/255 left of an opaque pixel
    return qRound(one * (1 - qPow(2 * (1 / qreal(255)), 1 / radius)));
}

/**
 * Filter a line of alpha values, forwards and then backwards.
 * The second pass starts one pixel before the end with the state of the first one
 */
void filterLine(uchar *first, const int count, const qsizetype stride, const int weight)
{
    int state = 0;
    const auto step = [&state, weight](uchar &alpha) {
        state += weight * ((int(alpha) << s_valueBits) - (state >> s_weightBits));
        alpha = uchar(state >> (s_weightBits + s_valueBits));
    };

    uchar *pixel = first;
    for (int i = 0; i < count; ++i, pixel += stride) {
        step(*pixel);
    }

    pixel = first + (count - 2) * stride;
    for (int i = count - 2; i >= 0; --i, pixel -= stride) {
        step(*pixel);
    }
}

int average(const int first, const int second)
{
    return (first + second) / 2;
}

//* alpha channel only
struct AlphaMap {
    int width = 0;
    int height = 0;
    std::vector<uchar> values;

    AlphaMap(const int width, const int height)
        : width(width)
        , height(height)
        , values(size_t(width) * size_t(height), 0)
    {
    }

    uchar *line(const int y)
    {
        return values.data() + qsizetype(y) * width;
    }
};

}

QImage blurredShadow(const QImage &source, const qreal radius)
{
    Q_ASSERT(source.format() == QImage::Format_ARGB32_Premultiplied);
    if (source.isNull() || radius <= 1) {
        return source;
    }

    // the effect adds a transparent margin around its source
    qreal extent = 2.5 * radius;
    const int margin = -qFloor(-(extent + 1));

    AlphaMap map(source.width() + 2 * margin, source.height() + 2 * margin);
    for (int y = 0; y < source.height(); ++y) {
        const auto pixels = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        uchar *line = map.line(y + margin) + margin;
        for (int x = 0; x < source.width(); ++x) {
            line[x] = uchar(qAlpha(pixels[x]));
        }
    }

    // large ones are blurred at half of the resolution
    int scale = 1;
    if (extent >= 4) {
        AlphaMap half(map.width / 2, map.height / 2);
        for (int y = 0; y < half.height; ++y) {
            const uchar *upper = map.line(2 * y);
            const uchar *lower = map.line(2 * y + 1);
            uchar *line = half.line(y);
            for (int x = 0; x < half.width; ++x) {
                line[x] = uchar(average(average(upper[2 * x], upper[2 * x + 1]), average(lower[2 * x], lower[2 * x + 1])));
            }
        }
        map = std::move(half);
        extent /= 2;
        scale = 2;
    }

    const int weight = filterWeight(extent);
    for (int y = 0; y < map.height; ++y) {
        filterLine(map.line(y), map.width, 1, weight);
    }

    // columns start at the bottom
    for (int x = 0; x < map.width; ++x) {
        filterLine(map.line(map.height - 1) + x, map.height, -map.width, weight);
    }

    QImage blurred(map.width, map.height, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < map.height; ++y) {
        const auto pixels = reinterpret_cast<QRgb *>(blurred.scanLine(y));
        const uchar *line = map.line(y);
        for (int x = 0; x < map.width; ++x) {
            pixels[x] = qRgba(0, 0, 0, line[x]);
        }
    }

    QImage result(source.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.translate(-margin, -margin);
    painter.scale(scale, scale);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRect(QPoint(0, 0), blurred.size()), blurred);
    return result;
}

}
