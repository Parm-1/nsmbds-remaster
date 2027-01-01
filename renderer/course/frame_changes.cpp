// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_changes.hpp"

namespace native {
// Compare a read-only view in both paths. Only retaining a new list
// depends on whether the caller can hand over its storage.
template <class List> bool FrameChanges::track(g3::Camera next, List &actors, Edit edit) {
    auto change = compare(next, actors, edit);
    if (change == Change::Actors) {
        remember(actors);
    }
    // An explicit cell edit still needs submission with identical actors.
    return change != Change::None || edit == Edit::Cells;
}

void FrameChanges::remember(std::span<const g3::Actor> actors) {
    lastActors.assign(actors.begin(), actors.end());
}

void FrameChanges::remember(std::vector<g3::Actor> &actors) {
    // Preserve the model builder's reservation on the first swap.
    // Later frames reuse the same two allocations.
    if (lastActors.capacity() < actors.capacity()) {
        lastActors.reserve(actors.capacity());
    }
    lastActors.swap(actors);
}

FrameChanges::Change FrameChanges::compare(g3::Camera next, std::span<const g3::Actor> actors, Edit edit) {
    if (edit == Edit::Cells) {
        // The renderer marks edits in both camera views. Rebuild
        // nearby coverage from the new cells before trimming a pan.
        pan.invalidate();
        empty = {};
        haveAnimation = false;
    }
    const bool dirty = edit == Edit::Full;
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
                // transmission() changes only across the moving edge.
                // Include both its old and new extent, in either direction.
                int first = 8 * int(std::min(next.wipePhase(), last.wipePhase())) - 38;
                int end = 8 * int(std::max(next.wipePhase(), last.wipePhase()));
                if (next.options & g3::Camera::bottomWipe) {
                    damage.add(0, 192 - end, 256, 192 - first);
                    bottom = 192;
                } else {
                    damage.add(0, first, 256, end);
                    bottom = std::min(192, end);
                }
            } else {
                bottom = counterRows(next);
            }
            scenery = std::max(scenery, bottom);
        }
        if (std::equal(actors.begin(), actors.end(), lastActors.begin(), lastActors.end())) {
            rows = scenery;
            // An identical image is also valid at the new sample
            // positions. Keep each subsequent scroll step small.
            last = next;
            return rows ? Change::Scenery : Change::None;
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
    last = next;
    valid = true;
    return Change::Actors;
}

FrameChanges::Frame FrameChanges::prepare(Models &models, const Stage &stage, g3::Camera next, bool cellsChanged) {
    // The closed iris covers every actor. Keep tracking the camera
    // and cell damage, including a room change under the blackout.
    // An empty list also retires the previous actor coverage.
    if (next.iris() && !next.irisRadius()) {
        std::span<const g3::Actor> hidden;
        return {hidden, updateScene(next, hidden, cellsChanged)};
    }
    auto actors = models.draw(stage, next);
    bool changed = track(next, models.visible, cellsChanged ? Edit::Cells : Edit::None);
    return {actors, changed};
}

bool FrameChanges::updateScene(g3::Camera next, std::span<const g3::Actor> actors, bool cellsChanged) {
    return track(next, actors, cellsChanged ? Edit::Cells : Edit::None);
}

bool FrameChanges::update(g3::Camera next, std::span<const g3::Actor> actors, bool dirty) {
    return track(next, actors, dirty ? Edit::Full : Edit::None);
}
} // namespace native
