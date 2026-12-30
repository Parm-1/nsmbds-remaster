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

void Snowfield::reset(const Course::Snowfield &at) {
    drifts.assign(at.drifts.size(), {});
    branches.assign(at.branches.size(), {});
    spikes.assign(at.spikes.size(), {});
    brothers.assign(at.brothers.size(), {});
    balls.clear();
    balls.reserve(at.spikes.size());
    random = {};
    hammers.clear();
    hammers.reserve(6);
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
            d.update(at.spans, segment, form == Form::Small, diving);
        }
        if (segment >= 0) {
            p.y = at.y * unit - d.height(segment, x & 0x7fff);
        }
    }
    advanceBranches(field, view);
    advanceSpikes(field, view, before, diving);
    if (!deathTicks && !transform) {
        advanceBrothers(field, view, before, diving);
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
                if (!star && !diving) {
                    bounceFromEnemy();
                    ++stomps;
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

void Stage::advanceBrothers(const Course::Snowfield &field, int view, const Body &before, bool diving) {
    auto &p = player;
    for (unsigned i = 0; i < snow.brothers.size(); ++i) {
        auto &e = snow.brothers[i];
        auto at = field.brothers[i];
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
                if (!star && !diving) {
                    bounceFromEnemy();
                    ++stomps;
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
