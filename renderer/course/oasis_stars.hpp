// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 2-4. The submerged pipe and the Mini shortcut have different
// destinations. Use the ordinary entrance and Small form throughout.
constexpr unsigned oasisStarsTicks = 5067 + (Controls::oasisTicks - 2661);
inline Controls oasisStars(unsigned tick) {
    if (tick < 381) {
        return Controls::oasis(tick);
    }
    if (tick < 1036) {
        // Pass under the low ceiling. Wall jump twice for the first
        // coin, wait for the plant and climb back over the roof.
        static constexpr Controls::Run shaft[] = {
            {105, 1}, {29, -1, true}, {1, -1},        {17, 1, true}, {1, 1},        {22, -1, true}, {30, -1}, {80, 0},
            {47, 1},  {165, -1},      {34, -1, true}, {34, 1},       {34, 1, true}, {26, 1},        {30, -1}};
        return Controls::sprint<shaft>(tick - 381);
    }
    if (tick < 1373) {
        return Controls::oasis(458 + (tick - 1036));
    }
    // Swim below the wall, then paddle faster to clear the tall pipe.
    // Each stroke holds Jump for eight updates.
    if (tick < 1534) {
        return {1, true, tick >= 1385 && tick < 1413};
    }
    if (tick < 1894) {
        return {1, true, (tick - 1534) % 36 < 8};
    }
    if (tick < 2169) {
        return {1, true, (tick - 1894) % 28 < 8};
    }
    if (tick < 2681) {
        return {1, true, false, tick < 2431 ? 1 : 0};
    }
    // Cross the submerged room below its ceiling, then swim up the
    // right shaft and hold Up to enter the downward-facing pipe.
    if (tick < 3029) {
        return {1, true, (tick - 2681) % 34 < 8};
    }
    if (tick < 3184) {
        return {1, true, (tick - 3029) % 14 < 8, -1};
    }
    if (tick < 4144) {
        // Return left for the second coin. Build speed against the step
        // and chain three jumps to land on the one-way platform above.
        static constexpr Controls::Run tunnel[] = {
            {271, -1}, {30, -1, true}, {140, -1}, {120, 1},       {40, 1, true}, {20, 1},       {63, -1}, {1, -1, true},
            {25, -1},  {1, -1, true},  {26, -1},  {40, -1, true}, {120, 1},      {34, 1, true}, {29, 1}};
        return Controls::sprint<tunnel>(tick - 3184);
    }
    if (tick < 4833) {
        return Controls::oasis(1771 + (tick - 4144));
    }
    if (tick < 5067) {
        // Land between the brick rows and jump again for the last coin.
        return {1, true, (tick >= 4867 && tick < 4897) || (tick >= 4934 && tick < 4947)};
    }
    return Controls::oasis(2661 + (tick - 5067));
}
} // namespace native
