// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Reach the 6-2 bonus room by vertical launcher and leave by pipe.
// The detour changes the tide phase and the swim back to the checkpoint.
constexpr unsigned tideCloudsTicks = 8112;
inline Controls tideClouds(unsigned tick) {
    constexpr unsigned fork = 1780, swim = 5359, coast = swim + 34 * 15, waves = coast + (3576 - 2806);
    constexpr unsigned exit = 7211;
    if (tick < fork) {
        return Controls::tide(tick);
    }
    if (tick < swim) {
        static constexpr Controls::Run inputs[] = {
            {80, 0, false, 1}, {643, 0},
            // Hit a coin block, then a 1-Up block. Double back to catch it.
            {16, 0, true}, {288, 0}, {16, 0, true}, {50, -1}, {2204, 0},
            // Step off the moving lift onto the return pipe.
            {31, -1}, {235, 0, false, 1}, {16, 0},
        };
        return Controls::sprint<inputs>(tick - fork);
    }
    if (tick < coast) {
        return {1, true, (tick - swim) % 15 < 11};
    }
    if (tick < waves) {
        return Controls::tide(2806 + tick - coast);
    }
    if (tick < exit) {
        return {1, true, (tick - waves) % 55 >= 5};
    }
    return Controls::tide(3740 + tick - exit);
}
} // namespace native
