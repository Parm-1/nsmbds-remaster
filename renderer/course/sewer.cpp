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

void Stage::firePlantShot(int x, int y) {
    int dx = player.column() - (x >> 12);
    bool far = std::abs(dx) >= 80;
    int vx = far ? 0xe00 : 0xb00, vy = far ? 0x500 : 0xb00;
    plantShots.push_back({x, y, dx < 0 ? -vx : vx, player.y - height() / 2 < y ? -vy : vy});
}

bool Stage::advancePlantShots(Course::ViewOrigin view, int halfWidth, int halfHeight) {
    // Projectiles outlive the plant. Use the same two fixed-point
    // diagonals and three-pixel contact box as Projectile::SetupDiagonal.
    for (auto it = plantShots.begin(); it != plantShots.end();) {
        auto &shot = *it;
        if (shot.column() < view.x - 8 || shot.column() > view.x + 264 || shot.row() < view.y - 8 ||
            shot.row() > view.y + 200) {
            it = plantShots.erase(it);
            continue;
        }
        shot.x += shot.vx;
        shot.y += shot.vy;
        if (std::abs(player.x - shot.x) < halfWidth + 3 * unit &&
            std::abs(player.y - halfHeight - shot.y) < halfHeight + 3 * unit) {
            it = plantShots.erase(it);
            if (!star && hitHazard()) {
                return true;
            }
        } else {
            ++it;
        }
    }
    return false;
}

void Stage::advanceSewerEnemies(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    auto &p = player;
    auto overlap = [&](int x, int y, int radius) {
        return std::abs(p.x - x) < halfWidth + radius && std::abs(p.y - halfHeight - y) < halfHeight + radius;
    };
    auto projectile = [&](int x, int y, int radius = 8) {
        auto shot = std::ranges::find_if(shots, [&](const Body &b) {
            return std::abs(b.x - x) < (radius + 3) * unit && std::abs(b.y - 4 * unit - y) < (radius + 3) * unit;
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
                advanceChain(star ? starChainCount : slipChainCount);
                bat.phase = Swooper::Gone;
            } else if (diving || (!p.grounded && p.vy > 0 && p.y < b.y - 8 * unit)) {
                bat.phase = Swooper::Gone;
                scoreStomp();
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
        int reach = plant.giant ? 128 : 96;
        if (plant.defeated || b.column() < view.x - reach || b.column() > view.x + 256 + reach ||
            b.row() < view.y - reach || b.row() > view.y + 192 + reach) {
            continue;
        }
        int oldY = b.y;
        if (course->bellows && b.column() == course->bellows->base.x) {
            b.y = (course->bellows->base.y - 74) * unit - unit / 2 - bellows.corkRise;
            if (bellows.flight) {
                plant.defeated = bellows.flight > 40;
                continue;
            }
        } else if (roomRules.conveyors && plant.age >= 0) {
            // Pakkun has one floor probe and no wall or ledge sensors.
            // A belt can take it off the end, opening a low passage.
            b.x += beltSpeed(b);
            b.vy = std::min(b.vy + 0x300, 4 * unit);
            b.y += b.vy;
            int floor = b.y & -(16 * unit);
            b.grounded = oldY <= floor && (flags(b.x, b.y) & 0x190000);
            if (b.grounded) {
                b.y = floor;
                b.vy = 0;
            } else if (b.row() > course->top + course->height + reach) {
                plant.defeated = true;
                continue;
            }
        } else if (plant.age >= 0 && !course->scrollPath.empty()) {
            // Pakkun can transfer between the rising platforms and a
            // passing rider platform. Gravity precedes the line test.
            b.vy = std::min(b.vy + 0x300, 4 * unit);
            b.y += b.vy;
            b.grounded = false;
            if (!landOnLift(b, oldY, false)) {
                int top = b.y & -(16 * unit);
                if (oldY <= top && (flags(b.x, b.y) & 0x190000)) {
                    b.y = top;
                    b.vy = 0;
                    b.grounded = true;
                }
            }
        }
        // FindNearest rounds the upward-positive world position down
        // before subtracting the two centres.
        auto offsetX = [&](Course::HeadPosition node) {
            auto [c, s] = fixedTurn(plant.yaw);
            return (node.x * c + node.z * s + 2048) >> 12;
        };
        int target = p.column();
        if (plant.shooting && plant.age >= 0) {
            // The attacking plant aims from the previous head pose.
            target -= offsetX(course->shootingPoses[plant.age / 2].muzzle) >> 12;
        }
        plant.advance(target, -((height() / 2 - p.y) >> 12));
        // The projectile becomes active after the clip reaches the fire
        // frame and the pool runs its entry step.
        if (plant.shooting && plant.age == 2 * GroundPlant::fireFrame + 3 && plantShots.size() < maxPlantShots) {
            auto muzzle = course->shootingPoses[GroundPlant::fireFrame].muzzle;
            int x = b.x + offsetX(muzzle);
            int y = oldY - muzzle.y;
            firePlantShot(x, y);
        }
        int scale = plant.giant ? 2 : 1;
        if (std::abs(b.x - p.x) > 40 * scale * unit && shots.empty()) {
            continue;
        }
        // The moving jaw and the narrow stalk have separate colliders.
        auto [c, s] = fixedTurn(plant.yaw);
        auto head = plant.shooting ? course->shootingPoses[plant.age / 2].head : course->plantHeads[plant.age / 2];
        auto offset = std::int64_t(head.x) * c + std::int64_t(head.z) * s;
        int x = b.x + int((scale * offset + 2048) >> 12), y = b.y - head.y * scale;
        int jaw = plant.giant ? 13 : 8, stalk = plant.giant ? 6 : 4;
        if (!shots.empty() && (projectile(x, y, jaw) || projectile(b.x, b.y - scale * 8 * unit))) {
            plant.defeated = !plant.giant || ++plant.hits >= 3;
        } else if (overlap(x, y, jaw * unit) || (std::abs(p.x - b.x) < halfWidth + stalk * unit &&
                                                 p.y > b.y - scale * 16 * unit && p.y - 2 * halfHeight < b.y)) {
            if (star || slipping) {
                advanceChain(star ? starChainCount : slipChainCount);
                plant.defeated = true;
            } else if (hitHazard()) {
                return;
            }
        }
    }
}

// Surface::AdvanceWave. Keep the base offset separate from the visible
// oscillation. Both swimming and the surface mesh use the same fixed12 rise.
void Stage::advanceTide(const Course::Water &water) {
    auto &w = tide;
    if (w.phase == Tide::Cycle) {
        // Six segments on creation, then only the last two on each reversal.
        static constexpr struct {
            int speed, offset;
        } signs[] = {{1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}, {-1, -1}};
        unsigned segment = w.index >> 5;
        w.speed += (water.speed >> 5) * signs[segment].speed;
        int delta = w.speed * signs[segment].offset;
        if (w.falling) {
            delta = -delta;
        }
        w.offset += segment ? delta >> 1 : delta;
        waterRise = w.offset;
        if (!--w.index) {
            w.phase = Tide::Move;
        }
        return;
    }
    if (w.phase == Tide::Move) {
        int limit = water.rise * unit;
        w.offset += w.falling ? -water.speed : water.speed;
        // The home test is strict. Reaching exactly zero costs one more tick.
        if (w.falling ? w.offset < 0 : w.offset >= limit) {
            w.offset = w.falling ? 0 : limit;
            w.delay = 60 * int(w.falling ? water.holds & 15 : water.holds >> 4);
            w.falling = !w.falling;
            w.amplitude = 0x8000;
            w.phase = Tide::Damp;
        }
        waterRise = w.offset;
        return;
    }
    if (w.phase == Tide::Hold) {
        if (w.delay) {
            --w.delay;
        } else if (!w.index) {
            // The restart tick retains the previous sample.
            w.speed = water.speed;
            w.index = 63;
            w.phase = Tide::Cycle;
            return;
        }
    }
    waterRise = w.offset + ((w.amplitude * fixedTurn(w.index << 9)[1] + 0x800) >> 12);
    w.index = (w.index + (w.offset ? 1 : -1)) & 127;
    if (w.phase == Tide::Damp) {
        w.amplitude -= 0x80;
        if (w.amplitude <= 0x3000) {
            w.phase = Tide::Hold;
        }
    }
}

void Stage::advanceBarrels(const Body &before) {
    // Barrel's AngleLine is 56 pixels wide, 16 above the cylinder's
    // centre. Keep both the old and new height for the crossing test.
    int surface = course->water->level * unit - waterRise;
    auto &p = player;
    for (auto &b : barrels) {
        int oldTop = b.y - 16 * unit;
        bool attached = b.ridden && before.grounded && p.vy >= 0 && std::abs(p.x - b.x) <= 28 * unit;
        if (!attached && b.ridden) {
            b.spin = 20;
            if (b.phase == Barrel::Sink) {
                b.phase = Barrel::Recover;
            } else {
                b.phase = Barrel::Rise;
                b.velocity = 0;
            }
        }
        switch (b.phase) {
            case Barrel::Float:
                b.y = surface;
                break;
            case Barrel::Lower:
                // AdvanceLowerState settles four pixels before sinking.
                if (b.y > surface + 4 * unit) {
                    b.phase = Barrel::Sink;
                    b.y = surface + 4 * unit;
                    b.velocity = 0;
                } else {
                    b.velocity += 0xc0;
                }
                break;
            case Barrel::Sink:
                // AdvanceSinkWithRiderState halves the first downward
                // step within 20 pixels of the surface.
                if (!b.velocity && b.y < surface + 20 * unit) {
                    b.velocity = 0x80;
                } else if (b.velocity <= 0x2000) {
                    b.velocity += 0x100;
                }
                if (b.y > surface + 64 * unit) {
                    b.phase = Barrel::Recover;
                    p.vy = -unit;
                    p.grounded = attached = false;
                    b.spin = 20;
                }
                break;
            case Barrel::Recover:
            case Barrel::Rise:
                b.velocity = std::max(-0x4000, b.velocity - (b.phase == Barrel::Recover ? 0x100
                                                             : !largeBody(form)         ? 0x800
                                                                                        : 0x1000));
                if (b.y < surface) {
                    b.y = surface;
                    b.velocity = 0;
                    b.phase = Barrel::Float;
                    b.spin = 20;
                }
                break;
        }
        b.y += b.velocity;
        if (b.spin) {
            --b.spin;
            b.turn += 0x400;
        }
        int top = b.y - 16 * unit;
        bool landing = !b.ridden && p.vy >= 0 && before.y <= oldTop && p.y >= top && std::abs(p.x - b.x) <= 28 * unit;
        if (attached || landing) {
            if (!b.ridden) {
                b.phase = Barrel::Lower;
                b.velocity = 0;
            }
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = true;
            pound = {};
            groundTimer = 4;
            startFall = false;
        }
        b.ridden = attached || landing;
    }
}

void Stage::hitCeilingSwitch(const Body &before, int column, int row, unsigned &contacts) {
    auto &p = player;
    int x = column * unit;
    bool pressed = contacts >= 2;
    // The switch is on the ceiling. A single underside hit starts
    // the animation, even when the player is swimming.
    int bottom = (row + (pressed ? 4 : 16)) * unit;
    if (p.vy < 0 && p.x >= x - 5 * unit && p.x < x + 21 * unit && before.y - height() >= bottom &&
        p.y - height() <= bottom) {
        // ResolveBlockPlayerContact gives the inverted sewer cap a
        // downward velocity and starts its first animation step on contact.
        bool cap = course->upperWaterSwitch.has_value();
        p.y = bottom + height() - (cap ? unit : 0);
        p.vy = cap ? 2 * unit : 0;
        if (!pressed) {
            contacts = cap ? 3 : 2;
        }
    }
}

void Stage::advanceSewerWater(const Body &before) {
    const auto &water = *course->water;
    const auto &upper = *course->upperWaterSwitch;
    auto flag = [](unsigned &contacts, unsigned short &timer, const Course::WaterSwitch &button) {
        if (timer && !--timer) {
            contacts = 0;
        }
        // Both caps run Block::AdvanceActivate for two ticks after
        // contact. The upright switch counts the two floor contacts first.
        if (contacts >= 2 && contacts < 5) {
            contacts = contacts == 2 ? 4 : contacts + 1;
            if (contacts == 5) {
                timer = currentPauseTicks + button.resetDelay;
            }
        }
        return timer > button.resetDelay;
    };
    bool lowerSet = flag(switchContacts, waterTimer, *course->waterSwitch);
    bool upperSet = flag(upperSwitchContacts, upperWaterTimer, upper);

    // Surface::AdvanceMoveByFlags finishes one full stroke before it
    // samples another flag edge, even if a timer expired mid-stroke.
    int step = water.rise * unit;
    int target = ((raisedWaterFlags & 1) + (raisedWaterFlags >> 1)) * step;
    sewerRiseStep = std::clamp(target - waterRise, -water.speed, water.speed);
    if (sewerRiseStep) {
        waterRise += sewerRiseStep;
    } else if (lowerSet != bool(raisedWaterFlags & 1)) {
        raisedWaterFlags ^= 1;
    } else if (raisedWaterFlags && upperSet != bool(raisedWaterFlags & 2)) {
        raisedWaterFlags ^= 2;
    }
    if (lowerSet) {
        hitCeilingSwitch(before, upper.x, upper.y, upperSwitchContacts);
    }
}

void Stage::advanceWater(const Body &before) {
    ++waterTicks;
    const auto &water = *course->water;
    if (water.holds) {
        advanceTide(water);
        return;
    }
    if (!course->waterSwitch || course->waterSwitch->event != water.event) {
        if (!barrels.empty()) {
            advanceBarrels(before);
        }
        return;
    }
    // Block::AdvanceActivate lowers the top to four pixels above
    // the floor after two contacts. Its two animation steps set the
    // event, then Surface::AdvanceMoveByFlags arms the rising edge.
    const auto &button = *course->waterSwitch;
    if (course->upperWaterSwitch) {
        advanceSewerWater(before);
    } else {
        if (waterTimer) {
            --waterTimer;
            // The falling edge arms the drain. The button stays down while
            // the surface returns to its starting height.
            if (waterTimer < button.resetDelay) {
                waterRise = std::max(0, waterRise - water.speed);
                if (!waterTimer) {
                    switchContacts = 0;
                }
            }
        }
        bool pressed = switchContacts >= 2;
        if (pressed) {
            if (switchContacts < 5) {
                if (++switchContacts == 5 && button.resetDelay) {
                    // WriteFlagAndFlagTimer counts in tens of gameplay ticks.
                    waterTimer = 0x36 * 10 + button.resetDelay;
                }
            } else if (!button.resetDelay || waterTimer > button.resetDelay) {
                waterRise = std::min(waterRise + water.speed, water.rise * unit);
            }
        }
    }
    bool pressed = switchContacts >= 2;
    if (!barrels.empty()) {
        advanceBarrels(before);
    }
    auto &p = player;
    int x = button.x * unit;
    if (button.inverted) {
        hitCeilingSwitch(before, button.x, button.y, switchContacts);
        return;
    }
    int top = (button.y + (pressed ? 12 : 0)) * unit;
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

void Stage::setRedTiles(bool active) {
    // The outline is immutable course data. Restoring it directly
    // keeps repeated presses out of the permanent tile undo list.
    for (auto cell : course->redTiles) {
        course->storeTile(cell.column, cell.row, active ? Course::redPanel : cell.outline);
        dirty.push_back({cell.column, cell.row});
    }
}

// Block::AdvanceUntilTimerEnds uses the shared 54 x 10 tick timer.
// Only the two edges of the timer change collision or dirty the terrain.
void Stage::advanceRedSwitch(const Body &before) {
    if (redTicks) {
        if (!--redTicks) {
            setRedTiles(false);
            switchContacts = 0;
        }
        return;
    }
    if (switchContacts >= 2) {
        if (++switchContacts == 5) {
            setRedTiles(true);
            redTicks = 540;
        }
        return;
    }
    auto at = *course->redSwitch;
    if (at.inverted) {
        hitCeilingSwitch(before, at.x, at.y, switchContacts);
        return;
    }
    auto &p = player;
    int top = (at.y + 1) * unit;
    if (p.vy >= 0 && before.y <= top && p.y >= top && p.x >= (at.x - 5) * unit && p.x < (at.x + 21) * unit) {
        p.y = top;
        p.vy = 2 * unit;
        p.grounded = true;
        groundTimer = 4;
        ++switchContacts;
    } else {
        switchContacts = 0;
    }
}

// Covers, gate hinges and scroll limits are loaded with the view. Only
// the broken bits and hinge timer change during play.
bool Stage::advanceChute(const Body &before, bool diving) {
    bool gateContact = false;
    auto &p = player;
    if (course->redSwitch) {
        advanceRedSwitch(before);
    }
    if (p.vy >= 0 && !p.grounded) {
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
        // Sliding down the back of an upright gate can catch the
        // side probe even if the step started one pixel inside it.
        // The same face becomes solid on a downward gate's sixth step.
        bool back = (!gate.facing && !age && p.y > y - 40 * unit && p.y < y - 4 * unit + height()) ||
                    (gate.facing == 5 && age >= 10 && age <= gateOpen && p.y > y && p.y < y + 50 * unit);
        if (back && before.vx < 0 && before.x >= x + 16 * unit && p.x <= x + 17 * unit) {
            p.x = x + 17 * unit;
            p.vx = 0;
            if (p.vy > 0 && !p.grounded) {
                slideSide = -1;
                wallGrace = 4;
            }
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
            int bottom = gate.facing < 2 ? y - 4 * unit : y + 40 * unit;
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
                    gateContact = true;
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
    return gateContact;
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
        int reach = exit.pipe ? 1 : swimming ? 3 : 2;
        bool reached = exit.left ? player.x < (course->left + reach) * unit
                                 : player.x >= (course->left + course->width - reach) * unit;
        if (!reached || exit.left != (before.vx < 0) || player.y <= exit.top * unit ||
            player.y > (exit.top + exit.height) * unit) {
            continue;
        }
        if (auto target = level->destination(exit.area, exit.entry, !exit.pipe)) {
            transit.destination = target;
            transit.exit = target->find(exit.entry);
            transit.sideExit = true;
            transit.swapScreens = exit.pipe;
            transit.fromBottom = transit.swapScreens;
            transit.wait = transit.sideDelay();
            player.vx = player.vy = 0;
        }
        return;
    }
}

void Stage::followChute(int oldY, const Body &before, bool gateContact) {
    auto &p = player;
    // Side contact can cancel the next velocity after the full step.
    auto &button = course->waterSwitch;
    bool blocked =
        slideSide || gateContact || (button && (p.x == (button->x - 8) * unit || p.x == (button->x + 25) * unit));
    int vx = !p.vx && (p.x == before.x + before.vx || (blocked && p.x != before.x)) ? before.vx : p.vx;
    followHall(p.x, before.x, vx);
    // The upper passage can rise above the fence after passing its
    // right edge. Do not pull the camera back across the left stop.
    if (auto fence = course->cameraFence; fence && oldY <= fence->y && cameraX >= fence->x - 128 &&
                                         p.x < (fence->x + 128) * unit) {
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
    for (auto limit : course->scrollLimits) {
        if (p.x < limit.left * unit || p.x >= limit.right * unit) {
            continue;
        }
        if (limit.floor && oldY <= limit.y) {
            cameraY = std::min(cameraY, limit.y);
        } else if (!limit.floor && oldY >= limit.y) {
            cameraY = std::max(cameraY, limit.y);
            if (limit.right - limit.left <= 256) {
                cameraX = std::min(cameraX, limit.right - 256);
            }
        }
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
