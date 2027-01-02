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

constexpr unsigned fingerStarsTicks = Controls::fingerHouseTicks + 3994;

// Visit all five doors before heading for the normal flag. Reuse the
// upper-room inputs and rejoin the original lower-right room on arrival.
inline Controls fingerStars(unsigned tick) {
    if (tick < 1751) {
        return fingerDip(tick);
    }
    if (tick >= 4413) {
        return Controls::fingerHouse(tick - 3994);
    }
    static constexpr Controls::Run rooms[] = {
        // Upper left. Jump over the pumpkins, then land on the wave.
        {44, 0}, {24, -1, true, -1}, {225, 0, false, -1}, {53, 1}, {75, 1, true}, {45, 1}, {290, 0, false, -1},
        // Upper right. Cross the block room to its return door.
        {32, 1, true, -1}, {235, 0, false, -1}, {32, 1}, {52, 1, true}, {48, 1}, {290, 0, false, -1},
        // Lower left. Climb to the switch, pass beneath the Boo and
        // use the ledge on the far right to approach the timed door.
        {12, -1, true, -1}, {244, 0, false, -1}, {45, 0}, {15, -1, true}, {45, -1}, {40, 1, true},
        {30, 0}, {20, 1, true}, {36, 0}, {4, 0, true}, {30, 0}, {68, 1}, {23, 0, true}, {44, 0},
        {20, -1, true}, {16, -1}, {300, 0, false, -1},
        // Lower right, through the pointing-hand room.
        {26, 1}, {199, 0, false, -1},
    };
    return Controls::sprint<rooms>(tick - 1751);
}
} // namespace native
