// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 6-A. Share the first tornado and final flag room with sand-spin.
constexpr unsigned sandStarsTicks = 4527 + (Controls::sandSpinTicks - 2185);
inline Controls sandStars(unsigned tick) {
    constexpr unsigned approach = 678;
    if (tick < approach) {
        return Controls::sandSpin(tick);
    }
    if (tick >= 4527) {
        return Controls::sandSpin(2185 + (tick - 4527));
    }
    // Brake over the sand pit. Wall jump to the coin, descend to the
    // bottom of the shaft and climb the opposite side to the exit.
    static constexpr Controls::Run inputs[] = {
        {24, -1},       {585, 0},      {62, -1},       {12, 1, true},     {41, 1},
        {300, -1},      {40, 1},       {18, 1, true},  {41, 1},           {24, 1, true},
        {12, 1},        {24, 1, true}, {6, 1},         {35, -1, true},    {20, -1},
        {35, -1, true}, {20, -1},      {30, -1, true}, {19, -1},          {31, 1, true},
        {18, 1},        {31, 1, true}, {18, 1},        {10, 1, true},     {328, 1},
        {640, 1, true}, {18, 1},       {66, 1, true},  {24, 1},           {45, 1, true},
        {10, 1},        {34, 1, true}, {58, 1},        {25, 0, false, 1}, {274, -1},
        {60, -1, true}, {90, -1},      {220, 1},       {39, 1, true},     {8, 1},
        {10, 1, true},  {39, 1},       {45, 1, true},  {22, 1},           {35, 1, true},
        {52, 1},        {25, 1, true}, {47, 1},        {50, 1, true},     {129, 1}};
    return Controls::sprint<inputs>(tick - approach);
}
} // namespace native
