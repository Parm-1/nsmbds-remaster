// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 1-4 from the normal Small Mario start. Collect the Mini Mushroom,
// backtrack through the low passage and press Down at the narrow rim.
// Use the right wall to reach Star Coin 1 and the left ledge to return.
// Take the low path for Star Coin 3, then double back to the flag route.
constexpr unsigned miniPipeTicks = 4556;
inline Controls miniPipe(unsigned tick) {
    constexpr unsigned approach = 430;
    if (tick < approach) {
        return Controls::ridge(Controls::duelTicks + tick);
    }
    static constexpr Controls::Run inputs[] = {
        {55, 1},        {8, -1},        {14, -1, true}, {3, -1},       {27, 1},           {20, 1, true},  {100, -1},
        {18, -1, true}, {100, -1},      {3, -1, true},  {63, -1},      {15, 0, false, 1}, {355, 1},       {40, 1, true},
        {48, 1},        {34, -1, true}, {90, -1},       {115, 1},      {159, -1},         {32, -1, true}, {65, -1},
        {25, 1},        {45, 1, true},  {296, 1},       {40, 1, true}, {320, 1},          {20, 1, true},  {80, 1},
        {41, 1, true},  {40, 1},        {46, 1, true},  {138, 1},      {26, 1, true},     {340, 1},       {53, -1},
        {36, -1, true}, {70, -1},       {25, -1, true}, {50, -1},      {65, 1},           {48, 1, true},  {154, 1},
        {36, 1, true},  {170, 1},       {40, 1, true},  {80, 1},       {35, 1, true},     {443, 1}};
    return Controls::sprint<inputs>(tick - approach);
}
} // namespace native
