// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
#include "snail.inc"
constexpr int unit = Body::unit;
using S = Snailicorn;
int approach(int value, int target, int step) {
    return value + std::clamp(target - value, -step, step);
}
void enter(S &a, S::Phase phase, unsigned timer = 0) {
    a.phase = phase;
    if (phase == S::Patrol) {
        a.range = 144;
    }
    a.timer = timer;
    unsigned clip = phase == S::Slide ? 2u : phase == S::Turn ? 1u : 0u;
    if (a.clip != clip) {
        a.clip = clip;
        a.animation = 0;
    }
    if (phase == S::Aim || phase == S::Turn) {
        a.direction = -a.direction;
    }
    if (phase == S::Jump || phase == S::Recover) {
        a.body.vx = 0;
    }
}
} // namespace
void Stage::advanceSnails(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    for (size_t i = 0; i < snails.size(); ++i) {
        auto &a = snails[i];
        if (a.phase == S::Gone) {
            continue;
        }
        auto &b = a.body;
        if (a.phase == S::Dormant) {
            const auto &spawn = course->snails[i];
            if (std::abs(spawn.x - view.x - 128) > 192 || std::abs(spawn.y - view.y - 96) > 160) {
                continue;
            }
            b = {spawn.x * unit, spawn.y * unit};
            a.direction = player.x < b.x ? -1 : 1;
            a.yaw = a.direction * 0x2000;
            enter(a, S::Wait, 64);
        } else if (b.row() > view.y + 288 && !b.grounded) {
            // Do not recreate a knocked enemy in the same visible pit.
            a.phase = S::Gone;
            continue;
        } else if (std::abs(b.column() - view.x - 128) > 224 || std::abs(b.row() - view.y - 96) > 192) {
            a = {};
            continue;
        }
        int dx = player.x - b.x, dy = player.y - b.y;
        bool near = std::abs(dx) <= int(a.range) * unit;
        bool behind = dx * a.direction < 0;
        int accel = SpeedPerCallBySurfaceFlag[a.icy];
        if (a.delay) {
            --a.delay;
        }
        if (a.hold) {
            --a.hold;
        } else if (a.timer) {
            --a.timer;
        }
        switch (a.phase) {
            case S::Patrol: {
                int speed = MoveVelocityXByFacing[a.direction < 0];
                b.vx = a.icy ? approach(b.vx, speed, accel) : speed;
                break;
            }
            case S::Turn:
            case S::Aim:
                b.vx = a.icy ? approach(b.vx, 0, accel) : 0;
                a.yaw = approach(a.yaw, a.direction * 0x2000, 0x400);
                break;
            case S::Jump:
                if (b.grounded) {
                    b.vy = -0x2800;
                }
                break;
            case S::Charge:
                b.vx = approach(b.vx, AccelTargetXByFacing[a.direction < 0], accel);
                break;
            case S::Brake:
                b.vx = approach(b.vx, 0, a.icy ? 0x80 : accel);
                break;
            case S::Slide:
                // Friction decreases on successive ice frames, even after
                // sliding over an edge. A dive first waits for touchdown.
                if (!a.landingSpeed) {
                    if (a.icy) {
                        a.drag = std::max(0x80, a.drag - 0x80);
                    }
                    b.vx = approach(b.vx, 0, a.drag);
                }
                break;
            default:
                break;
        }
        auto old = b;
        b.vy = std::min(4 * unit, b.vy + 0x300);
        walkPokey(b);
        // Only a knocked-back Snailicorn can slide over the lip.
        if (a.phase != S::Slide && a.phase != S::Jump && old.grounded && old.vx && (!b.grounded || b.vx != old.vx)) {
            if (!a.delay) {
                a.delay = a.phase == S::Patrol ? 32 : b.vx != old.vx ? 109 : 32;
            }
            b = old;
            b.vx = 0;
            if (a.phase != S::Turn && a.phase != S::Aim) {
                enter(a, S::Turn);
            }
        }
        if (b.grounded) {
            a.icy = (flags(b.x, b.y) & 0xf000) == 0x1000;
        }
        unsigned rate = (a.phase == S::Patrol && a.icy) || a.phase == S::Jump || a.phase == S::Charge ? 2 : 1;
        a.animation = a.clip == 1 ? std::min(21u, a.animation + rate) : (a.animation + rate) % (a.clip ? 4 : 22);
        switch (a.phase) {
            case S::Wait:
                if (!a.timer && b.grounded) {
                    enter(a, S::Patrol);
                }
                break;
            case S::Patrol:
                if (!a.delay && near && std::abs(dy) < 31 * unit && player.grounded) {
                    enter(a, behind ? S::Aim : S::Jump);
                }
                break;
            case S::Turn:
            case S::Aim:
                if (a.yaw == a.direction * 0x2000) {
                    enter(a, a.phase == S::Aim ? S::Jump : S::Patrol);
                }
                break;
            case S::Jump:
                if (b.grounded) {
                    enter(a, S::Charge);
                }
                break;
            case S::Charge:
                if (behind || !near || std::abs(dy) > 80 * unit) {
                    enter(a, S::Brake);
                }
                break;
            case S::Brake:
                if (!b.vx) {
                    enter(a, S::Recover, 32);
                }
                break;
            case S::Recover:
                if (!a.timer) {
                    if (behind || a.resumeTurn) {
                        enter(a, S::Turn);
                    } else {
                        enter(a, near && std::abs(dy) <= 80 * unit ? S::Jump : S::Patrol);
                    }
                    a.resumeTurn = false;
                }
                break;
            case S::Slide:
                if (b.grounded) {
                    if (a.landingSpeed) {
                        b.vx = a.landingSpeed;
                        a.landingSpeed = 0;
                    } else if (!b.vx) {
                        enter(a, S::Recover, 32);
                    }
                }
                continue;
            default:
                break;
        }
        int cx = b.x - a.yaw + contact[0], cy = b.y - contact[1];
        int overlap = player.y - (cy - contact[3]);
        if (std::abs(player.x - cx) >= halfWidth + contact[2] || overlap <= 0 ||
            player.y - 2 * halfHeight >= cy + contact[3]) {
            continue;
        }
        if (star) {
            a.phase = S::Gone;
        } else if (diving || (!player.grounded && player.vy >= 0 && overlap <= 8 * unit)) {
            ++stomps;
            player.vx = 0;
            if (!diving) {
                bounceFromEnemy();
            }
            a.resumeTurn = a.phase == S::Turn;
            int speed = (diving ? 0x7000 : a.icy ? 0x5800 : 0x5000) * (player.x < b.x ? 1 : -1);
            a.drag = a.icy ? (diving ? 0x7a0 : 0x850) : 0x500;
            bool land = diving || a.phase == S::Jump;
            b.vx = land ? 0 : speed;
            a.landingSpeed = land ? speed : 0;
            enter(a, S::Slide);
        } else if (hitHazard()) {
            a.direction = player.x < b.x ? -1 : 1;
            a.yaw = a.direction * 0x2000;
            a.range = 192;
            a.hold = holdAfterHit;
            enter(a, S::Recover, 64);
            return;
        }
    }
}
} // namespace native
