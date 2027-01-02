// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 3-3. Reuse the switch and first coin, then rejoin the
// regular lagoon replay on the beach after the second pipe trip.
constexpr unsigned lagoonStarsTicks = 6303 + (Controls::lagoonTicks - 4195);
inline Controls lagoonStars(unsigned tick) {
    if (tick < 3450) {
        return Controls::lagoon(tick);
    }
    if (tick >= 6303) {
        return Controls::lagoon(4195 + (tick - 6303));
    }
    // Four ticks of Jump per stroke. Steering changes at stroke
    // boundaries, except when diving into the last current.
    auto stroke = [tick](unsigned start, int direction, int vertical = 0) {
        return Controls{direction, false, (tick - start) % 20 < 4, vertical};
    };
    if (tick < 3760) {
        return {0, true, false, 1};
    }
    // Swim under the Bloopers, over two ridges and down to coin two.
    if (tick < 4548) {
        if (tick >= 4007 && tick < 4107) {
            return stroke(4007, 1);
        }
        if (tick >= 4257 && tick < 4357) {
            return stroke(4257, 1);
        }
        return {1, true};
    }
    if (tick < 4668) {
        return stroke(4548, -1);
    }
    if (tick < 4928) {
        return stroke(4668, 1, -1);
    }
    if (tick < 5073) {
        return {0, true};
    }
    // Return to the main reef and dive through the opposing jets.
    if (tick < 5353) {
        return stroke(5073, 1);
    }
    if (tick < 5587) {
        return {1};
    }
    if (tick < 5710) {
        return {0, true, false, 1};
    }
    if (tick < 5764) {
        return {1, true};
    }
    if (tick < 6224) {
        return stroke(5764, tick < 5804 ? -1 : tick >= 5844 && tick < 5864 ? 1 : 0, -1);
    }
    return {0, true};
}

// World 4-5. Carry the next pipe spawn onto the bridge, then
// return from the brick room and use the normal flag approach.
constexpr unsigned bombPassageTicks = 4327 + (Controls::bombBridgesTicks - 2351);
inline Controls bombPassage(unsigned tick) {
    if (tick < 1922) {
        return Controls::bombBridges(tick);
    }
    if (tick >= 4327) {
        return Controls::bombBridges(2351 + (tick - 4327));
    }
    static constexpr Controls::Run inputs[] = {
        // Catch a Bob-omb, release Run over the cover, jump clear.
        {28, -1}, {291, 0}, {1, -1}, {30, -1, true}, {38, 0}, {51, 1}, {13, -1}, {65, 0},
        {62, 0, false, 0, false}, {25, 0, true}, {130, 0}, {10, -1}, {320, 0, false, 1},
        // Drop the second bomb against the left side of the enclosure.
        {38, 1}, {25, 1, true}, {12, -1}, {75, 0}, {155, 1}, {1, 0, false, 0, false},
        {32, 0, true, 0, false}, {40, 0}, {12, 1, true}, {68, 1},
        // Jump back through the opening and take the ceiling pipe.
        {26, -1}, {20, -1, true}, {45, 0}, {32, -1, true}, {31, 1}, {22, 1, true}, {34, 1},
        {32, 1, true}, {79, 1}, {30, 0, true, -1}, {220, 0}, {44, 1}, {28, 1, true}, {240, 1},
    };
    return Controls::sprint<inputs>(tick - 1922);
}
} // namespace native
