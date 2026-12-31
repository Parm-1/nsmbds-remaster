// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cmath>

namespace native {
namespace {
#include "castle.inc"
using T = Tank;
constexpr int unit = Body::unit;

// The pilot and the chassis have independent state machines in ov019.
// Only the pilot can take damage. The steel decks are solid on top.
void pilot(T &s, int playerX) {
    ++s.age;
    auto &m = s.mole;
    m.x = s.body.x;
    // TryGetNodePosition(0) includes the lower model's 11-pixel
    // idle root translation, shared by the pilot and its collider.
    int base = s.deck(0) - 11 * unit;
    int lip = base - ChoropuOffsetsY[s.tier];
    if (s.cooldown) {
        --s.cooldown;
    }
    switch (s.pilot) {
        case T::Hidden:
            m.y = base + 10 * unit;
            if (s.phase == T::Fight && s.age >= 22 && !s.onTop) {
                s.facing = playerX < m.x ? -1 : 1;
                m.vy = -ChoropuVelocitiesY[s.tier];
                s.act(T::Jump);
            }
            break;
        case T::Jump:
            m.y += m.vy;
            m.vy = std::min(m.vy + 0x300, 4 * unit);
            if (m.vy > 0 && m.y >= lip) {
                m.y = lip;
                s.act(T::Land);
            }
            break;
        case T::Land:
            if (s.age >= 36) {
                s.act(T::Aim);
            }
            break;
        case T::Aim:
            s.facing = playerX < m.x ? -1 : 1;
            if (!s.cooldown && s.bombs.size() < 4) {
                s.act(T::Throw);
            }
            break;
        case T::Throw:
            if (s.age == 48) {
                auto roll = [&] {
                    s.random = s.random * 0x19660d + 0x3c6ef35f;
                    return s.random >> 17;
                };
                unsigned fuse = FuseTimers[roll() >> 13];
                int speed = 0x500 * (5 + int((roll() * 5) >> 15));
                s.bombs.push_back(
                    {{m.x, m.y - 16 * unit, speed * s.facing + ChoropuFacingOffsetX[s.facing < 0], -0x3800}, fuse});
            }
            if (s.age >= 68) {
                s.cooldown = 0x1a0;
                s.act(T::Aim);
            }
            break;
        case T::Hurt:
            if (s.age >= 38) {
                s.act(T::Duck);
            }
            break;
        case T::Duck:
            m.y = std::min(m.y + 2 * unit, base + 10 * unit);
            if (m.y == base + 10 * unit) {
                s.act(T::Hidden);
            }
            break;
    }
}
} // namespace

int Tank::deck(unsigned i) const {
    return body.y - BodyOffsetsY[i];
}

void Stage::tankSequence() {
    auto &s = tank;
    const auto &room = *course->tankArena;
    if (s.phase == T::Victory) {
        castleVictory(s.key, ++s.frame, s.left, {s.left + 232, room.marker.y});
        return;
    }
    ++ticks;
    ++s.frame;
    // The tank starts one tile above the road. Settle it before
    // the demo brings the wheels on screen.
    s.body.y = room.marker.y * unit;
    cameraX += std::clamp(s.left - cameraX, -4, 4);
    if (s.frame >= 183) {
        int limit = player.x - 52 * unit;
        s.body.x = std::min(s.body.x + 2 * unit, limit);
        s.wheel += unit;
        if (s.body.x == limit) {
            s.start(T::Fight);
            s.shotSide = 1;
            s.reload = 0x60;
            s.age = 22;
            player.vx = 2 * unit;
        }
    }
}

void Stage::advanceTank(const Body &before, bool diving) {
    auto &s = tank;
    auto &p = player;
    const auto &room = *course->tankArena;
    int floor = room.marker.y * unit;
    if (s.phase == T::Approach) {
        ++s.frame;
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.grounded && p.x >= room.trigger * unit) {
            p.vx = 0;
            jumpChain = 0;
            facing = 1;
            s.start(T::Intro);
        }
        return;
    }
    ++s.frame;
    cameraY = course->top;
    cameraX = s.left;
    auto clampPlayer = [&] { p.x = std::clamp(p.x, (s.left + 7) * unit, (s.left + 249) * unit); };
    if (s.phase == T::Key) {
        clampPlayer();
        dropKey(s.key, s.frame, floor);
        if (s.frame >= 40 && std::abs(before.x - s.key.x) <= 15 * unit && before.y > s.key.y - 36 * unit &&
            before.y - height() < s.key.y) {
            s.start(T::Victory);
            p = {before.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    if (s.phase == T::Defeat) {
        clampPlayer();
        s.mole.x += s.mole.vx;
        s.mole.y += s.mole.vy;
        s.mole.vy += 0x200;
        if (s.frame == 160) {
            s.start(T::Key);
            s.key = {s.body.x, s.deck(s.tier), ((s.left + 128) * unit - s.body.x) / 40, s.deck(s.tier)};
        }
        return;
    }

    // Attack pans towards the side occupied by the player. A sweep
    // instead keeps the same camera and reverses at +/-48 pixels.
    auto &body = s.body;
    int center = (s.left + 128) * unit;
    constexpr unsigned stop = 0x40;
    if (s.phase == T::Sweep) {
        // AdvanceStopForSweep brakes before the 240-tick crossing.
        if (s.frame < stop) {
            body.vx += std::clamp(-body.vx, -0x20, 0x20);
        } else if (s.frame == stop) {
            body.vx = VelocityXBySide[p.x < body.x];
        }
        if (s.frame == stop && s.tier < s.damage / 0x1000) {
            ++s.tier;
        }
        if (s.frame >= stop) {
            if (body.x >= center + 48 * unit) {
                body.vx = VelocityXBySide[1];
            }
            if (body.x <= center - 48 * unit) {
                body.vx = VelocityXBySide[0];
            }
            if (s.frame >= stop + 0xf0 && std::abs(body.x - center) < 32 * unit) {
                if (s.tier < s.damage / 0x1000) {
                    s.start(T::Sweep);
                } else {
                    s.start(T::Fight);
                    s.reload = 0x60;
                    s.cooldown = 0;
                }
                body.vx = 0;
            }
        }
    } else {
        body.vx = std::min(body.vx + 0x20, 0x400);
        int target = (body.x + ScrollOffsetsX[p.x < body.x]) >> 12;
        s.left =
            std::clamp(s.left + std::clamp(target - s.left, -1, 1), course->left, course->left + course->width - 256);
        cameraX = s.left;
    }
    clampPlayer();
    body.x += body.vx;
    s.wheel += body.vx >> 1;
    pilot(s, p.x);
    if (s.reload) {
        --s.reload;
    }
    int side = p.x < body.x ? -1 : 1;
    if (s.phase == T::Fight) {
        s.shotSide = side;
    }
    if (!s.reload && (s.phase == T::Sweep ? s.frame >= stop : std::abs(p.x - body.x) >= 72 * unit)) {
        s.shotSide = side;
        for (unsigned i = 0; i <= s.tier; ++i) {
            s.firing[i] = 40;
        }
        s.reload = s.phase == T::Sweep ? 88 : 96;
    }
    for (unsigned i = 0; i <= s.tier; ++i) {
        if (s.firing[i] && --s.firing[i] == 26 && bullets.size() < 10) {
            int dir = (i == 1 && s.phase == T::Sweep) ? -s.shotSide : s.shotSide;
            bullets.push_back({body.x + dir * int(40 - 4 * i) * unit, s.deck(i), dir});
        }
    }
    for (auto &bomb : s.bombs) {
        if (bomb.fuse && --bomb.fuse > 12) {
            bomb.x += bomb.vx;
            bomb.vy = std::min(bomb.vy + 0x300, 4 * unit);
            bomb.y += bomb.vy;
            if (bomb.y >= floor) {
                bomb.y = floor;
                bomb.vy = 0;
                bomb.vx = 0;
            }
        }
        int reach = bomb.fuse <= 12 ? 24 : 8;
        if (std::abs(p.x - bomb.x) < (reach + 5) * unit && p.y > bomb.y - (reach + 8) * unit &&
            p.y - height() < bomb.y + (reach - 8) * unit) {
            if (bomb.fuse > 12 && p.vy > 0 && before.y <= bomb.y - 12 * unit) {
                bomb.vx = (p.x < bomb.x ? 3 : -3) * unit;
                bomb.vy = -2 * unit;
                bounceFromEnemy();
            } else if (hitHazard()) {
                return;
            }
        }
    }
    std::erase_if(s.bombs, [&](const Tank::Bomb &bomb) {
        return !bomb.fuse || bomb.x < (s.left - 112) * unit || bomb.x > (s.left + 368) * unit;
    });

    auto &m = s.mole;
    unsigned damage = 0;
    if (s.exposed()) {
        for (auto it = shots.begin(); it != shots.end(); ++it) {
            if (std::abs(it->x - m.x) < 12 * unit && std::abs(it->y - m.y + 9 * unit) < 12 * unit) {
                shots.erase(it);
                damage = 0x600;
                break;
            }
        }
        if (!damage && std::abs(m.x - p.x) < 14 * unit && p.y >= m.y - 17 * unit && p.y - height() < m.y - unit) {
            if (!diving && (p.vy < 0 || before.y > m.y - 11 * unit)) {
                hitHazard();
                return;
            }
            damage = diving ? 0x2000 : 0x1000;
            if (!diving) {
                ++stomps;
            }
            bounceFromEnemy();
            pound = {};
            p.vy = -0x4000;
            p.vx = side * 0x2000;
        }
    }
    if (damage) {
        unsigned old = s.damage;
        s.damage += damage;
        s.act(T::Hurt);
        if (s.damage >= 0x3000) {
            s.start(T::Defeat);
            m.vx = -side * 0x1800;
            m.vy = -0x5000;
            s.bombs.clear();
            bullets.clear();
        } else if ((old >> 12) != (s.damage >> 12)) {
            s.start(T::Sweep);
            s.firing = {};
        }
        return;
    }
    int top = s.deck(s.tier) - (s.tier ? 13 : 11) * unit - (s.tier ? 0xd800 : 0x10000);
    if (std::abs(p.x - body.x) < 24 * unit && p.y > top && p.y - height() < floor) {
        if (p.vy >= 0 && (before.y <= top + 4 * unit || (s.frame == stop && s.phase == T::Sweep && s.onTop))) {
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = true;
            if (before.grounded) {
                p.x += body.vx;
            }
            if (++s.onTop > 90 && s.phase == T::Fight) {
                s.start(T::Sweep);
                s.act(T::Duck);
                s.firing = {};
                s.onTop = 0;
            }
        } else {
            p.x = body.x + side * 24 * unit;
            if (p.vx * side < 0) {
                p.vx = 0;
            }
            s.onTop = 0;
        }
    } else {
        s.onTop = 0;
    }
}
Controls Controls::tank(unsigned tick) {
    static constexpr Run path[] = {{48, 1},
                                   {24, 1, true},
                                   {12, 1},
                                   {48, 1, true},
                                   {48, 1},
                                   {48, 1, true},
                                   {12, -1},
                                   {12, 1},
                                   {60, 1, true},
                                   {24, -1},
                                   {24, 0},
                                   {12, 0, true},
                                   {96, 1, true},
                                   {12, 0},
                                   {48, 0, true},
                                   {24, -1, true},
                                   {60, 0, true},
                                   {11, 1},
                                   {22, -1},
                                   {44, 1, true},
                                   {11, 1},
                                   {22, 1, true},
                                   {33, -1},
                                   {33, 1, true},
                                   {11, 0},
                                   {11, -1, true},
                                   {11, 1, true},
                                   {11, 0},
                                   {11, 1},
                                   {77, 1, true},
                                   {11, 1},
                                   {22, 1, true},
                                   {44, -1},
                                   {33, -1, true},
                                   {11, 1},
                                   {77, 1, true},
                                   {33, 0, true},
                                   {11, -1},
                                   {11, -1, true},
                                   {11, 1},
                                   {44, 1, true},
                                   {11, 0, true},
                                   {21, 1},
                                   {21, 0},
                                   {35, 1, true},
                                   {14, -1},
                                   {49, 1, true},
                                   {14, 0},
                                   {7, 1, true},
                                   {21, -1},
                                   {141, 0, true},
                                   {16, 1},
                                   {8, 0},
                                   {56, -1, true},
                                   {72, 0, true},
                                   {24, 1},
                                   {168, 0},
                                   {16, 1, true},
                                   {16, -1},
                                   {8, 0},
                                   {8, 1},
                                   {104, 1, true},
                                   {8, -1},
                                   {24, 1, true},
                                   {32, -1, true},
                                   {16, 0},
                                   {32, 0, true},
                                   {24, 1},
                                   {24, 1, true},
                                   {24, 0},
                                   {12, 1, true},
                                   {36, 1},
                                   {12, 1, true},
                                   {24, 0},
                                   {36, 1},
                                   {36, 1, true},
                                   {12, 1},
                                   {108, 1, true},
                                   {12, 0, true},
                                   {12, 1, true},
                                   {24, -1},
                                   {214, 0, false, -1},
                                   {11, -1, true},
                                   {11, 0, true},
                                   {11, 0},
                                   {11, 0, true},
                                   {11, 0},
                                   {22, 0, true},
                                   {11, 0},
                                   {22, 0, true},
                                   {11, 0},
                                   {22, 0, true},
                                   {11, 0},
                                   {44, 0, true},
                                   {11, -1, true},
                                   {11, 1},
                                   {22, 0, true},
                                   {22, 1},
                                   {11, -1},
                                   {66, -1, true},
                                   {209, 0, false, -1},
                                   {429, 1},
                                   {20, -1},
                                   {30, -1, true},
                                   {10, 0, true},
                                   {120, 1},
                                   {50, -1, true},
                                   {70, 1},
                                   {10, 1, true},
                                   {80, -1},
                                   {10, -1, true},
                                   {30, 0, true},
                                   {140, 1},
                                   {7, -1, true},
                                   {98, 0},
                                   {7, -1, true},
                                   {63, 0},
                                   {28, -1},
                                   {42, 0, true},
                                   {14, -1},
                                   {21, 1, true},
                                   {35, 1},
                                   {21, 0, true},
                                   {21, -1, true},
                                   {35, -1},
                                   {7, 1, true},
                                   {22, -1, true},
                                   {24, -1},
                                   {216, 0}};
    return sprint<path>(tick);
}
} // namespace native
