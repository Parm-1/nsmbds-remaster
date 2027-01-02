// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 6-B. Reuse the regular crossings between the three detours.
constexpr unsigned swingStarsTicks = 3920 + (Controls::swingPathTicks - 3060);
inline Controls swingStars(unsigned tick) {
    if (tick < 901) {
        return Controls::swingPath(tick);
    }
    if (tick < 1176) {
        // Slide down the rod and swing left through the low coin.
        static constexpr Controls::Run first[] = {
            {44, 0, false, 1}, {32, 1}, {74, -1}, {52, 1}, {46, 1, true}, {27, 1},
        };
        return Controls::sprint<first>(tick - 901);
    }
    if (tick < 1692) {
        return Controls::swingPath(1001 + (tick - 1176));
    }
    if (tick < 2151) {
        // Bounce off the winged Koopa, then drop back into the launcher.
        static constexpr Controls::Run second[] = {
            {27, 1}, {21, -1}, {38, -1, true}, {34, 1, true}, {29, 1}, {310, 0, false, 1},
        };
        return Controls::sprint<second>(tick - 1692);
    }
    if (tick < 3290) {
        return Controls::swingPath(1517 + (tick - 2151));
    }
    if (tick < 3920) {
        // Pump the last swing to enter the high opening. Back out to
        // the left before taking the lower path toward the flag.
        static constexpr Controls::Run third[] = {
            {33, 1}, {68, -1}, {68, 1},  {68, -1}, {50, 1}, {40, 1, true},
            {84, -1}, {161, 1}, {30, 1, true}, {28, 1},
        };
        return Controls::sprint<third>(tick - 3290);
    }
    return Controls::swingPath(3060 + (tick - 3920));
}
} // namespace native
