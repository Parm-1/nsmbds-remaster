// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace native {
namespace {
#include "worm.inc"
using W = SandWorm;
constexpr int unit = Body::unit;
constexpr int buried = 89 * unit;

} // namespace

// AdvancePathToMarkerThenDrop, followed by half-height rebounds.
void Stage::dropKey(Body &k, unsigned frame, int floor) {
    if (frame <= 40) {
        k.x += k.vx;
        int t = frame;
        k.y = floor + (k.vy - floor) * (40 - t) / 40 - t * (40 - t) * unit / 5;
        if (t == 40) {
            k.vx = 0;
            k.vy = -2 * unit;
        }
    } else if (k.vy || k.y < floor) {
        k.vy += 0x300;
        k.y += k.vy;
        if (k.y >= floor) {
            k.y = floor;
            k.vy = k.vy > 0x300 ? -(k.vy >> 1) : 0;
        }
    }
}

void SandWorm::shakeView(bool active) {
    // Slot shake preset 7. The room is one screen high, so the
    // positive Y component is clipped by its lower edge.
    if (!active) {
        shakeX = shakeY = shake = 0;
        return;
    }
    static constexpr int dx[]{0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int dy[]{1, 1, 0, -1, -1, -1, 0, 1};
    unsigned d = random.choose(8);
    shake = std::min(2 * unit, std::max(1, shake) + std::max(16, (2 * unit - shake) >> 6));
    shakeX = ((dx[d] * shake) / 2) >> 12;
    shakeY = std::min(0, (dy[d] * shake) >> 12);
}

SandWorm::Pose SandWorm::pose() const {
    switch (phase) {
        case Intro:
            return frame >= 395 ? Pose{Idle, (frame - 395) / 2} : Pose{Appear, frame > 335 ? (frame - 335) / 2 : 0};
        case Rise:
        case Full:
            return {Appear, frame >= 32 ? (frame - 32) / 2 : 0};
        case Aim:
            return {Attack, frame / 2};
        case Hurt:
            return {Damage, frame / 2};
        case Sink:
            return {Hide, frame / 2};
        case Defeat:
            return {Dead, frame / 2};
        default:
            return {Idle, (frame / 2) % 21};
    }
}

void Stage::wormSequence() {
    auto &w = worm;
    const auto &room = *course->sandArena;
    auto &p = player;
    unsigned t = ++w.frame;
    int floor = room.marker.y * unit;
    int left = room.home.x - 32;
    if (w.phase == W::Intro) {
        if (t == 1) {
            p.x += 0x60;
            p.vy = 0x2580;
        }
        cameraX = std::min(left, cameraX + 4);
        // KoopaJrDemo closes the two gaps in the walls. Keep tile
        // changes in the ordinary undo and incremental redraw lists.
        // gTileValueTable[0x88] selects steel panel 0x66. The fourth
        // pair also fills the extra space above the left column.
        constexpr int panel = 0x66;
        if (t >= 185 && t <= 209 && (t - 185) % 8 == 0) {
            int y = floor - int(1 + (t - 185) / 8) * 16 * unit;
            replace(left * unit, y, panel);
            replace((left + 240) * unit, y, panel);
            if (t == 209) {
                replace(left * unit, y - 16 * unit, panel);
            }
        }
        // The music change holds the scene for three display frames.
        if (t < 332 || t > 334) {
            ++ticks;
        }
        if (t < 331 || t > 333) {
            w.shakeView(t >= 269 && t <= 395);
            if (t == 395) {
                w.shakeView(false);
            }
        }
        if (t >= 335) {
            w.body.y = std::max(room.home.y * unit, w.body.y - 4 * unit);
        }
        if (t == 428) {
            w.start(W::Ready);
            w.frame = 33; // control returns 32 ticks into the idle clip
        }
        return;
    }
    castleVictory(w.key, t, left, room.marker);
}

void Stage::castleVictory(const Body &key, unsigned t, int left, Course::Spawn marker) {
    auto &p = player;
    int floor = marker.y * unit;
    // Align to the key, count the time bonus and walk through the
    // opened passage. Retain the full 4:3 view during the DS zooms.
    if ((t < 17 || t > 19) && t <= 587) {
        ++ticks;
    }
    if (t <= 16) {
        p.x += std::clamp(key.x - p.x, -unit, unit);
    }
    if (t >= 298 && t < 318 && t % 5 == 3 && !course->tankArena) {
        int exit = left + (course->sandArena ? 240 : 256);
        replace(exit * unit, floor - 16 * unit * int(4 - (t - 298) / 5), 0);
    }
    if (t == 316 || t == 526) {
        p.vx = 2 * unit;
    } else if (p.vx) {
        p.vy = std::min(p.vy + 0x580, 4 * unit);
        p.x += p.vx;
        stride += p.vx;
        // The water castle exit steps down two tiles past the wall.
        if (course->skipperArena && p.x >= (left + 288) * unit) {
            p.y = std::min(floor + 32 * unit, p.y + p.vy);
        } else {
            p.y = floor;
        }
        if (t == 364) {
            p.vx = p.vy = 0;
        } else if (t > 526 && p.x >= (marker.x + 284) * unit) {
            goal.phase = Finish::Clear;
        }
    }
    cameraX = left + std::min(288, std::min(64, int(t) * 2) + std::max(0, int(t) - 318) * 3);
}

void Stage::advanceWorm(const Body &before, bool diving) {
    auto &w = worm;
    auto &b = w.body;
    auto &p = player;
    const auto &room = *course->sandArena;
    const int left = room.home.x - 32;
    if (w.phase == W::Approach) {
        p.x = std::min(p.x, (room.trigger + 3) * unit);
        if (p.grounded && p.x >= room.trigger * unit) {
            w.start(W::Intro);
            cameraX = std::min(cameraX + 1, left);
            p.vx = 0;
            facing = 1;
            jumpChain = 0;
        }
        return;
    }
    cameraX = left;
    const int floor = room.marker.y * unit;
    const int home = room.home.y * unit;
    unsigned t = ++w.frame;
    if (w.phase == W::Defeat) {
        w.body.y = std::max(room.home.y * unit, w.body.y - 4 * unit);
        if (t == W::dropFrame) {
            auto head = room.keyStart;
            auto &k = w.key;
            k.x = w.body.x + head.x(w.facing);
            k.y = w.body.y + head.y - 8 * unit;
            k.vx = (room.marker.x * unit - k.x) / 40;
            k.vy = k.y;
            w.start(W::Key);
        }
        return;
    }
    if (w.phase == W::Key) {
        dropKey(w.key, t, floor);
        if (std::abs(before.x - w.key.x) <= 15 * unit && before.y > w.key.y - 36 * unit &&
            before.y - height() < w.key.y) {
            w.start(W::Victory);
            p = {before.x, floor, 0, 0, true};
            pound = {};
            facing = 1;
            shots.clear();
        }
        return;
    }
    auto osc = [&] {
        ++w.oscillation;
        b.x += w.oscillation & 256 ? 0x400 : -0x400;
    };
    auto aim = [&] {
        w.start(W::Aim);
        w.oscillation = w.facing == 1 ? 256 : 0;
    };
    const int level = std::min(2u, w.damage / 50);
    bool shaking = false;
    switch (w.phase) {
        case W::Ready:
            if (t == 129) {
                w.cycle = w.random.choose(6);
                aim();
            }
            break;
        case W::Aim:
            osc();
            if (t == 24) {
                const auto &mouth = room.mouth;
                w.shot = {b.x + mouth.x(w.facing), b.y + mouth.y};
                int dx = p.x - w.shot.x, dy = p.y - height() / 2 - w.shot.y;
                int distance = std::max(1, int(std::hypot(dx, dy)));
                w.shot.vx = int(std::int64_t(dx) * 3 * unit / distance);
                w.shot.vy = int(std::int64_t(dy) * 3 * unit / distance);
                w.fire = true;
            }
            if (t == 39) {
                w.start(W::Hold);
            }
            break;
        case W::Hold:
            osc();
            if (t > SubmergeHoldTimers[level]) {
                w.start(W::Sink);
            }
            break;
        case W::Sink:
        case W::Hurt:
            if (w.phase == W::Sink) {
                b.vy = 3 * unit;
                shaking = b.y + b.vy < home + buried - 8 * unit;
            } else {
                b.vy = std::min(4 * unit, b.vy + 0x300);
            }
            b.y = std::min(b.y + b.vy, home + buried);
            if (b.y == home + buried && t >= (w.phase == W::Hurt ? 47u : 37u)) {
                w.start(W::Hidden);
                unsigned index = w.random.choose(10);
                if (w.position == (1u << index)) {
                    index = w.random.choose(5) + (index < 5 ? 5 : 0);
                }
                w.position = 1u << index;
                b.vx = int(index * 16 + w.random.choose(2) * 8 + 32) * unit;
            }
            break;
        case W::Hidden:
            if (t == 65) {
                // SandWorm::AdvanceRelocateWhileHidden avoids the previous
                // column and gives the player room on each side.
                int target = room.home.x * unit + b.vx;
                unsigned index = std::countr_zero(w.position);
                for (int i = 0; i < 6 && std::abs(target - p.x) <= 32 * unit; ++i) {
                    index = w.random.choose(6) + (index < 6 ? 6 : 0);
                    if (w.position == (1u << index)) {
                        ++index;
                    }
                    target = (room.home.x + std::min(200, 32 + 16 * int(index))) * unit;
                }
                b.x = target;
                w.position = 1u << index;
                w.facing = p.x < b.x ? -1 : 1;
                w.kind = 0;
                if (level) {
                    auto choice = level == 1 ? RiseChoiceLevel1[w.cycle] : RiseChoiceAboveLevel1[w.cycle];
                    w.kind = choice ? 3 - choice : 0;
                    w.cycle = (w.cycle + 1) % 6;
                }
                w.start(level && !w.kind ? W::Full : W::Rise);
            }
            break;
        case W::Full:
        case W::Rise: {
            bool full = w.phase == W::Full;
            int target = home + buried - (full ? buried : (w.kind == 1 ? 32 : 56) * unit);
            if (t >= 32) {
                b.y = std::max(target, b.y - (full ? 4 : 2) * unit);
            }
            shaking = b.y > target + 8 * unit;
            if (t == 92) {
                if (full) {
                    aim();
                } else {
                    w.start(W::Peek);
                    w.oscillation = w.facing == 1 ? 256 : 0;
                }
            }
            break;
        }
        case W::Peek:
            osc();
            if (t >= (w.kind ? PartialKindHoldTimers : PartialRiseHoldTimers)[level]) {
                if (w.kind == 1 || (p.x - b.x) * w.facing < 0) {
                    w.start(W::Sink);
                } else if (w.kind == 2) {
                    aim();
                } else {
                    w.start(W::Full);
                    w.frame = 31;
                }
            }
            break;
        default:
            break;
    }
    w.shakeView(shaking);
    if (w.fire) {
        auto &shot = w.shot;
        shot.x += shot.vx;
        shot.y += shot.vy;
        if (std::abs(p.x - shot.x) < 10 * unit && std::abs(p.y - height() / 2 - shot.y) < height() / 2 + 5 * unit) {
            w.fire = false;
            if (hitHazard()) {
                return;
            }
        }
        if (shot.y > floor || shot.y < course->top * unit || shot.x < left * unit || shot.x > (left + 256) * unit) {
            w.fire = false;
        }
    }
    if (w.phase == W::Hurt || w.phase == W::Hidden || b.y >= home + buried) {
        return;
    }

    auto [clip, frame] = w.pose();
    const auto &track = room.clips[clip];
    auto &parts = track[std::min<size_t>(frame, track.size() - 1)];
    int head = b.y + parts.head.y + 2 * unit;
    int dx = std::abs(p.x - b.x - parts.head.x(w.facing));
    bool contact = dx < 12 * unit && p.y >= head - 6 * unit && p.y - height() <= head + 6 * unit;
    // A diving landing sends its impact to the exposed head on the
    // next collision pass, before the next actor update.
    bool hit = w.pendingPound;
    w.pendingPound =
        diving && p.grounded && std::abs(p.x - b.x) <= 24 * unit && head >= floor - 32 * unit && head <= floor;
    if (hit || (contact && (diving || before.y < head - 3 * unit))) {
        bool poundHit = hit || diving;
        if (!poundHit) {
            bounceFromEnemy();
            // ResolveStompContact returns 2 for Mini without a dive.
            if (form == Form::Mini) {
                return;
            }
            ++stomps;
        }
        if ((w.phase == W::Rise || w.phase == W::Full) && w.frame < 41) {
            return;
        }
        w.stomped |= !poundHit;
        w.pounded |= poundHit;
        w.damage = w.stomped && w.pounded ? 150 : w.damage + (poundHit ? 75 : 50);
        w.shakeView(false);
        w.pendingPound = false;
        if (w.damage >= 150) {
            w.start(W::Defeat);
            w.fire = false;
        } else {
            w.start(W::Hurt);
            b.vy = b.y >= home + buried - 56 * unit ? -0x3800 : -0x2000;
        }
        return;
    }
    bool danger = contact;
    for (auto part : parts.parts) {
        int y = b.y + part.y;
        danger |= y < floor && std::abs(p.x - b.x - part.x(w.facing)) < 13 * unit && p.y > y - 8 * unit &&
                  p.y - height() < y + 8 * unit;
    }
    if (danger && !star && !w.pendingPound) {
        hitHazard();
    }
}
} // namespace native
