#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <bit>

namespace native {
// A camera step can move the foreground without changing the integer
// sample positions in either parallax layer. Only skip a tile when both
// the old and new foreground are also guaranteed transparent there.
class PanDamage {
    const g3::Terrain &terrain;
    bool enabled = false;
    static constexpr unsigned allRows = (1u << 24) - 1;

    struct Band {
        std::uint16_t length;
        bool blank, firstBlank;
    };
    std::array<Band, 512> bands[2];

    // A 128x64 camera region needs a 32x17-cell window. Expand each
    // occupied 16x16 cell to two bits in each of two 8-pixel rows.
    unsigned cached = ~0u;
    std::array<std::uint64_t, 34> occupancy;

    bool transparent(unsigned address) const {
        static constexpr std::uint8_t clear[64]{};
        return std::memcmp(terrain.characters + address, clear, sizeof(clear)) == 0;
    }

    void build(unsigned i, const std::uint16_t *map) {
        // A tile using character zero can be ignored only if the
        // character really is empty. Other characters are conservative.
        std::array<bool, 64> blank{};
        if (transparent(32768)) {
            for (unsigned row = 0; row < blank.size(); ++row) {
                auto first = map + row * 64;
                blank[row] = std::all_of(first, first + 64, [](auto tile) { return !(tile & 1023); });
            }
        }
        // Rate j applies to map line j+1 after HBlank. The first LCD
        // line uses its own rate before the delay takes effect.
        auto &rates = terrain.layers[i].rows;
        auto &table = bands[i];
        for (int j = 511; j >= 0; --j) {
            auto &band = table[j];
            band = {1, blank[((j + 1) & 511) / 8], blank[j / 8]};
            if (j < 511 && band.blank == table[j + 1].blank &&
                (band.blank || (rates[j].horizontalRate == rates[j + 1].horizontalRate &&
                                rates[j].velocity == rates[j + 1].velocity))) {
                band.length += table[j + 1].length;
            }
        }
    }

    // Compare only the nine integer texel bits used by terrain.comp.
    // Unsigned arithmetic preserves the wrap of negative scroll rates.
    unsigned backdrop(g3::Camera before, g3::Camera after) const {
        unsigned rows = 0;
        for (unsigned i = 0; i < 2; ++i) {
            const auto &layer = terrain.layers[i];
            const auto &table = bands[i];
            auto firstLine = [&](unsigned y) {
                unsigned delta = (y - layer.bottomCameraY) * layer.verticalRate;
                return (layer.offset + (delta >> 12)) & 511u;
            };
            unsigned line = firstLine(after.y);
            if (before.y != after.y && firstLine(before.y) != line) {
                return allRows;
            }
            auto moved = [&](unsigned delay) {
                auto rate = layer.rows[line];
                auto shift = [&](g3::Camera v) {
                    return (v.x - layer.left) * rate.horizontalRate + (v.frame + delay) * rate.velocity;
                };
                return ((shift(before) ^ shift(after)) & (511u << 12)) != 0;
            };
            if (!table[line].firstBlank && moved(0)) {
                rows |= 1;
            }
            for (unsigned y = 1; y < 192;) {
                auto band = table[line];
                if (!band.blank && moved(1)) {
                    unsigned bottom = std::min(192u, y + band.length);
                    rows |= ((1u << ((bottom + 7) / 8)) - 1) & (~0u << (y / 8));
                    if (rows == allRows) {
                        return rows;
                    }
                }
                y += band.length;
                line = (line + band.length) & 511;
            }
        }
        return rows;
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
        build(0, terrain.distant);
        build(1, terrain.near);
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
        unsigned rows = backdrop(before, after);
        if (rows == allRows) {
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
            damage.tiles[i] = (bits >> x0) | (bits >> x1);
        }
        for (; rows; rows &= rows - 1) {
            damage.tiles[std::countr_zero(rows)] = ~0u;
        }
    }
};
} // namespace native
