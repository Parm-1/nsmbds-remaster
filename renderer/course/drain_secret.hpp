// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 2-3, from the normal entrance in Small form.
constexpr unsigned drainSecretTicks = 4335;
inline Controls drainSecret(unsigned tick) {
    if (tick < 3080) {
        return Controls::drain(tick);
    }
    // Swim up the right side of the chamber, then jump left onto the ledge.
    if (tick < 3165) {
        return {1, true, (tick - 3080) % 8 < 4};
    }
    if (tick < 3392) {
        // Turn, jump into the ceiling switch and wait for the second rise.
        static constexpr Controls::Run ledge[] = {
            {29, -1, true}, {10, -1}, {54, -1, true}, {9, 1}, {28, 1, true}, {30, -1}, {67, 0}};
        return Controls::sprint<ledge>(tick - 3165);
    }
    if (tick < 3577) {
        return {1, true, (tick - 3392) % 8 < 4};
    }
    // Take the high passage and jump after landing outside the pipe.
    return {1, true, tick >= 3857};
}
} // namespace native
