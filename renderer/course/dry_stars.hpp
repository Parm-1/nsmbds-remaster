// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Approach the door from above, cross the hidden lifts and take
// the return platform. Also exercised from the checkpoint retry.
inline Controls dryPassage(unsigned tick) {
    static constexpr Controls::Run passage[] = {{34, 1},       {28, 1, true},  {40, -1, true}, {147, 0},
                                                {30, 1, true}, {6, 1},         {12, 1, true},  {54, 1},
                                                {6, 1, true},  {30, -1, true}, {24, 1},        {26, 1, true},
                                                {24, -1},      {8, -1, true},  {32, 1},        {104, 0},
                                                {24, -1},      {48, -1, true}, {40, 0},        {24, 1, true},
                                                {70, 0, true}, {6, 0},         {18, 0, true},  {18, 0},
                                                {12, 0, true}, {30, 0},        {12, 0, true},  {6, 0},
                                                {24, 1},       {36, 1, true},  {36, -1},       {250, 0, false, -1}};
    return Controls::sprint<passage>(tick);
}

constexpr unsigned dryStarsTicks = Controls::dryCastleTicks + (929 - 667) + (2670 - 1825);
inline Controls dryStars(unsigned tick) {
    // Stay on the upper track for the first coin. Pound the switch,
    // board the high lift and wait for it to fall onto the lower rail.
    static constexpr Controls::Run tracks[] = {
        {40, 1},      {19, 1, true}, {29, -1},      {49, 1},       {44, 1, true},
        {20, 1},      {41, 1, true}, {34, 1},       {57, 1, true}, {39, 0, false, 1, false},
        {1, 1, true}, {78, 1},       {45, 1, true}, {10, 1},       {30, 1, true},
        {12, 1},      {18, -1},      {265, 0},      {32, 1},       {40, 1, true},
        {26, -1}};
    if (tick < 929) {
        return Controls::sprint<tracks>(tick);
    }
    tick -= 929 - 667;
    if (tick < 1411) {
        return Controls::dryCastle(tick);
    }
    if (tick < 2670) {
        return dryPassage(tick - 1411);
    }
    return Controls::dryCastle(tick - 2670 + 1825);
}
} // namespace native
