// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
using S = Stage::Strider;

void skate(S &s, const Body &p, int left, CourseRandom &random) {
    s.phase = S::Skate;
    s.age = 0;
    s.hitWall = false;
    if (p.y < s.body.y) {
        s.body.vx = s.direction * 0x2000;
        s.brake = 0x80;
    } else {
        bool outside = s.body.x < left || s.body.x > left + 256 * unit;
        int vx = s.direction * (outside ? 0x6000 : 0x4000) + p.vx;
        s.body.vx = std::abs(vx) > 0x6000 ? s.direction * 0x6000 : vx;
        s.brake = outside ? 0x110 : 0x100 + (((random.advance() & 0x7fff) * 17 >> 15) << 4);
    }
}
} // namespace

void Stage::advanceStriders(int viewX, const Body &before) {
    int surface = waterLevel() * unit;
    int left = viewX * unit;
    auto &p = player;
    for (size_t i = 0; i < striders.size(); ++i) {
        auto &s = striders[i];
        auto origin = course->striders[i];
        auto &b = s.body;
        // Bakudan falls independently of its owner. Test the two ends of
        // gBakudanBoundsRecord, including the rightmost pixel (+7).
        if (s.bombAge) {
            auto &bomb = s.bomb;
            ++s.bombAge;
            bomb.vy = std::max(0xa00, bomb.vy - 0x400);
            bomb.y += bomb.vy;
            // ProbeTopTile reports a break separately from a stop. In
            // AdvanceFallWithRipple a break on either end keeps the bomb
            // falling, even when the other end touched a solid tile.
            bool broken = false, stopped = false;
            for (int x : {bomb.x - 8 * unit, bomb.x + 7 * unit}) {
                auto tile = flags(x, bomb.y);
                if (tile == 0x100007) {
                    continue;
                }
                if ((tile & 0x1c0000) && !(tile & 0x20000000)) {
                    // WriteTileAndBreakBlock leaves tile 15 only for
                    // variant four of the alternate break table.
                    bool leavesTile = (tile & 0x80000) && (tile & 0x3f) == 4;
                    replace(x, bomb.y, leavesTile ? 15 : 0);
                    broken = true;
                } else if ((tile & 0x190000) ||
                           ((tile & 0x80200000) == 0x80000000 && bomb.y - bomb.vy <= (bomb.y & -0x10000))) {
                    stopped = true;
                }
            }
            if (bomb.y > (course->top + course->height + 16) * unit || (stopped && !broken)) {
                s.bombAge = 0;
            } else if (std::abs(p.x - bomb.x) < 14 * unit && p.y >= bomb.y - 8 * unit &&
                       p.y - height() < bomb.y + 8 * unit) {
                s.bombAge = 0;
                if (!star && hitHazard()) {
                    return;
                }
            }
        }
        if (s.phase == S::Gone) {
            continue;
        }
        if (s.phase == S::Waiting) {
            if (origin.x < viewX - 88 || origin.x > viewX + 344) {
                continue;
            }
            s.direction = origin.x * unit > p.x ? -1 : 1;
            b = {origin.x * unit, surface};
            if (origin.stationary) {
                s.phase = S::Drop;
            } else {
                skate(s, p, left, underwaterRandom);
            }
            continue;
        }
        if (b.x < left - 448 * unit || b.x > left + 704 * unit) {
            s = {};
            continue;
        }
        int facing = p.x < b.x ? -1 : 1;
        ++s.age;
        if (s.phase == S::Skate) {
            b.vx += std::clamp(-b.vx, -s.brake, s.brake);
            int next = b.x + b.vx;
            if (b.vx && (flags(next + s.direction * 8 * unit, surface - 4 * unit) & 0x10000)) {
                s.hitWall = true;
                b.vx = 0;
            }
            b.x += b.vx;
            if (!b.vx && s.age >= 42) {
                if (s.hitWall || facing != s.direction) {
                    s.phase = S::Turn;
                    s.age = 0;
                    s.direction = -s.direction;
                } else if (b.x < left || b.x > left + 256 * unit) {
                    skate(s, p, left, underwaterRandom);
                } else {
                    s.phase = S::Drop;
                    s.age = 0;
                }
            }
        } else if (s.phase == S::Turn) {
            if (s.age >= 16) {
                if (s.hitWall && p.y >= surface) {
                    s.phase = S::Drop;
                    s.age = 0;
                } else {
                    skate(s, p, left, underwaterRandom);
                }
            }
        } else if (s.age == 69) {
            s.bomb = {b.x, surface + 8 * unit, 0, 0x3400};
            s.bombAge = 1;
        } else if (s.age >= (origin.stationary ? 138u : 89u)) {
            s.age = 0;
            if (!origin.stationary) {
                if (s.direction != facing && !s.hitWall) {
                    s.phase = S::Turn;
                    s.direction = facing;
                } else {
                    skate(s, p, left, underwaterRandom);
                }
            }
        }

        int y = surface - 10 * unit;
        if (!shots.empty()) {
            auto hit = std::ranges::find_if(shots, [&](const Body &shot) {
                return std::abs(shot.x - b.x) < 14 * unit && std::abs(shot.y - y) < 10 * unit;
            });
            if (hit != shots.end()) {
                shots.erase(hit);
                s.phase = S::Gone;
                continue;
            }
        }
        if (std::abs(p.x - b.x) < 16 * unit && p.y >= y - 6 * unit && p.y - height() < y + 6 * unit) {
            if (star) {
                advanceChain(starChainCount);
                s.phase = S::Gone;
            } else if (p.vy >= 0 && before.y <= y - 2 * unit) {
                bounceFromEnemy();
                pound = {};
                scoreStomp();
                s.phase = S::Gone;
            } else if (hitHazard()) {
                return;
            }
        }
    }
}

Controls Controls::striders(unsigned tick) {
    // Cross the wheels, jump over the switch wall and take the second
    // Star Coin. Visit the upper pipe room before the flagpole exit.
    static constexpr Run inputs[] = {{16, 1},
                                     {48, 1, true},
                                     {8, 1},
                                     {40, 0, true},
                                     {8, 1},
                                     {88, 1, true},
                                     {32, 1},
                                     {8, -1, true},
                                     {136, 1, true},
                                     {8, 0},
                                     {72, 1, true},
                                     {40, 1},
                                     {16, 1, true},
                                     {40, 1},
                                     {16, 1, true},
                                     {32, 1},
                                     {112, 1, true},
                                     {4, 1},
                                     {24, 1, true},
                                     {52, 1},
                                     {24, 1, true},
                                     {12, -1, true},
                                     {12, 0},
                                     {24, 1, true},
                                     {8, -1, true},
                                     {44, 1, true},
                                     {4, 1},
                                     {8, 1, true},
                                     {36, 1},
                                     {162, 1, true},
                                     {36, 1},
                                     {42, 1, true},
                                     {6, 1},
                                     {60, 1, true},
                                     {6, 1},
                                     {6, 1, true},
                                     {6, 1},
                                     {216, 1, true},
                                     {12, 1},
                                     {132, 1, false, -1},
                                     {54, 1, true, -1},
                                     {6, 1, false, -1},
                                     {18, 1, true, -1},
                                     {48, 1, false, -1},
                                     {48, 1, true, -1},
                                     {18, -1, false, -1},
                                     {108, 1, true, -1},
                                     {198, 1, false, -1},
                                     {66, 1, true, -1},
                                     {6, 1, false, -1},
                                     {72, 1, true, -1},
                                     {6, 1, false, -1},
                                     {6, 1, true, -1},
                                     {6, 1, false, -1},
                                     {54, 1, true, -1},
                                     {6, 1, false, -1},
                                     {48, 1, true, -1},
                                     {18, -1, false, -1},
                                     {120, 1, true, -1},
                                     {6, 1, false, -1},
                                     {162, 1},
                                     {18, 1, true},
                                     {24, 1},
                                     {66, 1, true},
                                     {138, 1},
                                     {6, 1, true},
                                     {134, 1},
                                     {72, 1, true},
                                     {8, 1},
                                     {448, 1, true},
                                     {12, 1}};
    return sprint<inputs>(tick);
}
} // namespace native
