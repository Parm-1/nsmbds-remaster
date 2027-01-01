// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cmath>

namespace native {
namespace {
#include "castle.inc"
constexpr int unit = Body::unit;
using P = Petey;
} // namespace

void Petey::start(Phase next, unsigned animation, int rate) {
    phase = next;
    frame = position = 0;
    clip = animation;
    speed = rate;
}

// BossPackun::ResetChaseParams. Positions in the course use positive Y
// downwards, so the vertical velocities and accelerations change sign.
void Petey::takeOff() {
    int tier = liftTier = damage / 30;
    start(Lift, 4, 0xa00);
    position = 23 * unit;
    flapSpeed = speed;
    nextVy = -(tier + 1) * 0x200;
    body.vx = 0;
    body.vy = -0xa00 - tier * 0x200;
    timer = 90 - tier * 10;
    contact = false;
}

Course::PeteyArena::Frame Petey::anchors(const Course::PeteyArena &room) const {
    auto joints = room.clips[clip][pose()];
    auto [c, s] = fixedTurn(yaw);
    for (auto p : {&joints.collider, &joints.bounds}) {
        p->x = body.x + int((std::int64_t(p->x) * c + std::int64_t(p->z) * s) >> 12);
        p->y += body.y;
    }
    return joints;
}

void Petey::advance(const Course::PeteyArena &room, int playerX) {
    auto &b = body;
    int left = room.left * unit, right = left + 256 * unit, floor = room.home.y * unit;
    int tier = std::min(2u, damage / 30);
    int maxSpeed = 0x1000 + liftTier * 0x400;
    ++frame;
    if (immune) {
        --immune;
    }
    int length = room.lengths[clip] * unit;
    position += speed;
    bool end = position >= length;
    if (end) {
        bool loop = clip == 1 || clip == 4 || clip == 7 || clip == 12;
        position = loop ? position - length : length - 1;
    }
    auto turn = [&] {
        yawSpeed = std::min(0x400, yawSpeed + 0x80);
        yaw += std::clamp(facing * 0x2800 - yaw, -yawSpeed, yawSpeed);
    };
    int wall = facing > 0 ? right - b.x : b.x - left;
    switch (phase) {
        case Approach:
            break;
        case Intro:
            if (frame == 277) {
                clip = 8;
                position = 0;
            } else if (clip == 8 && end) {
                takeOff();
            }
            break;
        case Lift: {
            constexpr int drag[] = {0x5c, 0x3c, 0x2c};
            turn();
            b.vy = std::min(0x800, b.vy + drag[liftTier]);
            b.y += b.vy;
            // Each wing cycle accelerates the clip at frame 25 and adds
            // lift on wrap. The final cycle runs at full speed.
            int step = (liftTier + 1) * 0x200;
            if (speed < maxSpeed) {
                if (speed == flapSpeed && pose() == 25) {
                    speed = std::min(maxSpeed, speed + step);
                }
                if (speed == flapSpeed + step && pose() == 0) {
                    nextVy -= 0xa00;
                    b.vy = nextVy;
                    flapSpeed = speed;
                }
            }
            if (timer) {
                --timer;
            } else if (speed == maxSpeed) {
                phase = Rise;
            }
            break;
        }
        case Rise: {
            constexpr int thrust[] = {0x80, 0x200, 0x400};
            if (b.vy > -0x1800) {
                b.vy -= thrust[tier];
                b.y += b.vy;
            } else {
                passes = 1 + ((random.advance() >> 13) & 3);
                if (passes == 4) {
                    passes = 2;
                }
                counted = false;
                timer = 0;
                phase = Fly;
            }
            break;
        }
        case Fly: {
            speed = std::max(maxSpeed / 2, speed - 0x100);
            b.vy = timer < 26 ? 0x800 : -0x800;
            timer = (timer + 1) % 52;
            int accel = 0x100 + tier * 0x80;
            b.vx += std::clamp(TargetVelocityXByTierAndFacing[tier][facing < 0] - b.vx, -accel, accel);
            b.x += b.vx;
            b.y += b.vy;
            wall -= facing * b.vx;
            int distance = facing * ((playerX - b.x) >> 12);
            if (!counted && yaw == facing * 0x2800 && distance >= 32 && distance <= 80) {
                counted = true;
                if (!--passes) {
                    b.vx = LeapVelocityXByTierAndFacing[tier][facing < 0];
                    if (wall <= 48 * unit) {
                        b.vx >>= 1;
                    }
                    if (wall <= 32 * unit) {
                        b.vx >>= 2;
                    }
                    phase = Aim;
                    break;
                }
            }
            if (wall <= 56 * unit) {
                facing = -facing;
                yawSpeed = 0x40;
                counted = false;
            }
            turn();
            break;
        }
        case Aim:
            if (pose() >= 22 && pose() < 25) {
                start(WindUp, 0);
            } else {
                speed = std::min(0x2000, speed + 0x400);
            }
            break;
        case WindUp:
            if (end) {
                start(Fall, 1, 0x2000);
                contact = false;
            }
            break;
        case Fall:
            b.vy = std::min(0x8000, b.vy + 0xc00);
            b.y += b.vy;
            b.x += b.vx;
            if (frame > 5 && b.vy > 0 && b.y >= floor) {
                b.y = floor;
                b.vx = b.vy = 0;
                if (contact && damage < 90) {
                    start(Land, 5);
                } else {
                    start(Slam, 10);
                }
            }
            break;
        case Land:
            if (end) {
                start(Recover, 6, 0x1000);
            }
            break;
        case Recover:
            if (end) {
                takeOff();
            }
            break;
        case Slam:
            if (end && damage >= 90) {
                start(Defeat, 2);
            } else if (end) {
                start(Stunned, 12);
                timer = (3 - tier) * 180;
            }
            break;
        case Stunned:
            if (!--timer) {
                start(Wake, 3);
            }
            break;
        case Wake:
        case Hurt:
            if (end) {
                start(Stand, 11);
            }
            break;
        case Stand:
            if (end) {
                facing = playerX < b.x ? -1 : 1;
                if (tier < 2) {
                    takeOff();
                } else {
                    start(Crouch, 4);
                }
            }
            break;
        case Crouch:
            if (frame <= 6) {
                b.y += unit;
            } else if (frame > 11) {
                b.y -= 2 * unit;
            }
            if (frame == 14) {
                b.vy = -0x4800;
                b.vx = 0;
                contact = false;
                phase = Hop;
            }
            break;
        case Hop:
            turn();
            b.vy += 0x200;
            b.x += b.vx;
            b.y += b.vy;
            if (b.vy < 0 && b.vy > -0x3000 && pose() == 12) {
                position -= speed;
            }
            if (b.y >= floor && b.vy > 0) {
                b.y = floor;
                if (!b.vx) {
                    passes = 2 + ((random.advance() >> 12) & 1);
                    b.vx = facing * 0x1800;
                } else if (contact || !--passes) {
                    b.vx = b.vy = 0;
                    phase = Turn;
                    break;
                }
                contact = false;
                b.vy = -0x4800;
            } else if (wall <= 16 * unit && b.vx) {
                b.vx = -b.vx;
                facing = -facing;
                yawSpeed = 0x80;
            }
            break;
        case Turn:
            turn();
            if (pose() == 25) {
                if (facing * (playerX - b.x) < 0) {
                    facing = -facing;
                } else {
                    takeOff();
                }
            }
            break;
        case Defeat:
            if (clip == 2 && end) {
                start(Defeat, 13);
            } else if (clip == 13 && frame >= 34 * 2 + 80) {
                auto k = anchors(room).collider;
                k.x -= facing * 16 * unit;
                key = {k.x, k.y, (room.marker.x * unit - k.x) / 40, k.y};
                start(Key, 0);
            }
            break;
        default:
            break;
    }
}

void Stage::peteySequence() {
    auto &s = petey;
    auto &room = *course->peteyArena;
    if (s.phase == P::Victory) {
        castleVictory(s.key, ++s.frame, room.left, room.marker);
        return;
    }
    ++ticks;
    sealCastle(room, s.frame + 1);
    s.advance(room, player.x);
}

void Stage::advancePetey(const Body &before, bool diving) {
    auto &s = petey;
    auto &room = *course->peteyArena;
    auto &p = player;
    int left = room.left * unit, right = left + 256 * unit;
    if (s.phase == P::Approach) {
        s.advance(room, p.x);
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.grounded && p.x >= room.trigger * unit) {
            s.phase = P::Intro;
            s.frame = 0;
            p.vx = 0;
            facing = 1;
            jumpChain = 0;
        }
        return;
    }
    cameraX = room.left;
    cameraY = course->top + course->height - 192;
    if (s.phase == P::Key) {
        int floor = room.marker.y * unit;
        dropKey(s.key, ++s.frame, floor);
        if (s.frame >= 40 && std::abs(before.x - s.key.x) <= 15 * unit && before.y > s.key.y - 36 * unit &&
            before.y - height() < s.key.y) {
            s.start(P::Victory, 0);
            p = {before.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    s.advance(room, p.x);
    if (s.damage >= 90 || s.immune) {
        return;
    }
    auto [hit, bounds] = s.anchors(room);
    int w = 16 * unit, h = 18 * unit;
    if (s.exposed()) {
        h = 16 * unit;
        if (s.phase != P::Slam) {
            w = 44 * unit;
            hit.x -= 32 * unit * s.facing;
        }
    } else {
        hit.y -= 4 * unit;
    }
    unsigned damage = 0;
    for (auto it = shots.begin(); it != shots.end(); ++it) {
        if (std::abs(it->x - hit.x) < w + 4 * unit && std::abs(it->y - hit.y) < h + 4 * unit) {
            shots.erase(it);
            damage = 10;
            break;
        }
    }
    if (!damage && !s.contact && std::abs(p.x - hit.x) < w + 6 * unit && p.y >= hit.y - h &&
        p.y - height() < hit.y + h) {
        auto push = [&](int dir, int speed) {
            if ((dir < 0 && p.x <= left + 64 * unit) || (dir > 0 && p.x >= right - 64 * unit)) {
                dir = -dir;
            }
            p.vx = dir * speed;
        };
        if (!s.exposed()) {
            if (!star) {
                s.contact = true;
                push(p.x < bounds.x ? -1 : 1, 0x3000);
                hitHazard();
            }
            return;
        }
        if (!diving && (p.vy < 0 || before.y > hit.y - h + 4 * unit)) {
            p.vx = p.x < bounds.x ? -unit : unit;
            return;
        }
        // BossPackun returns a harmless jump for Mini without a dive.
        if (form == Form::Mini && !diving) {
            bounceFromEnemy();
            p.vy = -0x4480;
            return;
        }
        damage = diving && form != Form::Mini ? 60 : 30;
        if (!diving) {
            ++stomps;
        }
        bounceFromEnemy();
        pound = {};
        if (s.damage + damage >= 90) {
            p.vy = -0x2480;
            p.vx = -s.facing * 0x1800;
        } else {
            p.vy = -0x4480;
            push(diving ? s.facing : (p.x < bounds.x ? -1 : 1), 0x3000);
        }
    }
    if (damage) {
        s.damage += damage;
        s.immune = damage == 10 ? 4 : 80;
        if (s.damage >= 90) {
            // ReactToProjectile routes a lethal airborne hit through
            // AdvanceFallThenSlam before starting the defeat clip.
            s.body.vx = 0;
            if (s.clip == 4) {
                s.start(P::WindUp, 0);
            } else if (s.clip <= 1) {
                s.start(P::Fall, 1, 0x2000);
            } else if (s.phase == P::Stand) {
                s.start(P::Slam, 10);
            } else {
                s.start(P::Defeat, 2);
            }
        } else if (damage > 10) {
            s.start(P::Hurt, 2);
        }
    }
}
// The two replays use the same fight. Only the hall needs a different
// line for Super Mario's taller head and side probes.
Controls Controls::petey(unsigned t) {
    if (t < iceGateTicks) {
        return iceGate(t);
    }
    static constexpr Run arena[]{
        {100, 0, false, -1},
        {350, 1},
        {560, 0},
        {190, 1},
        {90, -1},
        {60, -1, true},
        {690, 0},
        {40, -1, true},
        {270, 0},
        {180, 1}, // slip under the last hop
        {475, 0},
        {145, -1},
        {70, 1},
        {60, 1, true},
        {220, 1},
        {50, -1}, // wait for the key to land
    };
    return sprint<arena>(t - iceGateTicks);
}
Controls Controls::peteyRun(unsigned t) {
    if (t < capsRunTicks) {
        return capsRun(t);
    }
    t -= capsRunTicks;
    static constexpr Run hall[]{
        {30, 1},
        {70, 1, true},
        {10, 1},
        {70, 1, true},
        {130, 1},
        {10, 1, true},
        {90, 1},
        {30, -1},
        {10, 1},
        {140, 1, true},
        {30, 1},
        {30, 1, true},
        {50, 1},
        {90, 1, true},
        {20, 0},
        {50, 1},
        {52, 1, true},
        {6, -1},
        // Duck under the conveyor before the large Dry Bones drops.
        {6, 0, true, 1},
        {6, 1, false, 1},
        {30, 0, false, 1},
        {66, 1, true},
        {6, 0},
        {48, 1, true, 1},
        {6, 1},
        {62, 1, true},
        {10, 1},
        {110, 1, true},
        {10, 1},
        {20, 0, true},
        {20, 1},
        {140, 1, true},
        {10, 1},
        {130, 1, true},
        {20, -1},
        {40, 0, true},
        {10, 1},
        {20, 1, true},
        {50, 1},
        {30, -1, true},
    };
    constexpr unsigned extra = peteyRunTicks - capsRunTicks - peteyTicks;
    return t < iceGateTicks + extra ? sprint<hall>(t) : petey(t - extra);
}
} // namespace native
