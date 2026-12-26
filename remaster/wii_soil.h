#pragma once

#include <QImage>
#include <algorithm>
#include <array>

inline bool isWiiSoilCell(const uchar *rgba) {
    if (rgba[3] != 68 || rgba[0] < 211 || rgba[2] > 81 || rgba[0] - rgba[1] < 42) return false;
    // Live DS soil and wave colors sampled from floor and raised banks.
    constexpr unsigned colors[] = {
        0xd36118, 0xd37118, 0xd38a30, 0xdb8a20, 0xdb9a30, 0xe39220,
        0xe39a28, 0xe3a230, 0xe3a238, 0xeb6930, 0xeba230, 0xebaa41,
        0xf35128, 0xf35928, 0xf38a41, 0xf39241, 0xf3a249, 0xf3b241,
        0xf3b249, 0xf3ba49, 0xf3c351, 0xfb5930, 0xfb6930, 0xfb7130
    };
    const auto color = unsigned(rgba[0]) * 65536 + unsigned(rgba[1]) * 256 + rgba[2];
    return std::binary_search(std::begin(colors), std::end(colors), color);
}

// Keep the live soil silhouette, especially where a lower platform's
// grass overlaps the bank. Apply Wii texture inside that silhouette.
inline void drawWiiSoil(QImage &art, const QImage &grass, int scroll,
                        const QImage &layers, int vertical) {
    if (grass.isNull()) return;
    constexpr int width = 256, height = 192, scale = 4;
    constexpr int textureWidth = 256, tileHeight = 64;
    std::array<std::array<bool,width>,height> soil;
    for (int y = 0; y < height; ++y) {
        const auto *base = layers.constScanLine(y);
        for (int x = 0; x < width; ++x) soil[y][x] = isWiiSoilCell(base + 4*x);
    }
    auto inside = [&](int x, int y) {
        const int left = std::max(0, x - 1);
        const int right = std::min(width - 1, x + 1);
        for (int offset = -1; offset <= 1; ++offset) {
            const auto &row = soil[std::clamp(y + offset, 0, height - 1)];
            if (!row[left] || !row[x] || !row[right]) return false;
        }
        return true;
    };

    const int offsetX = ((scroll % 64 + 64) % 64) * scale;
    const int offsetY = ((vertical % 16 + 16) % 16) * scale;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!soil[y][x] || !inside(x,y)) continue;
            const bool left = !inside(std::max(0, x - 1), y);
            const bool right = !inside(std::min(width - 1, x + 1), y);
            const bool top = !inside(x, std::max(0, y - 1));
            const bool bottom = !inside(x, std::min(height - 1, y + 1));
            for (int j = 0; j < scale; ++j) {
                const int dstY = y * scale + j;
                auto *pixels = reinterpret_cast<QRgb *>(art.scanLine(dstY)) + x * scale;
                const auto *texture = reinterpret_cast<const QRgb *>(
                    grass.constScanLine(tileHeight + (dstY + offsetY) % tileHeight));
                for (int i = 0; i < scale; ++i) {
                    const int dstX = x * scale + i;
                    const auto texel = texture[(dstX + offsetX) % textureWidth];
                    const auto native = pixels[i];
                    // The Wii level shows distinct brown and tan bands.
                    // Retain a little DS warmth without lifting the shadows.
                    const int red = qRed(texel);
                    const int green = qGreen(texel);
                    const int blue = qBlue(texel);
                    int feather = 2 * scale;
                    if (left) feather = std::min(feather, 2*i + 1);
                    if (right) feather = std::min(feather, 2*(scale - i) - 1);
                    if (top) feather = std::min(feather, 2*j + 1);
                    if (bottom) feather = std::min(feather, 2*(scale - j) - 1);
                    const int alpha = 214 * feather / (2 * scale);
                    auto mix = [alpha](int source, int grade) {
                        return ((256-alpha)*source + alpha*grade + 128) / 256;
                    };
                    pixels[i] = qRgb(mix(qRed(native), red), mix(qGreen(native), green),
                                     mix(qBlue(native), blue));
                }
            }
        }
    }
}
