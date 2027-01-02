// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Start in Small form with a Mini Mushroom in reserve. Take the first
// two Star Coins along the regular Scuttlebug route.
constexpr unsigned miniScuttleRelease = 1810, miniScuttleTicks = 4146;
inline Controls miniScuttle(unsigned tick) {
    if (tick < miniScuttleRelease) {
        return Controls::scuttle(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Collect the reserve on the moving stone, run off its right
        // edge and double back underneath to enter the tiny pipe.
        {40, -1}, {164, 0}, {82, 1}, {65, -1}, {200, 0, false, 1},
        // Drop left, hop across the first step and run along the bottom.
        {90, -1}, {92, 1}, {2, 1, true}, {164, 1}, {70, 1, true}, {80, 1},
        // Climb the right wall and cross the eight-pixel tunnel.
        {31, -1}, {1, 1}, {50, 1, true}, {40, 1}, {12, -1, true}, {70, 0}, {7, -1},
        {50, -1, true}, {130, -1}, {15, -1, true}, {1, 1}, {90, -1},
        // Jump under the moving stone, then clear the pit.
        {149, 1}, {32, 1, true}, {29, 1}, {55, 1, true}, {525, 1},
    };
    return Controls::sprint<inputs>(tick - miniScuttleRelease);
}
} // namespace native
