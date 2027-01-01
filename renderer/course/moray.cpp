// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include "types.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace native {
namespace {
constexpr int unit = Body::unit;
struct BoundsRect {
    int x, y, halfWidth, halfHeight;
};
#include "moray.inc"

// Moray::RefreshBodyColliders. Positions are relative to the model
// origin in fixed12 screen coordinates, so positive Y points down.
bool contact(const Course::MorayRoom::Joints &key, int x, int y, const BoundsRect &box) {
    if (x > 205 * unit || x < -260 * unit || std::abs(y) > 132 * unit) {
        return false;
    }
    for (unsigned i = 0; i < key.head.size(); ++i) {
        auto point = key.head[i];
        int r = (i == 0 || i == 2 ? 46 : 24) * unit + (box.halfWidth + box.halfHeight) / 2;
        int dx = x - point.x, dy = y - point.y;
        if (std::abs(dx) <= r && std::abs(dy) <= r &&
            std::int64_t(dx) * dx + std::int64_t(dy) * dy <= std::int64_t(r) * r) {
            return true;
        }
    }
    constexpr int above[] = {38, 30, 26, 24, 24, 18}, below[] = {36, 28, 28, 28, 28, 16};
    for (unsigned i = 1; i < key.spine.size(); ++i) {
        auto a = key.spine[i - 1], b = key.spine[i];
        if (x + box.halfWidth < b.x || x - box.halfWidth > a.x) {
            continue;
        }
        int span = a.x - b.x;
        if (span <= 0) {
            continue;
        }
        int t = std::clamp(a.x - x, 0, span);
        // Cross-multiply the two sloping edges, avoiding division.
        auto inside = [&](int first, int last, int d) {
            return std::int64_t(d - first) * span <= std::int64_t(last - first) * t;
        };
        if (inside(above[i - 1] * unit - a.y, above[i] * unit - b.y, -y - box.halfHeight) &&
            inside(below[i - 1] * unit + a.y, below[i] * unit + b.y, y - box.halfHeight)) {
            return true;
        }
    }
    return false;
}
} // namespace

// WAwa::AdvanceScaleCycle. During the bounce the squeeze
// accelerates, then decays to the resting cycle.
void Stage::Bumper::advance() {
    if (timer && --timer) {
        speed = 0x100;
    } else {
        limit = std::max(0x1200, limit - 8);
        speed = std::max(0x20, speed - 4);
    }
    int &major = step < 2 ? sy : sx;
    int &minor = step < 2 ? sx : sy;
    bool shrink = step & 1;
    major += shrink ? -speed : speed;
    minor += shrink ? speed / 2 : -speed / 2;
    if (shrink ? major <= unit : major >= limit) {
        step = (step + 1) % 4;
        if (!step) {
            sx = sy = unit;
        }
    }
}

void Stage::advanceBumpers(int left) {
    auto &q = pursuit;
    int px = player.x, py = player.y;
    const auto &box = form == Form::Mini    ? gPowerBoundsRectRow4
                      : form == Form::Small ? gPowerBoundsRectRow0
                                            : gPowerBoundsRectRows1256;
    int center = py - box.y;
    // The WAwa bumpers have fixed centres. Advance just the
    // visible interval, including the radius at both edges.
    auto &pads = course->bumpers;
    while (q.first && pads[q.first - 1].x >= left - 40) {
        --q.first;
    }
    while (q.first < pads.size() && pads[q.first].x < left - 40) {
        ++q.first;
    }
    while (q.last && pads[q.last - 1].x > left + 296) {
        --q.last;
    }
    while (q.last < pads.size() && pads[q.last].x <= left + 296) {
        ++q.last;
    }
    for (size_t i = q.first; i < q.last; ++i) {
        auto &b = bumpers[i];
        b.advance();
        auto at = pads[i];
        int dx = px - at.x * unit, dy = center - at.y * unit;
        int radius = 28 * unit + (box.halfWidth + box.halfHeight) / 2;
        if (std::abs(dx) >= radius || std::abs(dy - 2 * unit) >= radius) {
            continue;
        }
        auto square = [](int v) { return std::int64_t(v) * v; };
        if (square(dx) + square(dy - 2 * unit) > square(radius)) {
            continue;
        }
        double length = std::sqrt(double(square(dx) + square(dy)));
        if (!length) {
            continue;
        }
        q.pushX = int(dx * double(0x1700) / length);
        q.pushY = int(dy * double(0x1700) / length);
        q.lock = b.timer = 64;
        b.limit = 0x1300;
    }
}

void Stage::advanceMorays(int left, int top) {
    const auto &room = *course->morays;
    auto &q = pursuit;
    int px = player.x, py = player.y;
    const auto &box = form == Form::Mini    ? gPowerBoundsRectRow4
                      : form == Form::Small ? gPowerBoundsRectRow0
                                            : gPowerBoundsRectRows1256;
    int center = py - box.y;
    if (!q.chasing) {
        const auto &r = room.zone;
        if (r.right > r.left && px >= r.left * unit && px <= r.right * unit && py >= r.top * unit &&
            py <= r.bottom * unit) {
            q.x = room.home.x * unit + gMorayStartOffsetX[0];
            q.y = room.home.y * unit;
            q.chasing = true;
        }
    } else {
        // AdvanceChasePlayer uses the previous pose, including on
        // frames where the renderer skipped presentation.
        auto &key = room.chase[(q.age / 2) % room.chase.size()];
        if (q.pause) {
            --q.pause;
        } else {
            int speed = gMorayChaseVelocitySpeedKindZero[0];
            if (std::abs(px - q.x - key.head[0].x) >= 256 * unit) {
                speed = gMorayFarVelocitySpeedKindZero[0];
                q.vy = 0;
            } else if (q.x + 32 * unit >= px) {
                speed = gMorayNearVelocitySpeedKindZero[0];
                q.vy = std::clamp(q.vy + (q.y + key.spine[0].y <= py ? 0x100 : -0x100), -0x800, 0x800);
            } else {
                q.vy = 0;
            }
            // InitBigMorayLayout sets a vertical side probe 144 pixels
            // ahead of the origin. Its break flag opens the brick pocket
            // beneath the second Star Coin. Only scan new tile spans.
            auto side = [](int x) { return (x + 144 * unit) >> 16; };
            auto upper = [](int y) { return (y - 60 * unit) >> 16; };
            auto lower = [](int y) { return (y + 36 * unit) >> 16; };
            int column = side(q.x), first = upper(q.y), last = lower(q.y);
            q.x += speed;
            q.y += q.vy;
            if (!q.age || column != side(q.x) || first != upper(q.y) || last != lower(q.y)) {
                int x = q.x + 144 * unit;
                for (int row = upper(q.y); row <= lower(q.y); ++row) {
                    int y = row * 16 * unit;
                    if (flags(x, y) & 0x1c0000) {
                        replace(x, y, 0);
                    }
                }
            }
            if (q.x >= (room.zone.right + 360) * unit) {
                q.x = room.home.x * unit + gMorayStartOffsetX[0];
            }
        }
        ++q.age;
        if (!star && contact(key, px - q.x, center - q.y, box) && hitHazard()) {
            q.pause = 120;
            return;
        }
    }

    // Only revisit the placed actor records on a change of camera
    // tile. Keep the live list compact for both collision and drawing.
    int column = left >> 4, row = top >> 4;
    if (column != q.column || row != q.row) {
        q.column = column;
        q.row = row;
        for (unsigned i = 0; i < room.eels.size(); ++i) {
            auto &at = room.eels[i];
            if (q.active & (1u << i)) {
                continue;
            }
            if (at.x < left - 80 || at.x > left + 336 || at.y < top - 48 || at.y > top + 240) {
                continue;
            }
            if (at.giant) {
                // The 2x2 object enters the spawn window one screen
                // before the offset model. Never restart a passed eel.
                if (at.x >= left - 32 && at.x <= left + 288) {
                    morays.push_back({at.x * unit + gMorayStartOffsetX[1], at.y * unit, i, 0, 0, Moray::Chase, true});
                    q.active |= 1u << i;
                }
                continue;
            }
            if (!at.ambush && !at.patrol && !at.left) {
                continue;
            }
            int offset = at.ambush ? 0 : 64;
            morays.push_back(
                {(at.x + offset) * unit, at.y * unit, i, 0, 0, at.ambush ? Moray::Idle : Moray::Swim, at.left});
            q.active |= 1u << i;
        }
    }
    std::erase_if(morays, [&](Moray &e) {
        auto &at = room.eels[e.index];
        if (e.clip == Moray::Chase) {
            // AdvanceChasePlayer adjusts velocity only when facing right.
            // Mirror the player into the right-facing skeleton so both
            // directions share the same sampled head and spine bounds.
            if (e.x <= (left - 360) * unit) {
                return true;
            }
            if (e.cooldown) {
                --e.cooldown;
            } else {
                e.x += gMorayChaseVelocitySpeedKindZero[1];
            }
            if (!star && contact(room.chase[e.frame()], e.x - px, center - e.y, box) && hitHazard()) {
                e.cooldown = 120;
            }
            ++e.age;
            return false;
        }
        if (at.y < top - 96 || at.y > top + 288 || e.x < (left - 192) * unit || e.x > (left + 448) * unit) {
            q.active &= ~(1u << e.index);
            return true;
        }
        ++e.age;
        int x = e.x, y = e.y + unit * 27 / 16, w = 12 * unit, h = unit * 81 / 8;
        if (e.clip == Moray::Swim) {
            e.x += gMorayMoveVelocity[e.left];
            if (at.patrol && (e.left ? e.x <= (left - 80) * unit : e.x >= (left + 336) * unit)) {
                e.left = !e.left;
            }
            x = e.x + (e.left ? 1 : -1) * unit * 27 / 2;
            y = e.y - unit * 27 / 16;
            w = unit * 99 / 2;
            h = unit * 27 / 4;
        } else if (e.clip == Moray::Idle) {
            if (e.cooldown) {
                --e.cooldown;
            }
            if (!e.cooldown && std::abs(px - e.x) <= 112 * unit && std::abs(py - e.y) <= 64 * unit) {
                e.left = px < e.x;
                e.clip = e.left ? Moray::Left : Moray::Right;
                e.age = 0;
            }
        } else {
            int home = at.x * unit;
            int offset = e.x + room.lunge[e.left][(e.age - 1) / 2] - home;
            e.x = home + (offset >> 2);
            x = e.x + offset;
            if (e.age == 60) {
                e.clip = Moray::Idle;
                e.cooldown = 128;
                e.age = 0;
            }
        }
        if (std::abs(px - x) < w + box.halfWidth && std::abs(center - y) < h + box.halfHeight) {
            if (star) {
                advanceChain(starChainCount);
                return true;
            }
            hitHazard();
        }
        return false;
    });
}
} // namespace native
