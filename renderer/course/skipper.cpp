// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cmath>

namespace native {
namespace {
#include "castle.inc"
using S = Skipper;
using Swimmer = S::Fish;
constexpr int unit = Body::unit;

void swim(Swimmer &f, bool boss, unsigned level, int direction) {
    f.state = Swimmer::Swim;
    f.age = 0;
    f.yaw = direction * 0x2000;
    f.target = f.body.vx =
        (boss ? BosspukuMoveVelocityByLevel[level] : SurfaceJumperMoveVelocitiesByLevel[f.level])[direction < 0];
}

void spawnSwimmer(S &s, unsigned i, Course::Spawn home) {
    auto &f = s.fish[i];
    f.body = {home.x * unit, home.y * unit};
    swim(f, i == S::boss, s.level(), -1);
}

void moveSwimmer(S &s, unsigned i, int left, int floor, int surface, int playerX) {
    auto &f = s.fish[i];
    if (f.state == Swimmer::Waiting || f.state == Swimmer::Gone) {
        return;
    }
    auto &b = f.body;
    bool boss = i == S::boss;
    int rest = surface + 12 * unit;
    int lastY = b.y;
    b.x += b.vx;
    b.y += b.vy;
    ++f.age;
    int x = b.x - left;
    if (f.state == Swimmer::Swim) {
        int accel = boss ? (lastY > rest ? 0x100 : 0x200) : SurfaceJumperSpeedPerCallByLevel[f.level];
        b.vx += std::clamp(f.target - b.vx, -accel, accel);
        if (b.y > rest) {
            b.vy = std::max(-0x400, b.vy - 0x200);
        } else {
            b.y = rest;
            b.vy = 0;
        }
        if (b.vx == f.target && (b.vx < 0 ? x < 48 * unit : x > 208 * unit)) {
            f.target = -f.target;
        }
        int turn = boss ? 0x800 : SurfaceJumperAngleYStepByLevel[f.level];
        if (f.target > 0 && b.vx > -0x200) {
            f.yaw = std::min(0x2000, f.yaw + turn);
        }
        if (f.target < 0 && b.vx < 0x200) {
            f.yaw = std::max(-0x2000, f.yaw - turn);
        }
        if (f.yaw == f.direction() * 0x2000 && (!boss || (b.vx < 0 ? x >= 112 * unit : x <= 144 * unit)) &&
            s.request(i)) {
            f.state = Swimmer::Dive;
            f.level = s.level();
            f.age = 0;
        }
    } else if (f.state == Swimmer::Dive || f.state == Swimmer::Rise) {
        int accel = boss ? 0x600 : -SurfaceJumperDiveAccelerations[f.level];
        int bottom = boss ? 0x3000 : 0x2000;
        if (f.state == Swimmer::Dive) {
            b.vy = std::min(bottom, b.vy + accel);
            if (b.vy == bottom) {
                f.state = Swimmer::Rise;
            }
        } else {
            b.vy = std::max(-0x4e00, b.vy - accel);
            if (b.y < rest) {
                f.state = Swimmer::Jump;
                unsigned choice = s.random.advance() & 3;
                int dir = f.direction();
                if (boss) {
                    b.vy = -BosspukuJumpVelocities[choice];
                    b.vx = dir * std::max(0x1c00, std::abs(b.vx));
                } else {
                    int dx = dir * (playerX - b.x);
                    bool near = dx >= -32 * unit && dx <= 48 * unit;
                    b.vy = -SurfaceJumperJumpVelocities[choice][0] - (near ? 0x1000 : 0);
                    b.vx = dir * (near ? 0x1800 : SurfaceJumperJumpVelocities[choice][1]);
                    f.yaw = dir * 0x3000;
                }
            }
        }
    } else {
        b.vy += 0x300;
        // Only Bosspuku rebounds off the top of the one-way bridge.
        int landing = floor - 16 * unit;
        if (boss && x > 32 * unit && x < 224 * unit && lastY <= landing && b.y >= landing) {
            b.y = landing;
            b.vy = -0x3000;
        }
        if (b.vy > 0 && b.y > surface - 32 * unit) {
            s.release(i);
        }
        if (b.vy > 0 && b.y > rest) {
            swim(f, boss, s.level(), f.direction());
            b.vy = 0x1800;
        }
    }
}
} // namespace

void Skipper::shuffle() {
    order = random.advance() & 7;
    index = 0;
    timer = random.advance() % 60 + BosspukuActionTimerMinimums[level()];
}

// AdvanceActionOrder runs once per eligible swimmer, not once per tick.
// A dead child consumes its slot. A child awaiting creation keeps it.
bool Skipper::request(unsigned actor) {
    if (timer) {
        --timer;
        return false;
    }
    if (active != none || index == 4) {
        return false;
    }
    unsigned next = BosspukuActionOrders[order][index];
    if (next == actor) {
        active = actor;
        ++index;
        return true;
    }
    if (fish[next].state == Swimmer::Gone && ++index == 4) {
        shuffle();
    }
    return false;
}

void Skipper::release(unsigned actor) {
    if (active != actor) {
        return;
    }
    active = none;
    if (index == 4) {
        shuffle();
    }
}

std::pair<unsigned, unsigned> Skipper::pose() const {
    auto &f = fish[boss];
    if (phase == Defeat) {
        if (frame < 38) {
            return {0, frame / 2};
        }
        if (frame < 132) {
            return {1, (frame - 38) / 2};
        }
        return {2, ((frame - 132) / 2) % 33};
    }
    if (immune > 42) {
        return {0, (80 - immune) / 2};
    }
    if (f.state == Swimmer::Swim) {
        return {3, (f.age / 2) % 21};
    }
    return {4, (f.age / 2) % 11};
}

void Stage::sealCastle(const Course::CastleArena &room, unsigned t) {
    cameraX += std::clamp(room.left - cameraX, -4, 4);
    // Demo kind 2 seals five rows, kind 4 extends only the left wall.
    if (t >= 185 && t <= (course->peteyArena ? 217u : 209u) && (t - 185) % 8 == 0) {
        int y = (room.marker.y - 16 * int(1 + (t - 185) / 8)) * unit;
        replace((room.left - 16) * unit, y, 0x66);
        replace((room.left + 256) * unit, y, 0x66);
        if (t == 209 && course->skipperArena) {
            replace((room.left - 16) * unit, y - 16 * unit, 0x66);
            replace((room.left - 16) * unit, y - 32 * unit, 0x66);
        }
    }
}

void Stage::skipperSequence() {
    auto &s = skipper;
    auto &room = *course->skipperArena;
    auto t = ++s.frame;
    if (s.phase == S::Victory) {
        castleVictory(s.key, t, room.left, room.marker);
        return;
    }
    ++ticks;
    sealCastle(room, t);
    if (t == 269) {
        s.start(S::Fight);
        spawnSwimmer(s, S::boss, room.home);
        s.shuffle();
    }
}

namespace {
using F = SurfaceFish;

void surfaceSwim(Body &b, int depth) {
    if (b.y > depth) {
        b.vy = std::max(-0x400, b.vy - 0x200);
    } else {
        b.y = depth;
        b.vy = 0;
    }
}

// SurfaceJumper's free swimmers use the view speed to choose the first
// dive. The children in the boss room instead follow the attack order.
void moveJumper(F &f, int left, int speed, int surface) {
    auto &b = f.body;
    int depth = surface + 12 * unit;
    int direction = b.vx < 0 ? -1 : 1;
    if (f.phase == F::Swim) {
        b.x += b.vx;
        b.y += b.vy;
        surfaceSwim(b, depth);
        int margin = speed < 0x2800 ? -16 : 48;
        if (f.turns ? ++f.turns == 20
                    : (direction < 0 ? b.x <= left + (256 + margin) * unit : b.x >= left - margin * unit)) {
            if (!f.turns) {
                f.turns = 1;
            }
            f.phase = F::Dive;
            int threshold = f.turns == 1 ? 0x1800 : 0x2800;
            b.vx = direction * (speed < threshold ? 0x1000 : 0x800);
        }
    } else if (f.phase == F::Jump) {
        b.x += b.vx;
        b.y += b.vy;
        b.vy = std::min(SurfaceJumperNonChildVelocities[0], b.vy + 0x300);
        if (b.vy > 0 && b.y > depth) {
            f.phase = F::Swim;
            b.vy = 0x1800;
            b.vx = SurfaceJumperMoveVelocitiesByLevel[0][direction < 0];
        }
    } else {
        b.vy = f.phase == F::Dive ? std::min(0x2000, b.vy + 0x600) : std::max(-0x4e00, b.vy - 0x600);
        b.x += b.vx;
        b.y += b.vy;
        if (b.y < depth) {
            f.phase = F::Jump;
            b.vy = -SurfaceJumperNonChildVelocities[0];
        } else if (b.vy == 0x2000) {
            f.phase = F::Rise;
        }
    }
    f.aim(f.phase == F::Jump ? 0x1000 : 0x4000);
}

// Togepuku rides the camera while swimming and diving. During its jump
// it travels in world space, then resumes its previous horizontal speed.
void moveSpinyFish(F &f, int left, int scroll, int surface) {
    auto &b = f.body;
    int depth = surface + 16 * unit;
    b.x += b.vx;
    b.y += b.vy;
    if (f.phase != F::Jump) {
        b.x += scroll;
    }
    if (f.phase == F::Swim) {
        int acceleration = b.y > depth ? 0x140 : 0x100;
        b.vx += std::clamp(f.target - b.vx, -acceleration, acceleration);
        surfaceSwim(b, depth);
        if (!f.leaving && b.vx == f.target && (b.vx < 0 ? b.x < left + 64 * unit : b.x > left + 192 * unit)) {
            f.target = -f.target;
            if (!(++f.turns & 1)) {
                f.timer = 0x42;
            }
        }
        if (f.timer && !--f.timer) {
            f.phase = F::Dive;
        }
        f.aim(0x180);
    } else if (f.phase == F::Jump) {
        b.vy = std::min(0x4e00, b.vy + 0x300);
        f.aim(0x200);
        if (b.vy > 0 && b.y > depth) {
            b.vy = 0x1800;
            b.vx = f.saved;
            f.age = 0;
            f.phase = F::Swim;
        }
    } else {
        b.vy = f.phase == F::Dive ? std::min(0x2000, b.vy + 0x400) : std::max(-0x4e00, b.vy - 0x400);
        if (b.y < depth) {
            f.phase = F::Jump;
            f.saved = b.vx;
            b.vx = b.vx < 0 ? -0x2000 : 0x2000;
            b.vy = -0x4e00;
        } else if (b.vy == 0x2000) {
            f.phase = F::Rise;
        }
        f.aim(0x400);
    }
}
} // namespace

void Stage::advanceSurfaceFish(int left, const Body &before, bool diving) {
    int scroll = fishView < 0 ? 0 : (left - fishView) * unit;
    fishView = left;
    const int surface = waterLevel() * unit;
    const auto count = course->surfaceJumpers.size();
    for (size_t i = 0; i < surfaceFish.size(); ++i) {
        auto &f = surfaceFish[i];
        auto &b = f.body;
        bool spiny = i >= count;
        if (spiny) {
            auto zone = course->spinyFishZones[i - count];
            bool inside = player.column() >= zone.left && player.column() < zone.right && player.row() >= zone.top &&
                          player.row() < zone.bottom;
            if (!f.visible()) {
                if (!inside) {
                    continue;
                }
                if (f.timer) {
                    --f.timer;
                    continue;
                }
                int x = left + (scroll < 0 ? -32 : 288);
                b = {x * unit, zone.altitude * unit, TogepukuVelocityXByFacing[x > player.column()]};
                f.target = b.vx;
                f.phase = F::Swim;
                continue;
            }
            f.leaving |= !inside;
            moveSpinyFish(f, left * unit, scroll, surface);
        } else {
            if (f.phase == F::Gone) {
                continue;
            }
            if (!f.visible()) {
                auto home = course->surfaceJumpers[i];
                if (home.x < left - 64 || home.x > left + 320) {
                    continue;
                }
                b = {home.x * unit, home.y * unit, home.x > player.column() ? -unit : unit};
                f.phase = F::Swim;
                continue;
            }
            moveJumper(f, left * unit, std::abs(scroll), surface);
        }
        ++f.age;
        if (b.column() < left - 96 || b.column() > left + 352) {
            f = {};
            f.timer = spiny ? 128 : 0;
            continue;
        }
        int radius = (spiny ? 16 : 4) * unit;
        bool defeated = false;
        for (auto it = shots.begin(); it != shots.end(); ++it) {
            if (std::abs(it->x - b.x) < radius + 4 * unit && std::abs(it->y - b.y) < radius + 4 * unit) {
                shots.erase(it);
                defeated = true;
                break;
            }
        }
        if (!defeated && std::abs(player.x - b.x) < radius + 6 * unit && player.y >= b.y - radius &&
            player.y - height() < b.y + radius) {
            if (star) {
                advanceChain(starChainCount);
                defeated = true;
            } else if (!spiny && f.phase == F::Jump && (diving || (before.y <= b.y && player.vy >= 0))) {
                bounceFromEnemy();
                pound = {};
                scoreStomp();
                defeated = true;
            } else if (hitHazard()) {
                return;
            }
        }
        if (defeated) {
            f = {};
            f.phase = spiny ? F::Waiting : F::Gone;
            f.timer = spiny ? 255 : 0;
        }
    }
}

void Stage::advanceSkipper(const Body &before, bool diving) {
    auto &s = skipper;
    auto &room = *course->skipperArena;
    auto &p = player;
    if (s.phase == S::Approach) {
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.grounded && p.x >= room.trigger * unit) {
            s.start(S::Intro);
            p.vx = 0;
            facing = 1;
            jumpChain = 0;
        }
        return;
    }
    cameraX = room.left;
    int left = room.left * unit;
    int floor = room.marker.y * unit;
    int water = waterLevel() * unit;
    auto t = ++s.frame;
    auto &body = s.fish[S::boss].body;
    if (s.phase == S::Defeat) {
        if (t >= 132) {
            body.y += body.vy;
            body.vy = std::min(4 * unit, body.vy + 0x300);
            if (body.y > water) {
                s.key = {body.x, body.y, (room.marker.x * unit - body.x) / 40, body.y};
                s.start(S::Key);
            }
        }
        return;
    }
    if (s.phase == S::Key) {
        dropKey(s.key, t, floor);
        // KoopaKey enables its collider only after the forty-tick path.
        if (t >= 40 && std::abs(before.x - s.key.x) <= 15 * unit && before.y > s.key.y - 36 * unit &&
            before.y - height() < s.key.y) {
            s.start(S::Victory);
            p = {before.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    if (s.immune) {
        --s.immune;
    }
    if (s.created < S::boss) {
        if (s.spawnTimer) {
            --s.spawnTimer;
        } else {
            spawnSwimmer(s, s.created++, room.home);
            s.spawnTimer = 80;
        }
    }
    for (unsigned j = 0; j < 4; ++j) {
        unsigned i = (j + 3) & 3;
        moveSwimmer(s, i, left, floor, water, p.x);
        auto &f = s.fish[i];
        auto &b = f.body;
        bool boss = i == S::boss;
        if (f.state == Swimmer::Waiting || f.state == Swimmer::Gone || (boss && s.immune)) {
            continue;
        }
        int x = b.x, y = b.y;
        int w = (boss ? 16 : 4) * unit, h = (boss ? 10 : 4) * unit;
        if (boss) {
            auto [clip, frame] = s.pose();
            auto offset = room.clips[clip][frame];
            auto [cosine, sine] = fixedTurn(f.yaw);
            x +=
                f.direction() * 4 * unit + int((std::int64_t(offset.x) * cosine + std::int64_t(offset.z) * sine) >> 12);
            y += offset.y;
        }
        unsigned damage = 0;
        for (auto it = shots.begin(); it != shots.end(); ++it) {
            if (std::abs(it->x - x) < w + 4 * unit && std::abs(it->y - y) < h + 4 * unit) {
                shots.erase(it);
                damage = 10;
                break;
            }
        }
        if (!damage && std::abs(p.x - x) < w + 6 * unit && p.y >= y - h && p.y - height() < y + h) {
            if (f.state == Swimmer::Jump && (diving || (before.y <= y - h + 4 * unit && p.vy >= 0))) {
                damage = diving ? 60 : 30;
                bounceFromEnemy();
                if (diving) {
                    pound = {};
                    p.vy = -0x4480;
                    p.vx = f.direction() * (s.damage + damage >= 90 ? -0x1800 : 0x3000);
                } else {
                    ++stomps;
                }
            } else if (!star && hitHazard()) {
                return;
            }
        }
        if (!damage) {
            continue;
        }
        if (!boss) {
            s.release(i);
            f.state = Swimmer::Gone;
        } else {
            s.damage += damage;
            s.immune = damage == 10 ? 4 : 80;
            if (s.damage >= 90) {
                s.start(S::Defeat);
                b.vx = b.vy = 0;
                return;
            }
        }
    }
}

Controls Controls::jumpingFish(unsigned tick) {
    // Swim under the island for the second Star Coin. Enter the overhead
    // pipe and step off the landing to reach the last coin from below.
    static constexpr Run inputs[] = {{56, 1, true},
                                     {8, 1},
                                     {16, 1, true},
                                     {40, 1},
                                     {200, 1, true},
                                     {8, 0},
                                     {16, 0, true},
                                     {80, 1},
                                     {8, -1, true},
                                     {48, 1},
                                     {8, 1, true},
                                     {8, 1},
                                     {40, 1, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {8, -1},
                                     {32, 1, true},
                                     {8, -1},
                                     {8, 1, true},
                                     {32, 1},
                                     {8, 1, true},
                                     {32, 1},
                                     {176, 1, true},
                                     {8, 1},
                                     {48, 1, true},
                                     {8, 1},
                                     {188, 1, true},
                                     {18, 0, true},
                                     {6, 1},
                                     {18, 1, true},
                                     {30, 1},
                                     {6, 1, true},
                                     {6, 1},
                                     {72, 1, true},
                                     {12, -1},
                                     {12, 1, true},
                                     {6, 1},
                                     {12, 1, true},
                                     {6, 1},
                                     {66, 1, true},
                                     {6, -1},
                                     {6, -1, true},
                                     {6, -1},
                                     {48, 1, true},
                                     {6, -1},
                                     {24, 0, true},
                                     {6, 1},
                                     {18, 1, true},
                                     {6, 1},
                                     {36, 1, true},
                                     {6, 1},
                                     {18, 1, true},
                                     {14, 0, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {8, 1},
                                     {8, -1},
                                     {16, 1, true},
                                     {16, 1},
                                     {64, 1, true},
                                     {48, 1},
                                     {64, 1, true},
                                     {32, 1},
                                     {192, 1, true},
                                     {12, -1, false, -1},
                                     {132, 1, true, -1},
                                     {12, 1, false, -1},
                                     {142, 0},
                                     {16, 1},
                                     {8, -1, true},
                                     {8, 1},
                                     {24, -1},
                                     {4, 0},
                                     {48, 1},
                                     {6, 1, true},
                                     {6, 1},
                                     {48, 1, true},
                                     {6, -1},
                                     {6, 0, true},
                                     {12, -1, true},
                                     {18, 1},
                                     {6, 1, true},
                                     {18, 1},
                                     {528, 1, true},
                                     {1, 1}};
    return sprint<inputs>(tick);
}
} // namespace native
