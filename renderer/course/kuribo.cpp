// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cmath>

namespace native {
namespace {
constexpr int unit = Body::unit;
using K = Kuribo;
// KoopaJrDemo signals Kuribo. MoveToHome walks 72 pixels at half
// speed, holds for 30 ticks, then plays scale_up at half rate.
constexpr unsigned signal = 209, reachHome = signal + 144, grow = reachHome + 30;
constexpr unsigned release = 64, shrink = release + 128;
constexpr int fullScale = Course::KuriboArena::fullScale;
} // namespace

int Kuribo::scale() const {
    if (phase == Approach) {
        return unit;
    }
    if (phase == Intro) {
        return std::min(fullScale, unit + std::max(0, int(frame) - int(grow)) * 0x400);
    }
    if (phase == Defeat) {
        return std::max(0, fullScale - std::max(0, int(frame) - int(shrink)) * 0x200);
    }
    return fullScale;
}

unsigned Kuribo::clip() const {
    switch (phase) {
        case Approach:
            return 3;
        case Intro:
            return frame >= grow ? 4 : frame >= signal && frame < reachHome ? 0 : 3;
        case Carry:
            return 1;
        case Throw:
            return 2;
        case Defeat:
            return frame < release ? 1 : 5;
        default:
            return 0;
    }
}

unsigned Kuribo::pose() const {
    unsigned index = clip(), t = frame;
    if (phase == Intro) {
        if (t >= grow) {
            t -= grow;
        } else if (t >= reachHome) {
            t -= reachHome;
        } else if (t >= signal) {
            t -= signal;
        }
    } else if (phase == Defeat && t >= release) {
        t -= release;
    }
    if (index == 0) {
        return t * (3 + damage / 90) / 4 % frames[index];
    }
    if (index == 3) {
        return t / 2 % frames[index];
    }
    return std::min(t / 2, frames[index] - 1);
}

void Stage::kuriboSequence() {
    auto &s = kuribo;
    auto &room = *course->kuriboArena;
    unsigned t = ++s.frame;
    if (s.phase == K::Victory) {
        castleVictory(s.key, t, room.right - 256, room.marker);
        return;
    }
    ++ticks;
    auto &p = player;
    if (s.phase == K::Intro) {
        // The wider room tracks the player at native 4:3. Close the
        // two corridor mouths at their actual edges, not the view edge.
        int target = std::clamp((p.column() + s.body.column()) / 2 - 128, room.left, room.right - 256);
        cameraX += std::clamp(target - cameraX, -4, 4);
        if (t >= 185 && t <= 209 && (t - 185) % 8 == 0) {
            int y = (room.marker.y - 16 * int(1 + (t - 185) / 8)) * unit;
            replace((room.left - 16) * unit, y, 0x66);
            replace(room.right * unit, y, 0x66);
        }
        if (t > signal && t <= reachHome) {
            s.body.x -= 0x800;
        }
        if (t >= grow + 2 * K::frames[4]) {
            s.start(K::Walk);
        }
        return;
    }
    if (s.phase == K::Carry) {
        // AdvanceHurtCarryPlayer holds the rider through the damage
        // clip. AdvanceHurtThrowPlayerAway releases toward the nearer side.
        p.y = s.body.y + room.carry[s.pose()].y;
        cameraY = std::max(cameraY, p.row() - 168);
        if (t >= 2 * K::frames[1]) {
            s.start(K::Throw);
            p.y = s.stomperY;
            bounceFromEnemy();
            p.vx = (p.x < s.body.x ? -1 : 1) * 0x6000;
            p.vy = -0x3800;
        }
        return;
    }
    if (t < release) {
        p.y = s.body.y + room.carry[s.pose()].y;
    } else {
        if (t == release) {
            p.vy = -0x3800;
        }
        p.vy = std::min(p.vy + 0x580, 4 * unit);
        p.y = std::min(room.marker.y * unit, p.y + p.vy);
        if (!s.scale()) {
            s.key = {s.body.x, s.body.y - 16 * unit};
            s.key.vx = (room.marker.x * unit - s.key.x) / 40;
            s.key.vy = s.key.y;
            s.switchTicks = 0;
            firstHeight = lastHeight = 0;
            s.start(K::Key);
        }
    }
    // Follow the rider down as the boss shrinks below the jump apex.
    cameraY = std::max(cameraY, p.row() - 160);
}

void Stage::advanceKuribo(const Body &before, bool diving) {
    auto &s = kuribo;
    auto &room = *course->kuriboArena;
    auto &p = player;
    unsigned t = ++s.frame;
    if (s.phase == K::Approach) {
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.grounded && p.x >= room.trigger * unit) {
            s.start(K::Intro);
            p.vx = 0;
            facing = 1;
            jumpChain = 0;
        }
        return;
    }
    p.x = std::clamp(p.x, (room.left + 8) * unit, (room.right - 8) * unit);
    // Keep the player in the middle half of the viewport while
    // bringing the boss (or the dropped key) into view.
    int focus = s.phase == K::Key ? room.marker.x : s.body.column();
    int center = p.column() + std::clamp((focus - p.column()) / 2, -64, 64);
    cameraX = std::clamp(center - 128, room.left, room.right - 256);
    if (s.phase == K::Key) {
        int floor = room.marker.y * unit;
        dropKey(s.key, t, floor);
        if (t >= 40 && std::abs(before.x - s.key.x) <= 15 * unit && before.y > s.key.y - 36 * unit &&
            before.y - height() < s.key.y) {
            s.start(K::Victory);
            p = {before.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    // A repeatable switch (flag 50) brings both plain lifts into play.
    int button = (room.button.y - 32) * unit;
    if (s.switchTicks) {
        if (!--s.switchTicks) {
            for (size_t i = 0; i < heightMushrooms.size(); ++i) {
                auto &m = heightMushrooms[i];
                m = RideHeightMushroom(course->heightMushrooms[i]);
                m.halfWidth = 8 * unit;
            }
            firstHeight = lastHeight = 0;
        }
    } else if (std::abs(p.x - room.button.x * unit) <= 16 * unit && before.y <= button + unit && p.y >= button &&
               p.vy >= 0) {
        s.switchTicks = 540;
    }
    if (s.squash) {
        --s.squash;
    }
    if (s.phase == K::Throw) {
        if (t >= 2 * K::frames[2]) {
            s.facing = -s.facing;
            s.start(K::Turn);
        }
        return;
    }
    if (s.phase == K::Turn) {
        if (t >= 48) {
            s.start(K::Walk);
        }
    } else {
        // AdvanceMoveInFacing selects 0xc00, 0x1000 or 0x1400.
        int left = (room.left + 48) * unit, right = (room.right - 48) * unit;
        s.body.x += s.facing * (0xc00 + 0x400 * int(s.damage / 90));
        if (s.body.x <= left || s.body.x >= right) {
            s.body.x = std::clamp(s.body.x, left, right);
            s.facing = -s.facing;
            s.start(K::Turn);
        }
    }
    // Three connected rider lines. Ordinary jumps bounce without
    // damage. Each successful ground pound adds 0x5a toward 0x10e.
    auto anchor = room.walk[s.pose()];
    int dx = std::abs(p.x - s.body.x - s.facing * anchor.x);
    if (dx > 54 * unit) {
        return;
    }
    int top = s.body.y + anchor.y - 40 * unit + std::max(0, dx - 16 * unit) * 60 / 32;
    if (dx <= 48 * unit && p.vy >= 0 && before.y <= top + 5 * unit && p.y >= top) {
        p.y = top;
        pound = {};
        if (diving) {
            s.stomperY = p.y;
            s.damage += 90;
            s.squash = 0;
            p.vx = p.vy = 0;
            p.grounded = false;
            s.start(s.damage >= 270 ? K::Defeat : K::Carry);
        } else {
            bounceFromEnemy();
            p.vx = 0;
            p.vy = -0x6000;
            s.squash = 32;
        }
    } else if (!s.squash && p.y > top + 5 * unit && (dx <= 38 * unit || p.y - height() < s.body.y - 44 * unit)) {
        hitHazard();
    }
}
} // namespace native
