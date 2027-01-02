// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// From the ordinary Tower entrance, leave the second Star Coin room
// through the upper gap. Take the ceiling pipe back to the shaft.
constexpr unsigned towerPassageTicks = 5601;
inline Controls towerPassage(unsigned tick) {
    constexpr unsigned split = 2924;
    if (tick < split) {
        return Controls::walls(tick);
    }
    static constexpr Controls::Run inputs[] = {
        {42, 1, true}, {144, 1}, {35, 1, true}, {30, 1}, {80, 0, true, -1}, {250, 0, false, -1},
        {32, -1, true}, {13, -1}, {30, 0}, {32, -1, true}, {7, -1}, {195, 0, false, 1}, {191, 0},
    };
    constexpr unsigned landing = 4005;
    if (tick < landing) {
        return Controls::sprint<inputs>(tick - split);
    }
    // Rejoin the normal approach 60 steps before the boss door.
    // Four more countdown steps convert the extra time into points.
    if (tick >= towerPassageTicks) {
        return {};
    }
    unsigned approach = Controls::spireTicks - 60 + tick - landing;
    return Controls::duel(std::min(approach, Controls::duelTicks - 1));
}
} // namespace native
