#pragma once
#include "g3/terrain.hpp"
#include "background.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace native {
using PanelMasks = std::array<std::uint8_t, std::extent_v<decltype(g3::Terrain::panels)>>;

// Reuse a tile when its visible layers sample the same colours.
// A fully opaque foreground can hide changes to both backgrounds.
class PanDamage {
    const g3::Terrain *terrain = nullptr;
    bool enabled = false;
    bool maskNear = false;
    bool hasOpaque = false;
    enum class Cover : std::uint8_t { Unknown, Partial, Complete };
    Cover cover = Cover::Unknown;
    unsigned scrolling = 0;
    // A set bit means the last view published a single static offset
    // for every row. The same map can have different rates elsewhere.
    unsigned uniformLayers = 0;
    // A horizontal pass over every band establishes all reusable rows.
    // Vertical passes split bands at both old and new rate boundaries,
    // and stationary passes can skip static bands. Neither is sufficient
    // to establish this bit after a reset.
    unsigned projectedLayers = 0;
    // While only the distant layer moves, the same near tiles occlude
    // it on every tick. Rebuild lazily after the camera moves.
    g3::TerrainDamage visible;

    // A bit marks a tile whose samples could change when shifted.
    // Repeat the first 24 rows so a whole LCD view fits across the seam.
    struct Map {
        using Edges = std::array<std::uint64_t, 64 + 24>;
        // Start a 64-column row at column 0 or 32. Select a half
        // once per band so each scan of the masks needs only a shift.
        struct Masks {
            Edges rows, wrapped;
            void prepare() {
                std::copy_n(rows.begin(), 24, rows.begin() + 64);
                for (unsigned r = 0; r < rows.size(); ++r) {
                    wrapped[r] = std::rotr(rows[r], 32);
                }
            }
        };
        // One horizontal mask per starting column within a character.
        std::array<Masks, 8> across;
        Masks down;
        std::array<std::uint16_t, 512> run;
    } maps[2];

    // A tile can sample one, two or four characters. Foreground ink
    // needs any occupied character. Uniform fill, opaque and blank
    // coverage require every sampled character to qualify.
    template <class Rows, bool all> struct Footprints {
        Rows single, across, down, square;
        void prepare() {
            if constexpr (std::is_same_v<Rows, Map::Edges>) {
                // A background view can wrap across either map seam.
                std::copy_n(single.begin(), 24, single.begin() + 64);
            }
            auto combine = [](auto a, auto b) { return all ? a & b : a | b; };
            for (unsigned i = 0; i < single.size(); ++i) {
                across[i] = combine(single[i], std::rotr(single[i], 1));
            }
            for (unsigned i = 0; i + 1 < single.size(); ++i) {
                down[i] = combine(single[i], single[i + 1]);
                square[i] = combine(across[i], across[i + 1]);
            }
        }
        const std::uint64_t *rows(unsigned x, unsigned y) const {
            const auto &mask = (y & 7) ? ((x & 7) ? square : down) : ((x & 7) ? across : single);
            return mask.data() + y / 8;
        }
    };
    using Background = Footprints<Map::Edges, true>;
    // Mixed characters belong to neither set.
    Background opaque, blank;
    // The foreground window holds 32x17 cells. Each 16x16
    // cell supplies four independent bits, one per 8x8 character.
    // The low two bits of each byte are a pair of characters. Pack
    // four cells together to get one byte each of upper and lower
    // occupancy, two for the common solid colour and two for strips
    // that repeat across a row but may vary between scanlines.
    std::array<std::uint64_t, std::extent_v<decltype(g3::Terrain::panels)>> ink;
    unsigned originX = 0, originY = 0;
    bool haveWindow = false;
    bool hasFill = false;
    bool haveForeground = false;
    // Reduce neighbouring characters once per window so a pan needs
    // only one shift per row and view. A cell edit retires the window.
    using Window = std::array<std::uint64_t, 34>;
    Footprints<Window, false> occupancy;
    Footprints<Window, true> fillTiles;
    Window stripEdges, stripPair;
    // One bit per cell in even positions. Keep the same two-bit
    // stride as the four packed panel pairs used to build this window.
    std::array<std::uint64_t, 17> animated;
    bool hasStrips = false;

    bool transparent(unsigned address) const {
        static constexpr std::uint8_t clear[64]{};
        return std::memcmp(terrain->characters + address, clear, sizeof(clear)) == 0;
    }

    // A horizontal sample can begin at any of eight offsets in the
    // character. Save the two edge columns and the width of the
    // constant strip extending inward from each.
    struct TileProfile {
        std::uint64_t column[2];
        std::uint8_t width[2];
        bool vertical, opaque, blank;
    };
    // The atlas is little endian. Each byte of changes compares
    // adjacent columns, ORed over all eight rows. A high bit in
    // (row - ones) & ~row detects a transparent palette index (zero).
    static TileProfile classify(const std::uint8_t *p) {
        std::uint64_t left = 0, right = 0, changes = 0, clear = 0;
        constexpr std::uint64_t ones = 0x0101010101010101ull;
        for (unsigned y = 0; y < 8; y++) {
            std::uint64_t row;
            std::memcpy(&row, p + y * 8, sizeof(row));
            left = (left << 8) | (row & 255);
            right = (right << 8) | (row >> 56);
            clear |= (row - ones) & ~row;
            changes |= row ^ (row >> 8);
        }
        changes &= 0x00ffffffffffffffull;
        auto prefix = std::uint8_t(std::min(8, 1 + std::countr_zero(changes) / 8));
        auto suffix = std::uint8_t(std::countl_zero(changes) / 8);
        // When all columns agree, the left column describes the whole tile.
        return {
            {left, right}, {prefix, suffix}, std::memcmp(p, p + 8, 56) == 0, !(clear & (ones << 7)), !(left | changes)};
    }

    static std::uint64_t flipColumn(std::uint64_t column) {
        std::uint64_t result = 0;
        for (int i = 0; i < 8; i++) {
            result = (result << 8) | (column & 255);
            column >>= 8;
        }
        return result;
    }

    template <unsigned layerIndex, class Profile> void build(const std::uint16_t *map, const Profile &profile) {
        auto &m = maps[layerIndex];
        auto changesDown = [&](unsigned a, unsigned b, const TileProfile &tile) {
            // Flipping identical rows vertically has no effect. Other
            // attributes still matter unless both characters are blank.
            if (!tile.vertical) {
                return true;
            }
            if (((a ^ b) & ~0x800u) == 0) {
                return false;
            }
            return !tile.blank || !profile(b).blank;
        };
        auto uniform = [](const std::uint16_t *row) { return std::memcmp(row, row + 1, 63 * sizeof(*row)) == 0; };
        for (unsigned y = 0; y < 64; ++y) {
            auto row = map + y * 64;
            auto next = map + ((y + 1) & 63) * 64;
            // Repeated tiles give the same answer at every column.
            // Check both rows because a vertical pan can cross the seam.
            if (uniform(row) && uniform(next)) {
                const auto &tile = profile(row[0]);
                for (auto &edge : m.across) {
                    edge.rows[y] = tile.width[0] == 8 ? 0 : ~std::uint64_t{};
                }
                m.down.rows[y] = changesDown(row[0], next[0], tile) ? ~std::uint64_t{} : 0;
                if constexpr (layerIndex == 1) {
                    opaque.single[y] = tile.opaque ? ~std::uint64_t{} : 0;
                    blank.single[y] = tile.blank ? ~std::uint64_t{} : 0;
                }
                continue;
            }
            // Many maps repeat horizontally. Both rows must repeat since
            // the vertical comparison includes the next row, even at y=63.
            // A bit at the start of each copy lets one multiply expand
            // a 16- or 32-bit result to the original 64-column mask.
            unsigned width = 64;
            std::uint64_t copies = 1;
            for (unsigned half : {32u, 16u}) {
                if (std::memcmp(row, row + half, half * sizeof(*row)) ||
                    std::memcmp(next, next + half, half * sizeof(*next))) {
                    break;
                }
                width = half;
                copies |= copies << half;
            }
            std::uint64_t down = 0, solid = 0, empty = 0;
            // A one-pixel pan compares nine pixels on each line. At
            // offset k, the first character supplies 8-k and its neighbor
            // k+1. Mark the endpoints of the interval of safe offsets.
            std::array<std::uint64_t, 9> toggle{};
            // The right character becomes the next pair's left one.
            // Identical neighbors need no second profile lookup.
            const auto *current = &profile(row[0]);
            for (unsigned x = 0; x < width; ++x) {
                auto a = row[x], b = row[(x + 1) & 63];
                const auto &leftTile = *current;
                auto bit = std::uint64_t{1} << x;
                if constexpr (layerIndex == 1) {
                    solid |= std::uint64_t(leftTile.opaque) << x;
                    empty |= std::uint64_t(leftTile.blank) << x;
                }
                if (changesDown(a, next[x], leftTile)) {
                    down |= bit;
                }
                // A repeated tile contributes all eight columns, even
                // if the sample starts halfway through it.
                if (a == b) {
                    if (leftTile.width[0] == 8) {
                        toggle[0] |= bit;
                    }
                    continue;
                }
                current = &profile(b);
                const auto &rightTile = *current;
                // Bit 10 mirrors X. Bit 11 mirrors the column's row order.
                unsigned leftEdge = !(a & 1024), rightEdge = (b >> 10) & 1;
                unsigned first = 8 - leftTile.width[leftEdge], end = rightTile.width[rightEdge];
                if (first >= end) {
                    continue;
                }
                auto edge = leftTile.column[leftEdge], other = rightTile.column[rightEdge];
                // The palette of a fully transparent edge has no effect.
                if (edge && ((a ^ b) & 0xf000)) {
                    continue;
                }
                if ((a ^ b) & 2048) {
                    other = flipColumn(other);
                }
                if (edge == other) {
                    toggle[first] |= bit;
                    toggle[end] |= bit;
                }
            }
            std::uint64_t mask = ~std::uint64_t{};
            for (unsigned k = 0; k < 8; k++) {
                mask ^= toggle[k] * copies;
                m.across[k].rows[y] = mask;
            }

            m.down.rows[y] = down * copies;
            if constexpr (layerIndex == 1) {
                opaque.single[y] = solid * copies;
                blank.single[y] = empty * copies;
            }
        }

        if constexpr (layerIndex == 1) {
            if (terrain->layers[1].offset >= repeatUpperPage) {
                // A high map row can denote either the lower page or
                // a repeated sky row. Keep both possibilities in the
                // damage masks. The 255->0 seam has a different neighbor.
                for (unsigned y = 32; y < 64; ++y) {
                    for (auto &a : m.across) {
                        a.rows[y] |= a.rows[y - 32];
                    }
                    m.down.rows[y] |= m.down.rows[y - 32];
                }
                m.down.rows[63] = ~std::uint64_t{};
            }
        }
        for (auto &a : m.across) {
            a.prepare();
        }
        m.down.prepare();
        // Join matching rates across the map seam. The scanlines on
        // either side can form one complete tile row, even on a layer
        // with a different rate elsewhere.
        const auto &rates = terrain->layers[layerIndex].rows;
        auto same = [&](unsigned a, unsigned b) {
            return rates[a].horizontalRate == rates[b].horizontalRate && rates[a].velocity == rates[b].velocity;
        };
        unsigned prefix = 1;
        while (prefix < 512 && same(0, prefix)) {
            ++prefix;
        }
        if (prefix == 512) {
            m.run.fill(512);
            return;
        }
        m.run[511] = same(511, 0) ? 1 + prefix : 1;
        for (int j = 510; j >= 0; --j) {
            m.run[j] = same(j, j + 1) ? m.run[j + 1] + 1 : 1;
        }
    }

    static unsigned firstLine(const g3::Terrain::Layer &layer, unsigned y) {
        unsigned delta = (y - layer.bottomCameraY) * layer.verticalRate;
        return (layer.offset + (delta >> 12)) & 511u;
    }

    // Two unaligned positions in one 8-pixel span cover the same
    // pair of characters. At an aligned edge only one contributes.
    static bool sameCharacters(unsigned a, unsigned b) {
        return (a ^ b) < 8 && (a & 7) && (b & 7);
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

    // A vertical step at a fractional tile position can touch column 33.
    // Even at the maximum shift of 31, the selected half has 33 bits
    // left. X may cross 512 on the last sample of a horizontal step.
    struct Sample {
        const std::uint64_t *row;
        unsigned shift;
        bool extraY;
        Sample(const Map::Masks &edges, unsigned x, unsigned y, bool extra)
            : row(((x & 256u) ? edges.wrapped : edges.rows).data() + y / 8), shift((x / 8) & 31), extraY(extra) {}
        std::uint64_t operator()(unsigned r) const {
            auto bits = row[r];
            if (extraY) {
                bits |= row[r + 1];
            }
            return bits >> shift;
        }
    };

    struct Coverage {
        const std::uint64_t *row;
        unsigned shift;
        Coverage(const Background &edges, unsigned x, unsigned y) : row(edges.rows(x, y)), shift((x / 8) & 63) {}
        std::uint32_t operator()(unsigned r) const {
            auto bits = row[r];
            // Coverage needs exactly 32 columns. Only views starting
            // past column 32 wrap to the low bits of the source row.
            return std::uint32_t(shift <= 32 ? bits >> shift : std::rotr(bits, shift));
        }
    };

    // Line zero precedes the first horizontal-blank update. Entries
    // 0 through 190 supply the other 191 lines of the LCD.
    static bool repeated(const g3::Terrain::Layer &layer, unsigned top) {
        // Normal bottom-relative origins end at line 320. Wrapped
        // origins in these rooms begin no earlier than line 408.
        return top > 320 && layer.offset >= repeatUpperPage;
    }
    bool uniformBand(unsigned i, unsigned top) const {
        return maps[i].run[top] >= 191 && !terrain->layers[i].rows[top].velocity && !repeated(terrain->layers[i], top);
    }

    void publish(g3::TerrainScroll &scroll, unsigned layer, unsigned x, unsigned first, unsigned end,
                 bool reuseNear = false) const {
        if (first >= end) {
            return;
        }
        auto &rows = scroll.rows[layer];
        std::fill(rows.begin() + first, rows.begin() + end, std::uint16_t(x + 1));
        if (layer == 1 && maskNear && !reuseNear) {
            projectBlank(scroll, x, first, end);
        }
    }

    void projectBlank(g3::TerrainScroll &scroll, unsigned x, unsigned first, unsigned end) const {
        Coverage clear(blank, x, scroll.top[1]);
        for (unsigned r = first; r < end; ++r) {
            scroll.emptyNear[r] = clear(r);
        }
    }

    template <bool stationary, class Project>
    static unsigned mark(unsigned y, unsigned end, g3::TerrainDamage &damage, Project project) {
        unsigned bottom = 0;
        for (unsigned r = y / 8; r < (end + 7) / 8; ++r) {
            auto bits = project(r);
            damage.tiles[r] |= std::uint32_t(bits);
            if constexpr (stationary) {
                if (std::uint32_t(bits)) {
                    bottom = std::min(end, (r + 1) * 8);
                }
            }
        }
        return bottom;
    }

    template <bool stationary>
    static unsigned horizontal(const Map &m, g3::TerrainDamage &damage, unsigned top, unsigned left, unsigned dx,
                               unsigned y, unsigned end) {
        // The isolated first scanline never crosses a tile row.
        // Ink below it may already use the next HBlank phase.
        bool extraRow = (top & 7) && end != 1;
        Sample first(m.across[left & 7], left, top, extraRow);
        if (dx == 1) {
            return mark<stationary>(y, end, damage, first);
        }
        // The first and last eight-boundary spans overlap
        // or meet for dx <= 8. Together they cover the step.
        unsigned right = left + dx - 1;
        Sample last(m.across[right & 7], right, top, extraRow);
        return mark<stationary>(y, end, damage, [&](unsigned r) { return first(r) | last(r); });
    }

    static void markVertical(const Map &m, g3::TerrainDamage &damage, unsigned x, unsigned upper, unsigned dy,
                             unsigned y, unsigned end) {
        Sample down(m.down, x, upper, (upper & 7) + dy > 8);
        mark<false>(y, end, damage, [&](unsigned r) {
            auto bits = down(r);
            return (x & 7) ? bits | (bits >> 1) : bits;
        });
    }

    // Keep the horizontal path free of map-line checks. When the
    // texel changes but the same characters cover each tile, publish
    // the new offset and retain the near-layer transparency mask.
    template <bool vertical>
    unsigned panUniform(unsigned i, unsigned x, unsigned top, g3::TerrainDamage &damage, g3::TerrainScroll &scroll,
                        bool maskDistant = false) const {
        const auto &layer = terrain->layers[i];
        unsigned prior = vertical ? scroll.top[i] : top;
        unsigned left = scroll.rows[i][0] - 1;
        unsigned next = (((x - layer.left) * layer.rows[top].horizontalRate) >> 12) & 511u;
        // Even a subpixel near step can hide changes on the distant
        // layer. Clip those first, then add the near layer's own damage.
        if (maskDistant) {
            Coverage solid(opaque, next, top);
            for (unsigned r = 0; r < 24; ++r) {
                damage.tiles[r] &= ~solid(r);
            }
        }
        if (prior != top) {
            // Check Y at the old X before checking X at the new Y.
            unsigned upper = prior, dy = distance(upper, top);
            if (dy > 8) {
                damage = g3::TerrainDamage::full();
            } else {
                markVertical(maps[i], damage, left, upper, dy, 0, 192);
            }
            scroll.top[i] = top;
        }
        bool sameRows = prior == top || sameCharacters(prior, top);
        if (left == next) {
            if (i == 1 && maskNear && !sameRows) {
                projectBlank(scroll, next, 0, 24);
            }
            return prior == top ? 0 : 192;
        }
        publish(scroll, i, next, 0, 24, sameCharacters(left, next) && sameRows);
        unsigned dx = distance(left, next);
        if (dx > 8) {
            damage = g3::TerrainDamage::full();
        } else {
            horizontal<false>(maps[i], damage, top, left, dx, 0, 192);
        }
        return 192;
    }

    // A diagonal pan is safe only when both legs preserve the sampled
    // colors. Check Y at the old X, then X at the new Y. The HBlank rate
    // can come from different map lines on the two frames. When panning,
    // a zero return means that no band needed a mask update.
    template <bool stationary, bool vertical>
    unsigned project(unsigned i, unsigned top, g3::Camera before, g3::Camera after, g3::TerrainDamage &damage,
                     g3::TerrainScroll &scroll) {
        const auto &layer = terrain->layers[i];
        const auto &m = maps[i];
        const bool cached = !vertical && (projectedLayers & (1u << i));
        scroll.top[i] = top;
        unsigned line = top, prior = vertical ? firstLine(layer, before.y) : top;
        if constexpr (vertical) {
            // Rate boundaries moved. A formerly complete row can now
            // straddle two bands and must return to per-line sampling.
            projectedLayers &= ~(1u << i);
            scroll.rows[i] = {};
            if (i == 1) {
                scroll.emptyNear = {};
            }
        } else if constexpr (!stationary) {
            projectedLayers |= 1u << i;
        }
        unsigned upper = prior, dy = vertical ? distance(upper, top) : 0;
        if (dy > 8) {
            damage = g3::TerrainDamage::full();
            return 192;
        }
        unsigned bottom = 0;
        // Only change rate lookup. The masks still use the actual
        // coordinates on either side of the page seam. Let the shader
        // sample this layer directly while it needs the shorter wrap.
        bool folded = repeated(layer, top);
        if (folded) {
            line = 0;
        }
        if (repeated(layer, prior)) {
            prior = 0;
        }
        auto markBand = [&](unsigned y, unsigned end, unsigned old, unsigned next) {
            unsigned left = old, dx = distance(left, next);
            if (dx > 8) {
                damage.add(0, y, 256, end);
                bottom = end;
                return;
            }
            if constexpr (vertical) {
                bottom = end;
                markVertical(m, damage, old, upper, dy, y, end);
            }
            if (dx) {
                auto changed = horizontal<stationary>(m, damage, top, left, dx, y, end);
                if constexpr (stationary) {
                    bottom = std::max(bottom, changed);
                } else {
                    bottom = end;
                }
            }
        };
        auto band = [&](unsigned y, unsigned end) {
            const auto rate = layer.rows[line];
            if constexpr (stationary) {
                if (!rate.velocity) {
                    return;
                }
            }
            const auto prev = vertical ? layer.rows[prior] : rate;
            unsigned oldPhase = (before.x - layer.left) * prev.horizontalRate + before.frame * prev.velocity;
            unsigned nextPhase = (after.x - layer.left) * rate.horizontalRate + after.frame * rate.velocity;
            auto texel = [](unsigned phase) { return (phase >> 12) & 511u; };
            unsigned old = texel(oldPhase + prev.velocity);
            unsigned next = texel(nextPhase + rate.velocity);
            unsigned first = (y + 7) / 8;
            if (y == 1) {
                // Lines 0 and 1 use the same rate. Project the leading
                // line separately only if the extra tick after HBlank
                // changes the sampled column in either view.
                if (texel(oldPhase) != old || texel(nextPhase) != next) {
                    markBand(0, 1, texel(oldPhase), texel(nextPhase));
                } else if (cached && old == next) {
                    return;
                }
                // Only publish a complete first tile row. A transition
                // from split to uniform must restore its coverage too.
                if (end >= 8) {
                    if (texel(nextPhase) == next) {
                        first = 0;
                    } else {
                        scroll.rows[i][0] = 0;
                        if (i == 1) {
                            scroll.emptyNear[0] = 0;
                        }
                    }
                }
            } else if (cached && old == next) {
                return;
            }
            // Leave partial tile rows to the shader's scanline lookup.
            if (!folded) {
                publish(scroll, i, next, first, end / 8);
            }
            markBand(y, end, old, next);
        };
        for (unsigned y = 1; y < 192;) {
            unsigned n = m.run[line];
            if constexpr (vertical) {
                n = std::min<unsigned>(n, m.run[prior]);
            }
            band(y, std::min(192u, y + n));
            y += n;
            line = (line + n) & 511;
            prior = (prior + n) & 511;
        }
        return bottom;
    }

    // Before adding near-layer changes, drop distant tiles hidden in
    // the new view. If their cover changed, the near pass restores them.
    void hideDistant(g3::Camera view, g3::TerrainDamage &damage, unsigned limit) const {
        const auto &layer = terrain->layers[1];
        unsigned top = firstLine(layer, view.y);
        if (repeated(layer, top)) {
            return;
        }
        for (unsigned r = 0; r < limit;) {
            // LCD lines 0 and 1 both use the first rate entry. The
            // first tile row therefore needs seven matching entries.
            unsigned first = r == 0;
            unsigned j = (top + 8 * r + first - 1) & 511;
            unsigned rows = (maps[1].run[j] + first) / 8;
            if (!rows) {
                ++r;
                continue;
            }
            auto rate = layer.rows[j];
            unsigned phase = (view.x - layer.left) * rate.horizontalRate + (view.frame + 1) * rate.velocity;
            // Line zero precedes HBlank. Keep its row if the two
            // phases sample different columns of the wrapping map.
            if (first && ((phase ^ (phase - rate.velocity)) & (511u << 12))) {
                ++r;
                continue;
            }
            Coverage solid(opaque, phase >> 12, top);
            unsigned end = std::min(limit, r + rows);
            for (; r < end; ++r) {
                damage.tiles[r] &= ~solid(r);
            }
        }
    }

    // One nonzero palette index must span each scanline. Different
    // scanlines can have different colours on a horizontal pan.
    static bool opaqueStrip(const std::uint8_t *p) {
        for (unsigned y = 0; y < 8; ++y, p += 8) {
            std::uint64_t row;
            std::memcpy(&row, p, sizeof(row));
            if (!*p || row != *p * std::uint64_t{0x0101010101010101ull}) {
                return false;
            }
        }
        return true;
    }

    void prepareInk(const PanelMasks &animations) {
        constexpr unsigned quadrant[] = {1, 2, 256, 512};
        std::array<bool, 1024> visible, striped{};
        std::array<std::uint8_t, 1024> flat{};
        for (unsigned id = 0; id < visible.size(); ++id) {
            auto p = terrain->characters + id * 64;
            visible[id] = !transparent(id * 64);
            if (*p && !std::memcmp(p, p + 1, 63)) {
                flat[id] = *p;
            } else if (*p) {
                striped[id] = opaqueStrip(p);
            }
        }
        // Track one solid colour and one repeating strip per panel
        // half. Count references without walking the mutable cell map.
        // Candidate bits occupy unused positions until the second pass.
        constexpr unsigned stripBit = 4, solidBit = 16;
        struct Strip {
            std::array<std::uint16_t, 1024> counts{};
            unsigned character = 0, tile = ~0u;
        } strip[2];
        std::array<std::uint16_t, 4096> count{};
        unsigned common = 0;
        auto entry = [&](unsigned tile) { return ((tile >> 12) << 8) | flat[tile & 1023]; };
        for (unsigned id = 0; id < ink.size(); ++id) {
            // Many unused panels contain four references to character
            // zero. That character can have ink in a custom tileset.
            std::uint64_t packed;
            std::memcpy(&packed, terrain->panels[id], sizeof(packed));
            if (!packed && !visible[0] && !animations[id]) {
                ink[id] = 0;
                continue;
            }
            unsigned mask = 0;
            for (unsigned i = 0; i < 4; ++i) {
                unsigned tile = terrain->panels[id][i];
                if ((animations[id] >> (2 * i)) & 3) {
                    // Even a blank animation frame can acquire ink.
                    mask |= quadrant[i];
                } else if (visible[tile & 1023]) {
                    mask |= quadrant[i];
                    if (flat[tile & 1023]) {
                        mask |= solidBit;
                        auto colour = entry(tile);
                        ++count[colour];
                        if (count[colour] > count[common]) {
                            common = colour;
                        }
                    }
                }
            }
            // Both characters must have the same row colours. X flips
            // disappear on a constant row. Keep the palette and Y flip.
            for (unsigned r = 0; r < 2; ++r) {
                unsigned a = terrain->panels[id][2 * r], b = terrain->panels[id][2 * r + 1];
                unsigned index = a & 1023;
                if (!striped[index] || ((a ^ b) & 0xf800) || ((animations[id] >> (4 * r)) & 15) ||
                    std::memcmp(terrain->characters + index * 64, terrain->characters + (b & 1023) * 64, 64)) {
                    continue;
                }
                auto &s = strip[r];
                auto n = ++s.counts[index];
                if (n > s.counts[s.character]) {
                    s.character = index;
                }
                mask |= stripBit << r;
            }
            ink[id] = mask | (std::uint64_t(animations[id] != 0) << 48);
        }
        for (unsigned id = 0; id < ink.size(); ++id) {
            constexpr unsigned candidates = solidBit | stripBit | (stripBit << 1);
            auto flags = ink[id] & candidates;
            if (!flags) {
                continue;
            }
            ink[id] &= ~std::uint64_t{candidates};
            for (unsigned r = 0; r < 2; ++r) {
                // Count character references together, then keep the
                // first palette and Y orientation of the chosen one.
                auto &s = strip[r];
                unsigned tile = terrain->panels[id][2 * r] & ~1024u;
                if (!(flags & (stripBit << r)) || (tile & 1023) != s.character) {
                    continue;
                }
                if (s.tile == ~0u) {
                    s.tile = tile;
                }
                if (tile == s.tile) {
                    ink[id] |= std::uint64_t{3} << (32 + 8 * r);
                }
            }
            if (flags & solidBit) {
                for (unsigned i = 0; i < 4; ++i) {
                    if (!((animations[id] >> (2 * i)) & 3) && entry(terrain->panels[id][i]) == common) {
                        ink[id] |= quadrant[i] << 16;
                    }
                }
            }
        }
    }

    void fill(unsigned column, unsigned row) {
        hasFill = false;
        hasStrips = false;
        for (unsigned y = 0; y < 17; ++y) {
            const auto &cells = terrain->cells[(row + y) & 255];
            std::uint64_t upper = 0, lower = 0, topFill = 0, bottomFill = 0;
            std::uint64_t topStrip = 0, bottomStrip = 0, moving = 0;
            // The cache starts on a four-cell boundary, so a group
            // of four cannot straddle the right edge of the cell map.
            for (unsigned x = 0; x < 32; x += 4) {
                const auto *p = cells + ((column + x) & 511);
                std::uint64_t four;
                std::memcpy(&four, p, sizeof(four));
                if (four) {
                    // Match the shader's clamp for malformed panel IDs.
                    auto panel = [&](unsigned i) { return ink[std::min<unsigned>(p[i], ink.size() - 1)]; };
                    auto block = panel(0) | (panel(1) << 2) | (panel(2) << 4) | (panel(3) << 6);
                    upper |= std::uint64_t(std::uint8_t(block)) << (2 * x);
                    lower |= std::uint64_t(std::uint8_t(block >> 8)) << (2 * x);
                    topFill |= std::uint64_t(std::uint8_t(block >> 16)) << (2 * x);
                    bottomFill |= std::uint64_t(std::uint8_t(block >> 24)) << (2 * x);
                    topStrip |= std::uint64_t(std::uint8_t(block >> 32)) << (2 * x);
                    bottomStrip |= std::uint64_t(std::uint8_t(block >> 40)) << (2 * x);
                    moving |= (block >> 48) << (2 * x);
                }
            }
            animated[y] = moving;
            occupancy.single[2 * y] = upper;
            occupancy.single[2 * y + 1] = lower;
            fillTiles.single[2 * y] = topFill;
            fillTiles.single[2 * y + 1] = bottomFill;
            stripEdges[2 * y] = topStrip;
            stripEdges[2 * y + 1] = bottomStrip;
            hasStrips |= (topStrip | bottomStrip) != 0;
            hasFill |= (topFill | bottomFill) != 0;
        }
        occupancy.prepare();
        if (hasFill) {
            fillTiles.prepare();
        }
        if (hasStrips) {
            // A bit joins two adjacent characters with identical rows.
            // Test each type separately so a solid-to-strip seam is dirty.
            for (unsigned i = 0; i < stripEdges.size(); ++i) {
                auto &rowBits = stripEdges[i];
                rowBits = (rowBits & (rowBits >> 1)) | (hasFill ? fillTiles.across[i] : 0);
            }
            for (unsigned i = 0; i + 1 < stripEdges.size(); ++i) {
                stripPair[i] = stripEdges[i] & stripEdges[i + 1];
            }
        }
    }

    void panBands(g3::Camera before, g3::Camera after, unsigned dx, unsigned dy, g3::TerrainDamage &changed,
                  g3::TerrainScroll &scroll) {
        // Recheck both bands after a vertical step. A rate change can
        // enter at either end of the display, including across the seam.
        if (uniformLayers == 3) {
            auto distant = firstLine(terrain->layers[0], after.y);
            auto near = firstLine(terrain->layers[1], after.y);
            if (uniformBand(0, distant) && uniformBand(1, near)) {
                auto touched = panUniform<true>(0, after.x, distant, changed, scroll);
                panUniform<true>(1, after.x, near, changed, scroll, touched && hasOpaque);
                return;
            }
        }
        for (unsigned i = 0; i < 2; ++i) {
            const auto &layer = terrain->layers[i];
            unsigned line = firstLine(layer, after.y);
            unsigned touched;
            if (!dy && (uniformLayers & (1u << i))) {
                touched = panUniform<false>(i, after.x, line, changed, scroll);
            } else if (dy && firstLine(layer, before.y) != line) {
                uniformLayers &= ~(1u << i);
                touched = project<false, true>(i, line, before, after, changed, scroll);
            } else if (dx || (scrolling & (1u << i))) {
                if (uniformBand(i, line)) {
                    uniformLayers |= 1u << i;
                }
                touched = project<false, false>(i, line, before, after, changed, scroll);
            } else {
                // The camera moved vertically but this layer stayed
                // on its previous map lines. Its offsets still apply.
                continue;
            }
            if (i == 0 && touched && hasOpaque) {
                hideDistant(after, changed, (touched + 7) / 8);
            }
        }
    }

    // Only the row rates affect the cached run lengths. Each view
    // still projects its own camera and layer origins. A changed map
    // or character can also change which background tiles are opaque.
    bool sameBackground(const g3::Terrain &next, bool nearMask) const {
        if ((!enabled && !scrolling) || terrain == &next || (nearMask && !maskNear)) {
            return false;
        }
        for (unsigned i = 0; i < 2; ++i) {
            const auto &rows = next.layers[i].rows;
            if ((terrain->layers[i].offset >= repeatUpperPage) != (next.layers[i].offset >= repeatUpperPage) ||
                std::memcmp(terrain->layers[i].rows, rows, sizeof(rows))) {
                return false;
            }
        }
        return !std::memcmp(terrain->distant, next.distant, sizeof(next.distant)) &&
               !std::memcmp(terrain->near, next.near, sizeof(next.near)) &&
               !std::memcmp(terrain->characters + 32768, next.characters + 32768, 1024 * 64);
    }

public:
    const g3::Terrain &source() const {
        return *terrain;
    }

    struct AnimatedCells {
        const std::uint64_t *row = nullptr;
        unsigned shift = 0;
    };
    // A large step can leave the window. Any cell edit retires the index.
    AnimatedCells animationRows(unsigned x, unsigned y) const {
        if (!haveWindow || x - originX > 256 || y - originY > 80) {
            return {};
        }
        return {animated.data() + (y - originY) / 16, 2 * ((x - originX) / 16)};
    }

    // Do a fresh classification on explicit re-entry to the same
    // object, which can have been repopulated in place.
    bool samePanels(const g3::Terrain &next) const {
        return terrain && terrain != &next && !std::memcmp(terrain->panels, next.panels, sizeof(next.panels));
    }
    void prepare(const g3::Terrain &next, bool nearMask, const PanelMasks &animations, bool panelsMatch) {
        bool reuseBackground = sameBackground(next, nearMask);
        bool reuseInk = enabled && panelsMatch && !std::memcmp(terrain->characters, next.characters, 1024 * 64);
        terrain = &next;
        maskNear = nearMask;
        invalidate();
        // Foreground transparency is only required when the camera moves.
        enabled = !animations[0] &&
                  std::ranges::all_of(terrain->panels[0], [&](auto tile) { return transparent((tile & 1023) * 64); });
        scrolling = 0;
        for (unsigned i = 0; i < 2; ++i) {
            if (std::ranges::any_of(terrain->layers[i].rows, [](auto rate) { return rate.velocity != 0; })) {
                scrolling |= 1u << i;
            }
        }
        if (!enabled && !scrolling) {
            return;
        }
        if (enabled && !reuseInk) {
            prepareInk(animations);
        }
        if (reuseBackground) {
            return;
        }
        // Both maps share the same character data. Classify a character
        // at first use, independent of its palette and orientation.
        std::array<TileProfile, 1024> entries;
        std::array<bool, 1024> known{};
        auto profile = [&](unsigned entry) -> const TileProfile & {
            unsigned id = entry & 1023;
            if (!known[id]) {
                const auto *p = terrain->characters + 32768 + 64 * id;
                // A blank character is uniform along both axes.
                if (!*p && transparent(32768 + 64 * id)) {
                    entries[id] = {{0, 0}, {8, 8}, true, false, true};
                } else {
                    entries[id] = classify(p);
                }
                known[id] = true;
            }
            return entries[id];
        };
        build<0>(terrain->distant, profile);
        build<1>(terrain->near, profile);
        hasOpaque = std::any_of(opaque.single.begin(), opaque.single.begin() + 64, [](auto row) { return row != 0; });
        if (hasOpaque) {
            opaque.prepare();
        }
        if (maskNear) {
            blank.prepare();
        }
    }

    // A full refresh has no previous view to project against. A single
    // static band covers the display when entries 0 through 190 match.
    void resetScroll(g3::Camera view, g3::TerrainScroll &scroll) {
        cover = Cover::Unknown;
        haveForeground = false;
        projectedLayers = uniformLayers = 0;
        scroll = {};
        if (!enabled && !scrolling) {
            return;
        }
        for (unsigned i = 0; i < 2; ++i) {
            const auto &layer = terrain->layers[i];
            unsigned top = firstLine(layer, view.y);
            if (uniformBand(i, top)) {
                unsigned dx = (view.x - layer.left) * layer.rows[top].horizontalRate;
                scroll.top[i] = top;
                publish(scroll, i, (dx >> 12) & 511u, 0, 24);
                uniformLayers |= 1u << i;
            }
        }
    }

    unsigned scrollRows(g3::Camera before, g3::Camera after, g3::TerrainDamage &damage, g3::TerrainScroll &scroll) {
        if (before.frame == after.frame || !scrolling) {
            return 0;
        }
        unsigned bottom = 0;
        if (scrolling & 1) {
            if (hasOpaque && !(scrolling & 2) && cover == Cover::Unknown) {
                visible = g3::TerrainDamage::full();
                hideDistant(after, visible, 24);
                cover = Cover::Partial;
                if (visible.tiles == g3::TerrainDamage{}.tiles) {
                    // No distant samples until the next camera move.
                    // Retire the old offsets before skipping projection.
                    scroll.rows[0] = {};
                    projectedLayers &= ~1u;
                    uniformLayers &= ~1u;
                    cover = Cover::Complete;
                }
            }
            if (cover == Cover::Complete) {
                return 0;
            }
            unsigned top = firstLine(terrain->layers[0], after.y);
            bottom = project<true, false>(0, top, before, after, damage, scroll);
            if (bottom && hasOpaque) {
                unsigned limit = (bottom + 7) / 8;
                if (cover == Cover::Partial) {
                    for (unsigned r = 0; r < limit; ++r) {
                        damage.tiles[r] &= visible.tiles[r];
                    }
                } else {
                    hideDistant(after, damage, limit);
                }
                // Preserve a partial last scanline band when it survives.
                while (bottom && !damage.tiles[(bottom - 1) / 8]) {
                    bottom = (bottom - 1) & ~7u;
                }
            }
        }
        if (scrolling & 2) {
            // Moving near scenery can reveal an unchanged distant tile.
            unsigned top = firstLine(terrain->layers[1], after.y);
            bottom = std::max(bottom, project<true, false>(1, top, before, after, damage, scroll));
        }
        return bottom;
    }

    void invalidate() {
        haveWindow = false;
        haveForeground = false;
    }

    // On success empty describes the new foreground. Keep that mask
    // until the next call, including on frames with no camera movement.
    // A false result requests a full reset of all three outputs.
    bool trim(g3::Camera before, g3::Camera after, g3::TerrainDamage &damage, g3::TerrainDamage &empty,
              g3::TerrainScroll &scroll) {
        unsigned left = std::min(before.x, after.x), top = std::min(before.y, after.y);
        unsigned dx = std::max(before.x, after.x) - left, dy = std::max(before.y, after.y) - top;
        if (!enabled || dx > 8 || dy > 8 || ((before.options | after.options) & (1u | g3::Camera::wipeMask))) {
            return false;
        }
        cover = Cover::Unknown;
        g3::TerrainDamage changed;
        if (!dy && uniformLayers == 3) {
            // Both layers still cover the LCD with one static rate each.
            // Use their published map lines and project each X only once.
            auto distant = panUniform<false>(0, after.x, scroll.top[0], changed, scroll);
            panUniform<false>(1, after.x, scroll.top[1], changed, scroll, distant && hasOpaque);
        } else {
            panBands(before, after, dx, dy, changed, scroll);
        }

        // A 512x272 window leaves 256x80 pixels beyond one LCD. Keep it
        // while both views fit. Unsigned offsets also cover a window
        // starting just before map coordinate zero, where fill wraps.
        if (!haveWindow || left - originX > 256 - dx || top - originY > 80 - dy) {
            // Align the trailing edge to four cells. Leave most space in
            // the direction of travel and some vertical slack for jumps.
            originX = after.x < before.x ? ((before.x + 63u) & ~63u) - 256u : left & ~63u;
            originY = (top - (after.y < before.y ? 48u : 16u)) & ~15u;
            fill(originX / 16, originY / 16);
            haveWindow = true;
        }
        // Sample the two footprints separately on a diagonal step.
        unsigned x0 = before.x - originX, y0 = before.y - originY;
        unsigned x1 = after.x - originX, y1 = after.y - originY;
        // On consecutive pans, empty still describes the previous
        // foreground. Reconstruct it after a reset or a cell edit.
        if (!haveForeground) {
            auto prior = occupancy.rows(x0, y0);
            for (unsigned i = 0; i < 24; ++i) {
                empty.tiles[i] = ~std::uint32_t(prior[i] >> (x0 / 8));
            }
            haveForeground = true;
        }
        // A one-axis pan inside the same character span preserves the
        // foreground footprint, including vertically stacked characters.
        bool reuse = !dy ? sameCharacters(x0, x1) : !dx && sameCharacters(y0, y1);
        if (reuse) {
            for (unsigned i = 0; i < 24; ++i) {
                damage.tiles[i] = changed.tiles[i] | ~empty.tiles[i];
            }
        } else {
            auto current = occupancy.rows(x1, y1);
            for (unsigned i = 0; i < 24; ++i) {
                auto now = std::uint32_t(current[i] >> (x1 / 8));
                damage.tiles[i] = changed.tiles[i] | ~empty.tiles[i] | now;
                empty.tiles[i] = ~now;
            }
        }
        if (!dy && dx && hasStrips) {
            // An eight-pixel tile moving 1..8 pixels crosses one or
            // two character seams. Test both, including in reverse.
            auto seams = ((y0 & 7) ? stripPair : stripEdges).data() + y0 / 8;
            unsigned first = (left - originX) / 8, last = (left - originX + dx - 1) / 8;
            for (unsigned i = 0; i < 24; ++i) {
                damage.tiles[i] &= ~std::uint32_t((seams[i] >> first) & (seams[i] >> last));
            }
        } else if (hasFill) {
            auto prior = fillTiles.rows(x0, y0);
            auto current = fillTiles.rows(x1, y1);
            for (unsigned i = 0; i < 24; ++i) {
                damage.tiles[i] &= ~std::uint32_t((prior[i] >> (x0 / 8)) & (current[i] >> (x1 / 8)));
            }
        }
        return true;
    }
};
} // namespace native
