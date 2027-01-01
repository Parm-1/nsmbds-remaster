// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
using W = WorldCannon;
} // namespace

Controls Controls::warp(unsigned tick) {
    static constexpr Run inputs[] = {{66, 1},        {37, 1, true}, {10, 1},         {3, -1},
                                     {33, -1, true}, {18, -1},      {3, 0, false, 1}};
    return sprint<inputs>(tick);
}

// The spare 6-12 entrance drops the player onto the lower floor. Jump
// up the steps, turn back in the air and press Down on the rim.
Controls Controls::spareWarp(unsigned tick) {
    static constexpr Run inputs[] = {{122, 1},       {38, 1, true}, {12, 1},    {2, -1},
                                     {31, -1, true}, {20, -1},      {3, -1, false, 1}};
    return sprint<inputs>(tick);
}

void Stage::touchWarp(const Body &before, Controls input) {
    // WCannon::SetupLinesAndAddToList and RecordWCannonNearbyPlayer.
    const auto &gate = *course->warp;
    auto &p = player;
    int x = gate.x * unit, y = gate.y * unit;
    int distance = std::abs(p.x - x);
    if (distance > 32 * unit || p.vy < 0 || deathTicks) {
        return;
    }
    int rim = y - 24 * unit;
    int base = y - 9 * unit + std::max(0, distance - 24 * unit) * 13 / 8;
    int surface = distance <= 12 * unit && before.y <= rim ? rim : base;
    if (before.y > surface || p.y < surface) {
        return;
    }
    p.y = surface;
    p.vy = 2 * unit;
    p.grounded = true;
    jumping = false;
    pound = {};
    if (surface == rim && distance <= 8 * unit && input.vertical > 0) {
        p.vx = p.vy = 0;
        facing = 1;
        warp.phase = W::Center;
    }
}

// The decomp reads joint 4 back from the render object. Solve its
// translation here so headless simulation never needs a GPU readback.
void Stage::advanceWarp() {
    ++ticks;
    auto &p = player;
    const auto &gate = *course->warp;
    int x = gate.x * unit, y = gate.y * unit;
    auto approach = [](int &pos, int target) {
        pos += std::clamp(target - pos, -unit / 2, unit / 2);
        return pos == target;
    };
    switch (warp.phase) {
        case W::Center:
            if (approach(p.x, x)) {
                warp.phase = W::Lower;
            }
            break;
        case W::Lower:
            if (approach(p.y, y + 8 * unit)) {
                p.grounded = false;
                warp.phase = W::Carry;
            }
            break;
        case W::Carry: {
            unsigned i = W::poseAt(++warp.age);
            constexpr int pivot = 101990; // gun_barrel1 translation in w_cannon.nsbca
            // The parent turns around local X. The barrel rotates about
            // its own pivot, so neither rotation moves the launch point.
            p.x = x;
            p.y = y + (40 - W::extension(i)) * unit - pivot;
            if (warp.age == W::launch) {
                // SlotPlayer::AdvanceShootFlightAction, elevation 0x2000,
                // facing 0x6000 and speed 0x4000.
                auto [cosine, sine] = fixedTurn(0x2000);
                p.vx = (4 * cosine * fixedTurn(0x6000)[1] + 0x800) >> 12;
                p.vy = -4 * sine;
                warp.phase = W::Flight;
                warp.age = 0;
            }
            break;
        }
        case W::Flight:
            p.x += p.vx;
            p.y += p.vy;
            if (++warp.age >= 60) {
                p.vy += p.vy > -unit ? 0x100 : 0x200;
            }
            cameraX = std::max(cameraX, p.column() - 128);
            cameraY = std::min(cameraY, p.row() - 96);
            if (p.vy > 0x2400) {
                p.vx = p.vy = 0;
                warp.phase = W::Hidden;
                warp.age = 0;
            }
            break;
        case W::Hidden:
            if (++warp.age == W::fade) {
                goal.phase = Finish::Clear;
            }
            break;
        case W::Free:
            break;
    }
}
} // namespace native
