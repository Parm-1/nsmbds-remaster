// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "door_detours.hpp"

namespace native {
// World 4 Ghost House. Carry Mini form from a previous clear. All
// movement starts at the entrance, including the three turntable rides.
constexpr unsigned miniHauntTicks = 5475;
inline Controls miniHaunt(unsigned tick) {
    static constexpr Controls::Run inputs[] = {
        {10, 1}, {21, 1, true}, {40, 1}, {53, 1, true}, {68, 1}, {57, 1, true}, {73, 1}, {23, 1, true},
        {35, -1, true}, {88, 0}, {65, 1}, {26, 1, true}, {34, -1}, {130, 0}, {23, -1}, {120, 0}, {21, 1},
        {60, 1, true}, {13, 1}, {20, 1, true}, {34, -1}, {154, 0},
        // Draw the Balloon Boo away, hit the P Switch and enter the pipe.
        {11, -1}, {280, 0}, {84, 1},
        {25, 1, true}, {125, 1}, {8, -1, true}, {80, 0}, {10, -1}, {52, -1, true}, {33, -1},
        {53, -1, true}, {31, -1}, {137, 0},
        // Wall jump from the right, press the red switch and enter the high door.
        {126, 1}, {48, 1, true}, {3, 1}, {52, -1, true}, {42, -1}, {32, -1, true}, {135, 1},
        {46, 1, true}, {49, 1}, {32, -1, false, -1}, {188, 0, false, -1},
        // Climb the red blocks for Star Coin 2. Reset the switch on the left.
        {107, -1}, {4, 1, true}, {22, 1}, {78, 0}, {91, 1}, {45, 1, true}, {4, 1}, {47, -1, true},
        {36, 0}, {21, 1}, {49, -1, true}, {120, -1}, {115, 0}, {20, 1, true}, {100, 0},
        // Kick off both walls and climb the narrow shaft on the right.
        {68, 1}, {64, 1, true}, {23, 1}, {42, 1, true}, {13, 1}, {60, -1, true}, {34, -1}, {60, 1, true},
        {62, 1}, {42, 1, true}, {3, 1}, {54, -1, true}, {28, -1}, {42, -1, true}, {3, -1}, {50, 1, true},
        // Catch Star Coin 3 on the way down, then take the door to the red flag.
        {11, 1}, {53, -1, true}, {60, -1}, {21, 1}, {232, 0, false, -1}, {126, 1}, {56, 1, true},
        {12, 1}, {60, 1, true}, {487, 1}};
    return Controls::sprint<inputs>(tick);
}

// World 4 Ghost House, all three coins. Keep the Mini Mushroom in
// reserve until the return trip from the upper passage.
constexpr unsigned ghostStarsRelease = 2290;
constexpr unsigned ghostStarsTicks = 2700 + (miniHauntTicks - 615);
inline Controls ghostStars(unsigned tick) {
    if (tick < ghostMushroomTicks) {
        return ghostMushroom(tick);
    }
    if (tick < 1170) {
        return {-1, true};
    }
    if (tick < 1682) {
        return ghostReturn(718 + (tick - 1170));
    }
    if (tick < 2700) {
        static constexpr Controls::Run inputs[] = {
            // Step up the platforms, break one brick and jump through.
            {40, 1, true}, {28, -1}, {20, 0}, {24, -1, true}, {20, 1, true}, {4, 1},
            {10, -1, true}, {10, 1}, {48, 1, true}, {12, 1},
            // Clear the gap, then jump from the high ledge for coin 1.
            {30, 1, true}, {126, 1}, {48, 1, true}, {6, 1}, {20, 1, true},
            // Drop back to the platforms, catch the reserve and jump
            // left onto the next turntable from the bottom of the shaft.
            {187, -1}, {31, 1}, {180, 0}, {110, 1}, {13, -1, true}, {51, 0},
        };
        return Controls::sprint<inputs>(tick - 1682);
    }
    return miniHaunt(615 + (tick - 2700));
}
} // namespace native
