// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 3-2, from the normal entrance in Small form.
constexpr unsigned skywaySecretTicks = 2751;
inline Controls skywaySecret(unsigned tick) {
    if (tick < 1135) {
        return Controls::skyway(tick);
    }
    if (tick < 1295) {
        // Jump from the traveling mushroom into the ceiling pipe.
        return {0, false, true, -1};
    }
    if (tick < 1398) {
        return {};
    }
    if (tick < 1558) {
        // Cross the cloud, press the P Switch and jump onto the right pipe.
        return {1, true, tick - 1485 < 12 || tick - 1536 < 22};
    }
    // Brake over the pipe, then press Down after landing.
    if (tick < 1596) {
        return {tick < 1565 ? -1 : 0};
    }
    if (tick < 1751) {
        return {0, false, false, 1};
    }
    // Jump across the rocking mushrooms to the red flag.
    return {1, true, tick - 1870 < 8 * 58 && (tick - 1870) % 58 < 40};
}
} // namespace native
