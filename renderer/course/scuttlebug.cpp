// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include "types.h"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
#include "scuttlebug.inc"
using Bug = Stage::Scuttlebug;
constexpr int unit = Body::unit;

// Gasagoso::TryAdvanceLengthOscillation. The initial descent and subsequent
// extensions have different acceleration and speed limits.
void oscillate(Bug &a) {
    int limit = a.reach * unit;
    if (a.timer) {
        --a.timer;
    } else if (a.retracting) {
        a.length -= a.speed;
        a.speed = std::clamp(a.speed + (a.length <= limit - 56 * unit ? -0x180 : 0x180), 0x180, 0x1800);
        if (a.length <= limit - 64 * unit) {
            a.length = limit - 64 * unit;
            a.speed = 0;
            a.timer = 16;
            a.retracting = false;
        }
    } else {
        a.length += a.speed;
        int accel = gLengthAccelPerCall[a.cycled];
        a.speed =
            std::clamp(a.speed + (a.length >= limit - 8 * unit ? -accel : accel), accel, gMaxLengthSpeed[a.cycled]);
        if (a.length >= limit) {
            a.length = limit;
            a.speed = 0;
            a.timer = 16;
            a.retracting = a.cycled = true;
        }
    }
}

// TipCurveStrip::AdvanceLengthToTarget starts at the ceiling, then
// reflects the velocity on reaching the initial four-tile length.
void lower(Bug &a) {
    a.speed = std::min(a.speed + 0x400, 0x4000);
    a.length += a.speed;
    if (a.length >= 64 * unit) {
        a.speed = (-a.speed * 0xc00 + 0x800) >> 12;
        a.length = 64 * unit;
    }
    a.body.y = a.anchorY + a.length;
}
} // namespace

void Stage::advanceScuttlebugs(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    const auto &room = *course->webs;
    auto create = [&](int x, int y, bool waiting, int reach) {
        auto &a = scuttlebugs.emplace_back(Scuttlebug{{x, y}, x, y, waiting ? Bug::Waiting : Bug::Lowering});
        a.reach = reach;
        lower(a);
    };
    int px = player.column(), py = player.row();
    for (unsigned i = 0; i < room.nests.size(); ++i) {
        auto at = room.nests[i];
        if (at.x > view.x + 288) {
            break;
        }
        if (!(webState.spawned & (1u << i)) && at.x >= view.x - 32) {
            webState.spawned |= 1u << i;
            create(at.x * unit, (at.y - 8) * unit, !at.reach, at.reach);
        }
    }
    // GasagosoCreator::AdvanceCreateWhileInRect pauses each independent
    // timer outside its rectangle. The six-actor limit is tested per pair.
    for (unsigned i = 0; i < room.zones.size(); ++i) {
        auto &r = room.zones[i];
        if (player.x < r.left * unit || player.x > r.right * unit || player.y < r.top * unit ||
            player.y > r.bottom * unit) {
            continue;
        }
        auto &spawn = webState.creators[i];
        if (spawn.delay) {
            --spawn.delay;
        } else {
            unsigned index = spawn.count++ & 7;
            spawn.delay = gGasagosoCreatorCreateTimers[index];
            if (scuttlebugs.size() < 6) {
                int top = (view.y - 8) * unit;
                create(player.x + 128 * unit, top - gGasagosoCreatorFirstChildY[index & 3], false, false);
                create(player.x - (player.y <= 616 * unit ? 64 * unit : 0),
                       top - gGasagosoCreatorSecondChildY[index & 3], false, false);
            }
        }
    }
    std::erase_if(scuttlebugs, [&](Bug &a) {
        auto &b = a.body;
        if (b.column() < view.x - 32 || b.column() > view.x + 288 || b.row() > view.y + 320) {
            return true;
        }
        ++a.age;
        ++a.frame;
        int dx = std::abs(px - b.column());
        if (a.phase == Bug::Flattened) {
            return !--a.timer;
        }
        if (a.phase == Bug::Waiting && dx <= 96) {
            a.phase = Bug::Lowering;
            a.age = 0;
        }
        if (a.phase == Bug::Lowering) {
            lower(a);
            if (dx > gNearRangeByIndex[!a.reach]) {
                a.age = 0;
            } else if (a.age >= 50) {
                a.speed = 0;
                a.age = 0;
                if (a.reach) {
                    a.phase = Bug::Hanging;
                } else {
                    a.phase = Bug::Falling;
                    a.frame = 0;
                    a.direction = player.x < b.x ? -1 : 1;
                }
            }
        } else if (a.phase == Bug::Hanging) {
            oscillate(a);
            auto phase = fixedTurn(a.age * 0x400);
            auto [cosine, sine] = fixedTurn(phase[1] >> 3);
            b.x = a.anchorX + ((std::int64_t(a.length) * sine + 2048) >> 12);
            b.y = a.anchorY + ((std::int64_t(a.length) * cosine + 2048) >> 12);
        } else if (a.phase >= Bug::Falling) {
            int toward = player.x < b.x ? -1 : 1;
            bool near = dx <= 80 && std::abs(py - b.row()) <= 80;
            int target = 0, accel = 0x80;
            if (a.phase == Bug::Walking) {
                target = gMoveTargetSpeedByFacing[a.direction < 0];
                accel = 0x200;
                if (near && b.grounded && !a.timer) {
                    a.phase = Bug::Jump;
                    a.direction = toward;
                    b.vx = target = 0;
                    b.vy = -0x4000;
                }
            } else if (a.phase == Bug::Chase) {
                target = gFastTargetSpeedByFacing[a.direction < 0];
                accel = 0x180;
                if (!near || (!a.timer && toward != a.direction)) {
                    a.phase = Bug::Braking;
                }
            } else if (a.phase == Bug::Braking && !b.vx) {
                a.phase = Bug::Walking;
                a.direction = toward;
            }
            if (a.timer) {
                --a.timer;
            }
            b.vx += std::clamp(target - b.vx, -accel, accel);
            b.vy = std::min(4 * unit, b.vy + (a.phase == Bug::Falling ? 0x300 : 0x500));
            int oldY = b.y;
            walkPokey(b);
            if (b.vx * a.direction < 0) {
                a.direction = -a.direction;
                a.timer = 109;
            }
            if (b.vy >= 0 && !b.grounded) {
                for (auto j : activeStones) {
                    auto &m = stones[j];
                    if (b.x >= m.x && b.x < m.x + course->stones[j].width * unit && oldY <= m.y + 2 * unit &&
                        b.y >= m.y) {
                        b.y = m.y;
                        b.vy = 0;
                        b.grounded = true;
                        break;
                    }
                }
            }
            if (b.grounded && (a.phase == Bug::Falling || a.phase == Bug::Jump)) {
                a.phase = a.phase == Bug::Falling ? Bug::Walking : Bug::Chase;
            }
        }
        bool loose = a.phase >= Bug::Falling;
        int cy = b.y - (loose ? 10 : 2) * unit, radius = (loose ? 10 : 14) * unit;
        int overlap = player.y - (cy - radius);
        if (deathTicks || transform || b.y < view.y * unit || overlap <= 0 ||
            player.y - 2 * halfHeight >= cy + radius ||
            std::abs(player.x - b.x) >= halfWidth + (loose ? 10 : 12) * unit) {
            return false;
        }
        if (star) {
            advanceChain(starChainCount);
            return true;
        }
        if (diving || (!player.grounded && player.vy >= 0 && overlap <= 8 * unit)) {
            scoreStomp();
            if (!diving) {
                bounceFromEnemy();
            }
            if (!loose) {
                return true;
            }
            a.phase = Bug::Flattened;
            a.timer = 12;
        } else {
            hitHazard();
        }
        return false;
    });
}
} // namespace native
