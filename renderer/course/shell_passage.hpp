// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "tower_passage.hpp"

namespace native {
// Start small with a Blue Shell in reserve. Release it before the first
// waiting input in the hidden room, separately from the button mask.
constexpr unsigned shellReleaseTick = 3070, shellPassageTicks = 4754;
inline Controls shellPassage(unsigned tick) {
    if (tick < shellReleaseTick) {
        return towerPassage(tick);
    }
    static constexpr Controls::Run passage[] = {
        // Catch the item, jump the step and rebound through three bricks.
        {190, 0}, {52, 1}, {9, 1, true}, {287, 1},
        // Break the lowest brick above the ledge. Jump back into the gap.
        {42, 1, true}, {221, 1}, {52, 1, true},
        // Enter the wall pipe, then jump onto the red flag.
        {345, 1}, {37, 1, true}, {449, 1}};
    return Controls::sprint<passage>(tick - shellReleaseTick);
}

// World 5-B. Use the ordinary route through all three Star Coins, then
// wall jump up the shaft and double back over the roof.
constexpr unsigned iceShellReleaseTick = 3192, iceShellTicks = 4661;
inline Controls iceShell(unsigned tick) {
    constexpr unsigned split = 2938;
    if (tick < split) {
        return Controls::iceFields(tick);
    }
    static constexpr Controls::Run passage[] = {
        {36, -1, true}, {28, -1}, {24, -1, true}, {8, -1}, {25, 1, true}, {1, 1}, {37, -1, true}, {33, -1},
        // Brake on the ice, wait for the reserve and slide left under the lintel.
        {51, 1}, {210, 0}, {60, -1}, {380, -1, false, 1}, {100, 1},
        // Climb out of the pipe recess, cross the dip and jump for the red flag.
        {57, 1, true}, {5, 1}, {65, 1, true}, {25, 1}, {48, 1, true}, {47, 1}, {53, 1, true}, {430, 1}};
    return Controls::sprint<passage>(tick - split);
}

// World 1-A. The cartridge block supplies the item. No reserve or
// special starting form is needed.
constexpr unsigned sharkShellTicks = 6443;
inline Controls sharkShell(unsigned tick) {
    constexpr unsigned split = 2800;
    if (tick < split) {
        return Controls::sharks(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Dive under the roulette block and strike the Blue Shell icon.
        {50, 1, true, -1}, {28, 1, false, -1}, {1, 1, true, -1}, {10, 1, false, -1}, {16, 1, true, -1},
        // Let the prize catch up, then swim past the first current.
        {47, -1}, {321, 1}, {10, 1, false, -1}, {10, 1, true, -1}, {10, 1, false, -1}, {10, 1, true, -1},
        {10, 1, false, -1}, {338, 1, true, -1},
        // Pass under the low ledge.
        {3, 1, true, -1}, {10, 0, false, -1}, {10, 0, true, -1}, {10, 0, false, -1}, {10, 1, true, -1},
        {10, 1, false, -1}, {70, 1, true, -1}, {10, 1, false, -1}, {592, 1, true, -1}, {16, 1, false, -1},
        {16, 1, true, -1}, {16, 1, false, -1}, {16, 1, true, -1}, {16, 1, false, -1}, {16, 1, true, -1},
        {16, 1, false, -1}, {16, 1, true, -1}, {16, 1, false, -1}, {102, 1, true, -1}, {6, -1, false, -1},
        {6, 1, true, -1}, {6, 1, false, -1}, {12, 1, true, -1}, {6, 1, false, -1}, {12, 1, true, -1},
        {6, 1, false, -1}, {18, 1, true, -1}, {6, 1, false, -1}, {42, 1, true, -1}, {6, 1, false, -1},
        {14, 1, true, -1},
        // Double back for the third Star Coin from the right.
        {8, -1, false, -1}, {8, -1, true, -1}, {8, -1, false, -1}, {8, -1, true, -1}, {8, -1, false, -1},
        {8, -1, true, -1}, {8, -1, false, -1}, {8, -1, true, -1}, {8, -1, false, -1}, {8, -1, true, -1},
        {8, -1, false, -1}, {8, -1, true, -1}, {8, -1, false, -1}, {8, -1, true, -1}, {8, -1, false, -1},
        {8, -1, true, -1},
        // Swim to the exit pipe.
        {242, 1, true, -1}, {10, 1, false, -1}, {10, 1, true, -1}, {10, 1, false, -1}, {10, 1, true, -1},
        {10, 1, false, -1}, {10, 1, true, -1}, {10, 1, false, -1}, {10, 1, true, -1}, {10, 1, false, -1},
        {10, 1, true, -1}, {10, 1, false, -1}, {10, 1, true, -1}, {10, 1, false, -1}, {295, 1, true, -1},
        // Release Run on land to climb the steps without sliding.
        {105, 1, false, 0, false}, {25, 1, true, 0, false}, {8, 1, false, 0, false}, {25, 1, true, 0, false},
        {8, 1, false, 0, false}, {25, 1, true, 0, false}, {8, 1, false, 0, false}, {25, 1, true, 0, false},
        {8, 1, false, 0, false}, {25, 1, true, 0, false}, {8, 1, false, 0, false}, {25, 1, true, 0, false},
        {8, 1, false, 0, false}, {25, 1, true, 0, false}, {8, 1, false, 0, false}, {25, 1, true, 0, false},
        {8, 1, false, 0, false}, {25, 1, true, 0, false}, {8, 1, false, 0, false}, {25, 1, true, 0, false},
        {449, 1, false, 0, false}};
    return Controls::sprint<inputs>(tick - split);
}
} // namespace native
