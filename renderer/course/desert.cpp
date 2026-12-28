// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
using L = Course::Lift;

// Integrate the signed quarter-pixel steps analytically. Segment zero
// starts at frame eight, and the phase advances by four per joint.
int sway(unsigned age, int segment) {
    auto triangle = [](unsigned f) {
        int t = f & 31;
        return t < 16 ? t : 30 - t;
    };
    unsigned start = 8 + 4 * segment;
    return triangle(start + age) - triangle(start);
}
} // namespace

int MovingLift::left() const {
    return origin.x * unit + (origin.axis == L::Horizontal ? origin.direction * offset : 0);
}

int MovingLift::top(int index) const {
    if (origin.axis == L::Stream) {
        return origin.y * unit + origin.direction * (offset + (index * origin.range - 16) * unit);
    }
    return origin.y * unit + (origin.axis == L::Vertical ? origin.direction * offset : 0);
}

// The moving quads accelerate away from either end, with a minimum
// speed of 1/8 pixel. At a reversal the horizontal carry is zero.
int MovingLift::advance() {
    int distance = origin.range * unit;
    if (origin.axis == L::Stream) {
        offset += origin.speed;
        if (offset >= distance) {
            offset = 0;
        }
        return 0;
    }
    int step = std::min({(offset >> 4) + 0x200, ((distance - offset) >> 4) + 0x200, origin.speed});
    if (returning) {
        step = -step;
    }
    offset += step;
    if (offset >= distance || offset <= 0) {
        offset = std::clamp(offset, 0, distance);
        returning = !returning;
        return 0;
    }
    return origin.axis == L::Horizontal ? origin.direction * step : 0;
}

void ToggleBlock::advance() {
    if (!velocity && !offset) {
        return;
    }
    velocity = std::max(-2 * unit, velocity - (down ? 0x480 : 0x400));
    offset += velocity;
    int step = down ? 0xe0 : 0x80;
    scale = std::clamp(scale + (velocity > 0 ? step : -step), unit, 0x1480);
    if (offset <= 0) {
        offset = velocity = 0;
        scale = unit;
    }
}

void Stage::advanceWheels(int viewX, int viewY, int oldY) {
    auto &p = player;
    for (auto &w : wheels) {
        auto [x, y, step] = w.hub;
        if (!w.active) {
            if (x > viewX - 192 && x <= viewX + 448 && y > viewY - 160 && y <= viewY + 352) {
                w = {w.hub, true};
            }
            continue;
        }
        // IsBoundsOutsideViewPadded skips horizontal culling in the
        // tower (BG3 index 0x27). The opposite wheel keeps rotating
        // while the player crosses the room. Vertical padding is 256
        // pixels on each side of a 256px actor.
        if (y < viewY - 384 || y > viewY + 192 + 384) {
            w.active = false;
            continue;
        }
        auto previous = w;
        w.angle += step;
        w.turn = fixedTurn(w.angle);
        if (riding || p.vy < 0 || std::abs(x * unit - p.x) > 148 * unit || std::abs(y * unit - p.y) > 112 * unit) {
            continue;
        }
        // Probe the previous position before carrying a landing through
        // the current step. Each platform has a 96px one-way surface.
        for (unsigned arm = 0; arm < 4; ++arm) {
            auto [left, top] = previous.offset(arm);
            int surface = (y - 8) * unit + top;
            if (std::abs(p.x - (x * unit + left)) > 52 * unit || oldY > surface + unit || p.y < surface - unit) {
                continue;
            }
            auto [nx, ny] = w.offset(arm);
            p.x += nx - left;
            p.y = (y - 8) * unit + ny;
            p.vy = 2 * unit;
            p.grounded = riding = true;
            boardAngle = groundTimer = 0;
            break;
        }
    }
}

void Stage::advanceLifts(int viewX, int oldY) {
    for (auto &lift : lifts) {
        auto &a = lift.origin;
        // Horizontal actors have a wider spawn box to include their path.
        int margin = a.axis == L::Horizontal ? 304 : 48;
        if (a.x > viewX + 256 + margin || a.x + a.width < viewX - margin) {
            lift.active = false;
            continue;
        }
        if (!lift.active) {
            lift.active = true;
            lift.returning = false;
            lift.offset = lift.carry = 0;
        } else {
            lift.carry = lift.advance();
        }
    }
    if (!riding && landOnLift(player, oldY, true)) {
        riding = true;
        boardAngle = 0;
        groundTimer = 0;
    }
}

bool Stage::landOnLift(Body &b, int oldY, bool controlled) {
    if (b.vy < 0) {
        return false;
    }
    int reach = controlled ? 4 * unit : 0;
    for (const auto &lift : lifts) {
        if (!lift.active) {
            continue;
        }
        // A solid tile supporting a walking enemy takes precedence
        // over a horizontal line passing through the same surface.
        if (!controlled && b.grounded && lift.origin.axis == L::Horizontal) {
            continue;
        }
        int x = b.x - lift.left();
        if (x < -reach || x > lift.origin.width * unit + reach) {
            continue;
        }
        for (int j = 0; j < lift.count(); ++j) {
            int top = lift.top(j);
            // A grounded step can catch a moving platform up to half
            // a tile above the floor. Falling bodies must cross the line.
            int overlap = controlled && b.grounded && lift.origin.axis == L::Vertical ? 8 * unit : unit;
            if (oldY <= top + overlap && b.y >= top - (controlled ? unit : lift.origin.speed)) {
                b.x += lift.carry;
                b.y = top;
                b.vy = controlled ? 2 * unit : 0;
                b.grounded = true;
                return true;
            }
        }
    }
    return false;
}

int SpikedEnemy::segmentX(int i) const {
    return body.x + (origin.segments == 1 ? 0 : sway(age, i) * 0x400);
}
int SpikedEnemy::segmentY(int i) const {
    return body.y - (origin.segments == 1 ? 6 : (origin.segments - 1 - i) * 16 + 8) * unit;
}
int SpikedEnemy::turn(int i) const {
    int angle = sway(age, i) * 0x2a0;
    return i ? angle : angle / 2 + facing;
}

void Stage::advanceSpiked(int viewX, int halfWidth, int halfHeight) {
    for (auto &enemy : spiked) {
        const auto &a = enemy.origin;
        auto &b = enemy.body;
        if (enemy.defeated) {
            continue;
        }
        if (!enemy.active) {
            if (a.x - 8 > viewX + 304 || a.x < viewX - 48) {
                continue;
            }
            constexpr int speed[]{0, 0x800, 0x700, 0x600, 0x500, 0x400, 0x300, 0x200, 0x100, 0x80};
            int vx = speed[a.segments];
            b = {a.x * unit, a.y * unit, player.x < a.x * unit ? -vx : vx};
            enemy.active = true;
            enemy.age = enemy.facing = 0;
            continue;
        }
        if (b.column() < viewX - 96 || b.column() > viewX + 336 || b.row() > course->top + course->height + 48) {
            enemy.active = false;
            continue;
        }

        ++enemy.age;
        Body prev = b;
        if (a.segments == 1) {
            move(b, false, true);
        } else {
            walkPokey(b);
        }
        landOnLift(b, prev.y, false);
        if (!b.grounded) {
            b.vy = std::min(4 * unit, b.vy + 0x300);
            if (prev.grounded && a.segments > 1) {
                b.x = prev.x;
                b.y = prev.y;
                b.vx = -prev.vx;
            }
        }
        int target = player.x < b.x ? -0x1000 : 0x1000;
        enemy.facing += std::clamp(target - enemy.facing, -0x100, 0x100);
        // Sway never exceeds four pixels. Avoid per-segment tests
        // until the player can actually overlap the moving stack.
        if (std::abs(player.x - b.x) >= 18 * unit || player.y <= b.y - a.segments * 16 * unit ||
            player.y - height() >= b.y) {
            continue;
        }
        for (int i = 0; i < a.segments; ++i) {
            bool head = i == 0 && a.segments > 1;
            int y = enemy.segmentY(i), half = (head ? 4 : 6) * unit;
            if (std::abs(player.x - enemy.segmentX(i)) >= halfWidth + (head ? 4 : 8) * unit || player.y <= y - half ||
                player.y - 2 * halfHeight >= y + half) {
                continue;
            }
            if (star) {
                enemy.defeated = true;
                enemy.active = false;
            } else if (hitHazard()) {
                return;
            }
            break;
        }
    }
}
} // namespace native
