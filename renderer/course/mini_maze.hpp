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

// World 8-8. The regular route and the Mini detour share the approach
// to the checkpoint. The reserve is released just after the fork.
constexpr unsigned miniEruptionRelease = 1420, miniEruptionTicks = 5405;
inline Controls miniEruption(unsigned tick) {
    constexpr unsigned fork = 1375;
    if (tick < fork) {
        return Controls::eruption(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Use the reserve and let the eruption expose the pipe.
        {35, -1}, {266, 0}, {6, 1, true}, {43, 1}, {245, 0, false, 1},
        // Cross the roof and drop into the first narrow shaft on the left.
        {48, -1}, {18, -1, true}, {79, -1}, {45, -1, true}, {5, 0}, {45, 1}, {20, -1}, {35, -1, true},
        {25, 1}, {10, -1, true}, {5, 0}, {5, 1, true}, {10, -1},
        // Descend the coin column. Climb the steps to the lower chamber.
        {5, -1}, {5, 1, true}, {5, -1, true}, {5, 1}, {20, -1}, {5, -1, true}, {5, 0}, {10, 1, true}, {5, -1},
        {45, 1}, {10, 1, true}, {5, 1}, {40, 1, true}, {5, 1}, {20, 1, true}, {5, -1, true}, {25, 1, true},
        {10, 0}, {5, -1, true}, {10, 1}, {5, 0}, {5, -1, true}, {20, 1}, {5, 1, true}, {20, -1, true},
        {40, 1}, {25, 1, true}, {5, 1}, {20, 1, true}, {5, -1},
        // Retrace the turns to the ceiling pipe on the left.
        {5, -1}, {5, 0}, {20, -1}, {15, -1, true}, {5, 1, true}, {40, -1}, {5, 1, true}, {15, -1},
        {20, -1, true}, {10, 1}, {20, -1}, {5, -1, true}, {20, 1, true}, {15, -1}, {20, 0, true}, {35, -1},
        {15, -1, true}, {5, 1}, {10, -1, true}, {5, -1}, {35, -1, true}, {15, 1}, {25, -1, true}, {10, 0},
        {5, 1, true}, {40, 1}, {5, -1, true}, {15, 1}, {10, 1, true}, {5, 0}, {5, -1, true}, {15, 1},
        {10, 0, true}, {5, 1}, {5, 1, true}, {15, 0}, {40, -1, true}, {5, -1}, {30, -1, true}, {5, -1},
        // Return before the checkpoint. Let the Kab-omb pass overhead.
        {35, 0, true, -1}, {340, 0},
        // Bounce off the patrol twice and wait below the brick enclosure.
        {61, 1, true}, {47, 1}, {53, 1, true}, {97, 1}, {1, 1, true}, {157, 1}, {320, 0},
        // Jump through the opening, then cross the final gaps.
        {60, 0, true}, {35, 0}, {27, 1}, {48, 1, true}, {49, 1}, {58, 1, true}, {169, 1}, {49, 1, true},
        {494, 1},
    };
    return Controls::sprint<inputs>(tick - fork);
}
} // namespace native
