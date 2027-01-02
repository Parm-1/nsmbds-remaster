// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
constexpr unsigned cloudStarsTicks = 4353;
inline Controls cloudStars(unsigned tick) {
    static constexpr Controls::Run inputs[] = {
        // Wait for Lakitu to pass the Flower block before hitting it.
        {104, 1}, {11, 1, true}, {28, -1}, {120, 0}, {56, 1}, {38, 1, true},
        {102, 1}, {19, 1, true}, {25, -1}, {45, 0}, {33, 0, true}, {21, 1}, {25, -1, true},
        // Release Run on takeoff, fire, then ride up to the first coin.
        {247, 0}, {3, 1}, {3, 1, true, 0, false}, {11, 1, true}, {424, 1, false, -1}, {541, 1},
        // Brake before jumping off so the cloud cannot catch the rider.
        // Ground pound through both rows of bricks and release Down.
        {32, 0}, {1, 0, true}, {11, 1, true}, {82, 1}, {62, 0, false, 1}, {35, 0}, {70, 1}, {30, 1, true}, {96, 1}, {39, 1, true}, {85, 1}, {9, 1, true},
        {38, 1}, {31, 1, true}, {28, 1}, {7, 1, true}, {15, 1}, {1, 1, true}, {33, 1}, {18, 1, true}, {33, 1},
        // Duck into the cannon and hold Up at the ceiling pipe. Launch
        // again in the bonus room and steer onto the right pipe on descent.
        {52, 0, false, 1},
        {120, 0},
        {65, 0, false, -1},
        {207, 0},
        {12, 1},
        {20, 1, true},
        {31, 1},
        {41, 0, false, 1},
        {215, 0},
        {76, 1},
        {92, 0, false, 1},
        {216, 1},
        {36, 1, true},
        {34, 1},
        {37, 1, true},
        {34, 1},
        {38, 1, true},
        {85, 1}};
    return Controls::sprint<inputs>(tick);
}
} // namespace native
