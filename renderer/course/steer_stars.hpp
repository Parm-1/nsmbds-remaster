// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 7-2. Release a stored Blue Shell on the first climb.
constexpr unsigned steerStarsRelease = 1900;
constexpr unsigned steerStarsTicks = 9758 + (Controls::steerTicks - 9567);
inline Controls steerStars(unsigned tick) {
    if (tick < 2700) {
        return Controls::steer(tick);
    }
    if (tick >= 9758) {
        return Controls::steer(9567 + (tick - 9758));
    }
    static constexpr Controls::Run inputs[] = {
        // Break the lower brick, jump inside for coin 1 and leave through the roof.
        {10, 1}, {12, 0}, {35, 0, true}, {4, 0}, {1, -1, true}, {160, 0, true}, {5, 0}, {30, 0, true}, {6, 0},
        {19, -1, true}, {40, 0},
        // Steer back to the center of the shaft and pass the checkpoint.
        {4, 1}, {264, 0}, {8, 1}, {267, 0}, {13, -1}, {662, 0}, {5, -1}, {507, 0}, {7, 1, true},
        {55, 0, true}, {360, 0}, {7, -1}, {113, 0}, {7, -1}, {139, 0},
        // Bounce off the Koopas and keep the lift between the ledges.
        {9, 1}, {111, 0}, {1, -1, true}, {60, 0, true}, {149, 0}, {9, -1}, {111, 0}, {17, 1}, {193, 0},
        {1, 1, true}, {119, 0, true}, {11, -1}, {209, 0}, {7, 1}, {113, 0}, {3, -1}, {237, 0}, {1, 1},
        {119, 0}, {3, -1}, {177, 0}, {1, 1}, {119, 0}, {3, -1}, {157, 0}, {1, 1}, {119, 0}, {5, -1}, {35, 0},
        // Pound through the two bricks at the left edge of the screen.
        {12, -1}, {46, -1, true}, {8, 0}, {12, 0, false, 1}, {23, 0}, {15, -1},
        // Roll across the seam. Reverse twice to open the passage to coin 2.
        {140, 0, false, 1}, {28, -1, false, 0, false}, {120, 0, false, 1}, {1, 0, false, 0, false},
        // Jump onto the lip and board the lift again.
        {1, -1, true}, {47, 0, true}, {1, 0}, {24, 1, true}, {90, 0, true},
        // Cross to the left for coin 3.
        {9, 1}, {111, 0}, {3, -1, true}, {60, 0, true}, {369, 0}, {11, -1}, {109, 0}, {9, 1, true},
        {60, 0, true}, {41, 0},
        // Climb past the last Koopas and jump into the ceiling pipe.
        {17, 1}, {103, 0}, {11, -1, true}, {60, 0, true}, {109, 0}, {8, 1}, {232, 0}, {20, 1, false, -1},
        {12, 1, true, -1}, {73, 0, true, -1}, {223, 0},
    };
    return Controls::sprint<inputs>(tick - 2700);
}
} // namespace native
