// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Carry the World 1-1 clear into the shaft and follow the normal
// underground route as far as the last seesaw.
constexpr unsigned relaySecretTicks = Controls::starTicks + 3569;
inline Controls relaySecret(unsigned tick) {
    constexpr unsigned split = Controls::starTicks + 1907;
    if (tick < split) {
        return Controls::relay(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Brake on the left, hop onto the raised end and jump above the roof.
        {27, -1}, {53, 0, false, 0, false}, {51, 1}, {40, 1, true}, {10, 1}, {48, 1, true}, {177, 1},
        // Drop below the pipe for the third Star Coin and hop back to the step.
        {135, 0, false, 0, false}, {65, 1}, {80, -1}, {14, -1, true}, {41, 0, false, 0, false},
        // Jump to the pipe, then climb the steps outside to the red flag.
        {7, 1}, {45, 1, true}, {279, 1}, {40, 1, true}, {11, 1}, {45, 1, true}, {31, 1}, {38, 1, true}, {425, 1},
    };
    return Controls::sprint<inputs>(tick - split);
}
} // namespace native
