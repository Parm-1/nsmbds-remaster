#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

namespace native {
// Both parallax layers must preserve the sampled colors. During a pan
// the old and new foreground must also be transparent at the tile.
class PanDamage {
    const g3::Terrain &terrain;
    bool enabled = false;
    unsigned scrolling = 0;

    // Each bit describes a boundary between neighboring map tiles.
    // Repeat the first 24 rows so a whole LCD view fits across the seam.
    struct Map {
        using Edges = std::array<std::uint64_t, 64 + 24>;
        Edges across, down;
        std::array<std::uint16_t, 512> run;
    } maps[2];

    // A 128x64 camera region needs a 32x17-cell window. Expand each
    // occupied 16x16 cell to two bits in each of two 8-pixel rows.
    unsigned cached = ~0u;
    std::array<std::uint64_t, 34> occupancy;

    bool transparent(unsigned address) const {
        static constexpr std::uint8_t clear[64]{};
        return std::memcmp(terrain.characters + address, clear, sizeof(clear)) == 0;
    }

    struct Flat {
        bool horizontal, vertical;
    };
    static bool uniformRows(const std::uint8_t *pixels) {
        for (unsigned y = 0; y < 8; ++y, pixels += 8) {
            std::uint64_t row;
            std::memcpy(&row, pixels, sizeof(row));
            if ((row ^ (row >> 8)) << 8) {
                return false;
            }
        }
        return true;
    }

    void build(unsigned i, const std::uint16_t *map, const std::array<Flat, 1024> &flat) {
        auto &m = maps[i];
        bool clearZero = transparent(32768);
        for (unsigned y = 0; y < 64; ++y) {
            auto row = map + y * 64;
            auto next = map + ((y + 1) & 63) * 64;
            std::uint64_t across = 0, down = 0;
            for (unsigned x = 0; x < 64; ++x) {
                auto a = row[x];
                auto uniform = flat[a & 1023];
                // Palette and flip bits matter except on transparent zero.
                auto differs = [&](unsigned b, bool same) {
                    return (a != b || !same) && !(clearZero && !((a | b) & 1023));
                };
                across |= std::uint64_t(differs(row[(x + 1) & 63], uniform.horizontal)) << x;
                down |= std::uint64_t(differs(next[x], uniform.vertical)) << x;
            }
            m.across[y] = across;
            m.down[y] = down;
        }
        std::copy_n(m.across.begin(), 24, m.across.begin() + 64);
        std::copy_n(m.down.begin(), 24, m.down.begin() + 64);
        // Keep horizontally uniform rows in separate runs. A rate
        // change there cannot spill damage onto a neighboring row.
        auto &rates = terrain.layers[i].rows;
        m.run[511] = 1;
        for (int j = 510; j >= 0; --j) {
            bool match =
                rates[j].horizontalRate == rates[j + 1].horizontalRate && rates[j].velocity == rates[j + 1].velocity;
            bool sameInk = bool(m.across[(j + 1) / 8]) == bool(m.across[(j + 2) / 8]);
            m.run[j] = match && sameInk ? m.run[j + 1] + 1 : 1;
        }
    }

    static unsigned firstLine(const g3::Terrain::Layer &layer, unsigned y) {
        unsigned delta = (y - layer.bottomCameraY) * layer.verticalRate;
        return (layer.offset + (delta >> 12)) & 511u;
    }

    // Return the shorter span on a wrapping 512-texel map.
    static unsigned distance(unsigned &first, unsigned last) {
        unsigned step = (last - first) & 511;
        if (step > 256) {
            first = last;
            step = 512 - step;
        }
        return step;
    }

    // Union the boundary masks spanning both 8x8 samples. At most one
    // extra row and one extra column are needed for steps up to 8 texels.
    template <bool stationary>
    static unsigned mark(const Map::Edges &edges, unsigned left, unsigned top, bool extraX, bool extraY, unsigned y,
                         unsigned end, g3::TerrainDamage &damage) {
        unsigned bottom = 0;
        auto row = edges.data() + top / 8;
        for (unsigned r = y / 8; r < (end + 7) / 8; ++r) {
            auto bits = std::rotr(row[r] | row[r + extraY], left / 8);
            if (extraX) {
                bits |= bits >> 1;
            }
            damage.tiles[r] |= std::uint32_t(bits);
            if constexpr (stationary) {
                if (std::uint32_t(bits)) {
                    bottom = std::min(end, (r + 1) * 8);
                }
            }
        }
        return bottom;
    }

    // A diagonal pan is safe only when both legs preserve the sampled
    // colors. Check Y at the old X, then X at the new Y. The HBlank rate
    // can come from different map lines on the two frames.
    template <bool stationary, bool vertical>
    unsigned project(unsigned i, unsigned top, g3::Camera before, g3::Camera after, g3::TerrainDamage &damage) const {
        const auto &layer = terrain.layers[i];
        const auto &m = maps[i];
        unsigned line = top, prior = vertical ? firstLine(layer, before.y) : top;
        unsigned upper = prior, dy = vertical ? distance(upper, top) : 0;
        if (dy > 8) {
            damage = g3::TerrainDamage::full();
            return 192;
        }
        unsigned bottom = 0;
        auto band = [&](unsigned y, unsigned end, unsigned delay) {
            if constexpr (!vertical) {
                if (!m.across[(line + delay) / 8] || (stationary && !layer.rows[line].velocity)) {
                    return;
                }
            }
            auto shift = [&](g3::Camera v, unsigned j) {
                auto rate = layer.rows[j];
                unsigned dx = (v.x - layer.left) * rate.horizontalRate + (v.frame + delay) * rate.velocity;
                return (dx >> 12) & 511u;
            };
            unsigned old = shift(before, vertical ? prior : line);
            unsigned left = old, dx = distance(left, shift(after, line));
            if (dx > 8) {
                damage.add(0, y, 256, end);
                bottom = end;
                return;
            }
            if constexpr (vertical) {
                mark<false>(m.down, old, upper, old & 7, (upper & 7) + dy > 8, y, end, damage);
            }
            if (dx) {
                unsigned changed = mark<stationary>(m.across, left, top, (left & 7) + dx > 8, top & 7, y, end, damage);
                if constexpr (stationary) {
                    bottom = std::max(bottom, changed);
                }
            }
        };
        // Line zero precedes the first horizontal-blank update.
        band(0, 1, 0);
        for (unsigned y = 1; y < 192;) {
            unsigned n = m.run[line];
            if constexpr (vertical) {
                n = std::min<unsigned>(n, m.run[prior]);
            }
            band(y, std::min(192u, y + n), 1);
            y += n;
            line = (line + n) & 511;
            prior = (prior + n) & 511;
        }
        return bottom;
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
        // Foreground transparency is only required when the camera moves.
        enabled = !animatedZero &&
                  std::ranges::all_of(terrain.panels[0], [&](auto tile) { return transparent((tile & 1023) * 64); });
        scrolling = 0;
        for (unsigned i = 0; i < 2; ++i) {
            if (std::ranges::any_of(terrain.layers[i].rows, [](auto rate) { return rate.velocity != 0; })) {
                scrolling |= 1u << i;
            }
        }
        if (!enabled && !scrolling) {
            return;
        }
        // Test each axis independently. A vertical stripe can move
        // along Y without changing its samples, even if X is patterned.
        std::array<Flat, 1024> flat;
        for (unsigned id = 0; id < flat.size(); ++id) {
            auto p = terrain.characters + 32768 + 64 * id;
            flat[id] = {uniformRows(p), std::memcmp(p, p + 8, 56) == 0};
        }
        build(0, terrain.distant, flat);
        build(1, terrain.near, flat);
    }

    unsigned scrollRows(g3::Camera before, g3::Camera after, g3::TerrainDamage &damage) const {
        unsigned bottom = 0;
        if (before.frame != after.frame) {
            for (auto layers = scrolling; layers; layers &= layers - 1) {
                unsigned i = std::countr_zero(layers);
                unsigned top = firstLine(terrain.layers[i], after.y);
                bottom = std::max(bottom, project<true, false>(i, top, before, after, damage));
            }
        }
        return bottom;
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
        for (unsigned i = 0; i < 2; ++i) {
            const auto &layer = terrain.layers[i];
            unsigned line = firstLine(layer, after.y);
            if (before.y != after.y && firstLine(layer, before.y) != line) {
                project<false, true>(i, line, before, after, changed);
            } else if (dx || (scrolling & (1u << i))) {
                project<false, false>(i, line, before, after, changed);
            }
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
