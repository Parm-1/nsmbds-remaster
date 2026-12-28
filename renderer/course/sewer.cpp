#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
}

// Basabasa uses integer angles and fixed12 speeds. Only the committed
// dive changes to level flight. The rise begins after passing the player.
void Swooper::advance(const Body &player) {
    auto &b = body;
    int dx = player.x - b.x;
    if (phase == Waiting) {
        animation = (animation + 2) % (80 * 4);
        if (player.y > b.y && std::abs(dx) < 80 * unit) {
            facing = dx < 0 ? -1 : 1;
            phase = Dive;
        }
    } else if (phase == Dive) {
        b.vy = std::min(b.vy + 0x300, 2 * unit);
        b.y += b.vy;
        yaw += facing * 0x1000;
        if (player.y - b.y < 32 * unit) {
            b.vy = 2 * unit;
            phase = Turn;
            animation = 3;
        }
    } else if (phase == Turn || phase == Rise) {
        b.vx = facing * std::min(std::abs(b.vx) + 0x100, unit);
        b.vy = phase == Turn ? std::max(0, b.vy - 0x100) : std::max(-unit, b.vy - 0x40);
        b.x += b.vx;
        b.y += b.vy;
        if (phase == Turn) {
            if (yaw != std::uint16_t(facing * 0x2000)) {
                yaw += facing * 0x1000;
            } else {
                pitch = std::max(0, pitch - 0x800);
                if (!pitch && !b.vy && (player.x - b.x) * facing < 0) {
                    phase = Rise;
                    animation = 0;
                }
            }
        }
        animation = (animation + (phase == Turn ? 3 : 4)) % (36 * 4);
    }
}

void Stage::advanceSewerEnemies(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    auto &p = player;
    auto overlap = [&](int x, int y, int radius) {
        return std::abs(p.x - x) < halfWidth + radius && std::abs(p.y - halfHeight - y) < halfHeight + radius;
    };
    auto projectile = [&](int x, int y) {
        auto shot = std::ranges::find_if(shots, [&](const Body &b) {
            return std::abs(b.x - x) < 11 * unit && std::abs(b.y - 4 * unit - y) < 11 * unit;
        });
        if (shot == shots.end()) {
            return false;
        }
        shots.erase(shot);
        return true;
    };
    for (auto &bat : swoopers) {
        auto &b = bat.body;
        if (bat.phase == Swooper::Gone || b.column() < view.x - 96 || b.column() > view.x + 352 ||
            b.row() < view.y - 96 || b.row() > view.y + 288) {
            continue;
        }
        bat.advance(p);
        if (!shots.empty() && projectile(b.x, b.y - 8 * unit)) {
            bat.phase = Swooper::Gone;
        } else if (overlap(b.x, b.y - 8 * unit, 8 * unit)) {
            if (star || slipping) {
                bat.phase = Swooper::Gone;
            } else if (diving || (!p.grounded && p.vy > 0 && p.y < b.y - 8 * unit)) {
                bat.phase = Swooper::Gone;
                ++stomps;
                if (!diving) {
                    bounceFromEnemy();
                }
            } else if (hitHazard()) {
                return;
            }
        }
    }
    for (auto &plant : groundPlants) {
        auto &b = plant.base;
        if (plant.defeated || b.column() < view.x - 96 || b.column() > view.x + 352 || b.row() < view.y - 96 ||
            b.row() > view.y + 288) {
            continue;
        }
        // FindNearest rounds the upward-positive world position down
        // before subtracting the two centres.
        plant.advance(p.column(), -((height() / 2 - p.y) >> 12));
        if (std::abs(b.x - p.x) > 40 * unit && shots.empty()) {
            continue;
        }
        // The moving jaw and the narrow stalk have separate colliders.
        auto [c, s] = fixedTurn(plant.yaw);
        auto head = course->plantHeads[plant.age / 2];
        int x = b.x + ((head.x * c + head.z * s + 2048) >> 12), y = b.y - head.y;
        if (!shots.empty() && (projectile(x, y) || projectile(b.x, b.y - 8 * unit))) {
            plant.defeated = true;
        } else if (overlap(x, y, 8 * unit) || (std::abs(p.x - b.x) < halfWidth + 4 * unit && p.y > b.y - 16 * unit &&
                                               p.y - 2 * halfHeight < b.y)) {
            if (star || slipping) {
                plant.defeated = true;
            } else if (hitHazard()) {
                return;
            }
        }
    }
}

void Stage::advanceWater(const Body &before) {
    ++waterTicks;
    const auto &water = *course->water;
    if (!course->waterSwitch || course->waterSwitch->event != water.event) {
        return;
    }
    // Block::AdvanceActivate lowers the top to four pixels above
    // the floor after two contacts. Its two animation steps set the
    // event, then Surface::AdvanceMoveByFlags arms the rising edge.
    bool pressed = switchContacts >= 2;
    if (pressed) {
        if (switchContacts < 5) {
            ++switchContacts;
        } else {
            waterRise = std::min(waterRise + water.speed, water.rise * unit);
        }
    }
    auto &p = player;
    auto button = *course->waterSwitch;
    int x = button.x * unit, top = (button.y + (pressed ? 12 : 0)) * unit;
    if (p.vy >= 0 && before.y <= top && p.y >= top && p.x >= x - 5 * unit && p.x < x + 21 * unit) {
        p.y = top;
        p.vy = 2 * unit;
        p.grounded = true;
        groundTimer = 4;
        startFall = false;
        if (!pressed) {
            ++switchContacts;
        }
        return;
    }
    if (!pressed) {
        switchContacts = 0;
    }
    if (p.y - 4 * unit >= top && p.y - height() < (button.y + 16) * unit) {
        int left = x - 8 * unit, right = x + 25 * unit;
        if ((before.x >= right && p.x < right) || (before.x <= left && p.x > left)) {
            p.x = before.x >= right ? right : left;
            p.vx = 0;
        }
    }
}

// Covers, gate hinges and scroll limits are loaded with the view. Only
// the broken bits and hinge timer change during play.
void Stage::advanceChute(const Body &before, bool diving) {
    auto &p = player;
    if (p.vy >= 0) {
        for (size_t i = 0; i < course->manholes.size(); ++i) {
            auto cover = course->manholes[i];
            int y = cover.y * unit;
            if (before.y > y || p.y < y - unit || std::abs(p.x - cover.x * unit) >= 21 * unit || openManholes[i]) {
                continue;
            }
            p.y = y;
            p.vy = 2 * unit;
            slideSide = wallGrace = 0;
            // The break phase keeps the dive active through stacked covers.
            p.grounded = !(diving || pound.cover);
            if (!p.grounded) {
                openManholes[i] = true;
                groundTimer = 0;
                pound = {GroundPound::Phase::Break, 0, 0, false, true};
            }
            break;
        }
    }
    for (size_t i = 0; i < course->gates.size(); ++i) {
        const auto &gate = course->gates[i];
        auto &age = gateAges[i];
        int x = gate.x * unit, y = gate.y * unit;
        // Inactive gates only need a point test outside the swing radius.
        if (!age && (std::abs(p.x - x) > 56 * unit || std::abs(p.y - y) > 80 * unit)) {
            continue;
        }
        if (age > gateOpen) {
            if (++age == gateOpen + 13) {
                age = 0;
            }
        } else if (age == gateOpen) {
            // WBen switches its solid bounds on the last swing step.
            // A vertical flap becomes a walkable bridge across the shaft.
            if (!gate.horizontal()) {
                int dx = (p.x - x) * ((gate.facing & 1) ? -1 : 1);
                int top = y - 8 * unit;
                if (dx >= -5 * unit && dx <= 47 * unit && p.vy >= 0 && before.y <= top && p.y >= top) {
                    p.y = top;
                    p.grounded = true;
                    p.vy = 2 * unit;
                    groundTimer = 0;
                }
            }
            int offset = (p.x - x) >> 12;
            bool left = gate.horizontal() ? gate.facing >= 6 : (gate.facing & 1);
            if (offset < (left ? -50 : -16) || offset > (left ? 18 : 53) ||
                std::abs(p.y - height() / 2 - y) > 64 * unit) {
                ++age;
            }
            continue;
        } else if (age) {
            // Horizontal gates move twice as fast and stop blocking on contact.
            age = std::min(gateOpen, unsigned(age) + (gate.horizontal() ? 2u : 1u));
        }
        if (age >= gateOpen) {
            continue;
        }
        if (!gate.horizontal()) {
            int top = gate.facing < 2 ? y - 42 * unit : y;
            int bottom = gate.facing < 2 ? y : y + 40 * unit;
            if (p.y <= top || p.y - height() >= bottom) {
                continue;
            }
            bool fromRight = before.x >= x + 17 * unit && p.x < x + 17 * unit;
            bool fromLeft = before.x <= x - 16 * unit && p.x > x - 16 * unit;
            if (fromRight || fromLeft) {
                p.x = x + (fromRight ? 17 : -16) * unit;
                p.vx = 0;
                if (!age && fromRight == bool(gate.facing & 1)) {
                    age = 1;
                }
            }
            continue;
        }
        int dx = (p.x - x) * (gate.facing >= 6 ? -1 : 1);
        if (age || dx < -5 * unit || dx > 47 * unit) {
            continue;
        }
        int top = y - 8 * unit;
        if (p.vy >= 0 && before.y <= top && p.y >= top) {
            p.y = top;
            if (gate.opensDown() && dx > (gate.facing == 7 ? 8 : 10) * unit) {
                // BOUNDS_OPTION_FLAG_NO_TOP_CONTACT_FLAGS leaves falling
                // velocity intact when the flap releases below the feet.
                age = 2;
            } else {
                p.grounded = true;
                p.vy = 2 * unit;
                groundTimer = 0;
            }
        } else if (p.vy < 0 && p.y - height() < y + 8 * unit && before.y - height() >= y) {
            if (!gate.opensDown() && dx > 4 * unit) {
                age = 2;
            } else {
                p.y = y + 8 * unit + height();
                p.vy = 0;
            }
        }
    }
}

// WBen angles use a full turn of 65536. Mirror the same textured mesh
// for opposing directions. The return includes three half-step vibrations.
int Stage::gateTurn(const Course::Gate &gate, unsigned age) {
    constexpr int rest[] = {0x8000, 0x8000, 0, 0, -0x4000, 0x4000, -0x4000, 0x4000};
    int angle = rest[gate.facing];
    int swing = std::clamp(int(age) - 1, 0, 16) * 0x400;
    if (age > gateOpen) {
        constexpr int wobble[] = {0, -512, 512, -512, 0};
        unsigned step = age - gateOpen;
        if (step <= 4) {
            swing += wobble[step];
        } else {
            swing -= int(step - 5) * 0x800;
        }
    }
    return angle - swing;
}

void Stage::crossSideExit(const Body &before) {
    if (!level || !before.vx) {
        return;
    }
    for (const auto &exit : course->sideExits) {
        // The swimming pose reaches one pixel farther into the exit.
        // Preserve the fractional position before the edge clamp.
        int reach = swimming ? 3 : 2;
        bool reached = exit.left ? player.x < (course->left + reach) * unit
                                 : player.x >= (course->left + course->width - reach) * unit;
        if (!reached || exit.left != (before.vx < 0) || player.y <= exit.top * unit ||
            player.y > (exit.top + 32) * unit) {
            continue;
        }
        if (auto target = level->destination(course->address.area, exit.entry, true)) {
            transit.destination = target;
            transit.exit = target->find(exit.entry);
            transit.sideExit = true;
            transit.wait = Transit::sideClose;
            player.vx = player.vy = 0;
        }
        return;
    }
}

void Stage::followChute(int oldY, const Body &before) {
    auto &p = player;
    // Side contact can cancel the next velocity after the full step.
    auto &button = course->waterSwitch;
    bool blocked = slideSide || (button && (p.x == (button->x - 8) * unit || p.x == (button->x + 25) * unit));
    int vx = !p.vx && (p.x == before.x + before.vx || (blocked && p.x != before.x)) ? before.vx : p.vx;
    followHall(p.x, before.x, vx);
    if (auto fence = course->cameraFence; fence && oldY <= fence->y && cameraX >= fence->x - 128) {
        cameraX = fence->x - 128;
        leadLimited = true;
        cameraLead = std::max(0, fence->x * unit - p.x);
    }
    if (auto stop = course->upperStop; stop && (!course->chuteCorner || oldY < course->chuteCorner->y) &&
                                       cameraX >= stop->x - 256 && p.x < stop->x * unit) {
        cameraX = stop->x - 256;
        leadLimited = true;
        cameraLead = std::clamp((cameraX + 128) * unit - p.x, 0, 32 * unit);
    }
    cameraY = std::clamp(oldY, p.row() - course->walking.lower, p.row() - course->walking.upper);
    if (auto maze = course->mazeCorner; maze && p.x >= maze->x * unit && oldY >= maze->y) {
        cameraY = std::max(cameraY, maze->y);
    }
    if (auto corner = course->chuteCorner; corner && oldY >= corner->y) {
        cameraY = std::max(cameraY, corner->y);
        if (cameraX < corner->x) {
            cameraX = corner->x - 1;
            leadLimited = true;
            cameraLead = std::clamp((cameraX + 128) * unit - p.x, -32 * unit, 0);
        }
    }
}
} // namespace native
