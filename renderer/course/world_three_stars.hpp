// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Swim down the green pipe before the checkpoint current, return
// above the seabed and use a reserve Mushroom to break into the alcove.
constexpr unsigned coastStarsTicks = 6558, coastStarsRelease = 3810;
inline Controls coastStars(unsigned tick) {
    if (tick < 2292) {
        return Controls::coast(tick);
    }
    if (tick < 2592) {
        return {1, false, false, 1};
    }
    // The bonus room has a low ceiling. Take the lower line through
    // the fish and shorten the interval between strokes at the exit.
    if (tick < 3024) {
        return {1, false, tick >= 2648 && (tick - 2648) % 42 < 11};
    }
    if (tick < 3444) {
        return {1, false, (tick - 3024) % 28 < 12, -1};
    }
    if (tick < 3650) {
        return {1, false, tick >= 3449 && (tick - 3449) % 14 < 10, tick >= 3449 ? -1 : 0};
    }
    // Turn back to draw Cheep Chomp down. Swim above its bite and
    // catch the descending power-up just beyond the second Star Coin.
    if (tick < 3756) {
        return {-1};
    }
    if (tick < 4141) {
        return {1, false, (tick - 3756) % 14 < 10, -1};
    }
    if (tick < 4562) {
        return {1, false, tick < 4490 && (tick - 4141) % 33 < 11};
    }
    if (tick < 4756) {
        bool right = tick < 4576;
        return {right ? 1 : -1, false, (tick - (right ? 4562 : 4576)) % 18 < 10, -1};
    }
    // Line up with the one-tile gap before dropping out of the alcove.
    if (tick < 4868) {
        return {tick < 4774 || tick >= 4844 ? 1 : 0, false, false, 1};
    }
    if (tick < 5658) {
        return {1, false, tick < 5654 && (tick - 4868) % 35 < 10};
    }
    if (tick < 5934) {
        return {1, false, (tick - 5658) % 25 < 10, -1};
    }
    return Controls::coast(tick - 5934 + 4200);
}

// Brake over the first pipe after the checkpoint. The detour changes
// the phase of the moving caps, so rejoin the old route in sections.
constexpr unsigned skywayStarsTicks = 3440;
inline Controls skywayStars(unsigned tick) {
    if (tick < 750) {
        return Controls::skyway(tick);
    }
    if (tick < 1994) {
        static constexpr Controls::Run bonus[] = {
            {42, -1, false, 1}, {280, 0, false, 1}, {57, 1}, {50, 1, true}, {5, 1},
            {30, 1, true, -1}, {210, 0, false, -1}, {36, 1}, {40, 1, true}, {39, 1},
            {40, 1, true}, {4, 1}, {40, 1, true}, {71, 1}, {300, 0},
        };
        return Controls::sprint<bonus>(tick - 750);
    }
    if (tick < 2672) {
        return Controls::skyway(tick - 1994 + 1421);
    }
    if (tick < 2832) {
        static constexpr Controls::Run third[] = {
            {12, 1}, {4, 1, true}, {17, -1, true}, {127, 0, false, 0, false},
        };
        return Controls::sprint<third>(tick - 2672);
    }
    return Controls::skyway(tick - 2832 + 2291);
}

// The upper right door leads to the timed red platforms. Start Small
// and drop the reserve Mushroom while returning through the centre gap.
constexpr unsigned towerStarsTicks = 5812, towerStarsRelease = 2190;
inline Controls towerStars(unsigned tick) {
    if (tick < 291) {
        return Controls::fence(tick);
    }
    if (tick < 1001) {
        // Cross to the left shaft, wall jump twice and drop to the cannon.
        static constexpr Controls::Run shaft[] = {
            {50, -1, false, 1}, {90, -1, false, -1}, {110, 0, false, -1}, {30, -1, true}, {3, -1},
            {39, 1, true}, {3, 1}, {60, -1, true}, {63, 0}, {88, 1}, {174, 0, false, 1, false},
        };
        return Controls::sprint<shaft>(tick - 291);
    }
    if (tick < 1316) {
        return Controls::fence(tick - 1001 + 209);
    }
    if (tick < 1503) {
        // Cross behind the sparks and release Run before the second flip.
        static constexpr Controls::Run cross[] = {
            {42, 0, false, -1}, {102, -1}, {42, 0, false, 1}, {1, 0, false, 0, false},
        };
        return Controls::sprint<cross>(tick - 1316);
    }
    if (tick < 2025) {
        // The second flip keeps us on the same side as the second coin.
        return Controls::doorway(tick - 1503 + 446);
    }
    if (tick < 4425) {
        static constexpr Controls::Run bonus[] = {
            // Drop back down, catch the Mushroom and climb the right net.
            {30, 1, false, 1}, {94, 1}, {24, -1}, {46, 0, false, 0, false}, {58, 1},
            {120, 0, false, 0, false}, {8, 1}, {30, 0, true, -1}, {52, 0, false, -1}, {6, 1, false, -1},
            // Break through three rows of bricks to the right door.
            {6, 1, false, -1}, {2, 0, false, -1}, {18, 0, true, -1}, {10, 0, false, -1},
            {43, 0, true, -1}, {15, 0, false, -1}, {35, 0, true, -1}, {8, 0, false, -1},
            {35, 0, true, -1}, {15, 0, false, -1}, {11, 0, true, -1}, {5, 0, false, -1},
            {40, 0, true, -1}, {78, 0, false, -1}, {8, 0, true, -1}, {6, 0, false, -1}, {18, 0, true, -1},
            {30, 1}, {14, 1, true}, {260, 0, false, -1},
            // Stamp the switch and jump between the temporary ledges.
            {8, -1}, {35, -1, true}, {28, -1}, {6, 0, true}, {42, 0}, {8, 1}, {39, 1, true}, {9, 1},
            {16, -1}, {35, 0, true, -1}, {37, 0, false, -1}, {38, -1, true}, {2, -1}, {34, 1, true},
            {10, 1}, {9, -1}, {38, -1, true}, {6, -1},
            // Clear the upper nets before the platforms disappear.
            {36, 1, true, -1}, {34, 0, false, -1}, {34, 0, true, -1}, {50, 0, false, -1},
            {37, 1, true, -1}, {6, 1}, {37, -1}, {38, -1, true}, {14, -1},
            // Wall jump to the last coin and take the door beneath it.
            {30, -1, true}, {3, -1}, {40, 1, true}, {9, -1}, {33, -1, true}, {26, 0}, {12, -1},
            {260, 0, false, -1},
            // The standing exit starts above the lower corridor.
            {21, -1}, {31, -1, true}, {27, -1}, {28, -1, true}, {69, -1},
        };
        return Controls::sprint<bonus>(tick - 2025);
    }
    return Controls::tower3(tick - 4425 + 2556);
}
} // namespace native
