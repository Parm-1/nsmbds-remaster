#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
}

// Covers, gate hinges and scroll limits are loaded with the view. Only
// the broken bits and hinge timer change during play.
void Stage::advanceChute(const Body &before, bool diving) {
    auto &p = player;
    if (p.vy >= 0) {
        for (size_t i = 0; i < course->manholes.size(); ++i) {
            auto cover = course->manholes[i];
            int y = cover.y * unit;
            if (before.y > y || p.y < y || std::abs(p.x - cover.x * unit) >= 21 * unit || openManholes[i]) {
                continue;
            }
            p.y = y;
            p.vy = 2 * unit;
            slideSide = wallGrace = 0;
            p.grounded = !diving;
            if (diving) {
                openManholes[i] = true;
                groundTimer = 0;
                pound = {GroundPound::Phase::Break, 0, 0, false, true};
            }
            break;
        }
    }
    for (size_t i = 0; i < course->leftGates.size(); ++i) {
        auto &gateAge = gateAges[i];
        auto gate = course->leftGates[i];
        // The pivot is at the top. The flap swings towards the left
        // and stays out of the way while the player passes underneath.
        int x = gate.x * unit;
        int y = gate.y * unit;
        if (gateAge && gateAge < gateOpen) {
            ++gateAge;
        }
        if (p.y > y && p.y - height() < y + 40 * unit) {
            if (gateAge < gateOpen && before.x >= x + 17 * unit && p.x < x + 17 * unit) {
                p.x = x + 17 * unit;
                p.vx = 0;
                if (!gateAge) {
                    gateAge = 1;
                }
            } else if (!gateAge && before.x <= x - 16 * unit && p.x > x - 16 * unit) {
                p.x = x - 16 * unit;
                p.vx = 0;
            }
        }
        if (gateAge == gateOpen && std::abs(p.x - x) > 64 * unit) {
            gateAge = 0;
        }
    }
}

void Stage::followChute(int oldY, int oldX) {
    auto &p = player;
    followHall(p.x, oldX, p.vx);
    if (auto stop = course->upperStop; stop && cameraX >= stop->x - 256 && p.x < stop->x * unit) {
        cameraX = stop->x - 256;
        leadLimited = true;
        cameraLead = std::clamp((cameraX + 128) * unit - p.x, 0, 32 * unit);
    }
    cameraY = std::clamp(oldY, p.row() - course->walking.lower, p.row() - course->walking.upper);
}
} // namespace native
