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
} // namespace native
