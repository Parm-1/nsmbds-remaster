// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 3-B. Share the approach to the red pipe with the direct clear.
constexpr unsigned pipeStarsTicks = 3475;
inline Controls pipeStars(unsigned tick) {
    if (tick < 792) {
        return Controls::pipeMaze(tick);
    }
    static constexpr Controls::Run inputs[] = {
        // Take the lower passage left, then jump in the enclosed pipe shaft.
        {258, 0, false, 1}, {90, -1, true}, {6, -1}, {18, 0, true}, {36, 1}, {6, -1},
        {252, 0, true, -1}, {2, 0}, {40, 0, true},
        // Return through both pipes and clear the shooting plants.
        {248, 0, false, 1}, {124, 1}, {50, 1, true, -1}, {202, 0, true, -1},
        {3, 1}, {56, 1, true}, {24, 1}, {72, 1, true}, {9, 1}, {38, 1, true},
        // Kick between the pipes, go over the rim and drop past the hidden block.
        {17, 1}, {36, 0, true}, {2, 1}, {16, -1, true}, {12, -1}, {82, 1, true},
        // Brake for the hanging pipe. Hop under the last elbow before the flag.
        {100, 1}, {16, -1}, {76, 1}, {18, 1, true}, {73, 1}, {80, 1, true},
        {74, 1}, {13, 1, true}, {37, 1}, {497, 1, true}};
    return Controls::sprint<inputs>(tick - 792);
}
} // namespace native
