// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
constexpr unsigned fingerDipTicks = Controls::fingerHouseTicks + 1592;

inline Controls fingerDip(unsigned tick) {
    if (tick < 226) {
        return Controls::fingerHouse(tick);
    }
    if (tick >= 2011) {
        // Same arrival in the pointing-hand room as the normal route.
        return Controls::fingerHouse(tick - 1592);
    }
    // Three ground pounds over the second Star Coin, then four over
    // the buried switch. Ride the floor back up to the temporary door.
    static constexpr Controls::Run room[] = {
        {3, 0}, {30, -1, true}, {216, 0, false, -1}, {45, -1}, {65, 0},
        {10, 0, true}, {65, 0, false, 1}, {10, 0, true}, {65, 0, false, 1}, {10, 0, true}, {65, 0, false, 1},
        {145, 0}, {59, 1}, {60, 0},
        {10, 0, true}, {65, 0, false, 1}, {10, 0, true}, {65, 0, false, 1},
        {10, 0, true}, {65, 0, false, 1}, {10, 0, true}, {65, 0, false, 1},
        {57, 0}, {30, 0, true}, {50, -1}, {240, -1, false, -1}, {61, 1}, {199, 0, false, -1},
    };
    return Controls::sprint<room>(tick - 226);
}
} // namespace native
