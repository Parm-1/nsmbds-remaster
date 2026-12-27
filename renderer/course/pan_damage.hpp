#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

namespace native {
// Reuse a tile only if neither parallax sample can change its color
// and both the old and new foreground are transparent there.
class PanDamage {
    const g3::Terrain &terrain;
    bool enabled = false;

    struct Band {
        std::uint16_t length;
        bool uniform, firstUniform;
    };
    std::array<Band, 512> bands[2];
    // A set bit at x means a horizontal step across tiles x and x+1
    // can change a pixel. Each row wraps at the 512-pixel map seam.
    std::array<std::uint64_t, 64> edges[2];

    // A 128x64 camera region needs a 32x17-cell window. Expand each
    // occupied 16x16 cell to two bits in each of two 8-pixel rows.
    unsigned cached = ~0u;
    std::array<std::uint64_t, 34> occupancy;

    bool transparent(unsigned address) const {
        static constexpr std::uint8_t clear[64]{};
        return std::memcmp(terrain.characters + address, clear, sizeof(clear)) == 0;
    }

    using Flat = std::array<bool, 1024>;
    static bool uniformRows(const std::uint8_t *pixels) {
        for (unsigned y = 0; y < 8; ++y, pixels += 8) {
            if (std::memcmp(pixels, pixels + 1, 7) != 0) {
                return false;
            }
        }
        return true;
    }

    void build(unsigned i, const std::uint16_t *map, const Flat &flat) {
        bool clearZero = transparent(32768);
        for (unsigned y = 0; y < 64; ++y) {
            auto row = map + y * 64;
            std::uint64_t bits = 0;
            for (unsigned x = 0; x < 64; ++x) {
                auto a = row[x], b = row[(x + 1) & 63];
                // Include palette and flip flags, except on transparent zero.
                bool bothClear = clearZero && ((a | b) & 1023) == 0;
                if (!bothClear && (a != b || !flat[a & 1023])) {
                    bits |= std::uint64_t{1} << x;
                }
            }
            edges[i][y] = bits;
        }
        // Rate j applies to map line j+1 after HBlank. The first LCD
        // line uses its own rate before the delay takes effect.
        auto &rates = terrain.layers[i].rows;
        auto &table = bands[i];
        for (int j = 511; j >= 0; --j) {
            auto &band = table[j];
            band = {1, !edges[i][((j + 1) & 511) / 8], !edges[i][j / 8]};
            if (j < 511 && band.uniform == table[j + 1].uniform &&
                (band.uniform || (rates[j].horizontalRate == rates[j + 1].horizontalRate &&
                                  rates[j].velocity == rates[j + 1].velocity))) {
                band.length += table[j + 1].length;
            }
        }
    }

    // Compare only the nine integer texel bits used by terrain.comp.
    // Unsigned arithmetic preserves the wrap of negative scroll rates.
    bool backdrop(g3::Camera before, g3::Camera after, g3::TerrainDamage &changed) const {
        for (unsigned i = 0; i < 2; ++i) {
            const auto &layer = terrain.layers[i];
            const auto &table = bands[i];
            auto firstLine = [&](unsigned y) {
                unsigned delta = (y - layer.bottomCameraY) * layer.verticalRate;
                return (layer.offset + (delta >> 12)) & 511u;
            };
            unsigned top = firstLine(after.y);
            if (before.y != after.y && firstLine(before.y) != top) {
                return false;
            }
            unsigned line = top;
            auto mark = [&](unsigned y, unsigned bottom, unsigned delay) {
                auto rate = layer.rows[line];
                auto shift = [&](g3::Camera v) {
                    unsigned dx = (v.x - layer.left) * rate.horizontalRate + (v.frame + delay) * rate.velocity;
                    return (dx >> 12) & 511u;
                };
                unsigned left = shift(before), right = shift(after);
                unsigned step = (right - left) & 511;
                if (!step) {
                    return;
                }
                if (step > 256) {
                    left = right;
                    step = 512 - step;
                }
                if (step > 8) {
                    changed.add(0, y, 256, bottom);
                    return;
                }
                // The union of the two 8-pixel samples spans two or
                // three map tiles. Test both rows for unaligned Y.
                bool third = (left & 7) + step > 8;
                for (unsigned r = y / 8; r < (bottom + 7) / 8; ++r) {
                    auto bits = edges[i][(top / 8 + r) & 63] | edges[i][((top + 7) / 8 + r) & 63];
                    auto mask = std::rotr(bits, left / 8);
                    if (third) {
                        mask |= mask >> 1;
                    }
                    changed.tiles[r] |= std::uint32_t(mask);
                }
            };
            if (!table[line].firstUniform) {
                mark(0, 1, 0);
            }
            for (unsigned y = 1; y < 192;) {
                auto band = table[line];
                if (!band.uniform) {
                    mark(y, std::min(192u, y + band.length), 1);
                }
                y += band.length;
                line = (line + band.length) & 511;
            }
        }
        return true;
    }

    void fill(unsigned column, unsigned row) {
        for (unsigned y = 0; y < 17; ++y) {
            const auto &cells = terrain.cells[(row + y) & 255];
            std::uint64_t bits = 0;
            for (unsigned x = 0; x < 32; x += 4) {
                const auto *p = cells + ((column + x) & 511);
                std::uint64_t four;
                std::memcpy(&four, p, sizeof(four));
                if (four) {
                    for (unsigned j = 0; j < 4; ++j) {
                        bits |= std::uint64_t(p[j] != 0) << ((x + j) * 2);
                    }
                }
            }
            occupancy[2 * y] = occupancy[2 * y + 1] = bits * 3;
        }
    }

public:
    explicit PanDamage(const g3::Terrain &t) : terrain(t) {}

    void prepare(bool animatedZero) {
        if (animatedZero) {
            return;
        }
        for (auto tile : terrain.panels[0]) {
            if (!transparent((tile & 1023) * 64)) {
                return;
            }
        }
        // Classify the shared backdrop characters once per room. Rows
        // may differ vertically, as long as each row is constant in X.
        Flat flat;
        for (unsigned id = 0; id < flat.size(); ++id) {
            flat[id] = uniformRows(terrain.characters + 32768 + 64 * id);
        }
        build(0, terrain.distant, flat);
        build(1, terrain.near, flat);
        enabled = true;
    }

    void invalidate() {
        cached = ~0u;
    }

    void trim(g3::Camera before, g3::Camera after, g3::TerrainDamage &damage) {
        if (!enabled || ((before.options | after.options) & (1u | g3::Camera::wipeMask))) {
            return;
        }
        unsigned left = std::min(before.x, after.x), top = std::min(before.y, after.y);
        unsigned dx = std::max(before.x, after.x) - left, dy = std::max(before.y, after.y) - top;
        if (dx > 8 || dy > 8) {
            return;
        }
        g3::TerrainDamage changed;
        if (!backdrop(before, after, changed)) {
            return;
        }

        // Each projected 8x8 screen tile spans at most two 16x16 cells
        // per axis across both views. Test the two extremes together.
        unsigned x = (left & 8191) >> 7, y = (top & 4095) >> 6;
        unsigned key = x | (y << 6);
        if (key != cached) {
            fill(x * 8, y * 4);
            cached = key;
        }
        unsigned x0 = (left & 127) >> 3, x1 = ((left & 127) + dx + 7) >> 3;
        unsigned y0 = (top & 63) >> 3, y1 = ((top & 63) + dy + 7) >> 3;
        for (unsigned i = 0; i < 24; ++i) {
            auto bits = occupancy[i + y0] | occupancy[i + y1];
            damage.tiles[i] = changed.tiles[i] | (bits >> x0) | (bits >> x1);
        }
    }
};
} // namespace native
