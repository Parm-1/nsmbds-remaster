#include "movement.hpp"
#include <algorithm>
#include <cstdlib>

namespace native {
namespace {
using s32 = std::int32_t;
#include "movement.inc"

constexpr int unit = Body::unit;
constexpr int tileSize = 16 * unit;
constexpr unsigned solid = 0x190000, coin = 0x20000, block = 0x40000, brick = 0x100000;
constexpr auto stats = gPowerRecordRow0;

// SlotPlayer::UpdateAccelerationBySpeed, for normal dry ground.
int accelerate(int speed, Controls key, bool ground) {
    const auto &a = gAccelerationTable;
    int target = key.direction * (key.run ? stats.mRunSpeed : stats.mNoRunSpeed);
    // Releasing run in midair retains existing speed until landing.
    if (!ground && speed * key.direction > stats.mNoRunSpeed && !key.run) {
        return speed;
    }
    int v = std::abs(speed);
    int delta;
    if (!target) {
        delta = ground ? a.mDefaultAcceleration : 0;
    } else if (speed * target < 0) {
        delta = ground ? a.mBrakeAcceleration : a.mInAirBrakeAcceleration;
    } else if (v < 0x800) {
        delta = 0x120;
    } else if (v < stats.mNoRunSpeed) {
        delta = key.run ? a.mRunKeyAcceleration : a.mDefaultAcceleration;
    } else if (v < stats.mTargetSpeedNoRunKey) {
        delta = a.mBelowThresholdAcceleration;
    } else {
        delta = a.mAboveThresholdAcceleration;
    }
    return speed + std::clamp(target - speed, -delta, delta);
}

// UpdateGravityByRiseBands / UpdateGravityBySlowFall use positive Y up.
int gravity(int vy, bool held) {
    int rise = -vy;
    int band = held && rise > 0x2800 ? 1 : held && rise > 0x1800 ? 2 : rise < 0 && rise > -0x2000 ? 3 : 0;
    return std::min(vy - gVerticalAccelerationTables[0][band], -gVerticalTargetTables[0][0]);
}
} // namespace
Stage::Stage(Course &level) : course(level) {
    enemies.reserve(course.walkers.size());
    shots.reserve(2);
    items.reserve(8);
    bumps.reserve(2);
    changes.reserve(64);
    dirty.reserve(8);
    restart();
}
void Stage::restart() {
    // A bump can write the same cell twice. Undo the writes in reverse.
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
        auto c = *it;
        course.terrain.cells[c.y][c.x] = c.original;
        dirty.push_back({c.x, c.y});
    }
    changes.clear();
    player = {(course.spawnX + 8) * unit, (course.spawnY + 16) * unit};
    player.grounded = (flags(player.x, player.y) & solid) != 0;
    facing = 1;
    held = startFall = false;
    landing = -1;
    groundTimer = deathTicks = 0;
    stride = coins = stomps = ticks = 0;
    enemies.clear();
    bumps.clear();
    items.clear();
    coinBlocks.clear();
    shots.clear();
    transform = protection = star = extraLives = 0;
    requested = form = previous = Form::Small;
    runHeld = false;
    fireDelay = 0;
    next = 0;
    cameraX = course.spawnX - 32;
    cameraY = course.spawnY - 160;
    spawn();
}
g3::Camera Stage::camera(bool collision) const {
    return course.camera(cameraX, cameraY, ticks, collision);
}
void Stage::spawn() {
    auto view = camera();
    while (next < course.walkers.size() && course.walkers[next].x < int(view.x) + 256 + 64) {
        auto p = course.walkers[next++];
        if (p.x >= course.left && p.y >= course.top && p.y <= course.top + course.height) {
            enemies.push_back({p.x * unit, p.y * unit, -unit / 2});
        }
    }
}
unsigned Stage::flags(int x, int y) const {
    if (unsigned(x) >= 512 * tileSize || unsigned(y) >= 256 * tileSize) {
        return 0;
    }
    auto id = course.terrain.cells[y >> 16][x >> 16];
    return id < 0x600 ? course.terrain.flags[id] : 0;
}
void Stage::replace(int x, int y, std::uint16_t value) {
    auto &cell = course.terrain.cells[y >> 16][x >> 16];
    changes.push_back({x >> 16, y >> 16, cell});
    cell = value;
    dirty.push_back({x >> 16, y >> 16});
}

// Axis-separated tile probes. Normal speeds are below one tile per tick.
// Side sensors leave room for the feet to clear a step during a jump.
void Stage::move(Body &b, bool controlled) {
    const int side = 7 * unit, foot = 5 * unit;
    int height = controlled ? this->height() : 16 * unit;
    int upper = controlled && form != Form::Small ? 19 * unit : 11 * unit;
    int dx = b.vx < 0 ? -1 : 1;
    int x = b.x + b.vx, edge = x + dx * side - (dx < 0);
    bool wall = ((flags(edge, b.y + b.vy - 4 * unit) | flags(edge, b.y + b.vy - upper)) & solid) != 0;
    if (wall) {
        x = (edge & -tileSize) + (dx < 0 ? tileSize + side : -side - 1);
        b.vx = controlled ? 0 : -b.vx;
    }
    if (controlled) {
        int left = course.left * unit + side;
        int right = std::max(left, (course.left + course.width) * unit - side - 1);
        if (x < left || x > right) {
            b.vx = 0;
        }
        x = std::clamp(x, left, right);
    }
    b.x = x;
    int y = b.y + b.vy;
    bool grounded = b.grounded;
    b.grounded = false;
    if (b.vy >= 0) {
        // The centre probe follows the original linear profile. Shape 10
        // fills the row under a slope. A grounded body can also cross the
        // seam into the profile immediately above the current row.
        int row = y & -tileSize;
        auto shape = flags(x, row);
        if ((shape & 0x2000ff) == 0x20000a ||
            (grounded && (y - row) < 4 * unit && (flags(x, row - tileSize) & 0x200000))) {
            row -= tileSize;
            shape = flags(x, row);
        }
        auto index = shape & 255;
        if ((shape & 0x200000) && index < 19 && index != 10) {
            auto slope = gTopSlopeProfiles[index];
            int surface = row + slope.mLeftDepth + (((x & 65535) * slope.mDepthSlope + 2048) >> 12);
            if (surface >= b.y - 6 * unit && surface <= y + (grounded ? 6 * unit : 0)) {
                y = surface;
                b.grounded = true;
                b.vy = 0;
            }
        } else if (((flags(x - foot, y) | flags(x + 4 * unit, y)) & solid) && (y & -tileSize) >= b.y - 4 * unit) {
            y &= -tileSize;
            b.vy = controlled ? 0x2000 : 0;
            b.grounded = true;
        }
    } else {
        int top = y - height;
        for (int probe : {x, x - 2 * unit, x + unit}) {
            auto info = flags(probe, top);
            if (!(info & solid)) {
                continue;
            }
            y = (top & -tileSize) + tileSize + height;
            b.vy = 0;
            if (controlled && (info & (block | brick))) {
                strike(probe, top, info);
            }
            break;
        }
    }
    b.y = y;
    if (controlled) {
        // RefreshContactFlags resets horizontal speed within the side probe
        // even when no position correction is required.
        int sensor = x + dx * 8 * unit;
        if (b.vx && ((flags(sensor, y - 4 * unit) | flags(sensor, y - upper)) & solid)) {
            b.vx = 0;
        }
        if (wall || b.vy < 0) {
            groundTimer = 0;
        } else if (b.grounded) {
            groundTimer = b.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        } else if (groundTimer) {
            if (--groundTimer) {
                b.vy = 0;
            } else {
                startFall = true;
            }
        }
    }
}

// ResolveTileStrike uses separate content tables for question blocks and
// bricks. Preserve unsupported contents instead of silently consuming them.
void Stage::strike(int x, int y, unsigned info) {
    int column = x & -tileSize, row = y & -tileSize;
    bool isBrick = info & brick;
    unsigned index = info & 63;
    auto table =
        isBrick ? std::span<const int>(gStrikeObjectCodesKind1) : std::span<const int>(gStrikeObjectCodesKind0);
    if (index >= table.size()) {
        return;
    }
    Reward reward;
    std::uint16_t result = 0x18; // gTileValueTable[1], spent block
    switch (table[index]) {
        case CONTENT_NONE:
            if (!isBrick) {
                return;
            }
            if (form != Form::Small) {
                replace(x, y, 0);
                return;
            }
            reward = Reward::None;
            result = course.terrain.cells[y >> 16][x >> 16];
            break;
        case CONTENT_MUSHROOM:
            reward = form == Form::Small ? Reward::Mushroom : Reward::Flower;
            break;
        case CONTENT_PROJECTILE:
            reward = Reward::Flower;
            break;
        case CONTENT_INVINCIBLE:
            reward = Reward::Star;
            break;
        case CONTENT_EMITTER_TIMER:
            reward = Reward::Life;
            break;
        case CONTENT_COIN_PER_HIT: {
            auto it =
                std::find_if(coinBlocks.begin(), coinBlocks.end(), [&](auto c) { return c.x == column && c.y == row; });
            if (it == coinBlocks.end()) {
                coinBlocks.push_back({column, row, 0});
                it = coinBlocks.end() - 1;
            }
            if (++it->hits < 10) {
                result = course.terrain.cells[y >> 16][x >> 16];
            }
            [[fallthrough]];
        }
        case CONTENT_COIN:
            reward = Reward::Coin;
            ++coins;
            items.push_back({{column + tileSize / 2, row, 0, -0x3000}, reward, 0});
            break;
        default:
            return;
    }
    // Keep a solid, invisible cell while the animated block is drawn.
    replace(x, y, 8);
    bumps.push_back({{column + tileSize / 2, row + tileSize, 0, -0x2000}, row + tileSize, reward, result, isBrick});
}

void Stage::changeForm(Form target) {
    if (target == form) {
        return;
    }
    previous = form;
    requested = form = target;
    transform = SLOT_PLAYER_POWER_MODEL_CHANGE_FRAMES;
    fireDelay = 0;
}

float Stage::verticalScale() const {
    if (!transform) {
        return 1;
    }
    unsigned kind = form == Form::Small ? 1 : previous == Form::Small ? 0 : 6;
    int step = 6 - transform / 6;
    return float(gPowerChangeScaleRows[kind][step]) / (form == Form::Small ? 0x1000 : 0x2000);
}

bool Stage::firePalette() const {
    return (transform && (transform / 6 & 1) ? previous : form) == Form::Fire;
}

void Stage::updateRewards() {
    if (items.empty() && bumps.empty()) {
        return;
    }
    constexpr int riseSpeed = 0x500;
    constexpr unsigned riseFrames = (tileSize + riseSpeed - 1) / riseSpeed;
    auto &p = player;
    std::erase_if(items, [&](Item &item) {
        auto &b = item.body;
        ++item.age;
        if (item.kind == Reward::Coin) {
            b.vy += 0x300;
            b.y += b.vy;
            return item.age >= 28;
        }
        if (item.rise) {
            int step = std::min(item.rise, riseSpeed);
            item.rise -= step;
            b.y -= step;
            if (!item.rise) {
                if (item.kind != Reward::Flower) {
                    b.vx = gContentVelocityXBySide[0];
                }
                if (item.kind == Reward::Star) {
                    b.vy = -0x4000;
                }
            }
        } else if (item.age > riseFrames + 1) {
            // AdvanceRun enters its first step without moving the object.
            b.vy = std::min(4 * unit, b.vy + 0x300);
            move(b, false);
            if (item.kind == Reward::Star && b.grounded) {
                b.vy = -0x4000;
            }
        }
        if (b.row() > course.top + course.height + 24 || b.column() < course.left - 32 ||
            b.column() > course.left + course.width + 32) {
            return true;
        }
        if (item.rise > 8 * unit || transform || std::abs(b.x - p.x) >= 13 * unit || p.y - b.y >= height() ||
            b.y - p.y >= 16 * unit) {
            return false;
        }
        switch (item.kind) {
            case Reward::Mushroom:
                if (form == Form::Small) {
                    requested = Form::Super;
                }
                break;
            case Reward::Flower:
                requested = Form::Fire;
                break;
            case Reward::Star:
                star = 600;
                break;
            case Reward::Life:
                ++extraLives;
                break;
            default:
                break;
        }
        return true;
    });
    std::erase_if(bumps, [&](Bump &bump) {
        if (bump.entering) {
            bump.entering = false;
            return false;
        }
        auto &b = bump.body;
        b.vy = std::min(0x2000, b.vy + 0x480);
        b.y += b.vy;
        if (b.y < bump.homeY) {
            return false;
        }
        replace(b.x, bump.homeY - tileSize, bump.result);
        if (bump.reward != Reward::None && bump.reward != Reward::Coin) {
            items.push_back({{b.x, bump.homeY}, bump.reward, tileSize});
        }
        return true;
    });
}

void Stage::updateShots(bool fire) {
    if (fire && form == Form::Fire && shots.size() < 2 && !fireDelay) {
        fireDelay = 4;
        fireDirection = facing;
    }
    if (!shots.empty()) {
        auto view = camera();
        std::erase_if(shots, [&](Body &b) {
            b.x += b.vx;
            b.y += b.vy;
            b.vy = std::min(b.vy + 0x700, 4 * unit);
            int x = b.column() - int(view.x), y = b.row() - int(view.y);
            if (x < -8 || x > 264 || y < -8 || y > 200) {
                return true;
            }
            if (flags(b.x + (b.vx < 0 ? -4 : 4) * unit, b.y - 4 * unit) & solid) {
                return true;
            }
            if (b.vy >= 0 && (flags(b.x, b.y) & solid)) {
                b.y &= -tileSize;
                b.vy = -gSlopeVelocityYs[0][0];
            }
            auto hit = std::find_if(enemies.begin(), enemies.end(), [&](auto &e) {
                return std::abs(e.x - b.x) < 11 * unit && std::abs(e.y - b.y - 4 * unit) < 12 * unit;
            });
            if (hit == enemies.end()) {
                return false;
            }
            enemies.erase(hit);
            return true;
        });
    }
    if (fireDelay && !--fireDelay) {
        shots.push_back({player.x + fireDirection * 8 * unit, player.y - 12 * unit,
                         gSlotKindVelocityXs[fireDirection < 0], 0x3000});
    }
}

void Stage::step(Controls input) {
    if (requested != form) {
        changeForm(requested);
        return;
    }
    if (transform) {
        --transform;
        return;
    }
    ++ticks;
    auto &p = player;
    if (deathTicks) {
        // StartDeadPose pauses the player, then StartDeathRise launches
        // vertically before relinquishing the current attempt.
        ++deathTicks;
        if (deathTicks == 32) {
            p.vy = -0x3400;
        }
        if (deathTicks > 32) {
            p.vy = std::min(4 * unit, p.vy + 0x200);
            p.y += p.vy;
            if (p.row() > int(camera().y) + 216) {
                restart();
            }
        }
        return;
    }
    if (protection) {
        --protection;
    }
    if (star) {
        --star;
    }
    updateRewards();
    if (input.direction) {
        facing = input.direction;
    }
    // TryLandFromFall holds the horizontal speed after an upward correction
    // onto a ledge. AdvanceFallLandedStep releases at animation frame ten
    // with input, or at the end of the 34-frame clip at double speed.
    if (landing >= 0) {
        p.vx = 0;
        if (landing >= (input.direction ? 10 : 34)) {
            landing = -1;
        } else {
            landing += 2;
        }
    }
    if ((p.grounded || groundTimer) && input.jump && !held) {
        landing = -1;
        p.vy = -(stats.mJumpSpeed + gJumpSpeedAddBySpeedRow[(std::abs(p.vx) >> 11) & 15]);
    }
    held = input.jump;
    p.vx = accelerate(p.vx, input, p.grounded);
    if (startFall) {
        p.vy = 0;
        startFall = false;
    }
    p.vy = gravity(p.vy, held);
    updateShots(input.run && !runHeld);
    runHeld = input.run;
    int oldY = p.y;
    move(p, true);
    if (p.grounded && p.y < oldY && !(flags(p.x, p.y) & 0x200000)) {
        landing = 0;
    }
    stride += std::abs(p.vx);
    for (int x : {p.x - 5 * unit, p.x + 5 * unit}) {
        for (int y : {p.y - unit, p.y - height() + unit}) {
            if ((flags(x, y) & 0xffff0000) == coin) {
                replace(x, y, 0);
                ++coins;
            }
        }
    }
    auto old = camera();
    cameraX = std::clamp(int(old.x), p.column() - 112, p.column() - 64);
    cameraY = std::clamp(int(old.y), p.row() - 176, p.row() - 48);
    spawn();
    int bottom = (course.top + course.height + 24) * unit;
    if (p.y > bottom) {
        ++deaths;
        restart();
        return;
    }
    bool died = false;
    std::erase_if(enemies, [&](Body &e) {
        e.vy = std::min(e.vy + 0x300, 4 * unit);
        move(e, false);
        if (e.y > bottom || e.column() < int(old.x) - 64) {
            return true;
        }
        if (std::abs(e.x - p.x) >= 13 * unit || e.y - p.y >= 15 * unit || p.y - e.y >= height() - unit) {
            return false;
        }
        if (star) {
            return true;
        }
        if (protection || transform) {
            return false;
        }
        if (p.vy > 0 && !p.grounded && oldY <= e.y - 15 * unit) {
            ++stomps;
            startFall = false;
            groundTimer = 0;
            p.vy = input.jump ? -0x4000 : -0x2000;
            p.grounded = false;
            return true;
        }
        if (form != Form::Small) {
            changeForm(Form::Small);
            protection = 60;
            return false;
        }
        died = true;
        return false;
    });
    if (died) {
        requested = form;
        ++deaths;
        deathTicks = 1;
        p.y -= 2 * unit;
        p.vx = p.vy = 0;
        p.grounded = false;
    }
}
} // namespace native
