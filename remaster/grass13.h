#pragma once
#include "foreground_tile.h"

#include "grassland65.h"
#include <QList>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>

class GrassMaterial {
    struct Signature {
        uint16_t first;
        uint64_t pixels;
    };

public:
    void begin() { cells.clear(); }

    void observe(int left, int top, const uint16_t (&ids)[4],
                 ForegroundRow &row) {
        static constexpr Signature signatures[] = {
            {0x30c0, 0x3801f5439d2a2186ULL},
            {0x30c2, 0x2baf09c5a6586991ULL},
            {0x30c4, 0x94a6d63511ec13d1ULL},
            {0x30c6, 0xf11508263f04a4ccULL},
            {0x30c8, 0x695dcfd35de346d2ULL},
            {0x30ca, 0xd439d3b1b91bd0bdULL},
            {0x30cc, 0xca4bc9f5d7bdc89cULL},
            {0x30ce, 0xca4bc9f5d7bdc89cULL},
            {0x30d0, 0xca4bc9f5d7bdc89cULL},
            {0x30d2, 0xca4bc9f5d7bdc89cULL},
            {0x30d4, 0xb8217815da780ccbULL},
            {0x30d6, 0xa244ef85c08fbb8aULL},
            {0x30d8, 0xa244ef85c08fbb8aULL},
            {0x30da, 0xa244ef85c08fbb8aULL},
            {0x30dc, 0xa244ef85c08fbb8aULL},
            {0x3100, 0xec0fb406b78ae3b3ULL},
            {0x3102, 0x8c612e5361990e63ULL},
            {0x3104, 0x1314f5d1d262b146ULL},
            {0x3106, 0x3119968b6677ac74ULL},
            // Ledge corner and both halves of the steep slope in G05_1.
            {0x3114, 0x6e4cd1715ade6594ULL},
            {0x314e, 0x9ca79f64b3066480ULL},
            {0x318e, 0x5fbf84bbeaad035aULL},
            {0x354f, 0x0c517ef9d9d84466ULL},
            {0x358f, 0xdb4b6b30f7cd3f60ULL},
            // The downhill turf uses horizontally flipped DS cells.
            {0x3641, 0x8cf63c96cbc05ff9ULL},
            {0x3643, 0x7af46e319e2b0ebeULL},
            {0x3645, 0xdb335e3ca35c385dULL},
            {0x3647, 0x7c24c35a9dcf9d09ULL},
            {0x34d5, 0x19f956ba81fbf7bfULL},
            {0x3515, 0x1e152c6db87b5e3aULL},
        };

        // A complete palette-tagged 2x2 BG2 tile tuple identifies the cell.
        if (ids[1] != (ids[0] ^ 1) || ids[2] != ids[0] + 32 || ids[3] != ids[1] + 32)
            return;
        const auto candidate = std::find_if(std::begin(signatures), std::end(signatures),
                                            [&](const Signature &s) { return s.first == ids[0]; });
        if (candidate == std::end(signatures))
            return;

        if (row.signature(ids) == candidate->pixels)
            cells.append(QPoint(left,top));
    }

    void paint(QImage &art, const QImage &layers, const QImage &material,
               int scroll, int vertical, bool subtle) const {
        if (cells.isEmpty() || material.isNull())
            return;

        // Supply the existing turf and soil passes with verified source
        // regions. Keep original per-pixel compositor provenance for sprites,
        // transparencies and any other layers within these logical cells.
        QImage ground(layers.size(), layers.format());
        ground.fill(Qt::transparent);
        const QPoint camera(scroll + 48, vertical);
        for (const QPoint &cell : cells) {
            const QRect box = QRect(cell - camera, QSize(16, 16)).intersected(layers.rect());
            if (box.isEmpty())
                continue;
            for (int y = box.top(); y <= box.bottom(); ++y)
                std::memcpy(ground.scanLine(y) + box.left() * 4,
                            layers.constScanLine(y) + box.left() * 4, box.width() * 4);
        }
        // Share the opening bank's native contours and Wii surface grain.
        // Keep the regional cliff shading and amber strata independent.
        grassland::paint<grassland::Surface::TurfOnly>(art,material,ground,scroll,vertical);
        paintSoil(art, material, ground, camera, subtle);
    }

private:
    // The DS vertical cliff has a strongly colored lip. Add the repeating
    // material's luma across the interior while keeping the original hue.
    static void paintSoil(QImage &art, const QImage &material, const QImage &ground,
                          QPoint camera, bool subtle) {
        if (material.size() != QSize(256,128))
            return;
        constexpr int width = 256, height = 192, scale = 4, period = 64;
        std::array<std::array<bool, width>, height> soil{};
        for (int y = 0; y < height; ++y) {
            const auto *line = ground.constScanLine(y);
            for (int x = 0; x < width; ++x)
                soil[y][x] = isWiiSoilCell(line + x * 4);
        }
        for (int y = 0; y < height; ++y) {
            const auto &above = soil[std::max(0, y - 1)];
            const auto &below = soil[std::min(height - 1, y + 1)];
            for (int x = 0; x < width; ++x) {
                const int left = std::max(0, x - 1), right = std::min(width - 1, x + 1);
                const auto &center = soil[y];
                if (!(center[x] && center[left] && center[right] &&
                      above[x] && above[left] && above[right] &&
                      below[x] && below[left] && below[right]))
                    continue;
                for (int j = 0; j < scale; ++j) {
                    int dstY = y * scale + j;
                    int tileY = ((camera.y() * scale + dstY) % period + period) % period;
                    auto dst = reinterpret_cast<QRgb *>(art.scanLine(dstY)) + x * scale;
                    auto texels = reinterpret_cast<const QRgb *>(material.constScanLine(period + tileY));
                    for (int i = 0; i < scale; ++i) {
                        int sampleX = (camera.x() + x) * scale + i;
                        int tileX = (sampleX % (scale * period) + scale * period) % (scale * period);
                        // On rolling hills the DS already has strong amber waves.
                        // Retain those contours and use a lighter Wii grain.
                        int detail = (qGray(texels[tileX]) - 150) * 2 / (subtle ? 8 : 3);
                        int r = qRed(dst[i]), g = qGreen(dst[i]), b = qBlue(dst[i]);
                        int gain = std::clamp(detail, -std::min({r, g, b}), 255 - std::max({r, g, b}));
                        dst[i] = qRgb(r + gain, g + gain, b + gain);
                    }
                }
            }
        }
    }

    QList<QPoint> cells;
};
