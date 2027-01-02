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
    if (track) {
        return track->path[offset].x - origin.width * (unit / 2);
    }
    return origin.x * unit +
           ((origin.axis == L::Horizontal || origin.axis == L::Rider) ? origin.direction * offset : 0);
}

int MovingLift::top(int index) const {
    if (track) {
        return track->path[offset].y + (origin.axis == L::Frame ? 8 : -8) * unit;
    }
    if (origin.axis == L::Stream) {
        return origin.y * unit + origin.direction * (offset + (index * origin.range - 16) * unit);
    }
    return origin.y * unit + ((origin.axis == L::Vertical || origin.axis == L::Climb || origin.axis == L::Fall)
                                  ? origin.direction * offset
                                  : 0);
}

// The moving quads accelerate away from either end, with a minimum
// speed of 1/8 pixel. At a reversal the horizontal carry is zero.
int MovingLift::advance() {
    if (track) {
        if (!started) {
            return 0;
        }
        if (pause) {
            --pause;
            return 0;
        }
        int old = offset;
        int step = origin.direction * (origin.speed >> 11);
        offset += returning ? -step : step;
        int size = int(track->path.size());
        if (track->loop) {
            if (offset >= size) {
                offset -= size;
            } else if (offset < 0) {
                offset += size;
            }
        } else if (offset < 0 || offset >= size) {
            if (offset >= size && track->returnIndex >= 0) {
                // The landing sample is already on the lower rail. Keep
                // moving from there without replaying the fall backwards.
                returning = true;
                offset = track->returnIndex - step;
            } else if (!track->reverseAtEnd) {
                offset = std::clamp(offset, 0, size - 1);
            } else {
                returning = !returning;
                if (origin.axis == L::Frame) {
                    // WNegi counts the reversal itself as the first of eight held updates.
                    pause = 7;
                    offset = std::clamp(offset, 0, size - 1);
                } else {
                    offset = offset < 0 ? -offset : 2 * (size - 1) - offset;
                }
            }
        }
        return track->path[offset].x - track->path[old].x;
    }
    if (origin.axis == L::Rider) {
        if (!started) {
            return 0;
        }
        offset += origin.speed;
        return origin.speed;
    }
    int distance = origin.range * unit;
    if (origin.axis == L::Fall) {
        // FallingQuadPlatform stops waiting on the first player contact.
        // The terminal position is outside the room and cannot overflow.
        if (started && offset < distance) {
            origin.speed = std::min(origin.speed + 0x200, 0x4000);
            offset = std::min(offset + origin.speed, distance);
        }
        return 0;
    }
    if (origin.axis == L::Climb) {
        if (started) {
            offset = std::min(offset + origin.speed, distance);
        }
        return 0;
    }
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

// ObjBellows compresses under a rider, then rises when they leave.
// BellowsCorkParent integrates a separate twenty-tick pressure pulse.
void Bellows::advance(bool contact, bool pound) {
    if (flight) {
        pressure = std::max(0, pressure - 0x2000);
        if (flight < 48) {
            ++flight;
            corkRise += 8 * unit;
        }
        return;
    }
    if (remaining) {
        pressure += stroke;
        if (remaining <= 10) {
            corkRise += 2 * stroke;
        }
        --remaining;
        if (pressure >= 0xc800) {
            flight = 1;
            corkRise += 8 * unit;
            remaining = 0;
        }
    }
    if (lowering) {
        height = std::max(16 * unit, height - std::min(2 * unit, 0x200 - ((16 * unit - height) >> (diving ? 0 : 2))));
        if (height == 16 * unit && !contact) {
            lowering = false;
            rising = true;
        }
    } else if (rising) {
        height = std::min(32 * unit, height + std::min(2 * unit, ((32 * unit - height) >> 2) + 0x200));
        rising = height != 32 * unit;
    } else if (contact) {
        lowering = true;
        diving = pound;
        stroke = pound ? 0x600 : 0x200;
        remaining = 20;
    }
}

bool Stage::touchBellows(int oldY, bool diving) {
    auto &pipe = *course->bellows;
    auto &p = player;
    int centre = pipe.base.x * unit;
    if (p.x < std::min(centre, pipe.pump.x * unit) - 64 * unit && !bellows.flight && !bellows.remaining &&
        !bellows.lowering && !bellows.rising) {
        return false;
    }
    int top = pipe.pump.y * unit - bellows.height;
    bool present = bellows.flight < 2;
    bool contact =
        present && p.vy >= 0 && std::abs(p.x - pipe.pump.x * unit) < 20 * unit && oldY <= top + unit && p.y >= top;
    bellows.advance(contact, diving);
    if (contact) {
        p.y = top;
        p.vy = 2 * unit;
        p.grounded = true;
        if (bellows.flight == 2) {
            // Losing the last support resumes the dive under constant
            // gravity, without the freeze used when breaking bricks.
            bellows.dropping = true;
            startFall = true;
        }
        groundTimer = 0;
    }
    if (bellows.dropping && !contact && p.grounded) {
        bellows.dropping = false;
    }
    int lip = pipe.base.y * unit - bellows.rim();
    if (std::abs(p.x - centre) >= 24 * unit || p.y < lip || p.y - height() >= pipe.base.y * unit) {
        return false;
    }
    if (p.vy < 0 && p.y <= lip + 4 * unit) {
        return false;
    }
    if (oldY > lip + unit) {
        p.x = centre + (p.x < centre ? -24 : 24) * unit;
        p.vx = 0;
        return false;
    }
    if (p.vy < 0) {
        return false;
    }
    p.y = lip;
    p.grounded = true;
    p.vy = 2 * unit;
    if (!bellows.flight || bellows.pressure || !level || std::abs(p.x - centre) > 20 * unit) {
        return false;
    }
    auto target = level->destination(pipe.area, pipe.entry);
    if (!target) {
        return false;
    }
    // Once the cork is free the pipe claims the landing automatically.
    transit.mouth = Pipe::Up;
    transit.destination = target;
    transit.exit = target->find(pipe.entry);
    transit.sceneStep = transit.aligning = true;
    transit.targetX = centre;
    transit.targetY = (pipe.base.y - 16) * unit;
    transit.edge = lip / unit;
    p.vx = p.vy = 0;
    pound = {};
    return true;
}

void ToggleBlock::advance() {
    if (!velocity && !offset) {
        return;
    }
    bool fast = down && !roulette();
    velocity = std::max(-2 * unit, velocity - (fast ? 0x480 : 0x400));
    offset += velocity;
    int step = fast ? 0xe0 : 0x80;
    bool growing = down && roulette() ? velocity < 0 : velocity > 0;
    scale = std::clamp(scale + (growing ? step : -step), unit, 0x1480);
    if (offset <= 0) {
        offset = velocity = 0;
        scale = unit;
    }
}

// WheelLift uses three fixed-point phases, spaced by a third turn.
// Preserve the one-unit remainder in the original 16-bit step.
std::array<int, 2> WheelLift::riverOffset(unsigned arm) const {
    auto [cosine, sine] = fixedTurn(angle + arm * 0x5555);
    return {40 * cosine, -40 * sine};
}

// Kuruma4 accelerates according to the occupied arm, then applies
// friction. Arm indices in WheelLift::offset run clockwise in screen space.
void WheelLift::roll() {
    int a = std::int16_t(angle - rider * 0x4000 + 0x4000);
    if (rider >= 0 && std::abs(a) <= 0x200) {
        if (std::abs(velocity) <= 0x48) {
            velocity = std::clamp(-a, -0x48, 0x48);
        }
    } else {
        if (rider >= 0 && std::abs(a) < 0x7e00) {
            velocity += a < 0 ? 12 : -12;
        }
        velocity -= std::clamp(velocity, -4, 4);
    }
    velocity = std::clamp(velocity, -0x100, 0x100);
    angle += velocity;
    travel -= velocity * 8;
    rider = -1;
}

void Stage::advanceWheels(int viewX, int viewY, int oldY) {
    auto &p = player;
    for (size_t i = 0; i < wheels.size(); ++i) {
        auto &w = wheels[i];
        auto [x, y, step, river, rolling] = w.hub;
        if (river && (x <= viewX - 136 || x > viewX + 392)) {
            w.active = false;
            continue;
        }
        if (!w.active) {
            if (x > viewX - 192 && x <= viewX + 448 && y > viewY - 160 && y <= viewY + 352) {
                w = {w.hub, true};
                if (rolling) {
                    if (!course->wheelTracks.empty()) {
                        w.phase = course->wheelTracks[i].start * (unit / 2);
                    }
                    w.angle = 0xf000;
                    w.turn = fixedTurn(w.angle);
                }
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
        if (rolling) {
            int center = x + (w.travel >> 12);
            if (center < viewX - 320 || center > viewX + 576) {
                w.active = false;
                continue;
            }
            if (w.rider >= 0 || w.velocity) {
                w.roll();
                if (!course->wheelTracks.empty()) {
                    // Kuruma4 drives its hub along the tile follower at
                    // -8 times its angular velocity. Interpolate within
                    // a single half-pixel step, even when reversing.
                    auto &path = course->wheelTracks[i].path;
                    w.phase = std::clamp(w.phase - w.velocity * 8, 0, int(path.size() - 1) * (unit / 2));
                    unsigned at = w.phase >> 11;
                    auto a = path[at], b = path[std::min(size_t(at + 1), path.size() - 1)];
                    int fraction = w.phase & 2047;
                    w.travel = a.x - x * unit + (((b.x - a.x) * fraction) >> 11);
                    w.rise = a.y - y * unit + (((b.y - a.y) * fraction) >> 11);
                }
                w.turn = fixedTurn(w.angle);
                // A solid tile at either end of any deck rolls the whole
                // wheel back, including the horizontal hub displacement.
                for (unsigned arm = 0; arm < 4; ++arm) {
                    auto [dx, dy] = w.offset(arm);
                    int cx = x * unit + w.travel + dx, cy = y * unit + w.rise + dy;
                    if ((flags(cx - 16 * unit, cy) | flags(cx + 16 * unit, cy)) & 0x10000) {
                        w = previous;
                        w.velocity = 0;
                        w.rider = -1;
                        break;
                    }
                }
            }
        } else {
            w.angle += step;
            w.turn = fixedTurn(w.angle);
        }
        if (riding || p.vy < 0 || std::abs(x * unit + previous.travel - p.x) > 148 * unit ||
            std::abs(y * unit + previous.rise - p.y) > 112 * unit) {
            continue;
        }
        // Probe the previous position before carrying a landing through
        // the current step. The smaller wheels have narrower decks.
        int line = (y - (river ? 0 : 8)) * unit;
        int halfWidth = (rolling || river ? 24 : 52) * unit;
        for (unsigned arm = 0; arm < w.arms(); ++arm) {
            auto [left, top] = previous.offset(arm);
            int surface = line + previous.rise + top;
            if (std::abs(p.x - (x * unit + previous.travel + left)) > halfWidth || oldY > surface + unit ||
                p.y < surface - unit) {
                continue;
            }
            auto [nx, ny] = w.offset(arm);
            p.x += nx - left + w.travel - previous.travel;
            if (rolling) {
                w.rider = int(arm);
            }
            // WheelLift::JumpRidersBelowLimit lets a rider swim free.
            if (river && surface > (waterLevel() + 28) * unit) {
                p.grounded = false;
                p.vy = -unit;
                break;
            }
            p.y = line + w.rise + ny;
            p.vy = 2 * unit;
            p.grounded = riding = true;
            boardAngle = groundTimer = 0;
            break;
        }
    }
}

void Stage::advanceLifts(int viewX, int oldY) {
    if ((course->burnerHall() && !sandButtons.front().spent) ||
        (course->fingerTarget && !course->fingerTarget->power && !sandButtons.front().remaining)) {
        return;
    }
    // Keep only the live window on a forward path. Player contact,
    // falling plants and the draw pass all use this same short list.
    bool forward = course->forwardLifts();
    if (forward) {
        const auto &all = course->lifts;
        while (nextLift < all.size() && all[nextLift].activationX() <= viewX) {
            lifts.push_back({all[nextLift++]});
        }
    }
    bool retired = false;
    for (auto &lift : lifts) {
        auto &a = lift.origin;
        // Horizontal actors have a wider spawn box to include their path.
        // VerticalQuadMover keeps its 128-pixel view radius once
        // awake. Apply that extra reach from the platform centre.
        int margin = course->ghostHouse() && lift.active ? a.margin() + 128 - a.width / 2 : a.margin();
        int left = (a.axis == L::Rider || (lift.track && lift.active)) ? lift.left() >> 12 : a.x;
        // A switchback can revisit the launch column hundreds of
        // pixels higher. Do not respawn the old deck below the view.
        if ((lift.track && !lift.active && a.y > cameraY + 352) || left > viewX + 256 + margin ||
            left + a.width < viewX - margin) {
            lift.active = false;
            retired = true;
            continue;
        }
        if (!lift.active) {
            lift.active = true;
            lift.returning = false;
            lift.pause = 0;
            lift.started = lift.track && !lift.track->waitForRider;
            lift.offset = lift.track ? lift.track->start : 0;
            lift.carry = 0;
            if (a.axis == L::Fall) {
                a.speed = 0;
            }
            lift.previousTop = lift.track ? lift.top() : a.y * unit;
        } else {
            lift.previousTop = lift.top();
            lift.carry = lift.advance();
        }
    }
    if (forward && retired) {
        std::erase_if(lifts, [viewX](const MovingLift &lift) {
            const auto &a = lift.origin;
            int left = a.axis == L::Rider ? lift.left() >> 12 : a.x;
            return left + a.width < viewX - a.margin();
        });
    }
    if (!riding && landOnLift(player, oldY, true)) {
        riding = true;
        boardAngle = 0;
        groundTimer = 0;
    } else {
        liftSpeed = 0;
    }
}

// WNegi::TryInitOnCreate uses a full-width top and two side bounds
// with no top contact. landOnLift already handles the top surface.
int Stage::contactFrames(const Body &before, int wallDirection, int reach) {
    // The right edge is inclusive. The player's centre must clear
    // that last pixel on a push to the right.
    const int clearance = reach + unit;
    int wall = 0;
    auto &p = player;
    const int h = height();
    for (auto &lift : lifts) {
        if (!lift.active) {
            continue;
        }
        // WNegi::AdvanceNormalState carries the contacting player
        // before refreshing the bounds. Probe the old position and
        // apply horizontal movement once, after resolving the side.
        const int x = lift.left() - lift.carry, y = lift.previousTop;
        const int right = x + lift.origin.width * unit;
        const int bottom = y + (16 + lift.origin.range) * unit;
        if (p.y < y || p.y - h > bottom || p.x + reach < x || p.x - clearance > right) {
            continue;
        }
        bool contact = false;
        auto resolve = [&](int left, int edge, int top, int base) {
            if (p.x + reach < left || p.x - clearance > edge || p.y - h > base || p.y <= top) {
                return;
            }
            if (before.y - h >= base && p.y - h <= base && p.x + 5 * unit > left && p.x - 5 * unit < edge) {
                p.y = base + h;
                p.vy = std::max(0, p.vy);
                contact = true;
                if (p.grounded || (flags(p.x, p.y - 1) & 0x190000)) {
                    die();
                }
                return;
            }
            if (p.y - 4 * unit < top || p.y - h + 5 * unit > base) {
                return;
            }
            int side;
            if (before.x <= left) {
                p.x = left - reach + lift.carry;
                p.vx = std::min(0, p.vx);
                side = 1;
            } else if (before.x >= edge) {
                p.x = edge + clearance + lift.carry;
                p.vx = std::max(0, p.vx);
                side = -1;
            } else {
                return;
            }
            contact = true;
            if (!p.grounded && p.vy > 0 && wallDirection == side) {
                wall = side;
            }
        };
        resolve(x, right, y, y + 15 * unit);
        resolve(x, x + 16 * unit, y + 15 * unit, bottom);
        resolve(right - 16 * unit, right, y + 15 * unit, bottom);
        if (contact && !lift.started) {
            lift.started = true;
            lift.pause = 1;
        }
    }
    return wall;
}

bool Stage::landOnLift(Body &b, int oldY, bool controlled) {
    if (b.vy < 0) {
        return false;
    }
    int reach = controlled ? 4 * unit : 0;
    MovingLift *support = nullptr;
    int surface = 0;
    for (auto &lift : lifts) {
        if (!lift.active) {
            continue;
        }
        int x = b.x - lift.left() + ((lift.origin.axis == L::Rider || lift.track) ? lift.carry : 0);
        if (x < -reach || x > lift.origin.width * unit + reach) {
            continue;
        }
        // Walking enemies keep their tile footing. A player centered
        // on a one-way ledge also stays put when a lift crosses it.
        // A trailing foot on the lip still permits boarding the lift.
        if (b.grounded && lift.origin.axis == L::Horizontal &&
            (!controlled || (b.y == lift.top() && (flags(b.x, b.y) & 0x8000f000u) == 0x80000000u))) {
            continue;
        }
        for (int j = 0; j < lift.count(); ++j) {
            int top = lift.top(j);
            // A grounded step can catch a moving platform up to half
            // a tile above the floor. Falling bodies must cross the line.
            int overlap = controlled && b.grounded && lift.origin.axis == L::Vertical ? 8 * unit : unit;
            // Test the line before the lift moves, then carry the
            // player to its new height on a successful landing.
            int line = controlled && (course->ghostHouse() || lift.origin.axis == L::Fall) ? lift.previousTop : top;
            if (controlled && (!course->scrollPath.empty() || lift.track)) {
                // Probe the prior line, then snap to its new position.
                // A horizontal carrier can push the rider onto a higher ledge.
                line = lift.previousTop;
                overlap = liftSpeed ? 5 * unit : unit;
            }
            if (oldY <= line + overlap && b.y >= line - (controlled ? unit : lift.origin.speed)) {
                if (!course->scrollPath.empty() || lift.track) {
                    if (!support || top < surface || (top == surface && support->origin.axis == L::Rider)) {
                        support = &lift;
                        surface = top;
                    }
                    continue;
                }
                b.x += lift.carry;
                b.y = top;
                b.vy = controlled ? 2 * unit : 0;
                b.grounded = true;
                return true;
            }
        }
    }
    if (!support) {
        return false;
    }
    if (controlled && (support->origin.axis == L::Climb || support->origin.axis == L::Fall || support->track)) {
        if (support->origin.axis == L::Frame && !support->started) {
            support->pause = 1;
        }
        support->started = true;
    }
    if (controlled && support->origin.axis == L::Rider) {
        if (!liftSpeed && support->carry && b.vx > 0) {
            b.vx = std::max(0, b.vx - support->carry);
        }
        support->started = true;
        liftSpeed = support->origin.speed;
    } else if (controlled) {
        liftSpeed = 0;
    }
    b.x += support->carry;
    b.y = surface;
    b.vy = controlled ? 2 * unit : 0;
    b.grounded = true;
    return true;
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

void Stage::advanceSpiked(Course::ViewOrigin view, int halfWidth, int halfHeight) {
    int viewX = view.x;
    for (auto &enemy : spiked) {
        const auto &a = enemy.origin;
        auto &b = enemy.body;
        if (enemy.defeated) {
            continue;
        }
        if (!enemy.active) {
            if (a.x - 8 > viewX + 304 || a.x < viewX - 48 ||
                (course->volcanoShaft() && (a.y < view.y - 64 || a.y > view.y + 256))) {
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
            move<Probes::CenterFoot>(b);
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
        if (course->horizontalDistance(player.x - b.x) >= 18 * unit || player.y <= b.y - a.segments * 16 * unit ||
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
                advanceChain(starChainCount);
                enemy.defeated = true;
                enemy.active = false;
            } else if (hitHazard()) {
                return;
            }
            break;
        }
    }
}

Controls Controls::spinRiver(unsigned tick) {
    // Follow the river into the submerged passage beneath the upper pipe.
    static constexpr Run inputs[] = {{66, 1, true},  {6, 1},         {12, 1, true},
                                     {84, 1},        {18, 1, true},  {48, 1},
                                     {12, 1, true},  {90, 1},        {14, 1, true},
                                     {24, 1},        {8, 1, true},   {136, 1},
                                     {24, 1, true},  {48, 1},        {8, 1, true},
                                     {8, 1},         {40, 1, true},  {8, 1},
                                     {456, 0, true}, {24, -1, true}, {56, 1},
                                     {8, 1, true},   {8, 1},         {192, 1, true},
                                     {8, 1},         {160, 1, true}, {32, -1, true},
                                     {16, 1},        {16, 1, true},  {24, -1},
                                     {144, 1},       {8, 1, true},   {168, 1, false, 1},
                                     {104, 1},       {8, 1, true},   {8, 1},
                                     {8, 1, true},   {8, 1},         {16, 1, true},
                                     {8, 1},         {8, 1, true},   {8, -1},
                                     {40, 0, true},  {8, 1},         {24, 1, true},
                                     {8, 1},         {136, 1, true}, {8, 1},
                                     {496, 1, true}, {7, 1}};
    return sprint<inputs>(tick);
}

Controls Controls::spinRiverSecret(unsigned tick) {
    // Brake above the last Koopa. The rebound carries the spinning
    // player over the lip of the upper pipe to the third Star Coin.
    constexpr unsigned fork = 1190;
    if (tick < fork) {
        return spinRiver(tick);
    }
    static constexpr Run inputs[] = {{8, -1, true},  {8, -1},        {192, 1, true}, {8, 1},
                                     {160, 1, true}, {32, -1, true}, {16, 1},        {24, 1, true},
                                     {32, -1},       {296, 1},       {4, 1, true},   {124, 1},
                                     {168, 1, true}, {222, 1},       {444, 1, true}, {15, 1}};
    return sprint<inputs>(tick - fork);
}
} // namespace native
