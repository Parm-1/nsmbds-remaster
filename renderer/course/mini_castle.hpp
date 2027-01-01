// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Follow the ordinary World 2 Castle route up to the swinging chain.
// Pump the swing to land above the low passage, hit the Mini Mushroom
// block and wait for the pickup. Clear the gap, lower the sand, enter
// the boss door and ground pound twice before walking to the key.
constexpr unsigned miniCastleTicks = 6151;
inline Controls miniCastle(unsigned t) {
    constexpr unsigned chain = 2648;
    if (t < chain) {
        return Controls::mummy(t);
    }
    static constexpr Controls::Run inputs[] = {{32, 1},           {70, -1},          {63, 1},       {35, 1, true},
                                               {38, 1},           {8, 1, true},      {125, 0},      {40, 1},
                                               {9, 1, true},      {74, 1},           {14, 1, true}, {68, 1},
                                               {2, 1, true},      {119, 1},          {6, 1, true},  {71, 1},
                                               {31, -1},          {8, -1, true},     {36, -1},      {317, 0, false, -1},
                                               {625, 1},          {90, 0},           {55, 0, true}, {206, 0},
                                               {59, 1, true},     {94, 0, false, 1}, {49, 0},       {66, -1, true},
                                               {80, 0, false, 1}, {320, 0},          {108, 1}};
    return Controls::sprint<inputs>(t - chain);
}
} // namespace native
