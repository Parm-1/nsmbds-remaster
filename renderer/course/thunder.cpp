// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
using T = Thunder;
constexpr unsigned grown = T::signal + (unit + 23) / 24;
constexpr unsigned introBolt = grown + 64;
constexpr int span = 320;
constexpr int circleRadius = 16;
constexpr unsigned charge = 64, discharge = 15, repeat = charge + 32;
constexpr int speed[] = {0x3000, 0x2800, 0x3c00};
} // namespace

int Thunder::scale() const {
    if (phase == Approach) {
        return 0;
    }
    if (phase != Intro) {
        return unit;
    }
    return std::clamp((int(frame) - int(signal)) * 24, 0, unit);
}

bool Thunder::lightning() const {
    if (phase == Intro) {
        return frame >= introBolt && frame < introBolt + discharge;
    }
    return phase == Charge && frame >= charge && (frame - charge) % repeat < discharge;
}

unsigned Thunder::clip() const {
    switch (phase) {
        case Intro:
            return frame < grown ? 8 : frame < introBolt ? 4 : frame < introBolt + 28 ? 5 : 8;
        case Swoop:
            return 0;
        case Circle:
            return 1;
        case Charge:
            return lightning() ? 5 : 4;
        case Throw:
            return 3;
        case Hurt:
            return 2;
        case Defeat:
            return frame < 80 ? 6 : 7;
        default:
            return 8;
    }
}

unsigned Thunder::pose() const {
    unsigned i = clip(), t = frame;
    if (phase == Intro && t >= grown) {
        t -= t >= introBolt ? introBolt : grown;
    }
    if (phase == Charge && t >= charge) {
        t = (t - charge) % repeat;
    }
    if (phase == Defeat && t >= 80) {
        t -= 80;
    }
    return i == 0 || i == 8 ? (t / 2) % lengths[i] : std::min(t / 2, lengths[i] - 1);
}

void Thunder::nextAttack(int mid) {
    // ThunderJugem::StartNextAttack. The first tier loops after
    // three choices. Damage resets the index before selecting again.
    static constexpr Phase table[][4] = {
        {Circle, Circle, Charge, Circle}, {Circle, Throw, Circle, Throw}, {Circle, Charge, Circle, Throw}};
    unsigned tier = std::min(damage / 50, 2u);
    attack = (attack + 1) % (tier ? 4 : 3);
    start(table[tier][attack]);
    facing = body.x < mid ? 1 : -1;
    center = body.x + facing * circleRadius * unit;
    body.vx = body.vy = 0;
}

void Thunder::fly(int left, int right) {
    auto &b = body;
    int limit = phase == Throw ? 0x3000 : 0x2800;
    b.vx += std::clamp(facing * limit - b.vx, -0x100, 0x100);
    b.x += b.vx;
    if (b.x < left || b.x > right) {
        b.x = std::clamp(b.x, left, right);
        b.vx = 0;
        facing = -facing;
    }
}

void Stage::thunderSequence() {
    auto &s = thunder;
    const auto &room = *course->thunderArena;
    unsigned t = ++s.frame;
    if (s.phase == T::Victory) {
        castleVictory(s.key, t, room.left + span - 256, room.marker);
        return;
    }
    ++ticks;
    cameraY = course->top;
    int center = room.left + span / 2;
    cameraX += std::clamp(center - 128 - cameraX, -4, 4);
    if (t == T::signal) {
        for (int i = 1; i <= 11; ++i) {
            int y = (room.marker.y - 16 * i) * unit;
            replace((room.left - 16) * unit, y, 0x66);
            replace((room.left + span) * unit, y, 0x66);
        }
    }
    if (t >= T::signal) {
        // AdvanceIntroGrow reduces the sway and increases the scale
        // independently, both in fixed12.
        int age = int(t - T::signal);
        int amplitude = std::max(0, 0x20000 - age * 0x303);
        s.body.x = (center + 64) * unit + int((std::int64_t(amplitude) * fixedTurn(age * 0x400)[0]) >> 12);
        s.strike = s.body.x;
        if (t >= introBolt + 28 + 32) {
            s.start(T::Circle);
            s.center = s.body.x - circleRadius * unit;
        }
    }
}

void Stage::advanceThunder(const Body &before, bool diving) {
    const auto &room = *course->thunderArena;
    auto &s = thunder;
    auto &b = s.body;
    auto &p = player;
    unsigned t = ++s.frame;
    int floor = room.marker.y * unit;
    if (s.phase == T::Approach) {
        if (p.grounded && p.column() >= room.trigger && p.y == floor) {
            s.start(T::Intro);
            p.vx = 0;
            facing = 1;
            jumpChain = 0;
        }
        return;
    }
    int left = room.left * unit, right = left + span * unit, mid = (left + right) / 2;
    cameraY = course->top;
    if (s.phase == T::Key) {
        cameraX = std::clamp(p.column() - 112, room.left, room.left + span - 192);
        dropKey(s.key, t, floor);
        if (t >= 40 && std::abs(p.x - s.key.x) <= 15 * unit && p.y > s.key.y - 36 * unit && p.y - height() < s.key.y) {
            s.start(T::Victory);
            p = {p.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    p.x = std::clamp(p.x, left + 8 * unit, right - 8 * unit);
    cameraX = std::clamp(p.column() - 128, room.left, room.left + span - 256);
    int home = room.home.y * unit;
    int low = left + 24 * unit, high = right - 24 * unit;
    if (s.immune) {
        --s.immune;
    }
    int oldY = b.y;
    switch (s.phase) {
        case T::Circle: {
            int angle = (s.facing > 0 ? 0x8000 : 0) - int(t) * s.facing * 0x800;
            auto [c, sn] = fixedTurn(angle);
            b.x = s.center + circleRadius * c;
            b.y = home - circleRadius * sn;
            if (t == 32) {
                int x = p.column() - cameraX;
                bool across = (p.x < mid) != (b.x < mid);
                s.swoop = (x <= 48 || x >= 192) ? (across ? 2 : 1) : (across ? 0 : 1);
                s.target = s.facing * speed[s.swoop];
                b.vx = 0;
                b.vy = 0x3800;
                s.start(T::Swoop);
            }
            break;
        }
        case T::Swoop: {
            // AdvanceSwoop accelerates upward until it reaches the home
            // altitude. The shallower sweep has its own horizontal step.
            int step = s.swoop == 1 ? 0xa0 : b.vy < 0 ? 0xc0 : 0x100;
            b.vy = std::max(-0x2000, b.vy - 0x100);
            b.vx += std::clamp(s.target - b.vx, -step, step);
            b.y += b.vy;
            b.x += b.vx;
            if (b.vx == s.target) {
                s.target = (b.x < mid ? 1 : -1) * speed[s.swoop];
            }
            if (b.x < low || b.x > high) {
                b.x = std::clamp(b.x, low, high);
                b.vx = 0;
                s.target = (b.x < mid ? 1 : -1) * speed[s.swoop];
            }
            s.facing = b.vx < 0 ? -1 : 1;
            if (b.y <= home) {
                b.y = home;
                s.nextAttack(mid);
            }
            break;
        }
        case T::Charge: {
            unsigned count = s.damage ? 3 : 2;
            if (!s.lightning()) {
                s.fly(low, high);
            }
            if (t >= charge && (t - charge) % repeat == 0) {
                s.strike = b.x;
            }
            if (s.lightning() && p.y > b.y && std::abs(p.x - s.strike) < 14 * unit && !star) {
                hitHazard();
            }
            if (t == charge + repeat * (count - 1) + 64) {
                s.nextAttack(mid);
            }
            break;
        }
        case T::Throw:
            s.fly(low, high);
            if (t == 80) {
                s.shell = {b.x, b.y - 16 * unit, std::clamp((p.x - b.x) / 48, -3 * unit, 3 * unit), -3 * unit};
            }
            if (t == 2 * T::lengths[3]) {
                s.nextAttack(mid);
            }
            break;
        case T::Hurt:
            b.y = std::min(b.y + 2 * unit, floor - 16 * unit);
            if (t == 32) {
                s.start(T::Recover);
            }
            break;
        case T::Recover:
            b.y = std::max(home, b.y - 2 * unit);
            if (b.y == home) {
                s.immune = 16;
                s.nextAttack(mid);
            }
            break;
        case T::Defeat: {
            // Fall, rebound and wait for the 0x60-tick defeat countdown.
            int ground = floor - 8 * unit;
            b.vy = std::min(4 * unit, b.vy + 0x300);
            b.y += b.vy;
            b.x = std::clamp(b.x + b.vx, low, high);
            if (b.y >= ground) {
                b.y = ground;
                if (!s.target) {
                    b.vy = -6 * unit;
                    b.vx = (b.x < mid ? 2 : -2) * unit;
                } else {
                    b.vy = -b.vy * 7 / 8;
                    b.vx /= 2;
                }
                ++s.target;
            }
            if (t >= 176) {
                for (int i = 1; i <= 11; ++i) {
                    int y = floor - i * 16 * unit;
                    replace(left - 16 * unit, y, 0);
                    replace(right, y, 0);
                }
                s.key = {b.x, b.y - 8 * unit};
                s.key.vx = (room.marker.x * unit - b.x) / 40;
                s.key.vy = s.key.y;
                s.start(T::Key);
            }
            return;
        }
        default:
            return;
    }
    if (s.shell.x) {
        auto &ball = s.shell;
        ball.vy = std::min(ball.vy + 0x300, 4 * unit);
        ball.y += ball.vy;
        ball.x += ball.vx;
        if (ball.x <= left || ball.x >= right || ball.y > floor + 16 * unit) {
            ball = {};
        } else if (std::abs(p.x - ball.x) < 13 * unit && std::abs(p.y - height() / 2 - ball.y) < 14 * unit && !star) {
            hitHazard();
        }
    }
    if (s.phase == T::Hurt || s.phase == T::Recover || s.immune || transform || deathTicks) {
        return;
    }
    int dx = std::abs(p.x - b.x);
    if (dx > 20 * unit) {
        return;
    }
    int top = b.y - 16 * unit;
    if (p.vy >= 0 && before.y <= oldY - 12 * unit && p.y >= top) {
        p.y = top;
        pound = {};
        bounceFromEnemy();
        ++stomps;
        // Mixing either attack with a previous hit of the other
        // kind ends the battle immediately.
        if (s.damage && diving != s.pounded) {
            s.damage = 150;
        } else {
            s.damage += diving ? 75 : 50;
        }
        s.pounded = diving;
        s.attack = 0;
        b.vx = 0;
        if (s.damage >= 150) {
            s.start(T::Defeat);
            s.target = 0;
            b.vy = 3 * unit;
            s.shell = {};
        } else {
            s.start(T::Hurt);
        }
    } else if (p.y > top && p.y - height() < b.y + 4 * unit && !star) {
        hitHazard();
    }
}
} // namespace native
