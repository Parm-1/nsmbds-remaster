#pragma once
#include "g3/terrain.hpp"
#include "g3/wipe.hpp"
#include "g3/actors.hpp"
#include "pan_damage.hpp"
#include "models.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <optional>

namespace native {
// The layer tables stay immutable while this view is active. Track the
// scenery separately so Vulkan can restore the previous actor tiles.
class FrameChanges {
    PanDamage pan;
    g3::TerrainScroll scroll;
    std::vector<g3::Actor> lastActors;
    g3::Camera last{};
    bool valid = false;
    unsigned rows = 192, scenery = 192;
    g3::TerrainDamage damage, empty;
    // A wipe moves by exactly one tile row per phase. The old and new
    // edge overlap at most six rows. Only the alignment differs between
    // the two directions. Build their masks once from the resident alpha.
    using Edge = std::array<std::uint32_t, 6>;
    std::array<Edge, 2> edges{};
    bool haveEdges = false;

    void buildEdges() {
        // Match transmission() in terrain.comp. Several LCD columns
        // can sample the same texel after wrapping and mirroring.
        static constexpr auto columns = [] {
            std::array<std::uint32_t, 16> masks{};
            for (unsigned x = 0; x < 256; ++x) {
                unsigned u = (x * 4 + (x >= 128)) / 9 + 7;
                unsigned col = (u & 16) ? 15 - (u & 15) : (u & 15);
                masks[col] |= 1u << (x / 8);
            }
            return masks;
        }();
        const auto &alpha = pan.source().wipe;
        auto sample = [&](int dy, unsigned u) {
            if (dy < 0 || dy >= 31) {
                return dy < 0 ? 0 : 255;
            }
            return int(alpha[(dy * 9 + 239) >> 4][u]);
        };
        edges = {};
        for (int dy = -8; dy < 31; ++dy) {
            std::uint32_t mask = 0;
            for (unsigned u = 0; u < columns.size(); ++u) {
                if (sample(dy, u) != sample(dy + 8, u)) {
                    mask |= columns[u];
                }
            }
            // Signed distance from the later phase's edge, biased by
            // six tiles before division. Top uses +37, bottom uses +38.
            edges[0][(48 + dy - 37) / 8] |= mask;
            edges[1][(48 + dy - 38) / 8] |= mask;
        }
        haveEdges = true;
    }

    void changeWipe(unsigned lo, unsigned hi, bool bottom) {
        if (!lo || hi != lo + 1 || hi > g3::Camera::blackPhase) {
            int first = 8 * int(lo) - 38, end = 8 * int(hi);
            if (bottom) {
                damage.add(0, 192 - end, 256, 192 - first);
            } else {
                damage.add(0, first, 256, end);
            }
            return;
        }
        if (!haveEdges) {
            buildEdges();
        }
        const auto &edge = edges[bottom];
        for (unsigned i = 0; i < edge.size(); ++i) {
            unsigned row = hi + i - unsigned(edge.size());
            if (row < damage.tiles.size()) {
                damage.tiles[bottom ? 23 - row : row] |= edge[i];
            }
        }
    }

    // Each source line has an outer interval containing every nonblack
    // sample and an inner interval containing only alpha 255. Preserve
    // holes and asymmetric edges without expanding a full LCD mask.
    struct Band {
        std::uint8_t first, end, left, right;
        bool operator==(const Band &) const = default;
    };
    std::array<Band, 128> irisBands;
    std::array<std::uint8_t, 128> bandEnds;
    unsigned bandCount = 0;

    void readIris() {
        // The outer edges are the first and last nonzero samples. Walk
        // out from the center to find the uninterrupted opaque interval.
        for (unsigned y = 0; y < irisBands.size(); ++y) {
            const auto &row = pan.source().iris[y];
            Band b{0, 128, 64, 64};
            while (b.first < 128 && !row[b.first]) {
                ++b.first;
            }
            // An empty line has no opaque center and no visible span.
            // Otherwise the left scan already found one nonzero texel.
            if (b.first == 128) {
                b.end = 0;
            }
            while (b.end && !row[b.end - 1]) {
                --b.end;
            }
            while (b.left && row[b.left - 1] == 255) {
                --b.left;
            }
            while (b.right < 128 && row[b.right] == 255) {
                ++b.right;
            }
            // Identical adjacent intervals form one rectangle at every
            // radius. Keep the exact last row, including narrow features.
            if (!bandCount || irisBands[bandCount - 1] != b) {
                irisBands[bandCount++] = b;
            }
            bandEnds[bandCount - 1] = std::uint8_t(y + 1);
        }
    }

    struct Iris {
        g3::TerrainDamage visible, attenuated;
    };
    // Opening and closing use the same tiles between adjacent phases.
    std::array<g3::TerrainDamage, g3::Camera::blackPhase - 1> irisSteps;
    static_assert(g3::Camera::blackPhase - 1 <= 32);
    std::uint32_t readySteps = 0;
    // Neighboring uncached steps share an endpoint. Keep only the last
    // projection, even if a room change or seek interrupts the sequence.
    Iris lastIris;
    int lastRadius = -1;
    Iris projectIris(int radius) const {
        Iris out;
        if (!radius) {
            out.attenuated = g3::TerrainDamage::full();
            return out;
        }
        out.attenuated.add(0, 0, 256, 96 - radius);
        out.attenuated.add(0, 96 + radius, 256, 192);
        // The shader samples pixel centers. In 1/64 pixel units, include
        // both neighboring texels on a tie in case the GPU rounds across
        // the boundary. Lines between centers need no projection.
        auto x0 = [&](int u) { return 128 - radius + (u * radius + 31) / 64; };
        auto x1 = [&](int u) { return 128 - radius + (u * radius + 32) / 64; };
        int y = 0;
        for (unsigned i = 0; i < bandCount; ++i) {
            const auto &band = irisBands[i];
            int top = 96 - radius + (y + 31) / 64;
            y = bandEnds[i] * radius;
            int bottom = 96 - radius + (y + 32) / 64;
            if (top >= bottom || top >= 192 || bottom <= 0) {
                continue;
            }
            out.visible.add(x0(band.first), top, x1(band.end), bottom);
            out.attenuated.add(0, top, x1(band.left), bottom);
            out.attenuated.add(x0(band.right), top, 256, bottom);
        }
        return out;
    }
    void changeIris(g3::Camera before, g3::Camera after) {
        auto mark = [&](g3::TerrainDamage &target) {
            if (!bandCount) {
                readIris();
            }
            if (lastRadius != before.irisRadius()) {
                lastIris = projectIris(before.irisRadius());
            }
            auto next = projectIris(after.irisRadius());
            for (unsigned row = 0; row < target.tiles.size(); ++row) {
                target.tiles[row] |= (lastIris.visible.tiles[row] | next.visible.tiles[row]) &
                                     (lastIris.attenuated.tiles[row] | next.attenuated.tiles[row]);
            }
            lastIris = next;
            lastRadius = after.irisRadius();
        };
        auto lo = std::min(before.wipePhase(), after.wipePhase());
        auto hi = std::max(before.wipePhase(), after.wipePhase());
        // A seek or a skipped phase has no adjacent transition to reuse.
        // Phase zero disables the wipe and uses a full redraw in compare().
        if (!lo || hi != lo + 1 || hi > g3::Camera::blackPhase) {
            mark(damage);
            return;
        }
        auto &step = irisSteps[lo - 1];
        auto bit = 1u << (lo - 1);
        if (!(readySteps & bit)) {
            step = {};
            mark(step);
            readySteps |= bit;
        }
        // Combine the iris with this frame's animation and parallax.
        damage.include(step);
    }
    // Both rows of the 16-pixel HUD use the same tile columns.
    std::array<std::uint32_t, 5> digits{};
    std::uint32_t hudColumns = 0;

    unsigned counterRows(g3::Camera next) {
        constexpr unsigned visible = 1u << 31;
        unsigned changed = last.options ^ next.options;
        // Showing or hiding the HUD also changes its fixed symbols.
        unsigned mask = 0;
        if (changed & visible) {
            mask = hudColumns;
        } else if (next.options & visible) {
            for (unsigned i = 0; i < digits.size(); ++i) {
                if (changed & (15u << (8 + 4 * i))) {
                    mask |= digits[i];
                }
            }
        }
        damage.tiles[0] |= mask;
        damage.tiles[1] |= mask;
        return mask ? 16 : 0;
    }

    struct Animation {
        g3::TerrainDamage tiles;
        unsigned bottom = 0;
        void mark(int x, int y) {
            if (x <= -8 || x >= 256 || y <= -8 || y >= 192) {
                return;
            }
            // An 8x8 character touches at most two columns and
            // two rows. The left and top can be up to seven pixels
            // outside the screen. Unsigned shifts clip the right edge.
            unsigned mask = x < 0 ? 1u : ((x & 7) ? 3u : 1u) << (x / 8);
            unsigned row = std::max(0, y) / 8;
            tiles.tiles[row] |= mask;
            if (y >= 0 && (y & 7) && row + 1 < tiles.tiles.size()) {
                tiles.tiles[row + 1] |= mask;
            }
            bottom = std::max(bottom, unsigned(std::min(192, y + 8)));
        }
    } coin, block, question;
    bool haveAnimation = false;
    // Two bits for each of the panel's four 8x8 characters.
    enum PanelAnimation : std::uint8_t { Still, Coin, Brick, Question };
    PanelMasks animations;

    // Mirror the three animated tile groups in terrain.comp. Only scan
    // the visible panels if an animation advances while the camera rests.
    unsigned animationRows(g3::Camera next) {
        unsigned delta = last.options ^ next.options;
        bool first = (last.frame >= 11) != (next.frame >= 11);
        if (!first && !(delta & 126)) {
            return 0;
        }
        if (!haveAnimation) {
            coin = block = question = {};
            // An unaligned screen spans a seventeenth column. Process
            // the first sixteen in groups unless the map wraps.
            int firstX = -int(next.x & 15);
            unsigned col = (next.x >> 4) & 511;
            auto indexed = pan.animationRows(next.x, next.y);
            // Two bits per panel, including the partial seventeenth column.
            auto columns = (std::uint64_t{1} << (firstX ? 34 : 32)) - 1;
            for (int y = -int(next.y & 15); y < 192; y += 16) {
                const auto &row = pan.source().cells[((next.y + y) >> 4) & 255];
                auto visit = [&](int x, unsigned id) {
                    unsigned mask = animations[std::min<unsigned>(id, animations.size() - 1)];
                    for (unsigned i = 0; mask; ++i, mask >>= 2) {
                        unsigned kind = mask & 3;
                        int left = x + int(i & 1) * 8, top = y + int(i >> 1) * 8;
                        if (kind == Coin) {
                            coin.mark(left, top);
                        } else if (kind == Brick) {
                            block.mark(left, top);
                        } else if (kind == Question) {
                            question.mark(left, top);
                        }
                    }
                };
                if (indexed.row) {
                    auto bits = (*indexed.row++ >> indexed.shift) & columns;
                    while (bits) {
                        unsigned i = std::countr_zero(bits) / 2;
                        visit(firstX + int(i) * 16, row[(col + i) & 511]);
                        bits &= bits - 1;
                    }
                } else if (col <= 496) {
                    for (unsigned i = 0; i < 16; i += 4) {
                        // Zero cells are safe to skip only when panel zero is static.
                        std::uint64_t cells;
                        std::memcpy(&cells, &row[col + i], sizeof(cells));
                        if (!cells && !animations[0]) {
                            continue;
                        }
                        for (unsigned k = i; k < i + 4; ++k) {
                            visit(firstX + int(k) * 16, row[col + k]);
                        }
                    }
                    if (firstX) {
                        visit(firstX + 256, row[(col + 16) & 511]);
                    }
                } else {
                    for (int x = firstX; x < 256; x += 16) {
                        visit(x, row[((next.x + x) >> 4) & 511]);
                    }
                }
            }
            haveAnimation = true;
        }
        unsigned bottom = 0;
        auto mark = [&](const Animation &group) {
            damage.include(group.tiles);
            bottom = std::max(bottom, group.bottom);
        };
        if (delta & 6) {
            mark(coin);
        }
        if (delta & 24) {
            mark(block);
        }
        if (first || (next.frame >= 11 && (delta & 96))) {
            mark(question);
        }
        return bottom;
    }

    void classifyAnimations(const g3::Terrain &t) {
        // Each panel selects four 8x8 characters. Classify their
        // animation once per room, using the same pairs as terrain.comp.
        static constexpr auto kind = [] {
            std::array<std::uint8_t, 512> k{};
            k[7] = k[8] = Coin;
            k[3] = k[4] = k[17] = k[18] = Brick;
            k[1] = k[2] = Question;
            return k;
        }();
        for (unsigned id = 0; id < animations.size(); ++id) {
            // Character zero is static in all four quadrants.
            std::uint64_t panel;
            std::memcpy(&panel, t.panels[id], sizeof(panel));
            if (!panel) {
                animations[id] = 0;
                continue;
            }
            unsigned mask = 0;
            for (unsigned i = 0; i < 4; ++i) {
                mask |= kind[(t.panels[id][i] & 1023) >> 1] << (i * 2);
            }
            animations[id] = std::uint8_t(mask);
        }
    }

    void load(const g3::Terrain &t, bool nearMask) {
        const bool samePanels = pan.samePanels(t);
        if (!samePanels) {
            classifyAnimations(t);
        }
        pan.prepare(t, nearMask, animations, samePanels);
        digits = {};
        hudColumns = 0;
        // Read the same layout as counterPixel in terrain.comp. A
        // digit can straddle tile boundaries or be absent altogether.
        for (unsigned x = 0; x < std::size(t.counters.columns); ++x) {
            unsigned column = t.counters.columns[x];
            if (column & 0x8000u) {
                unsigned tile = 1u << (x / 8);
                hudColumns |= tile;
                unsigned slot = (column >> 4) & 15u;
                if (slot < digits.size()) {
                    digits[slot] |= tile;
                }
            }
        }
    }

public:
    explicit FrameChanges(const g3::Terrain &t, bool nearMask = true) {
        load(t, nearMask);
    }
    unsigned changedRows() const {
        return rows;
    }

    // At higher actor scales the LCD holds only scenery and counters.
    // A change to the overlaid mesh need not invalidate either.
    unsigned sceneryRows() const {
        return scenery;
    }

    const g3::TerrainDamage &sceneryDamage() const {
        return damage;
    }

    const g3::TerrainDamage &emptyForeground() const {
        return empty;
    }

    const g3::TerrainScroll &projection() const {
        return scroll;
    }

    // Linked rooms stay resident. Only their cell maps change during
    // play. Keep classifications of identical resources, never the last
    // view or draw list. The first frame must redraw even on a cache hit.
    static void enter(std::optional<FrameChanges> &slot, const g3::Terrain &terrain, bool nearMask = true) {
        if (!slot) {
            slot.emplace(terrain, nearMask);
            return;
        }
        slot->lastActors.clear();
        slot->valid = slot->haveAnimation = false;
        // The doorway mask usually survives a room change. Compare the
        // immutable resources while both rooms are live. Re-entering
        // the same object can follow an in-place edit.
        if (slot->haveEdges && (&slot->pan.source() == &terrain ||
                                std::memcmp(slot->pan.source().wipe, terrain.wipe, sizeof(terrain.wipe)))) {
            slot->haveEdges = false;
        }
        if (slot->bandCount && (&slot->pan.source() == &terrain ||
                                std::memcmp(slot->pan.source().iris, terrain.iris, sizeof(terrain.iris)))) {
            slot->bandCount = 0;
            slot->lastRadius = -1;
            slot->readySteps = 0;
        }
        slot->rows = slot->scenery = 192;
        slot->damage = slot->empty = {};
        slot->scroll = {};
        slot->load(terrain, nearMask);
    }

    struct Frame {
        std::span<const g3::Actor> actors;
        bool changed;
    };

    // The model builder and tracker exchange storage on a new draw
    // list. Swapping vectors preserves the span into the completed list.
    // Consume it before either object is updated or destroyed.
    Frame prepare(Models &models, const Stage &stage, g3::Camera next, bool cellsChanged) {
        // The closed iris covers every actor. Keep tracking the camera
        // and cell damage, including a room change under the blackout.
        // An empty list also retires the previous actor coverage.
        if (next.iris() && !next.irisRadius()) {
            std::span<const g3::Actor> hidden;
            return {hidden, track(next, hidden, cellsChanged)};
        }
        auto actors = models.draw(stage, next);
        bool changed = track(next, models.visible, cellsChanged);
        return {actors, changed};
    }

    // Caller-owned spans can be overwritten immediately after return.
    bool updateScene(g3::Camera next, std::span<const g3::Actor> actors, bool cellsChanged) {
        return track(next, actors, cellsChanged);
    }

    bool update(g3::Camera next, std::span<const g3::Actor> actors, bool dirty) {
        return compare(next, actors, dirty);
    }

private:
    template <class List> bool track(g3::Camera next, List &actors, bool cellsChanged) {
        if (cellsChanged) {
            // The renderer marks edits in both camera views. Rebuild
            // nearby coverage from the new cells before trimming a pan.
            pan.invalidate();
            empty = {};
            haveAnimation = false;
        }
        // Always advance the tracker, even for an explicit cell edit.
        return compare(next, actors, false) || cellsChanged;
    }

    void remember(std::span<const g3::Actor> actors) {
        lastActors.assign(actors.begin(), actors.end());
    }

    void remember(std::vector<g3::Actor> &actors) {
        // Preserve the model builder's reservation on the first swap.
        // Later frames reuse the same two allocations.
        if (lastActors.capacity() < actors.capacity()) {
            lastActors.reserve(actors.capacity());
        }
        lastActors.swap(actors);
    }

    template <class List> bool compare(g3::Camera next, List &actors, bool dirty) {
        bool stationary = valid && !dirty && next.x == last.x && next.y == last.y;
        haveAnimation &= stationary;
        scenery = rows = 192;
        if (stationary && ((next.options ^ last.options) & ~(126u | g3::Camera::counterMask)) == 0) {
            damage = {};
            scenery = pan.scrollRows(last, next, damage, scroll);
            scenery = std::max(scenery, animationRows(next));
            if ((next.options ^ last.options) & g3::Camera::counterMask) {
                unsigned bottom = 16;
                if (next.rotationStep()) {
                    // Every sample can cross a panel boundary, even with a
                    // stationary camera. Disable the unrotated empty mask.
                    damage = g3::TerrainDamage::full();
                    empty = {};
                    bottom = 192;
                } else if (next.iris()) {
                    int r = std::max(last.irisRadius(), next.irisRadius());
                    if (!next.wipePhase() || !last.wipePhase()) {
                        // Phase zero disables the transition pipeline.
                        damage = g3::TerrainDamage::full();
                    } else {
                        changeIris(last, next);
                    }
                    bottom = std::min(192, 96 + r);
                } else if (next.options & g3::Camera::wipeMask) {
                    auto lo = std::min(next.wipePhase(), last.wipePhase());
                    auto hi = std::max(next.wipePhase(), last.wipePhase());
                    bool fromBottom = next.options & g3::Camera::bottomWipe;
                    changeWipe(lo, hi, fromBottom);
                    bottom = fromBottom ? 192 : std::min(192u, 8 * hi);
                } else {
                    bottom = counterRows(next);
                }
                scenery = std::max(scenery, bottom);
            }
            if (std::equal(actors.begin(), actors.end(), lastActors.begin(), lastActors.end())) {
                // A held transition can hide the entire animated band.
                // Advance the scroll state even if no visible tile changed.
                if (scenery && next.wipePhase() && !next.rotationStep() &&
                    next.wipePhase() == last.wipePhase() && !g3::WipeRegion(next).intersects(damage)) {
                    damage = {};
                    scenery = 0;
                }
                rows = scenery;
                // An identical image is also valid at the new sample
                // positions. Keep each subsequent scroll step small.
                last = next;
                return rows != 0;
            }
        } else if (valid && !stationary && !dirty && pan.trim(last, next, damage, empty, scroll)) {
            if ((next.options ^ last.options) & g3::Camera::counterMask) {
                counterRows(next);
            }
        } else {
            damage = g3::TerrainDamage::full();
            empty = {};
            if (dirty) {
                pan.invalidate();
            }
            pan.resetScroll(next, scroll);
        }
        remember(actors);
        last = next;
        valid = true;
        return true;
    }
};
} // namespace native
