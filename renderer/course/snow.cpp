// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <bit>
#include <algorithm>
#include <cmath>

namespace native {
namespace {
#include "snow.inc"
constexpr int unit = Body::unit;
using Branch = Snowfield::Branch;
using Spike = Snowfield::Spike;
int approachHeight(int height, int target, bool drawing) {
    int gap = target - height;
    if (!gap) {
        return height;
    }
    if (gap > 0) {
        int step = drawing ? std::min(0x1000, (gap >> 5) + 0x80) : std::max(0x200, gap >> 5);
        return std::min(target, height + step);
    }
    int step = drawing ? std::max(-0x1000, ((gap * 0x300 + 0x800) >> 12) - 0x80)
                       : std::clamp((gap * 0xc00 + 0x800) >> 12, -0x4000, -0x200);
    return std::max(target, height + step);
}
} // namespace

// SinkingSurface uses two independent profiles. Track only displaced
// columns, including the ones still returning after the rider jumps.
void Snowfield::Drift::update(unsigned spans, int segment, bool small, bool diving) {
    unsigned pending = changed;
    if (segment >= 0) {
        for (int j = segment - (small ? 1 : 2); j <= segment + 2; ++j) {
            if (j >= 3 && j < int(spans) - 1) {
                pending |= 1u << j;
            }
        }
    }
    changed = 0;
    while (pending) {
        unsigned i = std::countr_zero(pending);
        pending &= pending - 1;
        int offset = int(i) - segment;
        int top = full, visible = full;
        if (segment >= 0) {
            if (small && std::abs(offset) <= 1) {
                top = SurfaceTargetsPower0[offset + 1];
            }
            if (!small && std::abs(offset) <= 2) {
                top = SurfaceTargetsPowerOther[offset + 2];
            }
            if (offset == 0 || offset == 1) {
                visible = small ? DrawTargetsPower0[offset] : DrawTargetsPowerOther[offset];
            }
        }
        // ClampTargetsToSlope keeps the caps fixed and limits the
        // first and last depressions to ten pixels.
        int cap = full - int(std::min(i - 2, spans - 1 - i)) * 0xa000;
        floor[i] = diving && top != full ? top : approachHeight(floor[i], std::max(top, cap), false);
        draw[i] = diving && visible != full ? visible : approachHeight(draw[i], visible, true);
        if (floor[i] != full || draw[i] != full) {
            changed |= 1u << i;
        }
    }
}

int Snowfield::Drift::height(unsigned segment, int dx) const {
    return floor[segment] + int((std::int64_t(floor[segment + 1] - floor[segment]) * dx) >> 15);
}

void Snowfield::reset(const Course::Snowfield &at, bool checkpoint) {
    drifts.assign(at.drifts.size(), {});
    branches.assign(at.branches.size(), {});
    spikes.assign(at.spikes.size(), {});
    flying = {};
    growing = {};
    brothers.clear();
    if (at.hammerHere && at.hammerStarts[checkpoint]) {
        hammerStart = *at.hammerStarts[checkpoint];
        brothers.emplace_back();
    }
    balls.clear();
    balls.reserve(at.spikes.size());
    random = {};
    hammers.clear();
    if (!brothers.empty()) {
        hammers.reserve(3);
    }
    rider = -1;
    buried = 0;
    last = {};
    for (unsigned i = 0; i < branches.size(); ++i) {
        auto spawn = at.branches[i];
        branches[i].body = {(spawn.x + 23 * spawn.sign) * unit, (spawn.y - 5) * unit};
        branches[i].angle = spawn.sign * 0xc00;
    }
}

void Snowfield::control(Controls &input, bool grounded) {
    // AdvanceBuried counts new presses, not held keys.
    bool press = (input.direction && input.direction != last.direction) ||
                 (input.vertical && input.vertical != last.vertical) || (input.jump && !last.jump) ||
                 (input.run && !last.run);
    unsigned step = press ? 7 : 1;
    last = input;
    input = {};
    if (buried > step) {
        buried -= step;
    } else if (grounded) {
        buried = 0;
    }
}

// FlyingBlock::AdvanceWavePosition stores an unmodulated position. The
// animation counter is half speed, independent of the 128-tick sine.
void Snowfield::FlyingCoin::advance() {
    if (phase == Flight) {
        if (hold && !--hold) {
            body.vx = -body.vx;
            hold = WaveHoldTimerStartValues[2];
        }
        body.x += body.vx;
        body.y = base - 16 * fixedTurn(wave)[1];
        wave = (wave + 0x200) & 0xffff;
        ++animation;
    } else if (phase == Bump) {
        body.vy = std::min(0x2000, body.vy + 0x480);
        body.y += body.vy;
        if (body.y >= base) {
            body.y = base;
            body.vy = 0;
            phase = Used;
        }
    }
}

void Snowfield::FlyingCoin::strike(bool fromAbove) {
    base = body.y;
    body.vx = 0;
    body.vy = fromAbove ? 0 : -0x2000;
    phase = fromAbove ? Used : Bump;
}

// GrowingBlock::AdvanceBumpUp. The collision height grows from the
// bottom, while a separate impulse lifts the whole stack temporarily.
void Snowfield::Growing::strike() {
    if (!velocity && !offset) {
        level = std::min(3u, unsigned(height >> 16) + 1);
        velocity = 0x2800;
        hold = 0x100;
    }
}

void Snowfield::Growing::advance() {
    if (velocity || offset) {
        velocity = std::max(-0x2000, velocity - 0x400);
        offset += velocity;
        if (height != HeightLimits[3] || scale != unit) {
            scale = std::clamp(scale + (velocity > 0 ? 0xe0 : -0xe0), unit, 0x1480);
        }
        height = std::min(HeightLimits[level], height + 0x2000);
        if (offset <= 0) {
            velocity = offset = 0;
            scale = unit;
        }
    } else if (hold) {
        --hold;
    } else if (height) {
        height -= 0x2000;
    }
}

// HangingStrip::UpdateLengthScale, capped variant. With no lateral
// displacement the 31 point pairs are collinear. Only their spacing
// is needed for the endpoint, bounds and strip rendering.
void Stage::Strip::advance() {
    spacing += speed;
    if (spacing > target) {
        speed = (-speed * 3 + 2) >> 2;
        spacing = target;
    }
    speed += 0x20;
    if (delay && !--delay) {
        target -= 0x400;
    } else if (!delay && target < 0x4800) {
        target = std::max(Body::unit, target - 0x400);
    }
}

void Stage::advanceBlocks(const Body &before, int view, bool diving) {
    const auto &field = course->snow;
    auto &p = player;
    // Resolve crossings against the previous bounds. A rider follows
    // the moving top until jumping or walking off the edge.
    auto contact = [&](int x, int oldX, int top, int oldTop, int bottom, int oldBottom, bool &rider, bool flying) {
        bool wasRiding = rider;
        rider = false;
        int left = x - 14 * unit, right = x + (flying ? 12 : 14) * unit;
        if (wasRiding && p.vy >= 0) {
            p.x += x - oldX;
        }
        if (p.x <= left || p.x >= right) {
            return false;
        }
        if (!riding && p.vy >= 0 && (wasRiding || (before.y <= oldTop && p.y >= top))) {
            p.y = top;
            p.grounded = riding = rider = true;
            p.vy = 2 * unit;
            groundTimer = 0;
            return flying && diving;
        }
        if (p.vy < 0 && before.y - height() >= oldBottom && p.y - height() <= bottom) {
            p.y = bottom + height();
            p.vy = 0;
            return true;
        }
        if (p.y > top + 2 * unit && p.y - height() < bottom) {
            int prior = before.x + x - oldX;
            if (prior <= left || prior >= right) {
                p.x = prior <= left ? left : right;
                p.vx = 0;
            }
        }
        return false;
    };
    if (course->fingerTarget) {
        auto &f = snow.flying;
        auto &b = f.body;
        using Flying = Snowfield::FlyingCoin;
        if (f.phase == Flying::Waiting) {
            auto at = *course->fingerTarget;
            b = {at.x * unit, at.y * unit, -0xa00, 0};
            f.phase = Flying::Flight;
            f.hold = 0xc0;
        }
        if (f.phase == Flying::Flight) {
            // FlyingBlock with the finger target bit suppresses the
            // vertical wave. Selector one starts with half a period.
            if (!--f.hold) {
                f.hold = WaveHoldTimerStartValues[1];
                b.vx = -b.vx;
            }
            b.x += b.vx;
            if (p.vy < 0 && p.x > b.x - 14 * unit && p.x < b.x + 12 * unit && before.y - height() >= b.y &&
                p.y - height() <= b.y) {
                p.y = b.y + height();
                p.vy = 0;
                f.strike(true);
                if (course->fingerTarget->power) {
                    // FlyingBlock kind 1 maps to CONTENT_MUSHROOM. The
                    // player's current power selects the actual reward.
                    bool flower = form == Form::Super || form == Form::Shell || form == Form::Fire;
                    items.push_back({{b.x, b.y}, flower ? Reward::Flower : Reward::Mushroom, 16 * unit});
                } else {
                    auto &button = sandButtons.front();
                    button.revealed = true;
                    button.shift = b.x - course->fingerTarget->x * unit;
                }
            }
        } else {
            contact(b.x, b.x, b.y - 16 * unit, b.y - 16 * unit, b.y, b.y, f.rider, true);
        }
    }
    using Flying = Snowfield::FlyingCoin;
    auto stepBlock = [&](Flying &f) {
        auto &b = f.body;
        int x = b.x, y = b.y;
        f.advance();
        if (contact(b.x, x, b.y - 15 * unit, y - 15 * unit, b.y, y, f.rider, true) && f.phase == Flying::Flight) {
            f.strike(f.rider);
            items.push_back({{b.x, b.y - (f.rider ? 0 : 3 * unit), 0, -0x3000}, f.life ? Reward::Life : Reward::Coin, 0});
        }
    };
    if (course->flyingCoin) {
        auto &f = snow.flying;
        auto &b = f.body;
        auto at = *course->flyingCoin;
        if (f.phase == Flying::Waiting && at.x >= view - 24 && at.x <= view + 280 &&
            (!at.stationary || std::abs(at.y - (viewOrigin().y + 96)) <= 120)) {
            b = {at.x * unit, at.y * unit, at.stationary ? 0 : -0xa00, 0};
            f.base = b.y;
            f.hold = at.stationary ? 0 : WaveHoldTimerStartValues[2];
            f.phase = Flying::Flight;
        }
        // FlyingBlock has a 256-pixel horizontal end margin. Release
        // an unhit block once both it and its spawn have left the view.
        if (f.phase == Flying::Flight && b.column() < view - 256 && at.x < view - 24) {
            f = {};
        } else if (f.phase != Flying::Waiting) {
            stepBlock(f);
        }
    } else if (!course->flyingRow.empty()) {
        // Unlike the reversing blocks, these fly left continuously.
        // A struck block stops moving, so removal cannot assume X order.
        std::erase_if(flyingRow, [view](const Flying &f) { return f.body.column() < view - 256; });
        const auto &row = course->flyingRow;
        while (nextFlyingBlock < row.size() && row[nextFlyingBlock].x <= view + 280) {
            const auto &at = row[nextFlyingBlock++];
            auto &f = flyingRow.emplace_back();
            f.phase = Flying::Flight;
            f.body = {at.x * unit, at.y * unit, -0xa00, 0};
            f.base = f.body.y;
            f.life = at.life;
        }
        for (auto &f : flyingRow) {
            stepBlock(f);
        }
    }
    if (!strips.empty()) {
        bool visible = false;
        for (size_t i = 0; i < strips.size(); ++i) {
            auto &strip = strips[i];
            if (strip.target == unit) {
                continue;
            }
            auto at = course->stripBlocks[i];
            int x = at.x * unit, oldTop = at.y * unit + strip.length();
            strip.advance();
            if (strip.target == unit) {
                strip.rider = false;
                continue;
            }
            visible = true;
            int top = at.y * unit + strip.length();
            if (strip.broken) {
                continue;
            }
            if (at.star && strip.used && top != oldTop) {
                // UpdateContentOffsetAndPos keeps the Star attached to
                // the moving end until its 0x500-per-tick rise completes.
                for (auto &item : items) {
                    if (item.kind == Reward::Star && item.rise && item.body.x == x) {
                        item.body.y += top - oldTop;
                    }
                }
            }
            if (form == Form::Mega && std::abs(p.x - x) < 32 * unit &&
                p.y >= top && p.y - 105 * unit <= top + 16 * unit) {
                strip.broken = true;
                strip.rider = false;
                strip.delay = 1;
                continue;
            }
            if (!contact(x, x, top, oldTop, top + 16 * unit, oldTop + 16 * unit, strip.rider, true)) {
                continue;
            }
            if (!strip.rider) {
                strip.speed = -0x100;
            }
            if (!strip.used) {
                strip.used = true;
                auto reward = at.star ? Reward::Star : largeBody(form) ? Reward::Flower : Reward::Mushroom;
                items.push_back({{x, top + 16 * unit}, reward, 16 * unit});
                items.back().downward = strip.rider;
            }
        }
        if (!visible) {
            strips.clear();
        }
        return;
    }
    auto grow = [&](Course::Spawn at, Snowfield::Growing &g) {
        if (!g.height && !g.velocity && !g.rider && std::abs(p.column() - at.x) > 16) {
            return;
        }
        int bottom = at.y * unit - g.offset;
        int top = bottom - 16 * unit - g.height;
        g.advance();
        int next = at.y * unit - g.offset;
        if (contact(at.x * unit, at.x * unit, next - 16 * unit - g.height, top, next, bottom, g.rider, false)) {
            g.strike();
        }
    };
    if (field && field->growing) {
        grow(*field->growing, snow.growing);
    }
    for (size_t i = 0; i < growingBlocks.size(); ++i) {
        grow(course->growingBlocks[i], growingBlocks[i]);
    }
}

void Stage::advanceSnow(const Body &before, int view, bool diving) {
    const auto &field = *course->snow;
    auto &p = player;
    int previous = snow.rider;
    snow.rider = -1;
    for (unsigned i = 0; i < field.drifts.size(); ++i) {
        auto at = field.drifts[i];
        auto &d = snow.drifts[i];
        int x = p.x - (at.x - 4) * unit;
        int segment = -1;
        if (!riding && p.vy >= 0 && x >= 0 && x < int(at.spans + 1) * 8 * unit) {
            int j = x >> 15;
            int floor = at.y * unit - d.height(j, x & 0x7fff);
            if (previous == int(i) || (before.y <= floor && p.y >= floor)) {
                segment = j;
                snow.rider = int(i);
                p.grounded = riding = true;
                p.vy = 2 * unit;
                groundTimer = 0;
            }
        }
        if (d.changed || segment >= 0) {
            d.update(at.spans, segment, !largeBody(form), diving);
        }
        if (segment >= 0) {
            p.y = at.y * unit - d.height(segment, x & 0x7fff);
        }
    }
    advanceBlocks(before, view, diving);
    advanceBranches(field, view);
    advanceSpikes(field, view, before, diving);
    if (!snow.brothers.empty() && !deathTicks && !transform) {
        advanceBrothers(view, before, diving);
    }
}

void Stage::advanceBranches(const Course::Snowfield &field, int view) {
    auto &p = player;
    for (unsigned i = 0; i < snow.branches.size(); ++i) {
        const auto &at = field.branches[i];
        auto &tree = snow.branches[i];
        auto &b = tree.body;
        if (tree.phase == Branch::Empty) {
            continue;
        }
        if (tree.phase == Branch::Loaded) {
            if (at.x < view - 48 || at.x > view + 304 || std::abs(p.column() - at.x) >= 80) {
                continue;
            }
            tree.start(Branch::Sway);
        }
        int t = ++tree.age;
        switch (tree.phase) {
            case Branch::Sway: {
                int phase = (t + 3) % 12;
                int offset = (phase < 6 ? phase - 3 : 9 - phase) * 0xc0;
                if (phase > 6 || !phase) {
                    offset = -offset;
                }
                b.y = (at.y - 5) * unit - 8 * offset * at.sign;
                tree.angle = (0xc00 + offset) * at.sign;
                if (t == 46) {
                    tree.start(Branch::Loosen);
                    b.y = (at.y - 5) * unit;
                    tree.angle = 0xc00 * at.sign;
                }
                break;
            }
            case Branch::Loosen:
                tree.scale += 0x20;
                b.vy += 0x80;
                b.y += b.vy;
                if (t == 16) {
                    tree.start(Branch::Fall);
                    b.vy = 0;
                }
                break;
            case Branch::Fall:
                tree.angle = at.sign * std::min(0x1800, 0xc00 + t * 0x200);
                tree.scale += 0xc0;
                b.vy += 0x300;
                move<Probes::CenterFoot>(b);
                if (b.grounded) {
                    tree.start(Branch::Shrink);
                } else if (b.row() > course->top + course->height + 24) {
                    tree.start(Branch::Empty);
                }
                break;
            case Branch::Shrink:
                tree.scale = std::max(0, tree.scale - 0x800);
                if (!tree.scale) {
                    tree.scale = unit;
                    tree.start(Branch::Landed);
                }
                break;
            case Branch::Landed:
                if (t > 90) {
                    tree.scale = std::max(0, tree.scale - 0x40);
                }
                if (t >= 160) {
                    tree.start(Branch::Empty);
                }
                break;
            default:
                break;
        }
        if (tree.phase <= Branch::Fall && !star && !snow.buried && std::abs(p.x - b.x) < 18 * unit &&
            p.y > b.y - 6 * unit && p.y - height() < b.y + 6 * unit) {
            snow.buried = 180;
            p.vx = 0;
            p.vy = std::max(0, p.vy);
            pound = {};
            tree.start(Branch::Empty);
            tree.angle = at.sign * 0x1800;
        }
    }
}

void Stage::advanceSpikes(const Course::Snowfield &field, int view, const Body &before, bool diving) {
    auto &p = player;
    for (unsigned i = 0; i < snow.spikes.size(); ++i) {
        auto &e = snow.spikes[i];
        const auto &at = field.spikes[i];
        if (e.state == Spike::Gone) {
            continue;
        }
        if (at.x < view - 64 || at.x > view + 304) {
            if (e.state != Spike::Off) {
                e = {};
            }
            continue;
        }
        auto &b = e.body;
        if (e.state == Spike::Off) {
            b = {at.x * unit, at.y * unit};
            e.dir = p.x < b.x ? -1 : 1;
            e.yaw = GabonYawByFacing[e.dir < 0];
            e.start(Spike::Wait);
        }
        b.vy = std::min(4 * unit, b.vy + 0x300);
        move<Probes::CenterFoot>(b);
        ++e.age;
        if (e.cooldown) {
            --e.cooldown;
        }
        if (e.state == Spike::Wait) {
            if (!e.cooldown) {
                e.start(Spike::Spit);
            } else if ((p.x - b.x) * e.dir < 0) {
                e.dir = -e.dir;
                e.start(Spike::Turn);
            }
        } else if (e.state == Spike::Turn) {
            e.yaw += 0x400 * e.dir;
            if (e.yaw == GabonYawByFacing[e.dir < 0]) {
                e.start(Spike::Wait);
            }
        } else if (e.state == Spike::Carry && e.age >= 38) {
            e.start(Spike::Throw);
        } else if (e.state == Spike::Throw && e.age >= 38) {
            e.cooldown = 128;
            e.start(Spike::Wait);
        }
        if (e.state >= Spike::Spit) {
            auto &clip = field.clips[e.clip()];
            auto &j = clip[std::min<size_t>(clip.size() - 1, e.age / 2)];
            auto hand = e.dir < 0 ? j.left : j.right;
            auto &ball = e.ball;
            auto attach = [&](auto at) { ball = {b.x + at.x * e.dir, b.y + at.y}; };
            if (e.state == Spike::Spit) {
                if (e.age < 24) {
                    attach(j.mouth);
                } else if (e.age == 24) {
                    ball.vx = GabonFlightVelocityXByFacing[e.dir < 0];
                    ball.vy = -0x3000;
                } else {
                    ball.x += ball.vx;
                    ball.y += ball.vy;
                    ball.vy += 0x300;
                    if (ball.vy > 0 && ball.y > b.y + hand.y) {
                        e.start(Spike::Carry);
                        attach(hand);
                    }
                }
            } else {
                attach(hand);
                if (e.state == Spike::Throw && e.age == 24) {
                    snow.balls.push_back({{ball.x, ball.y + 8 * unit, GabonThrowVelocityXByFacing[e.dir < 0], 0}});
                }
            }
        }
        if (std::abs(p.x - b.x) < 18 * unit && p.y >= b.y - 24 * unit && p.y - height() < b.y) {
            if (star || diving || (before.y <= b.y - 20 * unit && p.vy >= 0)) {
                e.state = Spike::Gone;
                if (star) {
                    advanceChain(starChainCount);
                } else if (!diving) {
                    bounceFromEnemy();
                    scoreStomp();
                }
            } else if (hitHazard()) {
                return;
            }
        }
    }
    std::erase_if(snow.balls, [&](Snowfield::Ball &ball) {
        auto &b = ball.body;
        ++ball.age;
        b.vy = std::min(4 * unit, b.vy + 0x300);
        int vx = b.vx;
        move<Probes::CenterFoot>(b);
        if (b.vx != vx || b.column() < view - 64 || b.column() > view + 320 ||
            b.row() > course->top + course->height + 32) {
            return true;
        }
        if (b.grounded) {
            ball.size = std::min(0x4000u, ball.size + 0x24);
        }
        int r = 7 * int(ball.size);
        if (std::abs(b.x - p.x) < r + 6 * unit && p.y > b.y - 2 * r && p.y - height() < b.y) {
            if (star) {
                return true;
            }
            hitHazard();
        }
        return false;
    });
}

void Stage::advanceBrothers(int view, const Body &before, bool diving) {
    auto &p = player;
    for (auto &e : snow.brothers) {
        auto at = snow.hammerStart;
        if (e.gone) {
            continue;
        }
        if (at.x < view - 32 || at.x > view + 288) {
            if (e.age) {
                e = {};
            }
            continue;
        }
        auto &b = e.body;
        int facing = p.x < at.x * unit ? -1 : 1;
        if (!e.age) {
            b = {at.x * unit, at.y * unit};
            e.dir = facing;
        }
        ++e.age;
        if (e.jump) {
            --e.jump;
        }
        if (e.delay) {
            --e.delay;
        }
        if (e.turn) {
            --e.turn;
        }
        if (e.rise) {
            --e.rise;
        }
        if (e.dir != (p.x < b.x ? -1 : 1)) {
            e.dir = -e.dir;
            e.turn = 16;
        }
        b.vx = e.age & 64 ? 0x300 : -0x300;
        b.vy = std::min(4 * unit, b.vy + 0x300);
        // AdvanceJumpAndThrowHammers ignores top contact while rising
        // through a platform. Both spawns in 5-1 use normal jumps.
        if (e.rise) {
            b.x += b.vx;
            b.y += b.vy;
        } else {
            move<Probes::CenterFoot>(b);
            if (b.grounded && !e.jump) {
                e.jump = ((snow.random.advance() >> 16) & 0x3e) + 0xc0;
                bool high = b.y >= (at.y - 16) * unit;
                b.vy = high ? -0x6000 : -0x3000;
                e.rise = high ? 32 : 40;
                b.grounded = false;
            }
        }
        using Brother = Snowfield::Brother;
        if (!e.delay) {
            switch (e.phase) {
                case Brother::Volley:
                    e.remaining = snow.random.choose(3) ? 3 : 1;
                    e.phase = Brother::Windup;
                    break;
                case Brother::Windup:
                    if (!e.turn) {
                        e.delay = 16;
                        e.phase = Brother::Pending;
                    }
                    break;
                case Brother::Pending:
                    snow.hammers.push_back({b.x - 4 * unit, b.y - 26 * unit, e.dir * 0xf00, -0x2600});
                    e.delay = 12;
                    e.phase = Brother::Recover;
                    break;
                case Brother::Recover:
                    --e.remaining;
                    e.phase = e.remaining ? Brother::Windup : Brother::Volley;
                    e.delay = e.remaining ? 16 : 128;
                    break;
            }
        }
        if (std::abs(p.x - b.x) < 14 * unit && p.y >= b.y - 28 * unit && p.y - height() < b.y) {
            if (star || diving || (before.y <= b.y - 24 * unit && p.vy >= 0)) {
                e.gone = true;
                if (star) {
                    advanceChain(starChainCount, ChainScore::High);
                } else if (!diving) {
                    bounceFromEnemy();
                    scoreStomp(ChainScore::High);
                }
            } else if (hitHazard()) {
                return;
            }
        }
    }
    std::erase_if(snow.hammers, [&](Body &b) {
        b.vy = std::min(4 * unit, b.vy + 0x1e0);
        b.x += b.vx;
        b.y += b.vy;
        if (b.column() < view - 8 || b.column() > view + 264 || b.row() > course->top + course->height + 16) {
            return true;
        }
        if (std::abs(b.x - p.x) < 10 * unit && p.y > b.y - 4 * unit && p.y - height() < b.y + 4 * unit) {
            if (star) {
                return true;
            }
            hitHazard();
        }
        return false;
    });
}
} // namespace native
