// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Small Mario from the 5-2 entrance. Take the ceiling pipe before
// the checkpoint, wall jump for Star Coin 2 and bounce off the
// springboard for Star Coin 3 on the return trip.
constexpr unsigned frostSecretTicks = 3926;
inline Controls frostSecret(unsigned tick) {
    constexpr unsigned pipe = 1213, rejoin = 2575, turn = 2950;
    if (tick < pipe) {
        return Controls::frost(tick);
    }
    if (tick < rejoin) {
        static constexpr Controls::Run room[] = {
            {30, 1, true, -1}, {262, 1}, {26, 1, true}, {38, 1}, {18, 1, true}, {38, 1}, {18, 1, true},
            {32, 1}, {48, 1, true}, {26, 1}, {27, 1, true}, {1, 1}, {18, -1, true}, {54, 1}, {36, 1, true},
            {260, 0, false, 1}, {71, -1}, {21, -1, true}, {20, 1}, {41, 0, true}, {277, 1}};
        return Controls::sprint<room>(tick - pipe);
    }
    if (tick < turn) {
        // Reuse the main route's run and crouch under the beetle.
        return Controls::frost(1597 + tick - rejoin);
    }
    // Wait against the step for the beetle to clear. Reverse on
    // landing and jump back into the ceiling pipe over the ledge.
    static constexpr Controls::Run flag[] = {
        {77, 1}, {15, 1, true}, {14, 1}, {11, -1}, {36, -1, true},
        {1, -1}, {30, 1, true, -1}, {316, 1}, {43, 1, true}, {433, 1}};
    return Controls::sprint<flag>(tick - turn);
}
} // namespace native
