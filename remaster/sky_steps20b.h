#pragma once

#include <QImage>
#include <QList>
#include <QPoint>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

class SkySteps {
    static constexpr int side = 8;
    static constexpr int scale = 4;
    static constexpr std::array<uint64_t, 2> signatures{
        0xc9c01ef41612ea43ULL, 0x492b3f25ab4b3e32ULL
    };
    struct Tile {
        QImage source, scaled;
    };
    struct Cell {
        QPoint world;
        unsigned variant;
    };
    std::array<Tile, signatures.size()> tiles;
    QList<Cell> cells;

    static QRgb expand(unsigned color) {
        if (!color) return 0;
        auto channel = [](unsigned v) {
            v &= 31;
            return (v << 3) | (v >> 3);
        };
        return qRgb(channel(color), channel(color >> 5), channel(color >> 10));
    }

    static QRgb mix(QRgb a, QRgb b, float weight) {
        auto lerp = [weight](int start, int end) {
            return int(std::lround(start + (end - start) * weight));
        };
        return qRgb(lerp(qRed(a), qRed(b)), lerp(qGreen(a), qGreen(b)),
                    lerp(qBlue(a), qBlue(b)));
    }

    static float smooth(float x) { return x * x * (3 - 2 * x); }

    static Tile scaleTile(const std::array<uint16_t, side * side> &pixels) {
        Tile tile{QImage(side, side, QImage::Format_ARGB32),
                  QImage(side * scale, side * scale, QImage::Format_ARGB32)};
        QRgb highlight = qRgb(0, 0, 0);
        QRgb shadow = qRgb(255, 255, 255);
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                const auto color = expand(pixels[y * side + x]);
                tile.source.setPixel(x, y, color);
                if (!qAlpha(color)) continue;
                if (qGray(color) > qGray(highlight)) highlight = color;
                if (qGray(color) < qGray(shadow)) shadow = color;
            }
        }

        // Protect the pre-existing scene sample around cutouts and tile
        // boundaries. A 3x3 opaque neighborhood leaves one native pixel
        // between the new lighting and any uncertain silhouette sample.
        std::array<bool, side * side> interior{};
        for (int y = 1; y < side - 1; ++y) {
            for (int x = 1; x < side - 1; ++x) {
                bool opaque = true;
                for (int j = y - 1; j <= y + 1; ++j)
                    for (int i = x - 1; i <= x + 1; ++i)
                        opaque &= qAlpha(tile.source.pixel(i, j)) != 0;
                interior[y * side + x] = opaque;
            }
        }

        tile.scaled.fill(Qt::transparent);
        for (int y = scale; y < (side - 1) * scale; ++y) {
            for (int x = scale; x < (side - 1) * scale; ++x) {
                const int ix = x / scale;
                const int iy = y / scale;
                if (!interior[iy * side + ix]) continue;

                const float fx = (x + 0.5f) / scale;
                const float fy = (y + 0.5f) / scale;
                float distance = 1;
                for (int j = iy - 1; j <= iy + 1; ++j) {
                    for (int i = ix - 1; i <= ix + 1; ++i) {
                        if (interior[j * side + i]) continue;
                        const float dx = std::max({i - fx, 0.f, fx - (i + 1)});
                        const float dy = std::max({j - fy, 0.f, fy - (j + 1)});
                        distance = std::min(distance, std::sqrt(dx * dx + dy * dy));
                    }
                }

                // Interpolate the original palette around texel centers.
                // The soft highlight and shadow use colors from this
                // tile's own bevel and follow its upper-left light.
                const int tx = int(fx - 0.5f);
                const int ty = int(fy - 0.5f);
                const float wx = fx - 0.5f - tx;
                const float wy = fy - 0.5f - ty;
                const auto top = mix(tile.source.pixel(tx, ty), tile.source.pixel(tx + 1, ty), wx);
                const auto bottom = mix(tile.source.pixel(tx, ty + 1),
                                        tile.source.pixel(tx + 1, ty + 1), wx);
                const float diagonal = (fx + fy) / (2 * side);
                auto color = mix(top, bottom, wy);
                color = mix(color, highlight, 0.32f * (1 - smooth(diagonal)));
                color = mix(color, shadow, 0.12f * smooth(diagonal));
                float weight = smooth(std::min(1.f, 1.65f * distance));
                tile.scaled.setPixel(x, y, qRgba(qRed(color), qGreen(color), qBlue(color),
                                                int(std::lround(255 * weight))));
            }
        }
        return tile;
    }

public:
    void begin() { cells.clear(); }

    void observe(int left, int top, const uint16_t (&ids)[4], const uint8_t *vram,
                 unsigned mask, unsigned base, const uint16_t *palette) {
        for (unsigned slot = 0; slot < 4; ++slot) {
            const unsigned id = ids[slot];
            const unsigned start = base + 64 * (id & 1023);
            const unsigned bank = (id >> 12) * 256;
            const unsigned flipX = id & 1024 ? 7 : 0;
            const unsigned flipY = id & 2048 ? 7 : 0;
            auto read = [&](unsigned x, unsigned y) -> uint16_t {
                unsigned index = vram[(start + 8 * (y ^ flipY) + (x ^ flipX)) & mask];
                return index ? 32768u | (palette[bank + index] & 32767u) : 0;
            };
            if (read(3, 3) != 0x969b) continue;
            uint64_t hash = 14695981039346656037ULL;
            std::array<uint16_t, side * side> pixels;
            for (int y = 0; y < side; ++y) {
                for (int x = 0; x < side; ++x) {
                    const auto color = read(x, y);
                    pixels[y * side + x] = color;
                    hash = (hash ^ color) * 1099511628211ULL;
                }
            }
            for (unsigned variant = 0; variant < signatures.size(); ++variant) {
                if (hash != signatures[variant]) continue;
                if (tiles[variant].source.isNull()) tiles[variant] = scaleTile(pixels);
                cells.append({QPoint(left + side * (slot % 2), top + side * (slot / 2)), variant});
                break;
            }
        }
    }

    void paint(QImage &art, const QImage &layers, QPoint camera) const {
        for (const auto &cell : cells) {
            const QPoint origin = cell.world - camera;
            const QRect visible = QRect(origin, QSize(side, side)).intersected(layers.rect());
            const auto &tile = tiles[cell.variant];
            for (int y = visible.top(); y <= visible.bottom(); ++y) {
                const auto *tags = layers.constScanLine(y) + 4 * visible.left();
                for (int x = visible.left(); x <= visible.right(); ++x, tags += 4) {
                    const QRgb native = tile.source.pixel(x - origin.x(), y - origin.y());
                    if (tags[3] != 68 || !qAlpha(native) || tags[0] != qRed(native) ||
                        tags[1] != qGreen(native) || tags[2] != qBlue(native))
                        continue;
                    for (int dy = 0; dy < scale; ++dy) {
                        auto *dst = reinterpret_cast<QRgb *>(art.scanLine(y * scale + dy)) + x * scale;
                        const auto *src = reinterpret_cast<const QRgb *>(
                            tile.scaled.constScanLine((y - origin.y()) * scale + dy)) +
                            (x - origin.x()) * scale;
                        for (int dx = 0; dx < scale; ++dx)
                            if (qAlpha(src[dx])) dst[dx] = mix(dst[dx], src[dx], qAlpha(src[dx]) / 255.f);
                    }
                }
            }
        }
    }
};
