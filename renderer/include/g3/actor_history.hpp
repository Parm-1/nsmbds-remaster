#pragma once
#include "actors.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace g3 {
// Each 32-tile row has at most 16 runs (alternating occupied and empty
// tiles). Pack exclusive bounds in four bytes for a single instanced draw.
struct ActorClearRects {
    static constexpr unsigned capacity = 24 * 16;
    std::array<std::uint32_t, capacity> bounds;
    unsigned count = 0, tiles = 0;

    explicit ActorClearRects(const TerrainDamage &coverage) {
        const auto &rows = coverage.tiles;
        for (unsigned top = 0, bottom; top < rows.size(); top = bottom) {
            auto mask = rows[top];
            bottom = top + 1;
            while (bottom < rows.size() && rows[bottom] == mask) {
                ++bottom;
            }
            tiles += (bottom - top) * std::popcount(mask);
            while (mask) {
                unsigned left = std::countr_zero(mask);
                // Carry past the lowest run. A carry out of bit 31 gives
                // zero, whose trailing-zero count is the right edge, 32.
                std::uint32_t next = mask + (1u << left);
                unsigned right = std::countr_zero(next);
                bounds[count++] = left | (top << 8) | (right << 16) | (bottom << 24);
                mask &= next;
            }
        }
    }
};

struct ActorEdits;

// One history per color image. Keep the coverage after invalidating the
// draw list so the compositor can still erase the previous footprints.
struct ActorHistory {
    TerrainDamage covered;
    std::vector<Actor> draws;
    ActorCoverage::Projection projection;

    // Swap in the projection only after both damage calculations are done.
    // Pass this history's own projection for color-only changes.
    // Supply edits only when they compare this image's draws with next.
    unsigned replace(std::span<const Actor> next, const TerrainDamage &coverage, ActorCoverage::Projection &current,
                     const ActorEdits *edits = nullptr);
};

// Compare one recorded draw list with the next. When color images
// rotate, use separate comparisons for the screen and the target.
struct ActorEdits {
    enum Change : std::uint8_t { Project, Repaint, Same };
    std::vector<Change> changes;
    unsigned prefix = 0, suffix = 0, matches = 0, repaints = 0;
    int waterBottom = 192;

    bool canRetain() const {
        return matches || waterBottom < 192;
    }

    static Change classifyEdit(const Actor &a, const Actor &b) {
        // Palettes never affect coverage. The wave mesh already bounds
        // the highest crest at every phase. Keep ordinary rotations exact.
        bool wave = (b.effect == Actor::Effect::Lava || b.effect == Actor::Effect::Water) && !b.rotateZ;
        if (!wave && a.paletteShift == b.paletteShift) {
            return Project;
        }
        auto adjusted = a;
        adjusted.paletteShift = b.paletteShift;
        if (wave) {
            adjusted.turn = b.turn;
        }
        return adjusted == b ? Repaint : Project;
    }

    // Return the image cache decision while finding the changed range.
    // The first and last mismatches are already known after the two scans.
    bool compare(std::span<const Actor> before, std::span<const Actor> next) {
        prefix = suffix = matches = repaints = 0;
        waterBottom = 192;
        unsigned shared = unsigned(std::min(before.size(), next.size()));
        while (prefix < shared && before[prefix] == next[prefix]) {
            ++prefix;
        }
        bool aligned = before.size() == next.size();
        if (aligned && prefix == shared) {
            matches = prefix;
            changes.clear();
            return true;
        }
        unsigned remaining = shared - prefix - unsigned(aligned);
        while (suffix < remaining && before[before.size() - 1 - suffix] == next[next.size() - 1 - suffix]) {
            ++suffix;
        }
        matches = prefix + suffix;
        // A moving water strip can still end in the same constant
        // tint. Only the intersection at the same depth survives. A
        // depth change can move the water behind an unchanged sprite.
        // Keep the draw itself changed so its projection and animation
        // are updated, even if no other actor stayed in place.
        if (!suffix && prefix < shared && next.back().flatWaterRows) {
            const auto &a = before.back(), &b = next.back();
            if (a.effect == Actor::Effect::Water && b.effect == Actor::Effect::Water && a.pose == b.pose &&
                a.first == b.first && a.count == b.count && a.anchor[3] == b.anchor[3] && a.clip == Actor::Clip{} &&
                b.clip == Actor::Clip{} && a.flatWaterRows <= 24 && b.flatWaterRows <= 24) {
                waterBottom -= 8 * std::min(a.flatWaterRows, b.flatWaterRows);
            }
        }
        if (!aligned) {
            // Insertions and removals can shift every intervening draw.
            changes.clear();
            return false;
        }
        unsigned count = shared - matches;
        changes.resize(count);
        for (unsigned j = 0; j < count; ++j) {
            unsigned i = prefix + j;
            bool same = j && j + 1 < count && before[i] == next[i];
            auto change = same ? Same : classifyEdit(before[i], next[i]);
            changes[j] = change;
            matches += same;
            repaints += change == Repaint;
        }
        return false;
    }

    // Repaints exist only in same-length lists. If every other draw
    // matches, the complete projection and coverage mask remain valid.
    bool repaintOnly() const {
        return repaints && matches + repaints == prefix + suffix + changes.size();
    }

    ActorCoverage::Cached lookup(const ActorCoverage::Projection &old, unsigned i, unsigned count) const {
        if (i < prefix) {
            return old[i];
        }
        if (i >= count - suffix) {
            return old[unsigned(old.ends.size()) - (count - i)];
        }
        if (!changes.empty() && changes[i - prefix] != Project) {
            return old[i];
        }
        return {};
    }

    void include(TerrainDamage &damage, const ActorHistory &old, std::span<const Actor> actors,
                 const ActorCoverage::Projection &next, const TerrainDamage &covered) const {
        if (damage.tiles == TerrainDamage::full().tiles) {
            return;
        }
        // A mesh or texture change drops the draw list but the former
        // pixels must still be erased. Handle an all-culled list here too.
        if (!canRetain() || actors.empty()) {
            damage.include(old.covered);
            damage.include(covered);
            return;
        }
        auto mark = [&](const ActorCoverage::Projection &list, unsigned i) {
            // Underwater sprites and changes to the scenery still
            // damage their own tiles, including below the waterline.
            int limit = i + 1 == list.ends.size() ? waterBottom : 192;
            for (auto c : list[i]) {
                damage.add(c.left, c.top, c.right, std::min<int>(c.bottom, limit));
            }
        };
        if (!changes.empty()) {
            for (unsigned j = 0; j < changes.size(); ++j) {
                if (changes[j] != Same) {
                    unsigned i = prefix + j;
                    mark(old.projection, i);
                    if (changes[j] == Project) {
                        mark(next, i);
                    }
                }
            }
        } else {
            for (unsigned i = prefix; i < old.draws.size() - suffix; ++i) {
                mark(old.projection, i);
            }
            for (unsigned i = prefix; i < actors.size() - suffix; ++i) {
                mark(next, i);
            }
        }
    }
};

inline unsigned ActorHistory::replace(std::span<const Actor> next, const TerrainDamage &coverage,
                                      ActorCoverage::Projection &current, const ActorEdits *edits) {
    if (&current != &projection) {
        covered = coverage;
        std::swap(projection, current);
    }
    if (next.empty()) {
        draws.clear();
        return 0;
    }
    // A camera pan can move every actor. Use the ordinary whole-list
    // copy immediately when there are no surviving records.
    if (!edits || !edits->matches || draws.size() != next.size()) {
        draws.assign(next.begin(), next.end());
        return unsigned(next.size());
    }
    // Bulk copy a contiguous group of changes. With scattered
    // edits, keep the unchanged records between the first and last edit.
    if (edits->matches == edits->prefix + edits->suffix) {
        auto changed = next.subspan(edits->prefix, next.size() - edits->prefix - edits->suffix);
        std::ranges::copy(changed, draws.begin() + edits->prefix);
    } else {
        for (unsigned j = 0; j < edits->changes.size(); ++j) {
            if (edits->changes[j] != ActorEdits::Same) {
                unsigned i = edits->prefix + j;
                draws[i] = next[i];
            }
        }
    }
    return unsigned(next.size()) - edits->matches;
}

// A partial pass keeps color outside box and replays draws in their
// original order inside it. Coordinates are native pixels at every scale.
struct ActorRepaint {
    enum Mode { Full, Partial, Reuse };
    Actor::Clip box{};
    std::vector<Actor> draws;
    unsigned culled = 0, retained = 0;

    // A partial pass replays every actor touching the box, including
    // unchanged ones between disjoint edits. Clear all their covered
    // tiles inside it, even where the edits themselves left a gap.
    TerrainDamage clearTiles(const TerrainDamage &covered) const {
        TerrainDamage clear;
        clear.add(box.left, box.top, box.right, box.bottom);
        for (unsigned y = 0; y < clear.tiles.size(); ++y) {
            clear.tiles[y] &= covered.tiles[y];
        }
        return clear;
    }

    // Pass the complete new projection and damage relative to this
    // particular image. A full pass consumes the unfiltered input list.
    Mode select(const TerrainDamage &covered, const TerrainDamage &damage, Actor::Clip region,
                std::span<const Actor> actors, const ActorCoverage::Projection &projected, bool indirectClear = false) {
        draws.clear();
        culled = retained = 0;
        // A vacated tile with no remaining actors is no longer sampled.
        // The compositor still restores it using the full screen damage.
        int l = 256, t = 192, r = 0, b = 0;
        for (int y = 0; y < 24; ++y) {
            auto bits = damage.tiles[y] & covered.tiles[y];
            if (bits) {
                l = std::min(l, std::countr_zero(bits) * 8);
                r = std::max(r, (32 - std::countl_zero(bits)) * 8);
                t = std::min(t, y * 8);
                b = (y + 1) * 8;
            }
        }
        if (l <= region.left && r >= region.right && t <= region.top && b >= region.bottom) {
            box = region;
            return Full;
        }

        // Replay every draw that touches the rectangle, in submission
        // order. Clip even unchanged meshes that extend beyond its edge.
        box = {std::int16_t(l), std::int16_t(t), std::int16_t(r), std::int16_t(b)};
        auto touches = [&](Actor::Clip c) {
            return c.left < r && l < c.right && c.top < b && t < c.bottom;
        };
        for (unsigned i = 0; i < actors.size(); ++i) {
            auto pieces = projected[i];
            if (pieces.empty()) {
                ++culled;
            } else if (l >= r || !std::ranges::any_of(pieces, touches)) {
                ++retained;
            } else {
                auto &c = draws.emplace_back(actors[i]).clip;
                // An indirect clear uses a full-frame render area. Keep the
                // original scissor when every visible strip fits. Otherwise
                // constrain this draw so it cannot overwrite retained color.
                if (indirectClear && std::ranges::all_of(pieces, [&](Actor::Clip piece) {
                        return piece.left >= l && piece.top >= t && piece.right <= r && piece.bottom <= b;
                    })) {
                    continue;
                }
                c = {std::max(c.left, box.left), std::max(c.top, box.top), std::min(c.right, box.right),
                     std::min(c.bottom, box.bottom)};
            }
        }
        if (draws.empty()) {
            box = {0, 0, 0, 0};
            return Reuse;
        }
        return Partial;
    }
};
} // namespace g3
