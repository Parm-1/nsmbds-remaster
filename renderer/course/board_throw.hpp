// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// A short interaction test from the normal World 2 tower entrance.
// End four ticks after launching from the relocated springboard.
constexpr unsigned boardThrowTicks = 2292;
inline Controls boardThrow(unsigned tick) {
    if (tick < 2104) {
        return Controls::wheels(tick);
    }
    if (tick < 2130) {
        return {1, true}; // Release Jump early to land beside the board.
    }
    if (tick < 2158) {
        return {-1, true}; // Turn and throw it down to the lower floor.
    }
    if (tick < 2238) {
        return {};
    }
    if (tick < 2249) {
        return {-1, false, true};
    }
    if (tick < 2271 || tick >= boardThrowTicks) {
        return {};
    }
    return {0, true, true}; // Hold Run through compression and launch.
}
} // namespace native
