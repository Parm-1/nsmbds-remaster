// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "relay_secret.hpp"

namespace native {
// Hit the 1-1 vine block and complete the red ring. Drop through
// the gap on the left so the underground pipe is still reachable.
constexpr unsigned openingVineTicks = Controls::starTicks + 944;
inline Controls openingVine(unsigned tick) {
    constexpr unsigned fork = 1044, rejoin = 2195;
    if (tick < fork) {
        return Controls::starRoute(tick);
    }
    if (tick >= rejoin) {
        return Controls::starRoute(tick - (openingVineTicks - Controls::starTicks));
    }
    static constexpr Controls::Run inputs[] = {
        // Strike the middle brick, jump back onto the row and climb.
        {16, 1}, {2, 1, true}, {24, -1}, {34, -1, true}, {62, 0}, {25, 0, true, -1}, {340, 0, false, -1},
        // Leap off the entrance vine and across the five cloud platforms.
        {20, 1, true}, {42, 1}, {7, 1, true}, {27, 1}, {12, 1, true}, {29, 1},
        {24, 1, true}, {32, 1}, {3, 1, true},
        // Double back for the falling flower, then steer left to the pipe.
        {53, 0}, {36, -1}, {86, 0}, {237, -1}, {40, 0, false, 1},
    };
    return Controls::sprint<inputs>(tick - fork);
}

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

// Detour through the pipe beyond the 1-2 checkpoint. Rejoin the
// six-coin route at the wall beyond the return pipe.
constexpr unsigned relayBonusTicks = relayStarsTicks + 645;
inline Controls relayBonus(unsigned tick) {
    constexpr unsigned fork = Controls::starTicks + 1765;
    constexpr unsigned rejoin = Controls::starTicks + 2556;
    if (tick < fork) {
        return relayStars(tick);
    }
    if (tick >= rejoin) {
        return relayStars(tick - (relayBonusTicks - relayStarsTicks));
    }
    static constexpr Controls::Run inputs[] = {
        // Brake over the green pipe, descend and jump to the ledge.
        {15, 1, true}, {20, -1}, {65, 0, false, 1}, {265, 1}, {30, 1, true}, {20, 1},
        // Bump the row from below, then turn into the side pipe.
        {3, -1, true}, {7, -1}, {3, -1, true}, {7, -1}, {3, -1, true}, {7, -1},
        {3, -1, true}, {7, -1}, {3, -1, true}, {7, -1}, {326, 1},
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
