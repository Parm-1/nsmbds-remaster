// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include "types.h"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
#include "bob_omb.inc"
constexpr int unit = Body::unit;
} // namespace

void Stage::advanceBobOmbs(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    using Bomb = BobOmb;
    auto inRange = [&](int x) { return x >= view.x - 48 && x < view.x + 304; };
    // Check for spawns on tile crossings. Include the origin in the mask even
    // while a bomb is carried away from its original spawn point.
    int column = view.x >> 4;
    if (column != bombColumn) {
        bombColumn = column;
        unsigned bit = 1;
        for (auto at : course->bobOmbs) {
            if (!(activeBombs & bit) && inRange(at.x)) {
                bool left = player.x < at.x * unit;
                bobOmbs.push_back({{at.x * unit, at.y * unit}, bit, gFacingAngleY[left], left});
                activeBombs |= bit;
            }
            bit <<= 1;
        }
    }
    // GoombaOrBombheiCreator counts all active Bob-ombs, including
    // placed ones. An attempt at the limit still resets the timer.
    for (unsigned i = 0; i < course->bombPipes.size(); ++i) {
        auto [x, y] = course->bombPipes[i];
        if (!inRange(x)) {
            bombTimers[i] = 60;
            continue;
        }
        if (!course->terrain.cells[y / 16][x / 16] || --bombTimers[i]) {
            continue;
        }
        bombTimers[i] = pipeInterval;
        if (bobOmbs.size() < 8) {
            int centre = x * unit + gBombheiCreateOffsetXByFacing[1];
            int feet = y * unit - gBombheiCreateOffsetYByFacing[1];
            bool left = player.x < centre;
            bobOmbs.push_back(
                {{centre, feet, 0, -gStartVelocityYByKind[1]}, 0, gFacingAngleY[left], left, Bomb::Emerge, 0, 32});
        }
    }

    bool blastActive = false;
    std::erase_if(bobOmbs, [&](Bomb &b) {
        Body &p = b.body;
        auto remove = [&] {
            activeBombs &= ~b.origin;
            return true;
        };
        if (p.column() < view.x - 96 || p.column() > view.x + 352 || p.row() > course->top + course->height + 64) {
            return remove();
        }
        if (b.phase == Bomb::Flight) {
            // ReactiveObject::AdvanceDefeatedFlightState ignores terrain.
            p.vy = std::min(p.vy + 0x300, 4 * unit);
            p.x += p.vx;
            p.y += p.vy;
            ++b.timer;
            return false;
        }
        if (b.phase == Bomb::Blast) {
            // AdvanceExplodeAndBreakTiles starts the collider one update
            // after expiry. Each of the first nine steps tests two cells.
            if (b.timer < 9) {
                int x = (p.column() & ~15) + 8 + static_cast<s16>(gExplosionTileOffsets[b.timer]);
                int y = (p.row() & ~15) + 8 + static_cast<s16>(gExplosionTileOffsets[b.timer + 9]);
                for (int i = 0; i < 2; ++i, x += 16) {
                    if (x >= course->left && x < course->left + course->width && y >= course->top &&
                        y < course->top + course->height && (flags(x * unit, y * unit) & 0x1c0000)) {
                        replace(x * unit, y * unit, 0);
                    }
                }
            }
            if (!deathTicks && !transform && !star && std::abs(player.x - p.x) < halfWidth + 18 * unit &&
                std::abs(player.y - halfHeight - p.y) < halfHeight + 18 * unit) {
                hitHazard();
            }
            if (++b.timer == 16) {
                return remove();
            }
            blastActive = true;
            return false;
        }
        auto kick = [&](bool left) {
            b.left = left;
            b.yaw = gFacingAngleY[left];
            b.phase = Bomb::Kick;
            b.frame = 0;
            p.vx = gPushVelocityXByFacing[left];
            p.vy = -2 * unit;
            p.grounded = false;
            b.grace = 10;
        };
        if (b.grace) {
            --b.grace;
        }
        if (b.phase == Bomb::Held) {
            p = {player.x + facing * 12 * unit, player.y - halfHeight + 8 * unit};
            // Keep the held centre on this side of a solid tile, even
            // when the player presses against the wall before release.
            if (flags(p.x, p.y - 8 * unit) & 0x1d0000) {
                p.x = (p.x & -(16 * unit)) + (facing > 0 ? -6 : 22) * unit;
            }
            // SlotPlayer::TryStartCarryThrow unlinks a Bob-omb in
            // place when walking slowly on the ground. A moving throw
            // takes five frames and keeps half the forward velocity.
            if (!runHeld && !b.timer) {
                b.left = facing < 0;
                if (player.grounded && std::abs(player.vx) < unit) {
                    b.phase = Bomb::Kick;
                    p.vx = b.left ? -0x600 : 0x600;
                    p.y -= 2 * unit;
                    if (!(flags(p.x + facing * 6 * unit, p.y - 8 * unit) & 0x1d0000)) {
                        p.x += facing * 6 * unit;
                    }
                    b.frame = 0;
                    b.grace = 12;
                } else {
                    b.timer = 5;
                }
            } else if (b.timer && !--b.timer) {
                b.phase = Bomb::Kick;
                p.vx = gSlideVelocityXHighByFacing[b.left];
                if ((player.vx < 0) == b.left) {
                    p.vx += player.vx >> 1;
                }
                b.frame = 0;
                b.grace = 12;
            }
            b.yaw = gFacingAngleY[b.left];
        } else if (b.phase == Bomb::Emerge) {
            p.y += p.vy;
            if (!--b.timer) {
                b.phase = Bomb::Walk;
                p.vy = 0;
            }
        } else {
            if (b.phase == Bomb::Walk) {
                p.vx = gMoveVelocityXByFacing[b.left];
            }
            int vx = p.vx;
            p.vy = std::min(p.vy + 0x300, 4 * unit);
            move<Probes::CenterFoot>(p);
            if (b.phase == Bomb::Turn) {
                if (b.yaw == gFacingAngleY[b.left]) {
                    b.phase = Bomb::Walk;
                    b.frame = 0;
                } else {
                    b.yaw += gYawPerCallByFacing[b.left];
                }
            } else if (b.phase == Bomb::Walk && p.vx != vx) {
                b.left = !b.left;
                p.vx = 0;
                b.phase = Bomb::Turn;
                b.frame = 0;
            } else if (b.phase == Bomb::Kick) {
                if (p.vx != vx) {
                    b.left = !b.left;
                    b.yaw = gFacingAngleY[b.left];
                    p.vx = -vx;
                }
                if (p.grounded) {
                    p.vx -= std::clamp(p.vx, -0x300, 0x300);
                    if (!p.vx) {
                        b.phase = Bomb::Lit;
                    }
                }
            }
        }
        if (b.fuse && !--b.fuse) {
            b.phase = Bomb::Blast;
            b.timer = 0;
            p.y -= 8 * unit;
            return false;
        }
        b.frame = (b.frame + 1) % (b.phase == Bomb::Held ? 32 : b.fuse ? 20 : 40);
        if (deathTicks || transform || b.grace || b.phase == Bomb::Held ||
            std::abs(player.x - p.x) >= halfWidth + 8 * unit ||
            std::abs(player.y - halfHeight - (p.y - 8 * unit)) >= halfHeight + 8 * unit) {
            return false;
        }
        if (star) {
            advanceChain(starChainCount);
            return remove();
        }
        if (b.fuse) {
            if (runHeld && std::ranges::none_of(bobOmbs, [](const Bomb &other) { return other.phase == Bomb::Held; })) {
                b.phase = Bomb::Held;
                b.frame = b.timer = 0;
            } else {
                kick(player.x > p.x);
            }
        } else if (diving || (!player.grounded && player.vy >= 0 && player.y <= p.y - 8 * unit)) {
            scoreStomp();
            bounceFromEnemy();
            p.vx = p.vy = 0;
            b.yaw = gFacingAngleY[b.left];
            b.phase = Bomb::Lit;
            b.frame = 0;
            b.fuse = fuseFrames;
        } else {
            hitHazard();
        }
        return false;
    });
    // ResolveExplosionContact schedules ReactToEnemyContact. Sample the
    // surviving colliders after movement so spawn order cannot change the
    // first step of flight. Newly expired fuses have no collider yet.
    if (!blastActive || bobOmbs.size() < 2) {
        return;
    }
    for (const auto &blast : bobOmbs) {
        if (blast.phase != Bomb::Blast || !blast.timer) {
            continue;
        }
        for (auto &other : bobOmbs) {
            auto &p = other.body;
            constexpr int reach = (18 + 8) * unit;
            if (other.phase == Bomb::Blast || other.phase == Bomb::Flight ||
                std::abs(p.x - blast.body.x) >= reach || std::abs(p.y - 8 * unit - blast.body.y) >= reach) {
                continue;
            }
            other.phase = Bomb::Flight;
            other.left = p.x < blast.body.x;
            other.fuse = other.timer = other.grace = 0;
            p.vx = gSideVelocityX[other.left];
            p.vy = -0x3000;
            p.grounded = false;
            break;
        }
    }
}

// Togezo::AdvanceMoveAlongCeiling and StartSlideFromStriker. Only
// ceiling variants are placed here. The egg and ground walkers keep
// using the cloud and desert paths.
void Stage::advanceCeilingSpinies(int cameraX, int halfWidth, int halfHeight) {
    using Spiny = CeilingSpiny;
    constexpr unsigned wall = 0x1d0000;
    for (unsigned i = 0; i < ceilingSpinies.size(); ++i) {
        auto &s = ceilingSpinies[i];
        auto at = course->ceilingSpinies[i];
        auto &p = s.body;
        if (s.phase == Spiny::Gone) {
            continue;
        }
        if (s.phase == Spiny::Waiting) {
            if (at.x < cameraX - 48 || at.x >= cameraX + 304) {
                continue;
            }
            p = {at.x * unit, (at.y + 12) * unit};
            s.left = player.x < p.x;
            s.yaw = s.left ? 0x6000 : -0x6000;
            s.phase = Spiny::Walk;
        }
        if (p.column() < cameraX - 96 || p.column() > cameraX + 352 || p.row() > course->top + course->height + 64) {
            s = {};
            continue;
        }
        if (s.phase == Spiny::Walk || s.phase == Spiny::Turn) {
            s.frame = (s.frame + 3) % 58;
            int ceiling = p.y - 12 * unit - 1;
            if (!(flags(p.x, ceiling) & wall) || (s.phase == Spiny::Walk && std::abs(player.x - p.x) < 64 * unit)) {
                s.phase = Spiny::Drop;
                s.left = player.x < p.x;
                p.y += unit;
            } else if (s.phase == Spiny::Turn) {
                s.yaw = static_cast<s16>(s.yaw + gYawPerCallByParamBitAndFacing[0][s.left]);
                if (s.yaw == (s.left ? 0x6000 : -0x6000)) {
                    s.phase = Spiny::Walk;
                }
            } else {
                int x = p.x + gVelocityXByParamBitAndFacing[0][s.left];
                if (!(flags(x, ceiling) & wall) || (flags(x + (s.left ? -6 : 6) * unit, p.y - 6 * unit) & wall)) {
                    s.left = !s.left;
                    s.phase = Spiny::Turn;
                } else {
                    p.x = x;
                }
            }
        } else {
            p.vy = std::min(p.vy + 0x300, 0x4800);
            move<Probes::CenterFoot>(p);
            if (s.phase == Spiny::Drop && p.grounded) {
                s.phase = Spiny::Slide;
                p.vx = gSlideVelocityXByFacing[s.left];
            }
            if (p.vx) {
                s.left = p.vx < 0;
            }
            s.yaw = static_cast<s16>(s.yaw + gRotateYawPerCallByFacing[s.left]);
        }
        if (!deathTicks && !transform && std::abs(player.x - p.x) < halfWidth + 8 * unit &&
            std::abs(player.y - halfHeight - (p.y - 6 * unit)) < halfHeight + 6 * unit) {
            if (star) {
                advanceChain(starChainCount);
                s.phase = Spiny::Gone;
            } else {
                hitHazard();
            }
        }
    }
}
} // namespace native
