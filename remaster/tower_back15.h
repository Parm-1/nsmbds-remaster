#pragma once

#include <QImage>
#include <QtEndian>
#include <array>
#include <cstdlib>

namespace tower15 {

inline bool stoneSample(const uchar *sample) {
    // The two background planes contain blue-violet stone. Keep the dark
    // mortar and window openings, and exclude the warmer torch colors.
    return sample[1] >= 16 && sample[2] >= sample[0] + 5 &&
           sample[2] >= sample[1] + 5;
}

inline bool sameStoneFace(const uchar *center, const uchar *sample) {
    constexpr int maxStep = 17;
    return center[3] == sample[3] && stoneSample(sample) &&
           std::abs(int(center[0]) - sample[0]) <= maxStep &&
           std::abs(int(center[1]) - sample[1]) <= maxStep &&
           std::abs(int(center[2]) - sample[2]) <= maxStep;
}

inline quint64 stoneLanes(const uchar *sample) {
    return quint64(sample[0]) | (quint64(sample[1]) << 16) |
           (quint64(sample[2]) << 32);
}

// Interpolate small changes in the captured shading within stone faces.
// The xBRZ output supplies block seams and all layer boundaries.
inline void background(QImage &art, const QImage &layers) {
    constexpr int width = 256, height = 192, scale = 4;
    if (layers.size() != QSize(width, height) ||
        layers.format() != QImage::Format_RGBA8888 ||
        art.size() != QSize(width * scale, height * scale) ||
        art.format() != QImage::Format_RGB32)
        return;

    for (int y = 1; y < height - 1; ++y) {
        const auto *row = layers.constScanLine(y);
        const auto *above = layers.constScanLine(y - 1);
        const auto *below = layers.constScanLine(y + 1);
        std::array<QRgb *, scale> target{};
        for (int j = 0; j < scale; ++j)
            target[j] = reinterpret_cast<QRgb *>(art.scanLine(y * scale + j));

        for (int x = 1; x < width - 1; ++x) {
            const auto *center = row + x * 4;
            if ((center[3] != 66 && center[3] != 72) || !stoneSample(center))
                continue;

            const auto *top = above + x * 4;
            const auto *bottom = below + x * 4;
            const quint32 source = qFromUnaligned<quint32>(center);
            bool interior = true;
            bool flat = true;
            for (const auto *sample : {center - 4, center + 4,
                                       top - 4, top, top + 4,
                                       bottom - 4, bottom, bottom + 4}) {
                if (qFromUnaligned<quint32>(sample) == source)
                    continue;
                if (!sameStoneFace(center, sample)) {
                    interior = false;
                    break;
                }
                flat = false;
            }
            if (!interior || flat)
                continue;

            // Eighth-pixel subpositions at 4x output. The 16-bit lanes
            // hold the weighted sum of each color without carry.
            for (int i = 0; i < scale; ++i) {
                const int dx = i < 2 ? -4 : 4;
                const int u = std::abs(2 * i - 3);
                const auto horizontal = [dx, u](const uchar *p) {
                    return (8 - u) * stoneLanes(p) + u * stoneLanes(p + dx);
                };
                const quint64 middle = horizontal(center);
                const quint64 upper = horizontal(top);
                const quint64 lower = horizontal(bottom);
                for (int j = 0; j < scale; ++j) {
                    const int v = std::abs(2 * j - 3);
                    const quint64 other = j < 2 ? upper : lower;
                    constexpr quint64 rounding = 0x2000200020ULL;
                    const quint64 color = ((8 - v) * middle + v * other + rounding) >> 6;
                    target[j][x * scale + i] = qRgb(color & 255, (color >> 16) & 255,
                                                   (color >> 32) & 255);
                }
            }
        }
    }
}

}
