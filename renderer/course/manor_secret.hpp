// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 5 Ghost House. Start at the front door, reveal the hidden
// foothold and jump around its left edge to strike the vine block.
constexpr unsigned manorShaftStart = 2117;
inline Controls manorToShaft(unsigned tick) {
    if (tick < 1111) {
        return Controls::manor(tick);
    }
    static constexpr Controls::Run approach[] = {
        {46, -1, true}, {11, 1}, {20, 0}, {40, 0, true}, {15, -1}, {6, 0},
        {15, 0, true}, {23, 1, true}, {4, -1}, {11, 0}, {2, 1, true}, {50, 0, false, -1},
        // Climb above the patrol and let it break both rows of bricks.
        {11, -1}, {4, 0}, {6, 0, true}, {26, 1, true}, {215, 0, false, -1}, {120, 0},
        // Drop to the tunnel, step off the vine, then enter the door.
        {70, 0, false, 1}, {130, 1}, {181, 0, false, -1}};
    return Controls::sprint<approach>(tick - 1111);
}

constexpr unsigned manorSecretTicks = 5727;
inline Controls manorSecret(unsigned tick) {
    if (tick < manorShaftStart) {
        return manorToShaft(tick);
    }
    tick -= manorShaftStart;
    if (tick < 1680) {
        return Controls::shaft(tick);
    }
    static constexpr Controls::Run detour[] = {
        // Step off the rising lift and cross the pumpkin room for Star Coin 3.
        {114, 1}, {48, 1, true}, {90, 1},
        // Strike the vine brick from below, turn back and jump onto the vine.
        {96, -1}, {10, -1, true}, {58, 1}, {28, 1, true}, {350, 0, false, -1},
        // Climb the two ledges on the left, enter the door and take the flag.
        {30, -1, true}, {6, -1}, {50, -1, true}, {2, -1}, {90, -1, true}, {44, -1},
        {228, 0, false, -1}, {200, 1}, {486, 1, true}};
    return Controls::sprint<detour>(tick - 1680);
}

// Collect all three Star Coins from the front entrance in Small form.
// Rejoin the secret exit replay on the three bricks below the vine.
constexpr unsigned manorStarsTicks = 3262 + (manorSecretTicks - 1188);
inline Controls manorStars(unsigned tick) {
    if (tick < 520) {
        return Controls::manor(tick);
    }
    if (tick < 1677) {
        static constexpr Controls::Run lower[] = {
            // Bait the punch from above, drop behind the patrol and stomp it three times.
            {165, 1}, {36, 0, true}, {30, 1}, {85, 0}, {58, -1}, {246, 1},
            // Alternate wall jumps in the narrow shaft to Star Coin 1.
            {29, 1, true}, {7, 1}, {26, -1, true}, {2, -1}, {26, 1, true}, {2, 1},
            {26, -1, true}, {7, -1}, {26, 1, true}, {2, 1}, {35, -1, true},
            // Drop down the same shaft and retrace the steps to the broken wall.
            {130, 1}, {70, -1}, {45, -1, true}, {4, -1}, {40, -1, true}, {15, -1}, {20, 1}, {25, 0}};
        return Controls::sprint<lower>(tick - 520);
    }
    if (tick < 1913) {
        return Controls::manor(520 + tick - 1677);
    }
    if (tick < 3262) {
        static constexpr Controls::Run bonus[] = {
            // Jump to the door on the left. Wall jump up the centre of the
            // brick stacks for Star Coin 2, then fall back to the return door.
            {40, -1}, {87, -1, true}, {40, 0, false, -1}, {270, 0},
            {33, 1, true}, {2, 1}, {26, -1, true}, {2, -1}, {6, 1, true}, {24, -1},
            {105, 0, false, -1}, {245, 0},
            // Cross the upper hall and land on the foothold below the hidden blocks.
            {205, 1}, {42, -1, true}, {2, -1}, {52, -1, true}, {2, -1}, {15, -1, true},
            {20, 1}, {30, 0}, {14, -1}, {42, -1, true}, {18, 1}, {27, 0}};
        return Controls::sprint<bonus>(tick - 1913);
    }
    return manorSecret(1188 + tick - 3262);
}
} // namespace native
