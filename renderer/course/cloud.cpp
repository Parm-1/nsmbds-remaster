// SPDX-License-Identifier: GPL-3.0-or-later
#include "movement.hpp"
#include <algorithm>
#include <bit>
#include <cstdlib>

namespace native {
namespace {
constexpr int unit = Body::unit;
using Shell = CloudRider::Shell;
constexpr int rise = 32, wait = 56;
} // namespace

bool Stage::hitHazard() {
    if (exitProtection || transform || protection || deathTicks) {
        return false;
    }
    if (!largeBody(form)) {
        die();
    } else {
        pound = {};
        changeForm(Form::Small);
        protection = 60;
    }
    return true;
}

void FirebarMotion::advance(const Course::Firebar &bar, Course::ViewOrigin view) {
    // Kind 0x38 tests a 31-by-31 tile spawn rectangle. Leave the
    // animation at angle zero on the entry step.
    int x = bar.x - view.x, y = bar.y - view.y;
    if (x < -248 || x >= 256 + 248 || y < -248 || y >= 192 + 248) {
        active = false;
        age = 0;
    } else if (active) {
        ++age;
    } else {
        active = true;
    }
}

bool FirebarMotion::touches(const Course::Firebar &bar, int x, int y, int halfWidth, int halfHeight) const {
    if (!active) {
        return false;
    }
    x -= bar.x * unit;
    y -= bar.y * unit;
    int reach = (bar.reach() + 4) * unit;
    if (std::abs(x) >= reach + halfWidth || std::abs(y) >= reach + halfHeight) {
        return false;
    }
    // Firebar1 has an eight-pixel hub and four-pixel segment colliders.
    if (std::abs(x) < halfWidth + 8 * unit && std::abs(y) < halfHeight + 8 * unit) {
        return true;
    }
    auto [dx, dy] = stride(bar);
    halfWidth += 4 * unit;
    halfHeight += 4 * unit;
    for (int i = 1; i <= bar.count; ++i) {
        if (std::abs(x - i * dx) < halfWidth && std::abs(y - i * dy) < halfHeight) {
            return true;
        }
        if (bar.opposite && std::abs(x + i * dx) < halfWidth && std::abs(y + i * dy) < halfHeight) {
            return true;
        }
    }
    return false;
}

void BurnerMotion::advance(const Course::Burner &jet, Course::ViewOrigin view) {
    // The long burner has a seven-tile spawn box. Once created, the
    // two sizes use different retirement bounds in TryInitOnCreate.
    int x = jet.x - view.x, y = jet.y - view.y;
    if (active) {
        int margin = jet.cycling ? 176 : 80;
        if (x < -margin || x >= 256 + margin || y < -margin || y >= 192 + margin) {
            active = false;
            return;
        }
    } else {
        // ReactiveObject expands the spawn viewport asymmetrically.
        int radius = jet.cycling ? 56 : 8;
        if (x < -32 - radius || x > 256 + 48 + radius || y < -16 - radius || y > 192 + 32 + radius) {
            return;
        }
        active = shown = true;
        frame = 0;
        scale = unit;
        timer = 90;
        return;
    }
    if (++frame == frames) {
        frame = 0;
    }
    if (!jet.cycling) {
        return;
    }
    // AdvanceBurnerShown starts at full size on creation. On subsequent
    // cycles growth overlaps the first eight updates of the 90-tick timer.
    if (!shown) {
        if (!--timer) {
            shown = true;
            timer = 90;
        }
    } else if (timer && --timer) {
        scale = std::min(unit, scale + 0x1e0);
    } else {
        scale -= 0x1e0;
        if (scale < 0x100) {
            scale = 0x100;
            shown = false;
            timer = 120;
        }
    }
}

bool BurnerMotion::touches(const Course::Burner &jet, int x, int y, int halfWidth, int halfHeight) const {
    // AdvanceBurnerShown records contacts after scaling, including its
    // last update. Entering the shown state only sets the timer.
    if (!active || (jet.cycling && (shown ? timer == 90 : timer != 120))) {
        return false;
    }
    // The short downward flame has four extra pixels on each side
    // of its center. Long burners shrink their offset and both extents.
    int length = jet.cycling ? 48 : jet.dy > 0 ? 24 : 20;
    int offset = (length + 8) * scale;
    int dx = x - jet.x * unit - jet.dx * offset;
    int dy = y - jet.y * unit - jet.dy * offset;
    return std::abs(dx) < halfWidth + (jet.dx ? length : 5) * scale &&
           std::abs(dy) < halfHeight + (jet.dy ? length : 5) * scale;
}

// The loop changes which columns are visible, not the saved contents
// of the course. Repeated mistakes must not grow the tile undo history.
void Stage::setRegionLoop(bool active) {
    region.pending = active;
    for (auto &panel : course->regions[region.number - 1].panels) {
        if (active) {
            // Preserve any coins or bricks changed during an earlier visit.
            panel.normal = course->terrain.cells[panel.y][panel.x];
        }
        course->storeTile(panel.x, panel.y, active ? panel.loop : panel.normal);
        dirty.push_back({panel.x, panel.y});
    }
}

// TileMapView::ActivateRegionPartAtPlayer and UpdateActiveRegionPart.
// Bounds are open, except that the left edge of each entry is inclusive.
void Stage::advanceRegion() {
    const int x = player.x, y = player.y;
    auto inside = [&](const Course::RegionPart &part) {
        return x > part.left * unit && x < part.right * unit && y > part.top * unit && y < part.bottom * unit;
    };
    if (!region.number) {
        for (unsigned i = 0; i < course->regions.size(); ++i) {
            if (inside(course->regions[i])) {
                region.number = i + 1;
                break;
            }
        }
        if (!region.number) {
            return;
        }
    }
    const auto &part = course->regions[region.number - 1];
    if (!inside(part)) {
        if (region.pending) {
            setRegionLoop(false);
            if (x >= part.right * unit) {
                // MovePlayerToRegionPart preserves sub-tile position,
                // velocity and the player's offset from the camera.
                int distance = part.right - part.left;
                player.x -= distance * unit;
                cameraX -= distance;
                if (region.number == 2 && firebars.back().active) {
                    firebars.front() = firebars.back();
                    firebars.back() = {};
                }
            }
        }
        region = {};
        return;
    }
    if (region.pending) {
        return;
    }
    for (unsigned i = 0; i < part.gates.size(); ++i) {
        const auto &gate = part.gates[i];
        if ((region.passed & (1u << i)) || x < gate.x * unit || x >= (gate.x + 16) * unit) {
            continue;
        }
        if (y > gate.top * unit && y < gate.bottom * unit) {
            region.passed = 0;
            setRegionLoop(true);
            return;
        }
        region.passed |= 1u << i;
    }
}

// ITekkyu rotates once per 512 updates. The entry step preserves
// the initial quarter turn. A culled pivot restarts on re-entry.
void SpikeBallMotion::advance(const Course::SpikeBall &at, Course::ViewOrigin view) {
    if (at.x < view.x - 112 || at.x > view.x + 368) {
        active = false;
        return;
    }
    turn = active ? std::uint16_t(turn + at.step) : at.phase;
    active = true;
}

bool SpikeBallMotion::touches(const Course::SpikeBall &at, int x, int y, int halfWidth) const {
    if (!active || std::abs(at.x * unit - x) > 104 * unit) {
        return false;
    }
    // UpdateColliderAndPointsFromAngle places the circular collider
    // three pixels below the centre of the 72-pixel arm's outer joint.
    auto [c, s] = fixedTurn(turn);
    std::int64_t dx = at.x * unit + 72 * c - x, dy = (at.y + 3) * unit - 72 * s - y;
    std::int64_t radius = 16 * unit + halfWidth;
    return dx * dx + dy * dy < radius * radius;
}

void Stage::advanceFireHazards(Course::ViewOrigin view, int halfWidth, int halfHeight) {
    int x = player.x, y = player.y - halfHeight;
    if (ledge.below()) {
        auto offset = hangOffset();
        x += offset.x;
        y = player.y + offset.y;
    }
    bool contact = false;
    for (size_t i = 0; i < spikeBalls.size(); ++i) {
        auto &motion = spikeBalls[i];
        auto &at = course->spikeBalls[i];
        motion.advance(at, view);
        if (!star && !contact) {
            contact = motion.touches(at, x, y, halfWidth);
        }
    }
    for (size_t i = 0; i < burners.size(); ++i) {
        auto &motion = burners[i];
        const auto &jet = course->burners[i];
        motion.advance(jet, view);
        if (!star && !contact) {
            contact = motion.touches(jet, x, y, halfWidth, halfHeight);
        }
    }
    for (size_t i = 0; i < firebars.size(); ++i) {
        const auto &bar = course->firebars[i];
        auto &motion = firebars[i];
        // Firebar1::AdvanceOnExecute removes the far pivot after two passes.
        if (region.number && bar.x == 2168 && std::popcount(region.passed) >= 2) {
            motion = {};
            continue;
        }
        motion.advance(bar, view);
        if (!star && !contact) {
            contact = motion.touches(bar, x, y, halfWidth, halfHeight);
        }
    }
    if (contact) {
        hitHazard();
    }
    if (!course->regions.empty() && !deathTicks && !transform) {
        advanceRegion();
    }
}

int PipePlant::extension() const {
    return std::clamp(std::min(cycle, 2 * rise + exposed - cycle), 0, rise);
}

void Stage::advancePlants(Course::ViewOrigin view, int halfWidth, int halfHeight) {
    int viewX = view.x;
    // Every active rim lies within [viewX - 64, viewX + 416].
    // The extra 32 on the right covers right-facing pipes. Rebuild the
    // conservative list only on crossing a 128-pixel camera boundary.
    int band = viewX & ~127;
    if (plantBand != band) {
        plantBand = band;
        nearbyPlants.clear();
        for (unsigned i = 0; i < plants.size(); ++i) {
            int x = plants[i].rim.x;
            if (x >= band - 64 && x <= band + 127 + 416) {
                nearbyPlants.push_back(i);
            } else {
                plants[i].cycle = -2;
            }
        }
    }
    bool useMargins = roomRules.dune || course->pipeForest() || course->pipeMaze();
    for (unsigned index : nearbyPlants) {
        auto &plant = plants[index];
        int x = plant.rim.x;
        auto rim = plant.rim;
        bool side = rim.horizontal();
        bool outside = x > viewX + 320;
        if (useMargins) {
            // Activation and retirement use different margins. A brief
            // reversal at a ledge must not restart the emergence clip.
            bool active = plant.cycle >= 0;
            int left = x - (rim.direction == Pipe::Right ? 32 : 0);
            int top = rim.y - (rim.direction == Pipe::Down ? 32 : 0);
            outside = left > viewX + (active ? 384
                                      : side ? 304
                                             : 320) ||
                      top > view.y + (active ? 288
                                      : side ? 240
                                             : 224) ||
                      rim.y < view.y - 48;
        }
        if (plant.defeated || outside || x < viewX - 64) {
            plant.cycle = -2;
            continue;
        }
        int dx = player.x - x * unit;
        int dy = player.y - halfHeight - rim.y * unit;
        int target = (side ? dy : dx) < 0 ? -0x4000 : 0x4000;
        if (plant.cycle < 0) {
            ++plant.cycle;
            plant.yaw = target;
            continue;
        }
        plant.yaw += std::clamp(target - plant.yaw, -0x600, 0x600);
        // A pipe stays closed under the player. Finish turning before
        // playing the retraction clip in reverse.
        // VPakkun pattern zero fires with 40 ticks left on its
        // 96-tick timer. Wait for the head to face the player.
        bool fire = rim.shooting && plant.cycle + 41 == rise + plant.exposed;
        if ((plant.cycle || rim.direction != Pipe::Up || std::abs(dx) >= 28 * unit) &&
            ((!fire && plant.cycle != rise + plant.exposed) || plant.yaw == target)) {
            if (fire && plantShots.size() < maxPlantShots) {
                const int mouth = rim.y + (rim.direction == Pipe::Down ? 24 : -24);
                firePlantShot(x * unit + 9 * plant.yaw / 4, mouth * unit);
            }
            ++plant.cycle;
            if (plant.cycle == 2 * rise + plant.exposed + wait) {
                plant.cycle = 0;
            }
        }
        int out = side ? dx : dy;
        if (rim.direction == Pipe::Left || rim.direction == Pipe::Up) {
            out = -out;
        }
        int reach = plant.extension() * unit;
        int half = side ? halfWidth : halfHeight;
        if (!reach || out <= -half || out >= reach + half ||
            std::abs(side ? dy : dx) >= (side ? halfHeight : halfWidth) + 8 * unit) {
            continue;
        }
        if (star) {
            advanceChain(starChainCount);
            plant.defeated = true;
        } else if (hitHazard()) {
            return;
        }
    }
}

Body CloudRider::held() const {
    // Move the egg from behind the cloud to the raised hand during wind-up.
    int height = std::clamp(animation - 40, 0, 8) + 8;
    auto turn = fixedTurn(yaw);
    return {body.x - 8 * turn[0] + 10 * turn[1], body.y - height * unit};
}

void CloudRider::remove() {
    phase = Absent;
    // JugemCreator starts its lockout on the removal tick.
    delay = 0xff - 1 + 0x80;
}

bool CloudRider::countDown() {
    remaining -= 0x5c;
    if (remaining < warning) {
        ++blink;
        if (remaining <= 0) {
            remove();
            return false;
        }
    }
    return true;
}

bool Stage::steerCloud(Controls input, bool pressed) {
    auto &r = clouds[riddenCloud];
    if (pressed) {
        // The rider jumps from rest. The released cloud keeps drifting.
        r.phase = CloudRider::Empty;
        r.delay = 0x60;
        riddenCloud = -1;
        player.grounded = true;
        player.vx = 0;
        return false;
    }
    if (!r.countDown()) {
        riddenCloud = -1;
        player.grounded = false;
        player.vy = 0;
        return false;
    }
    // Jugem::SteerFromRiderKeys, with positive Y down. Even with no
    // vertical input the cloud slowly descends.
    auto approach = [](int current, int target, int step) {
        return current + std::clamp(target - current, -step, step);
    };
    if (input.direction) {
        facing = input.direction;
    }
    r.yaw = approach(r.yaw, facing * 0x2000, 0x200);
    player.vx = approach(r.body.vx, input.direction * unit, input.direction ? 0x100 : 0x80);
    // On takeover the rider's original descent can still contact a
    // tile before the first cloud movement (AdvanceCarryRider).
    if (r.body.vy == 0x1800) {
        constexpr int tile = 16 * unit;
        int floor = (player.y + tile - 1) & -tile;
        if (floor <= player.y + player.vy && (flags(player.x, floor) & 0x190000)) {
            player.y = floor;
            r.body.vy = 0;
        }
    }
    int target = input.vertical < 0 ? -0xd00 : input.vertical > 0 ? 0x1300 : 0x300;
    player.vy = approach(r.body.vy, target, input.vertical ? 0x100 : 0x80);
    player.vy = std::max(player.vy, (course->top + 16) * unit - player.y);
    player.grounded = false;
    return true;
}

void Stage::advanceCloud(CloudRider &r, const Course::SpawnZone &zone, int viewFixed, int halfWidth, int halfHeight,
                         bool diving) {
    int viewX = viewFixed >> 12;
    auto &b = r.body;
    bool inside = player.x >= zone.left * unit && player.x <= zone.right * unit && player.y >= zone.top * unit &&
                  player.y <= zone.bottom * unit;
    for (auto &egg : r.shells) {
        if (egg.state == Shell::Inactive) {
            continue;
        }
        auto &s = egg.body;
        if (s.column() < viewX - 64 || s.column() > viewX + 320 || s.row() > course->top + course->height + 32) {
            egg.state = Shell::Inactive;
            continue;
        }
        ++egg.age;
        s.vy = std::min(s.vy + 0x300, 4 * unit);
        int speed = s.vy;
        move<Probes::CenterFoot>(s);
        if (s.grounded && egg.state == Shell::Thrown) {
            s.vy = -(speed >> 1);
            s.vx = s.vx * 7 / 8;
            if (std::abs(s.vx) <= 0x800 && speed < 0x800) {
                egg.state = Shell::Walking;
                s.vx = player.x < s.x ? -0x800 : 0x800;
                s.vy = 0;
            }
        }
        if (!spin.tornado && std::abs(player.x - s.x) < halfWidth + 8 * unit && player.y > s.y - 14 * unit &&
            player.y - 2 * halfHeight < s.y - 2 * unit) {
            if (star) {
                advanceChain(starChainCount);
                egg.state = Shell::Inactive;
            } else if (hitHazard()) {
                return;
            }
        }
    }

    if (r.phase == CloudRider::Absent) {
        if (r.delay) {
            --r.delay;
        } else if (inside) {
            r.phase = CloudRider::Growing;
            r.remaining = CloudRider::lifetime;
            r.blink = 0;
            b = {(viewX + 128) * unit, zone.altitude * unit, -0x2000};
            r.viewX = viewFixed;
            r.age = r.turns = r.animation = r.yaw = 0;
            r.target = 0x2000;
            r.acceleration = 0x120;
        }
        return;
    }
    if (r.phase == CloudRider::Empty || r.phase == CloudRider::Carrying) {
        ++r.animation;
        ++r.age;
        if (r.fall.vy < 4 * unit || r.fall.y < (course->top + course->height + 48) * unit) {
            r.fall.vy = std::min(r.fall.vy + 0x300, 4 * unit);
            r.fall.y += r.fall.vy;
        }
        if (r.phase == CloudRider::Carrying) {
            b = player;
            if (b.grounded) {
                b.vy = 0;
            }
            return;
        }
        // The clock pauses between rides unless the warning has begun.
        if (r.remaining < CloudRider::warning && !r.countDown()) {
            return;
        }
        b.x += b.vx;
        b.y += b.vy;
        if (r.delay) {
            --r.delay;
        } else {
            r.yaw -= std::clamp(r.yaw, -0xc0, 0xc0);
        }
        if (b.column() < viewX - 32 || b.column() > viewX + 288 || b.row() > course->top + course->height + 32 ||
            b.row() < course->top - 32) {
            r.remove();
            return;
        }
        if (riddenCloud < 0 && !player.grounded && player.vy > 0 && !diving && !spin.active && !carryingShell &&
            cannon.phase == Cannon::Free && player.y >= b.y - 2 * unit &&
            std::abs(player.x - b.x) < 12 * unit + halfWidth &&
            std::abs(player.y - halfHeight - b.y) < 12 * unit + halfHeight) {
            riddenCloud = int(&r - clouds.data());
            r.phase = CloudRider::Carrying;
            b = {player.x, player.y, 0, 0x1800};
            r.yaw = facing * 0x2000;
            player.vx = 0;
            jumpChain = jumpStage = groundTimer = slideSide = wallGrace = 0;
            jumping = wallLaunch = wallRising = skidding = false;
        }
        return;
    }
    if (r.phase == CloudRider::Falling) {
        b.vy = std::min(b.vy + 0x300, 4 * unit);
        b.y += b.vy;
        ++r.animation;
        if (b.row() > course->top + course->height + 48) {
            r.remove();
        }
        return;
    }
    // Jugem applies the previous camera displacement after its own step.
    // Re-evaluate steering only when it reaches a target velocity.
    int angle = std::clamp((player.x - b.x) / 64, -0x4000, 0x4000);
    r.yaw += std::clamp((angle - r.yaw) / 16, -0x200, 0x200);
    Body previousHand = r.animation == 118 ? r.held() : Body{};
    b.vx += std::clamp(r.target - b.vx, -r.acceleration, r.acceleration);
    b.x += b.vx + viewFixed - r.viewX;
    r.viewX = viewFixed;
    ++r.age;
    ++r.animation;
    bool growing = r.phase == CloudRider::Growing;
    if (r.phase == CloudRider::Leaving) {
        if (b.column() > viewX + 288) {
            r.phase = CloudRider::Absent;
            r.delay = 0x80;
        }
        return;
    }
    if (b.vx == r.target) {
        if (growing) {
            r.acceleration = std::max(0x60, r.acceleration - 0x60);
            if (++r.turns >= 3 && r.scale() == unit) {
                r.phase = CloudRider::Following;
                r.animation = 0;
            }
        }
        int center = (viewX + 128) * unit;
        if (r.phase == CloudRider::Following) {
            if (player.x <= center - 24 * unit) {
                center += 24 * unit;
            } else if (player.x >= center + 24 * unit) {
                center -= 24 * unit;
            }
        }
        r.target = b.x > center ? -0x2000 : 0x2000;
    }

    if (!growing) {
        if (!inside) {
            r.phase = CloudRider::Leaving;
            r.target = 0x2000;
            r.throwing = false;
            return;
        }
        // The 80-frame throw plays at half speed. Release on animation
        // frame 59. Keep the four slots alive independently of the rider.
        if (!r.throwing) {
            if (std::ranges::any_of(r.shells, [](const auto &s) { return s.state == Shell::Inactive; })) {
                r.throwing = true;
                r.animation = 0;
            }
        } else if (r.animation == 119) {
            // Only the rider allocates slots. One was free at wind-up
            // and none can be taken until this release.
            auto slot = std::ranges::find(r.shells, Shell::Inactive, &Shell::state);
            auto s = previousHand;
            int dx = player.x - b.x;
            int bias = std::abs(dx) < 32 * unit ? 0x200 : 0x800;
            s.vx = std::clamp((player.vx >> 1) + (dx < 0 ? -bias : bias), -0x2000, 0x2000);
            s.vy = -0x3000;
            *slot = {s, Shell::Thrown};
        } else if (r.animation >= 161) {
            r.throwing = false;
            r.animation = 0;
        }
    }
    int extent = r.scale() * 8;
    // A rising block under Lakitu takes the cloud with him, as on a stomp.
    for (const auto &bump : bumps) {
        if (bump.entering && b.y == bump.homeY - 16 * unit && std::abs(b.x - bump.body.x) < extent + 8 * unit) {
            r.phase = CloudRider::Falling;
            r.animation = 0;
            r.throwing = false;
            b.vy = -unit;
            return;
        }
    }
    if (!shots.empty() && !growing) {
        auto shot = std::ranges::find_if(shots, [&](const Body &s) {
            return std::abs(s.x - b.x) < extent + 4 * unit &&
                   std::abs(s.y - 4 * unit - (b.y - extent)) < extent + 4 * unit;
        });
        if (shot != shots.end()) {
            shots.erase(shot);
            // Coin::COIN_KIND_RAISED_VERTICAL at the rider's centre.
            scatterCoins.push_back({.body = {b.x, b.y - 9 * unit, 0, -3 * unit}, .entering = true});
            r.phase = CloudRider::Empty;
            r.fall = {b.x, b.y, -unit, r.yaw};
            r.animation = b.vx = b.vy = 0;
            r.delay = 0x60;
            r.throwing = false;
            return;
        }
    }
    int top = b.y - 2 * extent;
    if (!spin.tornado && r.scale() > unit / 2 && std::abs(b.x - player.x) < extent + halfWidth && player.y > top &&
        player.y - 2 * halfHeight < b.y) {
        if (star || diving || (!player.grounded && player.vy > 0 && player.y - top < 8 * unit)) {
            if (star) {
                advanceChain(starChainCount, ChainScore::High);
            } else if (!diving) {
                scoreStomp(ChainScore::High);
                bounceFromEnemy();
            }
            r.phase = CloudRider::Falling;
            r.animation = 0;
            r.throwing = false;
            b.vy = -unit;
        } else if (!growing) {
            // Grow-in accepts stomps but does no side damage.
            hitHazard();
        }
    }
}

Controls Controls::pipeMaze(unsigned tick) {
    static constexpr Run inputs[] = {
        {48, 1},       {32, 1, true}, {8, 0},         {16, 0, true}, {32, 1},       {96, 1, true}, {16, 0},
        {72, 1, true}, {8, 1},        {88, 1, true},  {8, 1},        {8, -1, true}, {8, 1, true},  {24, 1},
        {88, 1, true}, {8, -1},       {96, 1, true},  {8, 1},        {56, 1, true}, {8, -1, true}, {8, -1},
        {16, 1, true}, {8, -1, true}, {24, 0, true},  {8, 0},        {16, 1, true}, {24, 1},       {16, 0, true},
        {120, 1},      {32, -1},      {64, 1},        {8, 0, true},  {16, -1},      {48, 1, true}, {8, 1},
        {64, 1, true}, {8, 0},        {48, -1, true}, {72, 1, true}, {8, -1, true}, {32, 1},       {495, 1, true}};
    return sprint<inputs>(tick);
}
} // namespace native
