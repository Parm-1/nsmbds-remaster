// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Start in Small form with a Mini Mushroom in reserve. Take the first
// two Star Coins along the regular Scuttlebug route.
constexpr unsigned miniScuttleRelease = 1810, miniScuttleTicks = 4146;
inline Controls miniScuttle(unsigned tick) {
    if (tick < miniScuttleRelease) {
        return Controls::scuttle(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Collect the reserve on the moving stone, run off its right
        // edge and double back underneath to enter the tiny pipe.
        {40, -1}, {164, 0}, {82, 1}, {65, -1}, {200, 0, false, 1},
        // Drop left, hop across the first step and run along the bottom.
        {90, -1}, {92, 1}, {2, 1, true}, {164, 1}, {70, 1, true}, {80, 1},
        // Climb the right wall and cross the eight-pixel tunnel.
        {31, -1}, {1, 1}, {50, 1, true}, {40, 1}, {12, -1, true}, {70, 0}, {7, -1},
        {50, -1, true}, {130, -1}, {15, -1, true}, {1, 1}, {90, -1},
        // Jump under the moving stone, then clear the pit.
        {149, 1}, {32, 1, true}, {29, 1}, {55, 1, true}, {525, 1},
    };
    return Controls::sprint<inputs>(tick - miniScuttleRelease);
}

// World 7-5. The detour bypasses the checkpoint and rejoins the
// normal exit route beyond it. The middle Star Coin needs Mega Mario.
constexpr unsigned miniBatteryRelease = 1000, miniBatteryTicks = 3688;
inline Controls miniBattery(unsigned tick) {
    constexpr unsigned fork = 938;
    if (tick < fork) {
        return Controls::bombBattery(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Leave the lit Bob-omb by the cover. Collect the reserve on
        // the right, wait out the blast and return to the exposed pipe.
        {26, -1}, {265, 0}, {24, -1}, {240, 0, false, 1},
        // Scale the left ledge and the bricks, then cross the divider.
        {40, 1}, {20, 1, true}, {65, 1}, {25, 1, true}, {55, 0}, {23, 1, true}, {57, 0},
        {28, 1, true}, {403, 1},
        // Clear the gaps. Wait for the cannon before dropping to coin three.
        {55, 1, true}, {95, 1}, {50, 1, true}, {213, 1}, {45, 1, true}, {97, 1}, {30, 0},
        {30, 1, true}, {123, 1}, {16, 1, true}, {68, 1}, {20, 1, true}, {46, 1}, {43, 1, true}, {548, 1},
    };
    return Controls::sprint<inputs>(tick - fork);
}

constexpr unsigned megaBatteryTicks = 4930;
inline Controls megaBattery(unsigned tick) {
    constexpr unsigned fork = 1800, rejoin = 3439;
    if (tick < fork) {
        return miniBattery(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Brake above the gap, walk under the question block and catch the mushroom.
        {21, 1}, {30, -1}, {110, 0}, {30, 1}, {45, 0}, {22, 0, true}, {112, 0}, {25, 1}, {81, 0},
        // Break the divider, clear the ledge and drop into the alcove.
        {100, -1}, {8, -1, true}, {74, -1}, {24, 1}, {12, 1, true},
        // Run back to the exit. Jump onto the lip after shrinking.
        {682, 1}, {16, 1, true}, {247, 1},
    };
    if (tick < rejoin) {
        return Controls::sprint<inputs>(tick - fork);
    }
    // Repeat the approach to the last coin through the damage pause.
    unsigned t = tick - rejoin;
    return Controls::bombBattery(t + (t < 720 ? 1060 : 1020));
}
} // namespace native
