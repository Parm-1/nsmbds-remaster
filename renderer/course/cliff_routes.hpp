// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 6-1. Keep the regular route up to the last running jump,
// then turn back in midair to catch the ledge over the third Star Coin.
constexpr unsigned cliffHangTicks = 2382;
inline Controls cliffHang(unsigned tick) {
    if (tick < 1684) {
        return Controls::cliff(tick);
    }
    static constexpr Controls::Run finish[] = {
        {32, -1}, {30, 0, false, 1}, {15, 1, false, -1}, {105, 1}, {120, 1, true},
    };
    return Controls::sprint<finish>(tick - 1684);
}

constexpr unsigned miniCliffRelease = 1300, miniCliffTicks = 3224;
inline Controls miniCliff(unsigned tick) {
    if (tick < miniCliffRelease) {
        return Controls::cliff(tick);
    }
    static constexpr Controls::Run path[] = {
        // Catch the reserve and bounce off a Bullet Bill onto the ridge.
        {178, 0}, {8, 1}, {161, 1, true}, {18, 1}, {2, 1, true},
        // Brake over the one-tile recess and hold right into the pipe.
        {109, 1}, {65, 0}, {235, 1},
        // Cross the upper channel, then jump into the ceiling pipe.
        {22, 0}, {90, 1, true}, {4, 1}, {120, 1, true}, {2, 1}, {220, 0, true, -1},
        // Jump out of the recess and drop to the flag.
        {20, 1}, {65, 1, true}, {127, 1}, {120, 1, true},
    };
    return Controls::sprint<path>(tick - miniCliffRelease);
}
} // namespace native
