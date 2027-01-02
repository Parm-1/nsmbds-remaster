// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// The alternate climb rejoins the direct replay between detours.
// Index each new sequence once at compile time.
constexpr unsigned crusherStarsTicks = 6722;
inline Controls crusherStars(unsigned tick) {
    if (tick < 194) {
        return Controls::crusherTower(tick);
    }
    // Climb the left end of the moving slab to the first coin.
    if (tick < 730) {
        static constexpr Controls::Run lower[] = {{29, -1, true}, {11, 1},  {31, 1, true},  {2, -1},  {21, -1, true},
                                                  {14, 1, true},  {11, -1}, {51, -1, true}, {200, 0}, {35, 1},
                                                  {28, 1, true},  {11, 1},  {37, 1, true},  {55, 0}};
        return Controls::sprint<lower>(tick - 194);
    }
    if (tick < 935) {
        return Controls::crusherTower(tick);
    }
    // Wait for the short slab to cross under the ledge.
    if (tick < 1244) {
        static constexpr Controls::Run ledge[] = {{96, 0}, {45, 0, true}, {12, 1}, {14, 1, true}, {32, 1}, {110, 0}};
        return Controls::sprint<ledge>(tick - 935);
    }
    if (tick < 1642) {
        return Controls::crusherTower(tick);
    }
    // Stomp the skeleton and ride the returning block.
    if (tick < 1892) {
        static constexpr Controls::Run crossing[] = {{20, 1},       {34, -1, true}, {20, -1},
                                                     {35, 1, true}, {90, 0},        {51, -1}};
        return Controls::sprint<crossing>(tick - 1642);
    }
    if (tick < 2220) {
        return Controls::crusherTower(tick);
    }
    if (tick < 2275) {
        return Controls{0, true};
    }
    if (tick < 2615) {
        return Controls::crusherTower(tick - 55);
    }
    // Jump left onto the step under the next slab.
    if (tick < 2669) {
        static constexpr Controls::Run step[] = {{18, -1}, {36, -1, true}};
        return Controls::sprint<step>(tick - 2615);
    }
    if (tick < 2854) {
        return Controls::crusherTower(tick - 25);
    }
    // Enter the second coin pocket from below and ride the right lift.
    if (tick < 3396) {
        static constexpr Controls::Run pocket[] = {{38, -1}, {12, -1, true}, {16, 1, true}, {1, 1},  {28, 1, true},
                                                   {36, 1},  {20, -1},       {32, 1, true}, {24, 1}, {20, 1, true},
                                                   {55, 1},  {70, 0},        {33, 1, true}, {17, 1}, {24, 1, true},
                                                   {55, 1},  {39, 0},        {22, -1}};
        return Controls::sprint<pocket>(tick - 2854);
    }
    if (tick < 3558) {
        return Controls::crusherTower(tick - 412);
    }
    if (tick < 3594) {
        return Controls{0, true};
    }
    if (tick < 4286) {
        return Controls::crusherTower(tick - 448);
    }
    // Reveal a hidden block above the door. Kick off the left wall
    // and land on that block to reach the last coin.
    if (tick < 4901) {
        static constexpr Controls::Run upper[] = {
            {108, 0}, {27, 1, true}, {2, 1},         {32, -1, true}, {4, -1},  {8, -1, true},
            {16, 1},  {32, -1},      {68, -1, true}, {68, 1},        {51, -1}, {40, -1, true},
            {1, -1},  {39, 1, true}, {1, 1},         {15, 1, true},  {98, -1}, {5, 0, false, -1}};
        return Controls::sprint<upper>(tick - 4286);
    }
    return Controls::crusherTower(tick - 4901 + 4353);
}
} // namespace native
