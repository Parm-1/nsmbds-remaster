// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Wait for the giant moray to open the brick pocket under the second coin.
// The checkpoint retry plays the same inputs without a reserve Mushroom.
constexpr unsigned morayStarsTicks = Controls::morayTicks + (6390 - 6007), morayStarsRelease = 4110;
inline Controls morayStars(unsigned tick) {
    if (tick < 4138) {
        return Controls::moray(tick);
    }
    static constexpr Controls::Run pocket[] = {
        {6, 1, false, 0}, {6, -1, false, 0}, {12, 1, true, 0},  {24, -1, false, 0}, {6, 0, true, 0},  {24, -1, true, 0},
        {6, 1, false, 0}, {24, 0, true, 0},  {6, 0, false, 0},  {18, -1, true, 0},  {6, 1, false, 0}, {6, -1, false, 0},
        {6, 0, false, 0}, {6, 0, true, 0},   {6, -1, false, 0}, {6, 1, true, 0},    {6, 0, false, 0}, {12, 1, true, 0}};
    if (tick < 4324) {
        return Controls::sprint<pocket>(tick - 4138);
    }
    if (tick < 4475) {
        return {1, true};
    }
    if (tick < 5090) {
        return Controls::moray(tick - 4475 + 4202);
    }
    if (tick < 5102) {
        return {1, true, tick < 5100};
    }
    if (tick < 5800) {
        return Controls::moray(tick - 5102 + 4845);
    }
    if (tick < 6250) {
        return Controls::moray(tick - 5800 + 5538);
    }
    if (tick < 6390) {
        // Swim up to the return pipe in four strokes.
        return {1, true, tick >= 6260 && (tick - 6260) % 34 < 30, tick < 6260 ? 0 : -1};
    }
    return Controls::moray(tick - 6390 + 6007);
}
} // namespace native
