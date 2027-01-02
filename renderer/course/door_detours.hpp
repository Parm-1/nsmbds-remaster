// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Take the lower door in the World 4 Ghost House. Walk away from the
// entrance, reverse, then return through it and jump up to the turntable.
constexpr unsigned ghostReturnTicks = Controls::turntableHouseTicks + (1112 - 356);
inline Controls ghostReturn(unsigned tick) {
    if (tick < 288) {
        return Controls::turntableHouse(tick);
    }
    if (tick < 1112) {
        static constexpr Controls::Run detour[] = {
            {28, 1}, {184, 0, false, -1, false}, {136, 0, false, 0, false},
            {34, 1}, {48, -1}, {200, 0, false, -1, false}, {124, 0, false, 0, false},
            {5, 1}, {24, 1, true}, {10, 1}, {18, 1, true}, {13, 1},
        };
        return Controls::sprint<detour>(tick - 288);
    }
    return Controls::turntableHouse(tick - 1112 + 356);
}

// Land on the one-shot switch, drop to the left of its pedestal
// and strike the second hanging block. Catch the returning Super
// Star after the strips retract, then rejoin the lower door replay.
constexpr unsigned ghostSwitchTicks = 1466 + (ghostReturnTicks - 718);
inline Controls ghostSwitch(unsigned tick) {
    if (tick < 636) {
        return ghostReturn(tick);
    }
    if (tick < 1466) {
        static constexpr Controls::Run room[] = {
            {42, 1}, {30, 1, true}, {56, -1}, {100, 0}, {20, 0, true}, {520, 0}, {62, -1},
        };
        return Controls::sprint<room>(tick - 636);
    }
    return ghostReturn(718 + (tick - 1466));
}

// Stay left six updates longer than ghost-switch to hit the first
// hanging block. Chase the Mushroom and let the transformation finish.
constexpr unsigned ghostMushroomTicks = 1110;
inline Controls ghostMushroom(unsigned tick) {
    if (tick < 708) {
        return ghostSwitch(tick);
    }
    static constexpr Controls::Run inputs[] = {
        {62, -1}, {140, 0}, {20, 0, true}, {20, 1}, {160, 0},
    };
    return Controls::sprint<inputs>(tick - 708);
}

// The right door in the final castle skips the second Star Coin.
// Climb three steps and rejoin the rescue route at the exit door.
constexpr unsigned castleStairsTicks = Controls::rescueTicks - (6494 - 6188);
inline Controls castleStairs(unsigned tick) {
    if (tick < 5722) {
        return Controls::rescue(tick);
    }
    if (tick < 6188) {
        static constexpr Controls::Run stairs[] = {
            {10, 1}, {31, 1, true}, {20, 1}, {241, 0, false, -1, false},
            {28, 1}, {20, 1, true}, {28, 1}, {20, 1, true}, {28, 1}, {20, 1, true}, {20, 1},
        };
        return Controls::sprint<stairs>(tick - 5722);
    }
    return Controls::rescue(tick - 6188 + 6494);
}
} // namespace native
