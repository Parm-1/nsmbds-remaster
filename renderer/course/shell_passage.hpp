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
} // namespace native
