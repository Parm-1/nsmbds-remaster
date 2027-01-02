// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include "types.h"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
struct BoundsRect {
    int x, y, halfWidth, halfHeight;
};
#include "shark.inc"
using Shark = Stage::Shark;
constexpr int speedStep = 0x80;

int startSpeed(Shark::Motion motion, int sign) {
    unsigned facing = sign < 0;
    return motion == Shark::Swing      ? gHojiroStartVelocityXKind0ByFacing[facing]
           : motion == Shark::Straight ? gHojiroStartVelocityXKind1ByFacing[facing]
                                       : gHojiroStartVelocityXKind2ByFacing[facing];
}
} // namespace

// Hojiro::AdvanceStopThenAccelerate. Kind 3 enters from behind. A
// creator sends two kind 2 swimmers with independent braking times.
void Stage::Shark::advance() {
    ++age;
    unsigned brake = std::abs(startSpeed(motion, sign)) / speedStep;
    unsigned launch = brake + (motion == Swing ? 24 : 16);
    if (age <= brake) {
        body.vx -= sign * speedStep;
    }
    body.x += body.vx;
    if (age == launch - 6) {
        animationSpeed = 0x3000;
    }
    if (age == launch) {
        unsigned facing = sign < 0;
        body.vx = motion == Swing      ? gAccelerateStartVelocityXKind0[facing]
                  : motion == Straight ? gAccelerateStartVelocityXKind1[facing]
                                       : gAccelerateStartVelocityXOtherKind[facing];
    } else if (age > launch) {
        animationSpeed = std::max(unit, animationSpeed - 0x100);
        auto swing = [&](int lo, int hi) {
            int delta = gAngleZPerCallByMoveKind[motion];
            angle += descending ? -delta : delta;
            if (angle >= hi || angle <= lo) {
                descending = angle >= hi;
            }
        };
        if (motion == Swing) {
            int limit = gAngleZLimitByMoveKind[motion];
            swing(-limit, limit);
        } else if (motion == Tilt) {
            unsigned flight = age - launch;
            if (flight >= 60 && flight < 124) {
                angle += 0x100;
            } else if (flight >= 124) {
                swing(0x2800, 0x5800);
            }
        }
        if (sign < 0) {
            int cap = motion == Tilt && age >= launch + 123 ? gHojiroStartVelocityXKind0ByFacing[1]
                                                            : startSpeed(motion, sign);
            body.vx += std::clamp(cap - body.vx, -speedStep, speedStep);
        }
    }
    frame += animationSpeed;
    if (frame >= int(frames) * unit) {
        frame -= int(frames) * unit;
    }
}

void Stage::advanceSharks(int left, int top) {
    const auto &box = form == Form::Mini    ? gPowerBoundsRectRow4
                      : form == Form::Small ? gPowerBoundsRectRow0
                                            : gPowerBoundsRectRows1256;
    int center = player.y - box.y;
    auto spawn = [&](int x, int y, Shark::Motion motion, int sign) {
        if (sharks.size() < course->sharkCapacity()) {
            sharks.push_back({{x * unit, y * unit, startSpeed(motion, sign)}, motion, sign});
        }
    };
    // HojiroCreator pauses the timer outside its rectangle. Each pair
    // consumes one random value for height and one for motion.
    for (size_t i = 0; i < sharkCreators.size(); ++i) {
        const auto &zone = course->sharkZones[i];
        if (player.x < zone.left * unit || player.x > zone.right * unit || player.y < zone.top * unit ||
            player.y > zone.bottom * unit) {
            continue;
        }
        auto &c = sharkCreators[i];
        if (c.timer) {
            --c.timer;
            continue;
        }
        int row = ((underwaterRandom.advance() & 0x7fff) * 3) >> 15;
        bool tilt = ((underwaterRandom.advance() & 0x7fff) * 7 >> 15) == 4;
        int y = top - gChildStartYByRow[row] / unit;
        spawn(left + 304, y, tilt ? Shark::Tilt : Shark::Swing, -1);
        spawn(left + 320, y - gSecondChildOffsetYByRow[row] / unit, Shark::Straight, -1);
        c.timer = gCreateTimerValues[c.pairs++ & 7];
    }
    while (nextAmbush < course->sharkAmbushes.size() && course->sharkAmbushes[nextAmbush] <= left + 256) {
        int x = course->sharkAmbushes[nextAmbush++];
        if (x >= left) {
            spawn(left - 32, top + (center >= (top + 96) * unit ? 48 : 176), Shark::Swing, 1);
        }
    }
    for (size_t i = 0; i < sharks.size();) {
        auto &s = sharks[i];
        s.advance();
        int x = s.body.x, y = s.body.y;
        bool remove = x < (left - 128) * unit || x > (left + 384) * unit;
        if (!remove && x > (left - 48) * unit && x < (left + 304) * unit) {
            // The body and nose have separate colliders. Only the
            // tilt variant updates their vertical offsets each step.
            int tilt = s.motion == Shark::Tilt ? std::abs(s.angle) : 0;
            constexpr unsigned tiltLaunch = -gHojiroStartVelocityXKind2ByFacing[1] / speedStep + 16;
            bool pitching = s.motion == Shark::Tilt && s.age > tiltLaunch;
            int bodyY = y - (pitching ? 8 : 6) * unit + 2 * tilt;
            int noseY = y - 10 * unit + 3 * tilt;
            auto touch = [&](int px, int py, int w, int h) {
                return (std::abs(px - x) < w + 26 * unit && std::abs(py - bodyY) < h + 8 * unit) ||
                       (std::abs(px - x - s.sign * 30 * unit) < w + 5 * unit && std::abs(py - noseY) < h + 5 * unit);
            };
            if (!shots.empty()) {
                auto hit = std::ranges::find_if(
                    shots, [&](const Body &shot) { return touch(shot.x, shot.y, 4 * unit, 4 * unit); });
                if (hit != shots.end()) {
                    shots.erase(hit);
                    remove = true;
                }
            }
            if (!remove && touch(player.x, center, box.halfWidth, box.halfHeight)) {
                if (star) {
                    advanceChain(starChainCount);
                    remove = true;
                } else if (hitHazard()) {
                    return;
                }
            }
        }
        if (remove) {
            sharks[i] = sharks.back();
            sharks.pop_back();
        } else {
            ++i;
        }
    }
}

Controls Controls::sharks(unsigned tick) {
    // Take the first ceiling pipe to the island for the second Star
    // Coin. Return to the swim course and collect the third before exiting.
    static constexpr Run inputs[] = {{78, 1, true, 1},    {6, 1, false, 1},
                                     {12, 1, true, 1},    {138, 1, false, 1},
                                     {6, 1, true, 1},     {6, 1, false, 1},
                                     {160, 1, false, -1}, {160, 1, true, -1},
                                     {10, 0, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {20, 1, true, -1},
                                     {10, 1, false, -1},  {200, 1, true, -1},
                                     {10, 1, false, -1},  {160, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {180, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {20, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {30, 1, true, -1},
                                     {10, 1, false, -1},  {160, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {30, 1, true, -1},
                                     {10, 1, false, -1},  {20, 1, true, -1},
                                     {10, 1, false, -1},  {140, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {30, 1, true, -1},
                                     {10, 1, false, -1},  {20, 1, true, -1},
                                     {10, 1, false, -1},  {30, 1, true, -1},
                                     {10, 1, false, -1},  {80, 1, true, -1},
                                     {10, 1, false, -1},  {130, 1, true, -1},
                                     {10, 1, false, -1},  {114, 1},
                                     {36, 1, true},       {6, -1},
                                     {18, 1, true},       {6, -1},
                                     {6, 1, true},        {30, 1, false, 1},
                                     {12, -1, true, 1},   {132, 1, false, 1},
                                     {120, 1, false, -1}, {20, 1, true, -1},
                                     {10, 1, false, -1},  {74, 1, true, -1},
                                     {8, 1, false, -1},   {144, 1, true, -1},
                                     {34, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {220, 1, true, -1},
                                     {10, 0, false, -1},  {10, 0, true, -1},
                                     {10, 0, false, -1},  {10, 1, true, -1},
                                     {10, 1, false, -1},  {70, 1, true, -1},
                                     {10, 1, false, -1},  {554, 1, true, -1},
                                     {6, 1, false, -1},   {180, 1, true, -1},
                                     {6, -1, false, -1},  {6, 1, true, -1},
                                     {6, 1, false, -1},   {12, 1, true, -1},
                                     {6, 1, false, -1},   {12, 1, true, -1},
                                     {6, 1, false, -1},   {18, 1, true, -1},
                                     {6, 1, false, -1},   {42, 1, true, -1},
                                     {6, 1, false, -1},   {180, 1, true, -1},
                                     {18, 1, false, -1},  {48, 1, true, -1},
                                     {6, 1, false, -1},   {6, 1, true, -1},
                                     {6, 1, false, -1},   {6, 1, true, -1},
                                     {6, 1, false, -1},   {54, 1, true, -1},
                                     {6, -1, false, -1},  {162, 1, true, -1},
                                     {6, 1, false, -1},   {170, 1},
                                     {20, 1, true},       {20, 0},
                                     {80, 1, true},       {20, -1},
                                     {450, 1, true},      {12, 1}};
    return sprint<inputs>(tick);
}
} // namespace native
