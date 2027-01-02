// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "terrain.hpp"
#include <algorithm>

namespace g3 {
// Conservative native tile bounds for nonzero transmission in terrain.comp.
// The edge texture can have holes, so keep its entire sampling footprint.
struct WipeRegion {
    unsigned top = 0, bottom = 24;
    std::uint32_t columns = ~0u;

    explicit WipeRegion(const Camera &camera) {
        unsigned phase = camera.wipePhase();
        if (!phase || camera.rotationStep()) {
            return;
        }
        if (phase >= Camera::blackPhase) {
            bottom = columns = 0;
        } else if (camera.iris()) {
            // The iris is centered on the boundary of four tiles.
            unsigned radius = (camera.irisRadius() + 7) / 8;
            top = 12 - std::min(radius, 12u);
            bottom = 24 - top;
            unsigned border = 16 - std::min(radius, 16u);
            columns = (~0u << border) & (~0u >> border);
        } else {
            // The first possible sample lies 37 or 38 pixels before
            // phase * 8, in the fifth tile back in either direction.
            unsigned hidden = phase - std::min(phase, 5u);
            if (camera.options & Camera::topWipe) {
                top = hidden;
            } else {
                bottom -= hidden;
            }
        }
    }

    bool intersects(const TerrainDamage &mask) const {
        for (unsigned row = top; row < bottom; ++row) {
            if (mask.tiles[row] & columns) {
                return true;
            }
        }
        return false;
    }

    // Keep newly hidden tiles for the last write to black and newly
    // visible tiles for the first write of the scene underneath.
    void trim(TerrainDamage &damage, const WipeRegion &before) const {
        for (unsigned row = 0; row < damage.tiles.size(); ++row) {
            auto old = row >= before.top && row < before.bottom ? before.columns : 0u;
            auto now = row >= top && row < bottom ? columns : 0u;
            damage.tiles[row] &= old | now;
        }
    }
};
} // namespace g3
