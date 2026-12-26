#pragma once

#include <QImage>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cstdlib>

namespace sky14 {

inline quint64 rgbLanes(const uchar *p) {
    return quint64(p[0]) | (quint64(p[1]) << 16) | (quint64(p[2]) << 32);
}

inline bool close(const uchar *a, const uchar *b, int threshold) {
    return a[3] == b[3] &&
           std::abs(int(a[0]) - b[0]) <= threshold &&
           std::abs(int(a[1]) - b[1]) <= threshold &&
           std::abs(int(a[2]) - b[2]) <= threshold;
}

// Reconstruct the captured background gradients in place. Strong color
// edges and layer boundaries retain xBRZ's silhouette and coverage.
inline void polish(QImage &art, const QImage &layers, int vertical) {
    constexpr int width = 256, height = 192, scale = 4;
    if (art.size() != QSize(width * scale, height * scale) ||
        art.format() != QImage::Format_RGB32 ||
        layers.size() != QSize(width, height) ||
        layers.format() != QImage::Format_RGBA8888)
        return;

    // At the measured camera height, consecutive source rows share
    // quantized colors in the open sky. Recover its continuous ramp
    // only where both the source tag and the RGB555 color agree.
    constexpr std::array<int, 23> reds{
        24,32,40,48,56,65,73,81,89,97,97,105,
        113,121,130,138,146,154,162,170,170,178,186
    };
    constexpr std::array<int, 23> greens{
        146,154,154,162,162,170,170,170,178,178,186,186,
        186,195,195,203,203,211,211,211,219,219,227
    };
    const auto sky = [&](const uchar *p, int y) {
        if (p[3] != 66 || p[2] != 251 || y < 86 || y > 133)
            return false;
        const int step = (std::max(88, y) - 88) / 2;
        return p[0] == reds[step] && p[1] == greens[step];
    };

    for (int y = 1; y < height - 1; ++y) {
        const auto *above = layers.constScanLine(y - 1);
        const auto *row = layers.constScanLine(y);
        const auto *below = layers.constScanLine(y + 1);
        std::array<QRgb *, scale> output{};
        for (int j = 0; j < scale; ++j)
            output[j] = reinterpret_cast<QRgb *>(art.scanLine(y * scale + j));
        std::array<QRgb, scale> skyRow{};
        for (int j = 0; j < scale; ++j) {
            const int t = (y - 88) * 8 + 2 * j + 1;
            skyRow[j] = qRgb(24 + (t * 44 + 48) / 96,
                            146 + (t * 22 + 48) / 96, 251);
        }
        for (int x = 1; x < width - 1; ++x) {
            const int offset = 4 * x;
            const auto *center = row + offset;
            if (center[3] != 66 && center[3] != 72)
                continue;
            if (vertical == 812 && y >= 88 && y <= 132 &&
                sky(center, y) && sky(center - 4, y) && sky(center + 4, y) &&
                sky(above + offset, y - 1) && sky(below + offset, y + 1)) {
                for (int j = 0; j < scale; ++j)
                    std::fill_n(output[j] + x * scale, scale, skyRow[j]);
                continue;
            }

            // Interpolate only in the interior of a low-contrast patch.
            // This leaves the spots, cloud outlines and intersecting
            // foreground in the original edge-aware pass.
            constexpr int threshold = 20;
            if (!close(center, center - 4, threshold) ||
                !close(center, center + 4, threshold) ||
                !close(center, above + offset, threshold) ||
                !close(center, below + offset, threshold) ||
                !close(center, above + offset - 4, threshold) ||
                !close(center, above + offset + 4, threshold) ||
                !close(center, below + offset - 4, threshold) ||
                !close(center, below + offset + 4, threshold))
                continue;
            const quint32 packed = qFromUnaligned<quint32>(center);
            const auto same = [packed](const uchar *p) {
                return qFromUnaligned<quint32>(p) == packed;
            };
            if (same(center - 4) && same(center + 4) &&
                same(above + offset - 4) && same(above + offset) && same(above + offset + 4) &&
                same(below + offset - 4) && same(below + offset) && same(below + offset + 4))
                continue;

            // Two eighth-pixel weights per axis. A channel needs 14 bits
            // at most after both passes, so packed 16-bit lanes stay separate.
            constexpr quint64 round = 0x2000200020ULL;
            const auto horizontal = [](const uchar *p, int dx, int u) {
                return (8 - u) * rgbLanes(p) + u * rgbLanes(p + dx);
            };
            for (int i = 0; i < scale; ++i) {
                const int dx = i < 2 ? -4 : 4;
                const int u = std::abs(2 * i - 3);
                const auto mid = horizontal(center, dx, u);
                const auto top = horizontal(above + offset, dx, u);
                const auto bottom = horizontal(below + offset, dx, u);
                for (int j = 0; j < scale; ++j) {
                    const int v = std::abs(2 * j - 3);
                    const auto other = j < 2 ? top : bottom;
                    const quint64 color = ((8 - v) * mid + v * other + round) >> 6;
                    output[j][x * scale + i] = qRgb(color & 255, (color >> 16) & 255,
                                                      (color >> 32) & 255);
                }
            }
        }
    }
}

}
