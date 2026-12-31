// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
constexpr int fallAcceleration = 0x300;
constexpr int walkSpeed = 0x580;
constexpr int bridgeTiles = 14;
using B = CastleBoss;

// AdvanceRotateAndAccelerate caps the speed again on each tick near
// the far end of the bridge. Position remains in 20.12 fixed point.
void turn(CastleBoss &b, int right) {
    auto &a = b.body;
    a.vx = std::min(a.vx + 66, 0x1080);
    a.x += a.vx;
    if (a.x > right - 32 * unit) {
        a.vx = 0;
    }
}

// The vertical reference for KoopaNew is three pixels below the visible
// surface. Continue horizontal drag only until the first lava contact.
bool defeat(CastleBoss &b, int lava) {
    auto &a = b.body;
    int surface = (lava + 3) * unit;
    switch (b.fall) {
        case B::Drop:
            if (a.y <= surface) {
                a.vx -= std::clamp(a.vx, -0x80, 0x80);
            }
            a.vy += fallAcceleration;
            a.x += a.vx;
            a.y += a.vy;
            if (a.y > surface + 84 * unit) {
                b.fall = B::Submerged;
                b.wait = 21;
            }
            break;
        case B::Submerged:
        case B::Change:
            if (!--b.wait) {
                a.vx = 0;
                a.vy = -0x1100;
                b.fall = b.fall == B::Change ? B::Bones : B::Rise;
            }
            break;
        case B::Rise:
            a.y += a.vy;
            if (a.y < surface + 32 * unit) {
                b.fall = B::Cry;
                b.wait = 14;
            }
            break;
        case B::Cry:
            if (!--b.wait) {
                a.vy = 0xd00;
                b.fall = B::Sink;
            }
            break;
        case B::Sink:
            a.y += a.vy;
            if (a.y > surface + 84 * unit) {
                b.fall = B::Change;
                b.wait = 20;
            }
            break;
        case B::Bones:
            a.y += a.vy;
            if (a.y <= surface + 32 * unit) {
                a.vy = 0;
                b.fall = B::LastFall;
                b.wait = 100;
            }
            break;
        case B::LastFall:
            a.vy += 0x30;
            a.y += a.vy;
            if (!--b.wait) {
                b.fall = B::Gone;
                b.wait = 3;
            }
            break;
        case B::Gone:
            return !--b.wait;
    }
    return false;
}

// First variant of KoopaNew. Keep the ordinary walking encounter live
// even when the player waits on the bridge instead of taking the jump.
void patrol(CastleBoss &b, const Course::Bridge &room, const Body &player) {
    auto &a = b.body;
    int left = (room.boss.x - 86) * unit;
    int right = (room.boss.x + 24) * unit;
    ++b.frame;
    switch (b.phase) {
        case B::Throw: {
            // KoopaNew::AdvanceThrows runs the 35-frame throw clip at
            // 0xc00. At frame 24 the fifth ModelProjectile goes live.
            unsigned index = (b.frame - 1) / B::throwTicks;
            if (b.frame % B::throwTicks == 32 && index < b.bones.size()) {
                b.bones[index] = {{a.x + b.facing * 24 * unit, a.y - 55 * unit, -0x1c00, -0x4c00}, 1};
            }
            if (b.frame == 3 * B::throwTicks) {
                b.start(B::Walk);
            }
            break;
        }
        case B::Ready:
            if (b.frame == 44) {
                b.start(B::Walk);
            }
            break;
        case B::Walk:
            a.x += b.facing * (room.dry ? 0x840 : walkSpeed);
            if (a.x <= left || a.x >= right) {
                b.turning = false;
                b.start(B::Turn);
            } else if ((player.x - a.x) * b.facing < -30 * unit) {
                b.facing = -b.facing;
                b.turning = b.facing == 1;
                a.vx = 0;
                b.start(B::Turn);
            } else if (++b.steps == 83) {
                b.steps = 0;
                b.start(b.cycle++ % 2 ? B::Jump : B::Breathe);
            }
            break;
        case B::Turn:
            if (b.turning) {
                turn(b, right);
            }
            if (b.frame == (b.turning ? 62u : 45u)) {
                a.vx = 0;
                b.turning = false;
                b.facing = player.x < a.x ? -1 : 1;
                if (a.x <= left || a.x >= right) {
                    b.facing = a.x <= left ? 1 : -1;
                }
                b.start(B::Walk);
            }
            break;
        case B::Breathe:
            if (b.frame == 80) {
                b.flame = {a.x + b.facing * 50 * unit, a.y - 69 * unit, b.facing * 0x1400};
                b.fire = true;
            }
            if (b.frame == 112) {
                b.start(B::Walk);
            }
            break;
        case B::Jump:
            // gJumpAirFramePosByKind, gJumpSpeedXByDirection and
            // gJumpSpeedYByKind in ov013/koopa_new.cpp.
            if (b.frame == (room.dry ? 16u : 35u)) {
                a.vy = -0x6400;
            }
            if (b.frame >= (room.dry ? 16u : 35u)) {
                a.vy += fallAcceleration;
                a.x = std::clamp(a.x + b.facing * 0x800, left, right);
                a.y += a.vy;
                if (a.y >= room.floor * unit) {
                    a.y = room.floor * unit;
                    a.vy = 0;
                    b.start(B::Walk);
                }
            }
            break;
        default:
            break;
    }
    if (room.dry) {
        for (auto &bone : b.bones) {
            if (!bone.age) {
                continue;
            }
            auto &shot = bone.body;
            shot.vy = std::min(shot.vy + 0x300, 0x4800);
            shot.x += shot.vx;
            shot.y += shot.vy;
            ++bone.age;
            if (shot.row() > room.floor + 64 || shot.column() < room.trigger - 80) {
                bone.age = 0;
            }
        }
    }
    if (b.fire) {
        b.flame.x += b.flame.vx;
        if (std::abs(b.flame.x - a.x) > 320 * unit) {
            b.fire = false;
        }
    }
}
} // namespace

void Stage::advanceBridge(const Body &before) {
    const auto &room = *course->bridge;
    auto &b = castle;
    auto &p = player;
    const int right = room.button.x - 224;
    if (b.phase == B::Approach) {
        followHall(p.x, before.x, before.vx);
        // The camera leads farther into the arena as the corridor opens.
        int lead = std::clamp(((p.column() - (room.trigger - 312)) * 3 + 15) / 16, 0, 48);
        cameraX = std::min(cameraX + lead, right);
        // Stop a running jump at the entrance until the player lands.
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.x >= room.trigger * unit && p.grounded) {
            b.start(B::Intro);
            p.vx = 0;
            jumpChain = 0;
            cameraX = std::min(p.column() - 48, right);
        }
        return;
    }

    cameraX = std::clamp(p.column() - 48, room.trigger - 48, right);
    p.x = std::max(p.x, (room.trigger - 40) * unit);
    patrol(b, room, p);
    int button = room.button.x * unit;
    int surface = (room.button.y - 16) * unit;
    // TileClearSwitch uses a 16-pixel top face and separate side
    // contacts. Bumping the stem cannot activate the switch.
    if (before.y <= surface && p.y >= surface && p.vy >= 0 && std::abs(p.x - button) <= 12 * unit) {
        p.y = surface;
        p.vy = 2 * unit;
        p.vx = 0;
        p.grounded = true;
        pound = {};
        b.start(B::Collapse);
        b.fire = false;
        if (room.dry) {
            b.bones = {};
        }
        shots.clear();
        return;
    }
    if (p.y > surface + 4 * unit && p.x > button - 16 * unit) {
        p.x = button - 16 * unit;
        p.vx = std::min(0, p.vx);
    }

    const auto &a = b.body;
    int dx = (p.x - a.x) * b.facing;
    int dy = a.y - p.y;
    bool body = std::abs(dx) < 27 * unit && dy < 42 * unit && dy > -height();
    bool head = dx > 9 * unit && dx < 43 * unit && dy < 50 * unit && dy > 24 * unit - height();
    bool burn = b.fire && std::abs(p.x - b.flame.x) < 15 * unit &&
                std::abs(p.y - height() / 2 - b.flame.y) < height() / 2 + 7 * unit;
    if (room.dry) {
        for (auto &bone : b.bones) {
            if (bone.age && std::abs(p.x - bone.body.x) < 12 * unit &&
                std::abs(p.y - height() / 2 - bone.body.y) < height() / 2 + 6 * unit) {
                burn = true;
            }
        }
    }
    if ((body || head || burn) && !protection && !star && !exitProtection) {
        if (form == Form::Small) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = 127;
        }
    }
}

// These phases own the player. Use scene ticks for the choreography
// and keep the course countdown paused until the victory bonus.
void Stage::bridgeSequence() {
    const auto &room = *course->bridge;
    auto &b = castle;
    auto &a = b.body;
    auto &p = player;
    unsigned t = ++b.frame;
    // Landing and victory each hold the scene clock for three frames.
    unsigned pause = b.phase == B::Intro ? 380 : b.phase == B::Victory ? 11 : 0;
    // The exit fade holds the scenery while the player walks off.
    if ((!pause || t < pause || t >= pause + 3) && !(b.phase == B::Victory && t > 583)) {
        ++ticks;
    }
    if (b.phase == B::Intro) {
        if (t == 1) {
            p.x += 0x60;
            p.vy = 0x2580;
        }
        if (room.dry) {
            // The skeleton lands during bk_roar, then walks into
            // position during a single cycle of bk_walk.
            if (t > 282 && t <= 282 + B::dryIntro) {
                a.vy += fallAcceleration;
                a.y = std::min(room.floor * unit, a.y + a.vy);
                if (a.y == room.floor * unit) {
                    a.vy = 0;
                }
            } else if (t > 282 + B::dryIntro) {
                a.x -= 0x840;
                if (t == 282 + B::dryIntro + B::moveIn) {
                    b.start(B::Throw);
                }
            }
            return;
        }
        if (t > 282 && a.y < room.floor * unit) {
            a.vy += fallAcceleration;
            a.y += a.vy;
            if (a.y >= room.floor * unit) {
                a.vy = 0;
            }
        } else if (t > 282) {
            a.y = room.floor * unit;
        }
        if (t == 516) {
            b.start(B::Ready);
        }
        return;
    }

    if (b.phase == B::Collapse) {
        p.vy = std::min(p.vy + 0x580, 4 * unit);
        p.y = std::min(p.y + p.vy, room.button.y * unit);
        // TileClearSwitch waits ten ticks after the contact sequence,
        // then removes one tile every five ticks, starting on the right.
        if (t == 13 + b.clearedTiles * 5 && b.clearedTiles < bridgeTiles) {
            int x = room.button.x - 48 - 16 * int(b.clearedTiles++);
            replace(x * unit, room.floor * unit, 0);
        }
        // The event reaches the boss three ticks after switch contact.
        if (t < 3 && b.turning) {
            turn(b, (room.boss.x + 24) * unit);
        }
        if (t == 61) {
            // AdvanceDefeatFirstKind pushes the boss away from the player.
            a.vx = a.x < p.x ? -0x1400 : 0x1400;
            a.vy = -0x2c00;
        } else if (t > 61 && room.dry) {
            // AdvanceDefeatSecondKind has no lava or model swap. A
            // 150-tick fall and 60-tick hold precede the breakup.
            if (t <= 61 + B::dryFall) {
                a.vx -= std::clamp(a.vx, -0x80, 0x80);
                a.vy += fallAcceleration;
                a.x += a.vx;
                a.y += a.vy;
            }
            if (t == B::split + 11) {
                b.start(B::Victory);
                p.vx = p.vy = 0;
                facing = 1;
            }
        } else if (t > 61 && defeat(b, *course->lava)) {
            b.start(B::Victory);
            p.vx = p.vy = 0;
            facing = 1;
        }
        return;
    }

    // Walk off the switch, turn the time remaining into points and
    // leave through the far corridor. Keep the ordinary 4:3 camera.
    int x = room.button.x;
    if (t <= 16) {
        p.x += std::clamp((x + 4) * unit - p.x, -unit, unit);
    }
    if (t == 327 || t == 523) {
        p.vx = 2 * unit;
    } else if (p.vx) {
        p.vy = std::min(p.vy + 0x580, 4 * unit);
        p.x += p.vx;
        stride += p.vx;
        int floor = p.x < (x + 54) * unit ? room.button.y : room.floor + 16;
        p.y = std::min(p.y + p.vy, floor * unit);
        if (t == 372) {
            p.vx = p.vy = 0;
        } else if (t > 523 && p.x >= (x + 280) * unit) {
            p.x = (x + 280) * unit;
            goal.phase = Finish::Clear;
        }
    }
    cameraX = std::min(x + 64, x - 224 + std::min(int(t) * 2, 64) + std::max(0, int(t) - 318) * 3);
}
} // namespace native
