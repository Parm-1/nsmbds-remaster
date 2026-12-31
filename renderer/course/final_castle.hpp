// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace native::finalCastle {
// PotKoopaJr plays at half speed. Use one clock for motion, visibility
// and the two handoffs. These are the clip lengths in the USA release.
constexpr unsigned juniorFrames[] = {61, 65, 62, 17, 72, 25, 20};
constexpr unsigned potFrames[] = {43, 14, 16};
constexpr unsigned throwStart = 2 * juniorFrames[0];
constexpr unsigned launch = throwStart + 2 * 18;
constexpr unsigned turn = throwStart + 2 * juniorFrames[1];
constexpr unsigned expand = turn + 16; // -0x2000 to +0x2000 in steps of 0x400
constexpr unsigned shake = expand + 2 * 27;
// AdvancePotSequence counts frame zero ten times (twice per loop).
constexpr unsigned resume = shake + 5 * 2 * potFrames[1];
constexpr unsigned crack = resume + 2 * (potFrames[0] - 27);
constexpr unsigned emerge = crack + 2 * potFrames[2];
constexpr unsigned turnBack = emerge + 2 * juniorFrames[2];
constexpr unsigned laugh = turnBack + 16;
constexpr unsigned signal = emerge + 2 * 96;
constexpr unsigned release = laugh + 2 * 36;
static_assert(release >= signal);
constexpr unsigned battle = emerge + 2 * 127;

// PotKoopaJr::AdvanceFlyBones uses a common target 16 pixels
// above the pot. Store fixed-point rates so drawing needs no division.
struct Piece {
    int mesh, distance, height, duration, vx, vy, curve;
    bool spin;
    constexpr Piece(int id, int dx, int y, int peak, int frames, bool rotate = false)
        : mesh(id), distance((80 + dx) * 4096), height(y * 4096), duration(frames + 10),
          vx((distance + duration / 2) / duration), vy(((16 - y) * 4096 + duration / 2) / duration),
          curve(((peak * 4096 * 8 + duration * duration / 2) / (duration * duration)) >> 1), spin(rotate) {}
    struct Point {
        int x, y;
    };
    constexpr Point position(int t) const {
        return {t * vx - distance, height + t * vy + curve * t * (duration - t)};
    }
};
constexpr Piece pieces[] = {{2, 44, 8, 96, 60, true}, {0, 28, 4, 76, 50}, {4, 32, 16, 80, 40, true}, {0, 24, 8, 56, 52},
                            {1, 16, 8, 64, 38},       {3, 4, 4, 52, 45},  {1, 12, 8, 72, 42}};

// AdvanceDefeatThirdKind signals progress 2 after the fall and hold.
// TileClearSwitch then waits 80, 10 and 60 ticks before breaking the ledge.
constexpr unsigned drop = 61;
constexpr unsigned defeated = drop + 180 + 60;
constexpr unsigned ledge = 80 + 10 + 60;
constexpr unsigned descend = ledge + 1 + 45;
constexpr unsigned land = descend + 150; // 112 pixels at 0xc00 per tick
constexpr unsigned thank = land + 47 + 10 + 50 + 32;
constexpr unsigned kiss = thank + 24 + 70 + 75;
constexpr unsigned clear = kiss + 91 + 41 + 88;
} // namespace native::finalCastle
