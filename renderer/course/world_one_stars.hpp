// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "relay_secret.hpp"

namespace native {
// Preserve Super from 1-1 and collect all three Star Coins on the
// way to the red flag in 1-2. The original secret replay takes damage.
constexpr unsigned relayStarsTicks = Controls::starTicks + 3913;
inline Controls relayStars(unsigned tick) {
    constexpr unsigned fork = Controls::starTicks + 971;
    constexpr unsigned rejoin = Controls::starTicks + 1779;
    if (tick < fork) {
        return relaySecret(tick);
    }
    if (tick >= rejoin) {
        return relaySecret(Controls::starTicks + 1434 + tick - rejoin);
    }
    static constexpr Controls::Run inputs[] = {
        // Stomp the Koopa, open the low ceiling and carry the shell across the gap.
        {30, 1, true}, {20, 1}, {24, 1, true}, {8, 1}, {24, 1, true}, {8, 1},
        {24, 1, true}, {8, 1}, {24, 1, true}, {93, 1}, {34, 1, true}, {70, 1},
        // Centre on the seam, release the shell and hold Down through three rows.
        {18, 1, true}, {50, 0}, {20, 0, false, 0, false}, {20, 0, true}, {90, 0, false, 1},
        {42, 1, true}, {5, 1}, {30, 1, true}, {166, 1},
    };
    return Controls::sprint<inputs>(tick - fork);
}

// Enter the red door from the all-coin hall. This approach finishes
// the bridge sequence one tick earlier than the direct route.
constexpr unsigned castleStarsClearTicks = Controls::castleStarTicks + Controls::bridgeTicks - Controls::hallTicks - 1;
inline Controls castleStarsClear(unsigned tick) {
    return tick < Controls::castleStarTicks ? Controls::castleStars(tick)
                                           : Controls::bridge(Controls::hallTicks + tick - Controls::castleStarTicks);
}
} // namespace native
