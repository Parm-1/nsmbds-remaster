#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace native {
using PanelMasks = std::array<std::uint8_t, std::extent_v<decltype(g3::Terrain::panels)>>;

// During a pan, reuse only transparent foreground tiles whose visible
// background layers preserve the sampled colors.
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

    // One bit per fully opaque near tile. Repeat 24 rows at the map
    // seam so an unaligned 192-pixel view can touch a 25th row.
    Map::Edges opaque;
    // A 128x64 camera region needs a 32x17-cell window. Each 16x16
    // cell supplies four independent bits, one per 8x8 character.
    PanelMasks ink;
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
    // can come from different map lines on the two frames. When panning,
    // a zero return means that no band needed a mask update.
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
                bottom = end;
                mark<false>(m.down, old, upper, old & 7, (upper & 7) + dy > 8, y, end, damage);
            }
            if (dx) {
                unsigned changed = mark<stationary>(m.across, left, top, (left & 7) + dx > 8, top & 7, y, end, damage);
                if constexpr (stationary) {
                    bottom = std::max(bottom, changed);
                } else {
                    bottom = end;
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

    // Before adding near-layer changes, drop distant tiles hidden in
    // the new view. If their cover changed, the near pass restores them.
    void hideDistant(g3::Camera view, g3::TerrainDamage &damage) const {
        const auto &layer = terrain.layers[1];
        unsigned top = firstLine(layer, view.y);
        // The top scanline precedes HBlank. Keep its tile row.
        for (unsigned r = 1; r < 24;) {
            unsigned j = (top + 8 * r - 1) & 511;
            // Reuse the horizontal shift across complete rows in the
            // same scrolling band. A row crossing a boundary stays dirty.
            unsigned rows = maps[1].run[j] / 8;
            if (!rows) {
                ++r;
                continue;
            }
            auto rate = layer.rows[j];
            unsigned left = ((view.x - layer.left) * rate.horizontalRate + (view.frame + 1) * rate.velocity) >> 12;
            const auto *mask = opaque.data() + top / 8;
            unsigned end = std::min(24u, r + rows);
            for (; r < end; ++r) {
                // Intersect neighbors if the sample straddles two
                // characters. Only the low 32 bits cover the display.
                auto bits = std::rotr(mask[r] & mask[r + bool(top & 7)], (left / 8) & 63);
                damage.tiles[r] &= ~std::uint32_t(bits & (bits >> bool(left & 7)));
            }
        }
    }

    void fill(unsigned column, unsigned row) {
        for (unsigned y = 0; y < 17; ++y) {
            const auto &cells = terrain.cells[(row + y) & 255];
            std::uint64_t upper = 0, lower = 0;
            // The cache starts on an eight-cell boundary, so a group
            // of four cannot straddle the right edge of the cell map.
            for (unsigned x = 0; x < 32; x += 4) {
                const auto *p = cells + ((column + x) & 511);
                std::uint64_t four;
                std::memcpy(&four, p, sizeof(four));
                if (four) {
                    for (unsigned j = 0; j < 4; ++j) {
                        // Match the shader's clamp for malformed panel IDs.
                        auto mask = ink[std::min<unsigned>(p[j], ink.size() - 1)];
                        upper |= std::uint64_t(mask & 3) << (2 * (x + j));
                        lower |= std::uint64_t(mask >> 2) << (2 * (x + j));
                    }
                }
            }
            occupancy[2 * y] = upper;
            occupancy[2 * y + 1] = lower;
        }
    }

public:
    explicit PanDamage(const g3::Terrain &t) : terrain(t) {}

    void prepare(const PanelMasks &animations) {
        // Foreground transparency is only required when the camera moves.
        enabled = !animations[0] &&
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
        if (enabled) {
            std::array<bool, 1024> solid, visible;
            for (unsigned id = 0; id < 1024; ++id) {
                auto p = terrain.characters + 32768 + 64 * id;
                solid[id] = !std::memchr(p, 0, 64);
                visible[id] = !transparent(id * 64);
            }
            for (unsigned y = 0; y < 64; ++y) {
                std::uint64_t bits = 0;
                for (unsigned x = 0; x < 64; ++x) {
                    bits |= std::uint64_t(solid[terrain.near[y * 64 + x] & 1023]) << x;
                }
                opaque[y] = bits;
            }
            std::copy_n(opaque.begin(), 24, opaque.begin() + 64);
            for (unsigned id = 0; id < ink.size(); ++id) {
                unsigned mask = 0;
                for (unsigned i = 0; i < 4; ++i) {
                    // A transparent animation frame can acquire ink later.
                    if (visible[terrain.panels[id][i] & 1023] || ((animations[id] >> (2 * i)) & 3)) {
                        mask |= 1u << i;
                    }
                }
                ink[id] = mask;
            }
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
            unsigned touched;
            if (before.y != after.y && firstLine(layer, before.y) != line) {
                touched = project<false, true>(i, line, before, after, changed);
            } else if (dx || (scrolling & (1u << i))) {
                touched = project<false, false>(i, line, before, after, changed);
            } else {
                continue;
            }
            if (i == 0 && touched) {
                hideDistant(after, changed);
            }
        }

        // An unaligned step can touch three characters along either axis
        // across the two views. Include the middle one in that case.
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
            if (y1 - y0 == 2) {
                bits |= occupancy[i + y0 + 1];
            }
            auto columns = (bits >> x0) | (bits >> x1);
            if (x1 - x0 == 2) {
                columns |= bits >> (x0 + 1);
            }
            damage.tiles[i] = changed.tiles[i] | std::uint32_t(columns);
        }
    }
};
} // namespace native
