// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 1-5 from the regular entrance. Reuse the first two Star Coins
// and rejoin the ordinary sky route after the checkpoint.
constexpr unsigned skyStarsTicks = 3506;
inline Controls skyStars(unsigned tick) {
    constexpr unsigned fork = 1032, rejoin = 2389;
    if (tick < fork) {
        return Controls::sky(Controls::ridgeTicks + tick);
    }
    if (tick >= rejoin) {
        return Controls::sky(Controls::ridgeTicks + 1490 + tick - rejoin);
    }
    static constexpr Controls::Run bonus[] = {
        // Weigh down the left lift, cross to the raised right lift,
        // then brake on the jump into the ceiling pipe.
        {18, -1}, {61, 0}, {38, 1, true}, {8, 1}, {95, -1, true, -1},
        // Cross the traveling cap and boost off the spring under coin 3.
        {545, 1}, {34, 1, true}, {150, 1},
        // Drop beyond the last spring. Jump from the checkpoint ledge.
        {48, 0}, {46, 1}, {32, 1, true}, {282, 1}};
    return Controls::sprint<bonus>(tick - fork);
}
} // namespace native
