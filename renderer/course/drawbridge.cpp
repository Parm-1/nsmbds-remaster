// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
// MirroredLinePair (overlay 88), settings 0x91133000. The leaves
// hold for 30 updates at each end and move at 0x40 per update. The
// three settling cycles are symmetric, so each returns to its start.
constexpr auto angles = [] {
    std::array<int, 2 * (30 + 96 + 17 + 9 + 5)> result{};
    unsigned i = 0;
    int angle = 0x1800;
    for (int direction : {-1, 1}) {
        for (int n = 0; n < 30; ++n) {
            result[i++] = angle;
        }
        for (int n = 0; n < 96; ++n) {
            angle += direction * 0x40;
            result[i++] = angle;
        }
        for (int amplitude : {0x100, 0x80, 0x40}) {
            for (int speed = amplitude; speed >= -amplitude; speed -= 0x20) {
                angle -= direction * speed;
                result[i++] = angle;
            }
        }
    }
    return result;
}();
} // namespace

bool Stage::Drawbridge::advance(Course::Spawn at, int cameraX, Body &player, const Body &before, int &slope) {
    active = at.x + length >= cameraX - 48 && at.x - length < cameraX + 304;
    if (!active) {
        phase = 0;
        angle = angles[0];
        return false;
    }
    int old = angle;
    angle = angles[phase];
    phase = (phase + 1) % angles.size();
    if (player.vy < 0 || std::abs(player.x - at.x * unit) > length * unit + 4 * unit) {
        return false;
    }
    // Each end is pinned. Project the foot onto the leaf only as
    // far as its moving tip. In the open gap there is no floor.
    int side = player.x < at.x * unit ? 1 : -1;
    int pivot = (at.x - side * length) * unit;
    int along = (player.x - pivot) * side;
    auto [cosine, sine] = fixedTurn(angle);
    if (along < -4 * unit || along > length * cosine + 4 * unit) {
        return false;
    }
    int y = at.y * unit - int(std::int64_t(along) * sine / cosine);
    if (player.grounded && player.y <= y) {
        return false;
    }
    auto previous = fixedTurn(old);
    int last = at.y * unit - int(std::int64_t((before.x - pivot) * side) * previous[1] / previous[0]);
    bool riding = before.grounded && std::abs(before.y - last) <= unit;
    if (!riding && (before.y > last + unit || player.y < y)) {
        return false;
    }
    player.y = y;
    player.vy = 0;
    player.grounded = true;
    slope = side * angle;
    return true;
}
} // namespace native
