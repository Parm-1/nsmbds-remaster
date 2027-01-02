// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// Follow the three-coin route to Dorrie, then jump from the moving
// neck to the bricks. Turn back under the hidden block, catch the
// vine on the descent and climb to the ledge under the ceiling pipe.
constexpr unsigned swampSecretTicks = 3193;
inline Controls swampSecret(unsigned tick) {
    constexpr unsigned dismount = 2038;
    if (tick < dismount) {
        return Controls::swampRide(tick);
    }
    static constexpr Controls::Run inputs[] = {
        {32, 1}, {46, 1, true}, {3, 1}, {9, -1, true}, {28, -1}, {34, 1, true, -1}, {74, 0, false, -1},
        {48, 1}, {16, 1, true, -1}, {232, 1}, {13, 1, true}, {26, 1}, {21, 1, true}, {94, 1}, {36, 1, true}, {443, 1}};
    return Controls::sprint<inputs>(tick - dismount);
}
} // namespace native
