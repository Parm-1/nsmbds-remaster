// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include "types.h"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
struct SegmentColliderRow {
    int x, y, halfWidth, halfHeight;
};
#include "wiggler.inc"
constexpr int unit = Body::unit;
} // namespace

Stage::Wiggler::Wiggler(const Course::WigglerSpawn &at, unsigned index, int direction)
    : head{at.x * unit, at.y * unit}, origin(index), facing(direction) {
    trail.fill({head.x, head.y, gFacingAnglesY[facing]});
    std::copy_n(gSegmentSpacings[0], delay.size(), delay.begin());
}

void Stage::advanceWigglers(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    // The forest's spawn points fit in one bitset. Check for new
    // arrivals only on crossing a tile, including when backtracking.
    int column = view.x >> 4;
    if (column != wigglerColumn) {
        wigglerColumn = column;
        for (unsigned i = 0; i < course->wigglers.size(); ++i) {
            const auto &at = course->wigglers[i];
            if (!(liveWigglers & (1u << i)) && at.x >= view.x - 48 && at.x < view.x + 304) {
                wigglers.emplace_back(at, i, player.x < at.x * unit);
                liveWigglers |= 1u << i;
            }
        }
    }
    std::erase_if(wigglers, [&](Wiggler &w) {
        auto &head = w.head;
        int margin = course->wigglers[w.origin].wide ? 240 : 56;
        if (head.column() < view.x - margin || head.column() > view.x + 256 + margin ||
            head.row() > course->top + course->height + 96) {
            liveWigglers &= ~(1u << w.origin);
            return true;
        }
        // AdvanceMoveAlongGround reverses at a wall or the first
        // unsupported step. After a stomp, also turn toward a player
        // who has stayed behind the head for 40 consecutive ticks.
        if (w.pulse) {
            --w.pulse;
        }
        if (w.pause) {
            if (!--w.pause) {
                w.walkFrame = 0;
            }
        } else if (w.turn) {
            if (!--w.turn && w.angry) {
                w.walkFrame = 0;
            }
        } else {
            auto old = head;
            head.vx = gMoveSpeeds[w.angry][w.facing];
            head.vy = std::min(head.vy + 0x500, 4 * unit);
            move<Probes::CenterFoot>(head);
            bool edge = old.grounded && !head.grounded;
            if (edge) {
                head = old;
            }
            bool behind = (player.x < head.x) != w.facing;
            if (!behind) {
                w.reverse = 40;
            }
            if (edge || head.vx != gMoveSpeeds[w.angry][w.facing] || (w.angry && behind && !--w.reverse)) {
                w.facing ^= 1;
                w.turn = 8;
                w.reverse = 40;
                head.vx = 0;
            }
        }

        // AdvanceSegmentIndices advances a trailing segment an extra
        // step until its delay matches the faster walking speed.
        if (!w.pause || !head.grounded) {
            w.cursor = (w.cursor + 1) % w.trail.size();
            w.trail[w.cursor] = {head.x, head.y, gFacingAnglesY[w.facing] - int(w.turn) * gReverseAngleSteps[w.facing]};
            for (unsigned i = 1; i < w.delay.size(); ++i) {
                if (w.delay[i] > gSegmentSpacings[w.angry][i]) {
                    --w.delay[i];
                }
            }
        }
        ++w.animation;
        auto &frame = w.frames[w.animation & 15];
        if (w.pause) {
            frame = {1, static_cast<unsigned char>(((97 - w.pause) / 2) % 8)};
        } else {
            // The half-speed walk advances two frames per update
            // after the first stomp. Restart the angry clip on turns.
            w.walkFrame = (w.walkFrame + (w.angry ? 4 : 1)) % 40;
            frame = {static_cast<unsigned char>(w.angry ? 2 : 0), static_cast<unsigned char>(w.walkFrame / 2)};
        }

        if (deathTicks || transform || std::abs(player.x - head.x) > 64 * unit) {
            return false;
        }
        for (unsigned i = 0; i < 5; ++i) {
            auto p = w.point(i);
            auto &box = gSegmentColliderRows[i];
            int x = p.x + (i == 0 ? (box.x / unit) * fixedTurn(p.yaw)[1] : 0);
            if (std::abs(player.x - x) >= halfWidth + box.halfWidth) {
                continue;
            }
            int overlap = player.y - (p.y - box.y - box.halfHeight);
            if (overlap <= 0 || player.y - 2 * halfHeight >= p.y - box.y + box.halfHeight) {
                continue;
            }
            if (star) {
                advanceChain(starChainCount);
                return true;
            }
            if (diving || (!player.grounded && player.vy >= 0 && overlap <= 8 * unit)) {
                ++stomps;
                bounceFromEnemy();
                w.pulse = w.pause ? 24 : 48;
                if (!w.angry) {
                    w.angry = true;
                    w.turn = 0;
                    w.pause = 97;
                }
            } else {
                hitHazard();
            }
            break;
        }
        return false;
    });
}
} // namespace native
