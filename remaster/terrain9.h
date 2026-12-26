#pragma once

#include <QImage>
#include <algorithm>
#include <array>

// Green from the DS flat, raised and sloped grass tiles. BG2 also
// carries shrubs, so the layer number alone can't identify turf.
inline bool isTerrain9Green(const uchar *rgba) {
    if (rgba[3] != 68 || rgba[1] < 121 || rgba[2] > 105 || rgba[1] - rgba[0] < 42) return false;
    constexpr unsigned colors[] = {
        0x008a00, 0x009a00, 0x00a200, 0x00b200, 0x00c300, 0x00cb00, 0x00d300,
        0x00e300, 0x00eb00, 0x00f300, 0x00fb00, 0x087900, 0x188a00, 0x20fb00,
        0x388a00, 0x41fb00, 0x518a00, 0x61c300, 0x69e300, 0x69fb00, 0x79fb00,
        0x82d300, 0x82fb00, 0x8aeb00, 0x8afb00, 0x92fb20, 0x9af300, 0xaafb41,
        0xc3fb69
    };
    const auto color = unsigned(rgba[0]) * 65536 + unsigned(rgba[1]) * 256 + rgba[2];
    return std::binary_search(std::begin(colors), std::end(colors), color);
}

// Keep the upscale of the real DS silhouette and palette as the base.
// Use Wii U grass luminance inside the edge so the native bank, lip,
// ground line and overlapping tiles keep their shape.
inline void drawTerrain9(QImage &art, const QImage &grass, int scroll,
                         const QImage &reference, int scrollY = 0) {
    if (grass.isNull()) return;
    constexpr int width = 256, height = 192, scale = 4;
    constexpr int textureWidth = 256, textureHeight = 64;
    std::array<std::array<bool, width>, height> turf;
    std::array<bool, width> belowLip{};
    for (int y = 0; y < height; ++y) {
        const auto *source = reference.constScanLine(y);
        for (int x = 0; x < width; ++x) {
            const auto *rgba = source + 4*x;
            // Shadow greens also occur in shrubs. Require a contiguous
            // column descending from the warmer lime of the grass lip.
            belowLip[x] = isTerrain9Green(rgba) && (belowLip[x] || rgba[0] >= 105);
            turf[y][x] = belowLip[x];
        }
    }
    const int offsetX = ((scroll % 64 + 64) % 64) * scale;
    const int offsetY = ((scrollY % 16 + 16) % 16) * scale;
    for (int y = 0; y < height; ++y) {
        const auto &above = turf[std::max(0, y - 1)];
        const auto &row = turf[y];
        const auto &below = turf[std::min(height - 1, y + 1)];
        for (int x = 0; x < width; ++x) {
            const int left = std::max(0, x - 1);
            const int right = std::min(width - 1, x + 1);
            if (!(row[x] && row[left] && row[right] &&
                  above[left] && above[x] && above[right] &&
                  below[left] && below[x] && below[right])) continue;

            for (int j = 0; j < scale; ++j) {
                const int dstY = y * scale + j;
                auto *pixels = reinterpret_cast<QRgb *>(art.scanLine(dstY)) + x * scale;
                const auto *texture = reinterpret_cast<const QRgb *>(
                    grass.constScanLine((dstY + offsetY) % textureHeight));
                for (int i = 0; i < scale; ++i) {
                    const int dstX = x * scale + i;
                    const auto texel = texture[(dstX + offsetX) % textureWidth];
                    const int luma = (54 * qRed(texel) + 183 * qGreen(texel) + 19 * qBlue(texel)) / 256;
                    const int gain = 256 + (luma - 150) / 3;
                    const auto color = pixels[i];
                    auto grade = [gain](int channel) { return std::min(255, (channel * gain + 128) / 256); };
                    pixels[i] = qRgb(grade(qRed(color)), grade(qGreen(color)), grade(qBlue(color)));
                }
            }
        }
    }
}
