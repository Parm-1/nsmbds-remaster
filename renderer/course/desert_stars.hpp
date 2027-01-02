// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 2-1. Rejoin the regular route at the wall jump.
constexpr unsigned desertStarsTicks = Controls::desertTicks + 24;
inline Controls desertStars(unsigned tick) {
    if (tick < 1094) {
        // Hold the jump between the hanging pipes three updates longer.
        return tick >= 649 && tick < 652 ? Controls{1, true, true} : Controls::desert(tick);
    }
    if (tick < 1234) {
        // Drop through the third Star Coin and brake on the low ledge.
        // Jump left, turn back and clear the Pokey to reach the wall.
        static constexpr Controls::Run inputs[] = {
            {20, 1}, {11, -1}, {20, -1, true}, {25, 1}, {35, 1, true}, {29, 1},
        };
        return Controls::sprint<inputs>(tick - 1094);
    }
    return Controls::desert(tick - 24);
}
} // namespace native
