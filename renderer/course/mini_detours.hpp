// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
constexpr unsigned miniGlideRelease = 920, miniGlideTicks = 3811;
inline Controls miniGlide(unsigned tick) {
    if (tick < 726) {
        return Controls::glide(tick);
    }
    static constexpr Controls::Run path[] = {
        // Brake in the air at the first Star Coin. Fall down the left
        // shaft and wait for the reserve before jumping onto the pipe.
        {112, -1, true}, {290, 0}, {8, 1}, {4, 1, true}, {40, 1}, {230, 0, false, 1},
        // Drop left, cross the lower channel, then jump back to the
        // upper shelf and enter the ceiling pipe.
        {45, -1}, {110, 1}, {76, 1, true}, {4, 1}, {100, 1, true}, {2, 1},
        {47, -1, true}, {13, 1}, {218, 1, true, -1},
        // Clear the pit at the exit and cross the low ice tunnel.
        {48, 1}, {86, 1, true}, {96, 1}, {100, 1, true}, {33, 1}, {36, 1, true}, {33, 1},
        {46, 1, true}, {59, 1}, {35, 1, true}, {48, 1}, {53, 1, true},
        // Wall jump left to collect the third Star Coin above the ice.
        {31, 1}, {60, 1, true}, {1, 1}, {38, -1, true}, {223, 1},
        {65, 1, true}, {1, 1}, {109, 1, true}, {300, 1},
    };
    return Controls::sprint<path>(tick - 726);
}

constexpr unsigned miniCisternRelease = 1557, miniCisternTicks = 6450;
inline Controls miniCistern(unsigned tick) {
    if (tick < miniCisternRelease) {
        return Controls::cistern(tick);
    }
    // Swim strokes hold Jump for all but the last update of each cycle.
    // Use the regular route again for the first ceiling switch.
    if (tick < 1730) {
        return {0, true};
    }
    if (tick < 1794) {
        return {1, true, (tick - 1730) % 16 != 15};
    }
    if (tick < 2629) {
        // Run along the raised water into the side pipe. Jump between
        // the narrow shelves in area 3 and keep moving to its right exit.
        return {1, true, tick >= 2310 && tick < 2370};
    }
    if (tick < 2849) {
        return {1, true, (tick - 2629) % 20 != 19};
    }
    if (tick < 3199) {
        return {1, true};
    }
    if (tick < 3429) {
        return Controls::cistern(3302 + tick - 3199);
    }
    if (tick < 3689) {
        // Surface under the second Star Coin.
        return {0, true, (tick - 3429) % 10 != 9, -1};
    }
    if (tick < 4311) {
        static constexpr Controls::Run transfer[] = {{45, 0, false, 1}, {35, 1}, {9, 1, true}, {533, 1}};
        return Controls::sprint<transfer>(tick - 3689);
    }
    if (tick < 4641) {
        // Rise on the right of the dividing wall for the third Star Coin.
        return {1, true, (tick - 4311) % 15 != 14};
    }
    if (tick < 5199) {
        static constexpr Controls::Run dive[] = {{110, -1}, {200, 0, false, 1}, {200, -1}, {48, 1}};
        return Controls::sprint<dive>(tick - 4641);
    }
    if (tick < 5331) {
        // Activate the switch again and swim up the left channel.
        return {1, true, (tick - 5199) % 22 != 21};
    }
    if (tick < 5671) {
        return {tick < 5491 ? -1 : 1, true, (tick - 5331) % 10 != 9, tick < 5491 ? 0 : -1};
    }
    static constexpr Controls::Run goal[] = {{205, 1}, {40, 1, true}, {5, 1}, {124, 1, true}};
    return Controls::sprint<goal>(tick - 5671);
}

// The regular shaft and the all-coin route share this wall jump.
// Rejoin the regular inputs six updates later at the checkpoint pipe.
inline Controls cisternFirstCoin(unsigned tick) {
    if (tick < 2898) {
        return Controls::cistern(tick);
    }
    if (tick < 3092) {
        static constexpr Controls::Run shaft[] = {
            {25, -1}, {65, 1, true}, {68, -1, true}, {4, 0, true}, {32, 1, true},
        };
        return Controls::sprint<shaft>(tick - 2898);
    }
    return Controls::cistern(tick - 6);
}

constexpr unsigned cisternStarsRelease = 3308, cisternStarsTicks = 6747;
inline Controls cisternStars(unsigned tick) {
    if (tick < cisternStarsRelease) {
        return cisternFirstCoin(tick);
    }
    if (tick < 3490) {
        // Catch the reserve after the checkpoint and approach the switch.
        return {tick < 3488 ? 0 : 1, true};
    }
    if (tick < 3725) {
        return Controls::cistern(3310 + (tick - 3490));
    }
    // Share the two ascents. The last pipe takes one extra update
    // before the swim to the third Star Coin.
    return miniCistern(tick - (tick < 4461 ? 296 : 297));
}
} // namespace native
