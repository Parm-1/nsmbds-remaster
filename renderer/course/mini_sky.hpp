// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Mini Mario from the 7-4 entrance. Time the first two jumps to
// join the normal spinning route on the first occupied launcher.
constexpr unsigned miniSkyTicks = 4188;
inline Controls miniSky(unsigned tick) {
    constexpr unsigned launch = 301, turn = 1219;
    if (tick < launch) {
        static constexpr Controls::Run start[] = {
            {39, 1}, {80, 1, true}, {15, 1}, {12, 1, true}, {41, -1}, {89, 0}, {18, 1}, {7, 0}};
        return Controls::sprint<start>(tick);
    }
    if (tick < turn) {
        return Controls::skySpin(tick);
    }
    static constexpr Controls::Run climb[] = {
        // Collect Star Coin 2 and cross the checkpoint on the springs.
        {36, 0}, {150, -1}, {163, -1, true}, {201, 1}, {186, -1}, {69, 1, true}, {19, 1}, {56, 1, true},
        // Double back after Star Coin 3 and drift onto the winged block.
        {8, -1}, {177, -1, true}, {215, 1}, {201, -1}, {60, 1}, {70, -1}, {10, 1}, {184, 0},
        // Jump into the recess. Run to its edge and turn back over the wall.
        {100, -1, true}, {10, -1}, {34, 1}, {101, -1, true}, {68, -1},
        {38, -1, true, -1}, {175, 0}, {140, 1}, {80, 1, true}, {418, 1}};
    return Controls::sprint<climb>(tick - turn);
}
} // namespace native
