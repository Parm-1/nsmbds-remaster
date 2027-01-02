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
} // namespace native
