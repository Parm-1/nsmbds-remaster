// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 3-A. Use the normal entrance and release the Mini Mushroom
// from reserve only after crossing into the second stretch of water.
constexpr unsigned miniStridersRelease = 2110, miniStridersTicks = 5504;
inline Controls miniStriders(unsigned tick) {
    if (tick < 1060) {
        return Controls::striders(tick);
    }
    if (tick < 1883) {
        static constexpr Controls::Run first[] = {
            // Wait above the breakable tiles for two drops, then dive left.
            {15, 1},
            {29, -1},
            {287, 0},
            {23, 1},
            {94, -1},
            // Paddle out and turn on the barrel for the second Star Coin.
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {8, 1, true},
            {1, 1},
            {7, 1, true},
            {41, 1},
            {67, 1, true},
            {16, 1},
            {12, -1},
            {12, -1, true},
            {40, 1, true},
            {9, 1},
            {32, 1, true},
            {11, 1},
            {32, 1, true},
            {11, 1},
            {22, 1, true},
        };
        return Controls::sprint<first>(tick - 1060);
    }
    if (tick < miniStridersRelease) {
        return Controls::striders(1413 + (tick - 1883));
    }
    static constexpr Controls::Run water[] = {
        // Collect the reserve. Wait beside the covered pipe and move
        // left before the bomb reaches the two tiles underfoot.
        {196, 0},
        {36, 1, true},
        {67, 1},
        {200, 0},
        {18, -1},
        {124, 0},
        {14, 1},
        {307, 0, false, 1},
        // Swim along the upper channel and enter the ceiling pipe.
        {8, 1, true},
        {8, 1},
        {8, 1, true},
        {8, 1},
        {8, 1, true},
        {8, 1},
        {2, 1, true},
        {54, 1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {16, 1, false, -1},
        {8, 1, true, -1},
        {8, 1, false, -1},
        {8, 0, true, -1},
        {16, 0, false, -1},
        {8, 0, true, -1},
        {16, 0, false, -1},
        {8, 0, true, -1},
        {16, 0, false, -1},
        {8, 0, true, -1},
        {16, 0, false, -1},
        {8, 0, true, -1},
        {16, 0, false, -1},
        {80, -1, true, -1},
        // Turn back above the return pipe to enter the upper room.
        {10, -1, true, -1},
        {120, 0},
        // Jump for the third Star Coin, return and cross to the flag.
        {155, 1},
        {60, 1, true},
        {70, 1},
        {74, 1, true, -1},
        {240, 0},
        {15, 1},
        {43, 1, true},
        {59, 1},
        {43, 1, true},
        {437, 1},
        {40, 1, true},
        {482, 1},
    };
    return Controls::sprint<water>(tick - miniStridersRelease);
}
} // namespace native
