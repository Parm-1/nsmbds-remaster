// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Super Mario takes the normal three-coin climb. Move right earlier
// on the first launch after the pipe to clear the next pad from below.
constexpr unsigned skyBonusTicks = 7967;
inline Controls skyBonus(unsigned tick) {
    if (tick < 3541 || (tick >= 3603 && tick < 3815)) {
        return Controls::skySpin(tick);
    }
    if (tick < 3603) {
        return {1, true, true};
    }
    static constexpr Controls::Run vine[] = {
        // Drop onto the three bricks, break the stack and hit the vine brick from below.
        {65, 1}, {26, -1}, {32, 0}, {24, -1}, {55, 0}, {9, 0, true}, {55, 0, false, 1}, {9, 0, true},
        {55, 0, false, 1}, {9, 0, true}, {55, 0, false, 1}, {22, -1}, {38, 0}, {45, 1}, {40, 0}, {20, 0, true},
        // Catch the vine, then jump off to the right and enter the ceiling pipe.
        {37, -1}, {45, 0}, {36, 1}, {60, 1, true, -1}, {535, 0, false, -1}, {50, 1, true, -1},
        {180, 0, false, -1},
        // Land on the first spinner in the bonus shaft.
        {70, 0}, {16, 1, true}, {90, 0},
    };
    if (tick < 5493) {
        return Controls::sprint<vine>(tick - 3815);
    }
    // The next six pads alternate at identical vertical intervals.
    if (tick < 6393) {
        static constexpr Controls::Run pair[] = {
            {75, 0, true}, {24, -1}, {12, 1}, {39, 0}, {75, 0, true}, {24, 1}, {12, -1}, {39, 0},
        };
        return Controls::sprint<pair>((tick - 5493) % 300);
    }
    static constexpr Controls::Run trail[] = {
        // Hit the inverted P Switch, move past the ceiling and dive.
        {65, 0, true}, {32, 1}, {1, 0, false, 1},
        // Follow both columns and the connecting arcs for all 207 coins.
        {20, 0}, {50, 1}, {10, -1}, {20, 1}, {30, -1}, {20, 1}, {10, 0}, {10, -1}, {10, 0}, {10, -1}, {70, 0},
        {10, -1}, {10, 0}, {20, 1}, {10, 0}, {30, 1}, {40, -1}, {10, 0}, {10, 1}, {10, 0}, {10, -1}, {20, 1},
        {10, -1}, {10, 0}, {10, 1}, {10, -1},
        // Hop onto the pipe, return to the goal room and jump for the flag.
        {47, 1}, {29, 1, true}, {290, 0, false, 1}, {150, 1}, {480, 1, true},
    };
    return Controls::sprint<trail>(tick - 6393);
}
} // namespace native
