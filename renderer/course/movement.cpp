#include "movement.hpp"
#include "types.h"
#include <climits>
#include <algorithm>
#include <bit>
#include <bitset>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <utility>

namespace native {
namespace {
// Only the contact and motion state read by the matching routines is
// needed here. DS positions use fixed12 with positive Y up.
struct Vector {
    s32 x, y, z;
};
struct TileBoundsRecord {
    u32 mFlags;
    s32 mFirst, mSecond, mThirdValues[1];
};
struct SlotPlayer {
    Vector mPos, mTargetPos;
    BOOL ApproachTargetPosX(s32);
    BOOL ApproachTargetPosXWithinRange(s32, s32);
    BOOL ApproachTargetPosYWithOffset(s32, s32);
};
struct TileContact {
    const Course &room;
    const Vector *mPosition;
    const TileBoundsRecord *mTopBounds, *mUndersideBounds, *mSideBounds;
    const Course::Entrance *source = nullptr;
    static constexpr int mOwnerSlot = 0;
    bool tiny = false;
    bool door = false;
    u32 ProbeDoorEntrance(Vector *);
    u32 ProbePipeEntranceAbove(Vector *);
    u32 ProbePipeEntranceBelow(Vector *);
    u32 ProbePipeEntranceSide(Vector *, s32);
    u32 GetTileValueAt(u16 x, u16 y) const {
        if (x >= 8192 || y >= 4096) {
            return 0;
        }
        auto id = room.terrain.cells[y >> 4][x >> 4];
        return id < 0x600 ? room.terrain.flags[id] : 0;
    }
    u32 ResolveEntryAtPositionForSlot(s32 x, s32 y, s32) {
        int px = x >> 12, py = (-y) >> 12;
        for (auto index : room.passages) {
            const auto &e = room.entrances[index];
            // FlagEntrance has its own collider, independent of its art.
            if (door != e.door() || e.timed || (e.shortPipe() && !tiny)) {
                continue;
            }
            bool side = e.pipe() == Pipe::Left || e.pipe() == Pipe::Right;
            // ResolveEntryAtPositionForSlot uses a single tile in both
            // directions for short pipes, including horizontal mouths.
            unsigned width = side || e.shortPipe() ? 16 : 32;
            unsigned height = side && !e.shortPipe() ? 32 : 16;
            if (unsigned(px - e.x) < width && unsigned(py - e.y) < height) {
                source = &e;
                return e.pathSteps ? 2 : 1;
            }
        }
        return 0;
    }
};
struct ContactBox {
    int x, y, halfWidth, halfHeight;
};
using BoundsRect = ContactBox;
constexpr int scaled(int value, int scale) {
    return int((std::int64_t(value) * scale + 0x800) >> 12);
}
// FX_Div for the angle table uses positive distances. Pursuit passes
// fixed12 offsets, so widen before shifting by another 12 bits.
constexpr int pixelRatio(int minor, int major) {
    return int(((std::int64_t(minor) << 12) + major / 2) / major);
}
// FX_Div rounds its signed 32.32 quotient to 20.12.
int divideFixed(int value, int span) {
    auto numerator = std::int64_t(value) << 32;
    return int(((numerator / span) + (1 << 19)) >> 20);
}

struct PointRecord {
    int mX, mY, mTargetY;
};
// Only used during constant evaluation of the small missile roll.
struct Killer {
    static constexpr bool mIsSmall = true;
    int mSpeedPatternIndex = 0, mIsTiltDecreasing = 0;
    struct {
        s16 mAngleZ = 0;
    } mRotation;
    struct {
        s32 z = 0;
    } mPos;
    constexpr void AdvanceTiltBetweenLimits();
};
#include "movement.inc"
#include "lift_script.hpp"

constexpr int unit = Body::unit;
constexpr int tileSize = 16 * unit;
// Cache platform types on room entry and switch edges. Use a
// single load for the player step, including offscreen spawns.
enum PlatformMask : std::uint32_t {
    noPlatforms = 0,
    hasShaftLift = 1u << 0,
    hasSeesaw = 1u << 1,
    hasRockingMushroom = 1u << 2,
    hasPulley = 1u << 3,
    hasRope = 1u << 4,
    hasLift = 1u << 5,
    hasWheel = 1u << 6,
    hasSquareLift = 1u << 7,
    hasBlockhopper = 1u << 8,
    hasSnow = 1u << 9,
    hasHeightMushroom = 1u << 10,
    hasTilt = 1u << 11,
    hasLogs = 1u << 12,
    hasIslets = 1u << 13,
    hasSnake = 1u << 14,
    hasPulse = 1u << 15,
    hasCloudPlatform = 1u << 16,
    hasDrawbridge = 1u << 17,
    hasSwingDeck = 1u << 20,
    hasPathWiggler = 1u << 19,
    hasShiftingLift = 1u << 18,
    hasMovingBlocks = 1u << 21,
    hasWaveFloor = 1u << 22,
};
constexpr int riseSpeed = 0x500;
constexpr unsigned riseFrames = (tileSize + riseSpeed - 1) / riseSpeed;
constexpr unsigned halfTile = 0x08000000;
constexpr unsigned solid = 0x190000, block = 0x40000, brick = 0x100000;
constexpr auto stats = gPowerRecordRow0;
// The three player sizes have different contact sensors. The movement
// speeds in the three PowerRecords are identical.
constexpr const BoundsRect &playerRect(Form form) {
    return form == Form::Mini    ? gPowerBoundsRectRow4
           : form == Form::Small ? gPowerBoundsRectRow0
                                 : gPowerBoundsRectRows1256;
}
constexpr const PowerRecord &powerRecord(Form form) {
    return form == Form::Mini ? gPowerRecordRow4 : form == Form::Small ? gPowerRecordRow0 : gPowerRecordRows1256;
}
constexpr int crouchHalfHeight(Form form) {
    return form == Form::Mini ? 0x3000 : form == Form::Small ? 0x5800 : 0x8000;
}
constexpr auto standingBounds(Form form) {
    return form == Form::Mini    ? gPowerBoundsSetRow4
           : form == Form::Small ? gPowerBoundsSetRow0
                                 : gPowerBoundsSetRows1256;
}
constexpr auto squatBounds(Form form) {
    return form == Form::Mini    ? gSquatBoundsSetRow4
           : form == Form::Small ? gSquatBoundsSetRow0
                                 : gSquatBoundsSetRows1256;
}
constexpr int swimSpawnAhead = 256 + 56;

// Advance each active actor exactly once, in contact order. Entries
// only move after a removal. The callback may change the actor and
// other lists, but must not resize its own list.
template <class T, class Update> void advanceAndErase(std::vector<T> &actors, Update update) {
    auto next = actors.begin();
    for (auto it = next; it != actors.end(); ++it) {
        if (!update(*it)) {
            if (next != it) {
                *next = std::move(*it);
            }
            ++next;
        }
    }
    actors.erase(next, actors.end());
}

// The eight foot, head and side sensors often touch the same cell. All
// offsets are whole pixels, so the pixel within the player's 16x16 cell
// determines the exact list even when the position has a fractional part.
consteval auto coinContacts(const TileBoundsRecord (&bounds)[4]) {
    std::array<std::uint32_t, 256> cells{};
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            unsigned seen = 0, shift = 0;
            auto mark = [&](int dx, int dy) {
                // Each nibble stores the row distance above the feet and
                // the column offset biased by two. Zero ends the list.
                int column = 2 + ((x * unit + dx) >> 16);
                int above = -((y * unit - dy) >> 16);
                if (dx % unit || dy % unit || column < 1 || column > 3 || above < 0 || above > 3) {
                    throw "Unsupported player contact offset";
                }
                unsigned cell = (above << 2) | column;
                if (!(seen & (1u << cell))) {
                    seen |= 1u << cell;
                    cells[y * 16 + x] |= cell << shift;
                    shift += 4;
                }
            };
            for (unsigned i = 0; i < 2; ++i) {
                mark(bounds[i].mFirst, bounds[i].mThirdValues[0]);
                mark(bounds[i].mSecond, bounds[i].mThirdValues[0]);
            }
            // Preserve the original edit order and the mirrored left edge.
            int side = bounds[2].mThirdValues[0];
            for (int dx : {side, -unit - side}) {
                mark(dx, bounds[2].mFirst);
                mark(dx, bounds[2].mSecond);
            }
        }
    }
    return cells;
}
constexpr auto miniContacts = coinContacts(gPowerBoundsSetRow4);
constexpr auto miniSquatContacts = coinContacts(gSquatBoundsSetRow4);
constexpr auto squatContacts = coinContacts(gSquatBoundsSetRow0);
constexpr auto bigSquatContacts = coinContacts(gSquatBoundsSetRows1256);
constexpr auto smallContacts = coinContacts(gPowerBoundsSetRow0);
constexpr auto largeContacts = coinContacts(gPowerBoundsSetRows1256);
constexpr auto swimContacts = coinContacts(gSwimBoundsSetRow0);
static_assert(coinContacts(gSwimBoundsSetRows1256) == largeContacts);

static_assert(std::size(slopeSteps) == std::size(gTopSlopeProfiles));
constexpr unsigned flat = TILE_CONTACT_SLOPE_INDEX_FLAT;
constexpr auto turnAt(int angle) {
    return lineTurns[std::uint16_t(angle) >> 4];
}
// The net handler resets the target speed on contact, but
// WorldObject::ApproachTargetSpeed still applies the last air step.
int flatAcceleration(int speed, Controls key, bool ground) {
    const auto &a = gAccelerationTable;
    if (!key.direction) {
        return ground ? a.mDefaultAcceleration : 0;
    }
    if (speed * key.direction < 0) {
        return ground ? a.mBrakeAcceleration : a.mInAirBrakeAcceleration;
    }
    int v = std::abs(speed);
    if (v < 0x800) {
        return 0x120;
    }
    if (v < stats.mNoRunSpeed) {
        return key.run ? a.mRunKeyAcceleration : a.mDefaultAcceleration;
    }
    return v < stats.mTargetSpeedNoRunKey ? a.mBelowThresholdAcceleration : a.mAboveThresholdAcceleration;
}
// UpdateAccelerationByInput uses the surface on the previous tick. On
// takeoff the target and step switch to air values, while the incline
// still affects acceleration and displacement for this one tick.
int accelerate(int speed, Controls key, bool ground, unsigned shape, int lineAngle = 0, bool spinning = false,
               bool reverseOnLine = false, bool ice = false) {
    const auto &a = gAccelerationTable;
    int target = key.direction * (spinning ? 0x1800 : key.run ? stats.mRunSpeed : stats.mNoRunSpeed);
    // On level ground and in free flight a runner at target speed
    // needs neither an acceleration lookup nor a braking step.
    if (speed == target && shape == flat && !lineAngle) {
        return speed;
    }
    // Releasing run in midair retains existing speed until landing.
    if (!spinning && !ground && speed * key.direction > stats.mNoRunSpeed && !key.run) {
        return speed;
    }
    // UpdateTargetSpeed caps takeoff speed. On flat ground after a
    // descent, UpdateAccelerationOnGround instead brakes toward target.
    if (!spinning && !ground) {
        speed = std::clamp(speed, -stats.mRunSpeed, stats.mRunSpeed);
    }
    int v = std::abs(speed);
    int delta;
    // A moving line can have a shallow incline (class 1) while
    // retaining the flat target-speed shape (10).
    unsigned kind = lineAngle ? GetSlopeClassForAngle(lineAngle) : gSlopeClassByShape[shape];
    if (ground && shape == flat && !lineAngle && v > stats.mRunSpeed) {
        delta = a.mBrakeAcceleration << 2;
    } else if (ground && kind) {
        bool left = key.direction ? key.direction < 0 : speed < 0;
        bool uphill = ((lineAngle ? lineAngle : slopeSteps[shape].sine) > 0) != left;
        if (key.direction) {
            delta = uphill ? gUphillInputSpeedPerCallTable[kind] : gNotUphillInputSpeedPerCallTable[kind];
            target = !reverseOnLine && speed * key.direction < 0
                         ? 0
                         : scaled(target, gSlopeRunScales[shape][(key.run ? 0 : 2) + left]);
        } else {
            delta = uphill ? gUphillNoInputSpeedPerCallTable[kind] : gNotUphillNoInputSpeedPerCallTable[kind];
        }
    } else {
        delta = flatAcceleration(speed, key, ground);
    }
    if (shape != flat) {
        bool left = speed < 0;
        bool braking = left ? target > speed : target < speed;
        int factor = braking ? gSlopeBrakeScales[shape][left] : gSlopeAccelerationScales[shape][left];
        if (braking && (slopeSteps[shape].sine > 0) == left) {
            factor = scaled(factor, gSlopeClassScales[gSlopeClassByShape[shape]]);
        }
        delta = scaled(delta, factor);
    }
    // SlotPlayer::ScaleAccelerationBySpeedSigns. Preserve the original
    // fixed-point rounding, including the small final coast on release.
    if (ice) {
        if (!target) {
            delta = v < 0x800 ? 0x10 : scaled(delta, 0x600);
        } else if (speed && (speed ^ target) < 0) {
            delta = scaled(delta, v < stats.mNoRunSpeed ? 0x200 : 0x600);
        } else if (v < 0x800) {
            delta = scaled(delta, 0x400);
        }
    }
    return speed + std::clamp(target - speed, -delta, delta);
}

// UpdateGravityByRiseBands / UpdateGravityBySlowFall use positive Y up.
int gravity(Form form, int vy, bool held) {
    int rise = -vy;
    int band = held && rise > 0x2800 ? 1 : held && rise > 0x1800 ? 2 : rise < 0 && rise > -0x2000 ? 3 : 0;
    return std::min(vy - gVerticalAccelerationTables[form == Form::Mini][band], -gVerticalTargetTables[0][0]);
}
} // namespace
// SSEQ uses 48 pulses per quarter note. A sound alarm accumulates the
// tempo toward 240, independently of vertical blank. Round up to the
// alarm that executes the command, then down to its video update.
// Keep the absolute pulse count across loops to avoid accumulating drift.
void Stage::CueClock::schedule(const MusicCues &music) {
    constexpr unsigned alarmCycles = 174592, frameCycles = 560190;
    auto pulse = std::uint64_t(music.pulses[index]) + offset;
    auto alarms = (pulse * 240 + music.tempo - 1) / music.tempo;
    // The first interactive update occurs partway through the music.
    // Calibrated against gSeqVariables[2] at the two USA entrances.
    unsigned lead = (delay ? 59 : 62) * frameCycles / 16;
    auto cycles = alarms * alarmCycles;
    next = delay + unsigned(cycles > lead ? (cycles - lead) / frameCycles : 0);
    if (++index == music.pulses.size()) {
        index = music.loopStart;
        offset += music.loopLength;
    }
}

void Stage::CueClock::start(const MusicCues &music, unsigned reveal) {
    *this = {};
    if (music.pulses.empty()) {
        next = ~0u;
        return;
    }
    // The sequencer restarts five updates after the exit wipe.
    delay = reveal ? reveal + 5 : 0;
    schedule(music);
}

Stage::Stage(const Level &rooms) : Stage(rooms.start(), &rooms) {}
Stage::Stage(Course &room) : Stage(room, nullptr) {}
Stage::Stage(Course &room, const Level *rooms) : home(&room), course(&room), level(rooms) {
    enemies.reserve(course->walkers.size() + (course->walkerPipe || !course->ceilingPipes.empty() ? 8 : 0));
    shots.reserve(2);
    items.reserve(8);
    bumps.reserve(2);
    reserveRoomStorage();
    restart();
}

void Stage::reserveRoomStorage() {
    // A door replaces the active actors, but undo entries survive transfers.
    // Leave room for ordinary edits alongside a P Switch activation and expiry.
    // Switch blocks and the optional roulette share one active list.
    auto toggleCount = [](const Course &room) { return room.toggles.size() + room.roulette.has_value(); };
    size_t switches = toggleCount(*home);
    size_t coins = home->starCoins.size();
    size_t patrols = home->koopas.size();
    size_t blocks = home->stripBlocks.size();
    size_t tiles = home->blueTiles.size();
    if (level) {
        for (const auto &room : level->areas().subspan(1)) {
            switches = std::max(switches, toggleCount(*room));
            coins = std::max(coins, room->starCoins.size());
            patrols = std::max(patrols, room->koopas.size());
            blocks = std::max(blocks, room->stripBlocks.size());
            tiles = std::max(tiles, room->blueTiles.size());
        }
    }
    toggles.reserve(switches);
    starCoins.reserve(coins);
    koopas.reserve(patrols);
    strips.reserve(blocks);
    changes.reserve(64 + 2 * tiles);
    dirty.reserve(8 + tiles);
}

bool Stage::alternateExit() const {
    // The same exit bit must drive the immediate handoff and later map
    // reconstruction even after the player has changed form.
    return (course->goal && course->goal->secret) || (form == Form::Mini && (course->sandArena || course->peteyArena));
}

std::optional<Address> Stage::nextAddress() const {
    if (!cleared()) {
        return {};
    }
    if (course->warp) {
        return Address{course->warp->world, 1, 1};
    }
    return mapDestination(course->address, alternateExit());
}

static bool matchesExit(const Stage &stage, const Level &next) {
    auto target = stage.nextAddress();
    const auto &start = next.start().address;
    return target && target->world == start.world && target->course == start.course && target->area == start.area;
}

bool Stage::canAdvance() const {
    return level && level->nextCourse() && matchesExit(*this, *level->nextCourse());
}

bool Stage::advance() {
    return level && level->nextCourse() && advance(*level->nextCourse());
}

bool Stage::advance(const Level &next) {
    if (!matchesExit(*this, next)) {
        return false;
    }
    bankStars();
    entrance = {form, coins, extraLives, reserveBox.power};
    level = &next;
    home = &level->start();
    reserveRoomStorage();
    // Reuse the simulation buffers. Restart undoes old-room writes before
    // positioning the player and beginning a fresh course clock.
    restart();
    return true;
}

unsigned Stage::rememberedStars() const {
    const auto &a = home->address;
    if (a.world - 1 >= std::size(clearedStars) || a.course - 1 >= std::size(clearedStars[0])) {
        return 0;
    }
    return clearedStars[a.world - 1][a.course - 1];
}

unsigned Stage::totalStars() const {
    return completedStars + std::popcount(starCoinMask & ~rememberedStars());
}

void Stage::bankStars() {
    const auto &a = home->address;
    if (a.world - 1 < std::size(clearedStars) && a.course - 1 < std::size(clearedStars[0])) {
        auto &earned = clearedStars[a.world - 1][a.course - 1];
        completedStars += std::popcount(starCoinMask & ~unsigned(earned));
        earned |= starCoinMask & 7;
    }
}

void Stage::replay() {
    if (cleared()) {
        bankStars();
    }
    restart();
}

void Stage::restart() {
    retryRoom = nullptr;
    savedStars = 0;
    coins = entrance.coins;
    extraLives = entrance.extraLives;
    reserveBox = {entrance.reserve};
    respawn(entrance.form);
}

void Stage::respawn(Form initial) {
    if (region.pending) {
        setRegionLoop(false);
    }
    if (timedDoors) {
        setTimedDoors(false);
    }
    if (redTicks) {
        setRedTiles(false);
    }
    if (stairs.raised || stairs.step != 3) {
        setStairs(false, 3);
    }
    // A bump can write the same cell twice. Undo writes in reverse,
    // including changes in rooms visited earlier in this attempt.
    Course *start = retryRoom ? retryRoom : home;
    if (course != start) {
        dirty.clear();
    }
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
        auto c = *it;
        c.room->storeTile(c.x, c.y, c.original);
        if (c.room == start) {
            dirty.push_back({c.x, c.y});
        }
    }
    course = start;
    changes.clear();
    castleSwitches = 0;
    stripSwitchSpent = false;
    hubOpen = false;
    outlines.clear();
    coinBlocks.clear();
    reserveBox = {reserveBox.power};
    remaining = home->startTime * unit;
    // The reference World 1-1 start is four idle ticks into the
    // course clock when control begins at the surface entrance.
    if (!retryRoom && home->address.world == 1 && home->address.course == 1 && home->address.area == 1 &&
        !home->spawnId && remaining) {
        remaining -= 4 * timerStep;
    }
    slideHits = stomps = ticks = transfers = sideExits = doors = musicDelay = 0;
    placedCoinMask.reset();
    afterStomp = false;
    starCoinMask = savedStars;
    growthDelay = recovery = transform = protection = star = megaTimer = 0;
    requested = form = previous = initial;
    place(course->find(retryRoom ? course->checkpoint->entry : home->spawnId));
}

void Stage::place(const Course::Entrance *entry) {
    // These rules depend only on the view. Resolve them once on entry,
    // including respawns and same-area transfers.
    // Boss sequences and swallowed players can take over the course
    // clock. A waiting pursuer may activate much later in the room.
    roomRules.encounter = course->towerBoss || course->bridge || course->thunderArena || course->kuriboArena ||
                          course->tankArena || course->peteyArena || course->skipperArena || course->sandArena ||
                          course->warp || !course->chomps.empty();
    // A side pipe can be tried every grounded tick. Only a source
    // entrance in this view can resolve a pipe or a door. The level
    // is attached after the first place() call.
    roomRules.passages = !course->passages.empty();
    roomRules.zones = !course->entranceZones.empty();
    roomRules.ledges = bool(course->hangTracks);
    roomRules.treetops = course->treetopsCourse() && course->address.area == 1;
    roomRules.capWalkers = course->seesawCourse() || !course->islets.empty() || roomRules.treetops ||
                           !course->heightMushrooms.empty() || !course->pulses.empty();
    roomRules.nets = course->climbingTower();
    roomRules.cloud = course->cloudCourse();
    roomRules.conveyors = course->iceCastleHall();
    roomRules.icy = course->icy();
    roomRules.canCrouch = course->canCrouch();
    roomRules.sewer = course->sewerRoom();
    roomRules.dune = course->duneCourse();
    roomRules.battery = course->batteryHall();
    roomRules.pushRight = roomRules.cloud || course->ironHall() || roomRules.battery || course->stairs.event;
    roomRules.spikeFloor = course->netTower() || course->stoneTower() || course->stoneArena() || course->crusherTower() ||
                           course->crusherArena() || course->snakeTower() || course->secondTower() ||
                           course->snakeHall() || course->burnerHall() || course->tiltPlatform.has_value();
    roomRules.holdSlide = course->water || course->blockCourse() || roomRules.battery || course->stairs.event;
    roomRules.lowLanding = roomRules.sewer || course->squareRoom();
    roomRules.launchCamera = roomRules.cloud || roomRules.nets || course->swingCourse() || course->tornadoCourse() ||
                             course->tideCourse() || course->treetopBonus() ||
                             (course->spinCliffs() && !course->cannons.empty());
    roomRules.opening = course->openingCourse();
    cueClock.start(course->music);
    musicCue = false;
    roomRules.deferredSpawn = roomRules.treetops || roomRules.opening;
    roomRules.lead = course->usesCameraLead();
    roomRules.walkingBounds = course->usesWalkingBounds();
    // The beach and submerged passage keep a fixed horizon.
    bool fixedHorizon = roomRules.treetops ||
                        (course->beachCourse() && !course->striderCourse() && course->address.area == 1) ||
                        (course->coastCourse() && course->underwater);
    roomRules.followHeight = roomRules.walkingBounds && !fixedHorizon && !roomRules.nets;
    roomRules.insetProbes = roomRules.walkingBounds || roomRules.sewer ||
                            (course->firstTower() && course->viewId == 2);
    roomRules.funnels = !course->whirlpools.empty();
    roomRules.aquatic = !course->striders.empty() || !course->surfaceJumpers.empty() ||
                        !course->spinyFishZones.empty() || course->morays || !course->bumpers.empty() ||
                        course->sharkCapacity() || course->fishCapacity() || !course->bloopers.empty() ||
                        !course->kelp.empty() || !course->chomps.empty() || !course->currents.empty() ||
                        !course->angledCoins.empty() || roomRules.funnels;
    auto at = entry ? entry->position() : Course::Spawn{course->spawnX + 8, course->spawnY + 16};
    player = {at.x * unit, at.y * unit};
    boss = {};
    tilt = {};
    castle = {};
    if (course->snow) {
        snow.reset(*course->snow, retryRoom != nullptr);
    } else if (!snow.drifts.empty()) {
        snow = {};
    } else if (course->fingerTarget || snow.flying.phase != Snowfield::FlyingCoin::Waiting) {
        // Clear the previous room's flight, rider and spent state.
        snow.flying = {};
    }
    tank = {};
    if (const auto &room = course->tankArena) {
        tank.phase = Tank::Approach;
        tank.body = {room->home.x * unit, room->home.y * unit};
        tank.left = room->left;
        tank.bombs.reserve(4);
    }
    thunder = {};
    if (auto &room = course->thunderArena) {
        thunder.spinies.reserve(Thunder::capacity);
        thunder.start(Thunder::Approach);
        thunder.body = {room->home.x * unit, room->home.y * unit};
    }
    kuribo = {};
    if (auto &room = course->kuriboArena) {
        kuribo.start(Kuribo::Approach);
        kuribo.body = {(room->home.x + 72) * unit, room->home.y * unit};
    }
    petey = {};
    if (const auto &room = course->peteyArena) {
        petey.phase = Petey::Approach;
        petey.body = {room->home.x * unit, room->home.y * unit};
    }
    skipper = {};
    if (course->skipperArena) {
        skipper.start(Skipper::Approach);
    }
    worm = {};
    if (const auto &arena = course->sandArena) {
        worm.start(SandWorm::Approach);
        worm.body = {(arena->home.x + 160) * unit, (arena->home.y + 89) * unit};
    }
    if (auto room = course->bridge) {
        castle.start(CastleBoss::Approach);
        castle.body = {room->boss.x * unit, room->boss.y * unit};
    }
    if (auto spawn = course->towerBoss) {
        boss.start(TowerBoss::Intro);
        boss.masked = course->maskedArena();
        boss.floor = spawn->y * unit;
        boss.body = {spawn->x * unit, boss.floor};
        player.vy = 1;
    }
    door = {};
    cannon = {};
    warp = {};
    downHeld = slipping = slideFall = crouched = false;
    blueShell = {};
    starChainCount = slipChainCount = 0;
    slipDelay = 0;
    slideDrop = 0;
    slideBoost = false;
    gateAges.assign(course->gates.size(), 0);
    openManholes.assign(course->manholes.size(), false);
    currents.clear();
    currents.reserve(course->currents.size());
    for (auto at : course->currents) {
        currents.push_back({at});
    }
    firstCurrent = lastCurrent = 0;
    angledCoins.clear();
    angledCoins.reserve(course->movingCoinCapacity());
    nextAngledCoin = 0;
    pendingCoins.clear();
    spawnedBloopers.assign(course->bloopers.size(), 0);
    if (course->height > 192) {
        pendingCoins.reserve(course->angledCoins.size());
    }
    whirlpools.clear();
    whirlpools.reserve(course->whirlpools.size());
    for (auto at : course->whirlpools) {
        whirlpools.push_back({at});
    }
    firstWhirlpool = lastWhirlpool = 0;
    suction = {};
    chaseSchools.assign(course->chaseZones.size(), {player.x});
    drawbridges.assign(course->drawbridges.size(), {});
    ceilingSpinies.assign(course->ceilingSpinies.size(), {});
    bobOmbs.clear();
    activeBombs = 0;
    bombColumn = -1;
    if (course->hasBombs()) {
        bobOmbs.reserve(course->bobOmbs.size() + (course->bombPipes.empty() ? 0 : 8));
        bombTimers.fill(60);
    }
    wigglers.clear();
    liveWigglers = 0;
    wigglerColumn = -1;
    wigglers.reserve(course->wigglers.size());
    scuttlebugs.clear();
    swimmer = {};
    if (course->swamp && entry && course->checkpoint && entry->id == course->checkpoint->entry) {
        swimmer.start = course->swamp->retryIndex;
    }
    if (course->webs) {
        webState = {};
        scuttlebugs.reserve(course->webs->nests.size() + 6);
    }
    morays.clear();
    bumpers.clear();
    pursuit = {};
    if (course->morays) {
        morays.reserve(course->morays->eels.size());
    }
    sharkCreators.assign(course->sharkZones.size(), {});
    sharks.clear();
    sharks.reserve(course->sharkCapacity());
    nextAmbush = 0;
    if (!course->bumpers.empty()) {
        bumpers.resize(course->bumpers.size());
        for (unsigned i = 0; i < bumpers.size(); ++i) {
            auto &b = bumpers[i];
            b.step = i % 4;
            if (b.step == 1) {
                b.sy = 0x1100;
                b.sx = 0xf80;
            }
            if (b.step == 3) {
                b.sx = 0x1100;
                b.sy = 0xf80;
            }
        }
    }
    fish.clear();
    nextFish = nextChomp = firstBlooper = 0;
    kelp.clear();
    kelp.reserve(course->kelp.size());
    for (auto at : course->kelp) {
        kelp.push_back({at});
    }
    firstKelp = lastKelp = 0;
    nextBooTarget = 0;
    crows.assign(course->crows.size(), {});
    pumpkins.assign(course->pumpkins.size(), {});
    broozers.assign(course->broozers.size(), {});
    roomRules.housePatrols = !pumpkins.empty() || !broozers.empty() || !crows.empty();
    boos.assign(course->boos.size(), {});
    balloons.assign(course->balloons.size(), {});
    turntables.assign(course->turntables.size(), {});
    ridingTable = 0;
    if (course->ghostSideRoom()) {
        boos.reserve(boos.size() + 1);
    }
    bloopers.clear();
    bloopers.reserve(course->bloopers.size());
    striders.assign(course->striders.size(), {});
    surfaceFish.assign(course->surfaceJumpers.size() + course->spinyFishZones.size(), {});
    fishView = -1;
    chomp = {};
    fish.reserve(course->fishCapacity());
    fishSchools.assign(course->fishZones.size(), {});
    // Local stream before the first moving coin is created in each
    // underwater room on the clean USA route. Coin pulses, currents
    // and every third Blooper ascent advance this same stream.
    underwaterRandom.state = course->reefCourse() && course->underwater ? 0x1ce22c8c : 0xdec48d95;
    snails.assign(course->snails.size(), {});
    beetles.clear();
    beetleSpawned.assign(course->beetles.size(), false);
    firstBeetle = 0;
    swoopers.clear();
    swoopers.reserve(course->swoopers.size());
    for (auto at : course->swoopers) {
        swoopers.emplace_back().body = {at.x * unit, at.y * unit};
    }
    plantShots.clear();
    if (course->hasPlantShots()) {
        plantShots.reserve(maxPlantShots);
    }
    groundPlants.clear();
    groundPlants.reserve(course->groundPlants.size());
    for (auto at : course->groundPlants) {
        auto &plant = groundPlants.emplace_back();
        plant.base = {at.x * unit, at.y * unit};
        plant.giant = at.giant;
        plant.shooting = at.shooting;
    }
    slideSide = 0;
    stompChainCount = 0;
    frameSide = frameGrace = 0;
    wallGrace = wallCooldown = doorStartup = 0;
    wallLaunch = wallRising = false;
    wasGrounded = false;
    flag = {};
    initialSide = course->checkpoint && checkpointSide();
    player.grounded = (flags(player.x, player.y) & solid) != 0;
    facing = 1;
    hanging = false;
    net = {};
    net.vine = course->hasVine();
    roomRules.climbable = net.vine || roomRules.nets;
    netKoopas.assign(course->netKoopas.size(), {});
    for (const auto &spark : course->sparks) {
        net.lowest = std::max(net.lowest, (spark.y + 10) * unit);
    }
    handFrame = 0;
    held = runHeld = startFall = jumping = false;
    ledge = {};
    jumpStage = jumpChain = turnTicks = turned = 0;
    dunes.assign(course->dunes.size(), Dune{roomRules.battery});
    waveFloor = {};
    dipFloor.assign(course->dippingSurface ? course->dippingSurface->count : 0, {});
    dip = {};
    sandButtons.assign(course->sandSwitches.size(), {});
    strips.clear();
    if (!course->stripBlocks.empty()) {
        sandButtons.front().spent = stripSwitchSpent;
    }
    fingerAngles.assign(course->fingers.size(), 0);
    if (course->mirrorChamber() || course->burnerHall()) {
        // Opening a brick and pressing its switch are separate events.
        const auto &at = course->sandSwitches.front();
        sandButtons.front().revealed = course->terrain.cells[(at.y + 16) / 16][at.x / 16] != 0x50;
        sandButtons.front().spent = castleSwitches & (1u << course->viewId);
    }
    // The permanent TileBlock in the five-door hall keeps its flag
    // between views. A player may also leave after just hitting the brick.
    if (auto index = course->stairs.doorSwitch; index && course->sandSwitches[*index].permanent) {
        const auto &at = course->sandSwitches[*index];
        auto &button = sandButtons[*index];
        button.revealed = course->terrain.cells[(at.y + 16) / 16][at.x / 16] != 0x50;
        if (hubOpen) {
            button.contacts = 5;
            button.remaining = 0x36 * 10;
            setTimedDoors(true);
        }
    }
    brickStep = brickDelay = 0;
    blueActive = false;
    // A P Switch can change hundreds of tiles on one tick. Allow a
    // second write per tile for collection or expiry, plus the usual
    // per-frame edits that can share the activation tick.
    if (auto cells = course->blueTiles.size()) {
        changes.reserve(changes.size() + 2 * cells);
    }
    // Red outlines toggle as a batch and bypass the permanent undo list.
    if (auto cells = course->redTiles.size()) {
        dirty.reserve(cells + 8);
    }
    stairs = {};
    if (!course->stairs.cells.empty()) {
        dirty.reserve(course->stairs.cells.size() + 12 + 8);
    }
    waterTimer = upperWaterTimer = currentPause = 0;
    upperSwitchContacts = raisedWaterFlags = 0;
    waterTicks = switchContacts = redTicks = submergedTicks = strokeTicks = 0;
    swimming = swimRebound = false;
    miniSurfaceTicks = 0;
    waterRise = sewerRiseStep = 0;
    growingBlocks.assign(course->growingBlocks.size(), {});
    nextFlyingBlock = 0;
    flyingRow.clear();
    if (!course->flyingRow.empty()) {
        // A block enters at +280 and retires at -256. The scroll is
        // one-way and blocks only travel left, one spawn per tile.
        flyingRow.reserve(1 + (280 + 256) / 16);
    }
    barrels.clear();
    barrels.reserve(course->barrelCenters.size());
    for (int x : course->barrelCenters) {
        barrels.push_back({x * unit, course->water->level * unit});
    }
    if (course->water && course->water->holds) {
        tide = {};
        tide.speed = course->water->speed;
        advanceTide(*course->water); // Surface::TryInitWater advances on creation.
    }
    skidding = false;
    landing = -1;
    fireMotion = {};
    horizontalFrames = 0;
    floorShape = flat;
    stride = groundTimer = deathTicks = exitProtection = 0;
    submergedDeath = false;
    enemies.clear();
    ceilingPipes = {};
    pipeTimer = 60;
    pipeStep = 0;
    carry = {};
    carryingShell = false;
    shellPause = 0;
    koopas.clear();
    if (boss.masked) {
        koopas.reserve(11);
    }
    nextKoopa = recovery = 0;
    bumps.clear();
    items.clear();
    shots.clear();
    spin = {};
    forcedRise = boostWindow = recentJump = 0;
    boost = springRise = alwaysRise = enteringWater = false;
    launchers.clear();
    launchers.reserve(course->launchers.size());
    for (auto top : course->launchers) {
        launchers.push_back({top});
    }
    springs.clear();
    springs.reserve(course->springs.size());
    for (auto s : course->springs) {
        // SpringMushroom trims the attachment line at joined edges.
        int left = s.x - ((s.settings & 0x1000) ? 48 : 52);
        int right = s.x + ((s.settings & 0x100) ? 48 : 52);
        springs.push_back({s.x, s.y, int((s.settings & 7) + 1) * 16 + 4, left * unit, right * unit});
    }
    rails.clear();
    liftFlags = 0;
    if (course->rails) {
        rails.resize(course->rails->starts.size());
        liftFlags = course->rails->initialFlags;
    }
    toggles.clear();
    for (auto block : course->toggles) {
        toggles.push_back({block});
    }
    if (auto &at = course->roulette; at && course->terrain.cells[at->y / 16 - 1][at->x / 16] != 0x18) {
        toggles.push_back({{at->x, at->y, 0}});
    }
    squares.clear();
    pathWiggler = {};
    if (!course->wavePath.empty()) {
        const auto &start = course->wavePath.front();
        pathWiggler.x = start.x;
        pathWiggler.delay = start.delay;
        pathWiggler.speed = std::min(start.acceleration, start.speed);
    }
    shiftingLift = {};
    if (course->shiftingShaft()) {
        auto pos = course->shiftingLifts[retryRoom == course];
        shiftingLift.x = pos.x * unit;
        shiftingLift.y = pos.y * unit;
        shiftingLift.bottom = course->top + course->height;
        upperFollow = course->walking.upper * unit;
        lowerFollow = course->walking.lower * unit;
    }
    shaftLift = {};
    if (course->shaftLift) {
        shaftLift.x = course->shaftLift->x * unit;
        shaftLift.y = course->shaftLift->y * unit;
    }
    squares.reserve(course->squares.size());
    for (auto hub : course->squares) {
        squares.push_back({hub});
    }
    pendulum = {};
    riderVine = 0;
    vines.assign(course->vines.size(), {});
    roomRules.chains = course->pendulum || !vines.empty();
    ironBalls.clear();
    batteries.assign(course->batteries.size(), {});
    bullets.clear();
    roomRules.bulletSources = course->bulletCapacity() != 0;
    bullets.reserve(course->bulletCapacity());
    barrageDelays.assign(course->bulletZones.size(), 31);
    barrageRandom = {};
    nextBall = 0;
    wheels.clear();
    jumpBoard = {};
    boardMotion = {};
    if (auto at = course->jumpBoard) {
        boardMotion.body = {at->x * unit, at->y * unit, 0, 0, true};
        // Returning to the same area preserves the spent question block.
        boardMotion.active = !course->graveyard() || course->terrain.cells[at->y / 16][at->x / 16] == 0x18;
    }
    wheels.reserve(course->wheels.size());
    for (auto hub : course->wheels) {
        wheels.push_back({hub});
    }
    liftSpeed = 0;
    scroll = {};
    bellows = {};
    lifts.clear();
    lifts.reserve(course->lifts.size());
    nextLift = 0;
    if (!course->forwardLifts()) {
        auto track = course->liftTracks.begin();
        for (auto lift : course->lifts) {
            auto &platform = lifts.emplace_back(MovingLift{lift});
            if (lift.axis == Course::Lift::Track || lift.axis == Course::Lift::Frame) {
                platform.track = &*track++;
            }
        }
    }
    riddenCloud = -1;
    clouds.assign(course->cloudZones.size(), {});
    islets.assign(course->islets.size(), {});
    firstIslet = lastIslet = 0;
    rollingLogs.assign(course->rollingLogs.size(), {});
    plants.clear();
    plants.reserve(course->pipePlants.size());
    nearbyPlants.clear();
    nearbyPlants.reserve(course->pipePlants.size());
    plantBand = -1;
    for (auto rim : course->pipePlants) {
        nearbyPlants.push_back(static_cast<unsigned>(plants.size()));
        auto &plant = plants.emplace_back(PipePlant{rim});
        // Horizontal and vertical mouths in the sand course use
        // different waits between emergence and retraction.
        if (rim.shooting) {
            plant.exposed = 96;
        } else if (roomRules.dune) {
            plant.exposed = rim.horizontal() ? 66 : 58;
        }
    }
    thrower = {};
    brothers.assign(course->brothers.size(), {});
    kabombs.assign(course->kabombs.size(), {});
    eruption.reset();
    if (!kabombs.empty()) {
        eruption.emplace();
    }
    sledgeHold = 0;
    hoppers.clear();
    hoppers.reserve(course->hoppers.size());
    for (auto spawn : course->hoppers) {
        hoppers.push_back({spawn});
    }
    spiked.clear();
    spiked.reserve(course->spiked.size());
    for (auto enemy : course->spiked) {
        spiked.push_back({enemy, {}});
    }
    pulleys.clear();
    pulleys.reserve(course->pulleys.size());
    for (auto pulley : course->pulleys) {
        pulleys.emplace_back(pulley);
    }
    ropes.clear();
    ropes.reserve(course->ropes.size());
    for (auto rope : course->ropes) {
        ropes.emplace_back(rope);
    }
    ropeJump = 0;
    bubbleRandom = 0;
    lavaHeight = course->lava.value_or(0) * unit;
    nextLavaHeight = lavaHeight - course->lavaSpeed;
    bubbles.clear();
    thwomps.clear();
    thwomps.reserve(course->thwomps.size());
    for (auto &at : course->thwomps) {
        thwomps.push_back({at.y * unit});
    }
    bubbles.reserve(course->bubbles.size());
    for (auto spawn : course->bubbles) {
        bubbles.push_back({spawn});
    }
    riding = ridingSeesaw = false;
    cloudPlatforms.assign(course->cloudSpans.size(), {});
    swings.assign(course->swings.size(), {});
    seesaws.clear();
    seesaws.reserve(course->seesaws.size());
    for (auto pivot : course->seesaws) {
        seesaws.push_back({pivot});
    }
    // Local random stream on entry to World 3-2 in the clean USA replay.
    capRandom.state = 0x16bd7082;
    heightMushrooms.clear();
    heightMushrooms.reserve(course->heightMushrooms.size());
    for (auto spawn : course->heightMushrooms) {
        auto &m = heightMushrooms.emplace_back(spawn);
        if (course->kuriboArena) {
            m.halfWidth = (spawn.settings & 15) * 8 * unit;
        }
    }
    firstHeight = lastHeight = 0;
    mushrooms.clear();
    mushrooms.reserve(course->mushrooms.size());
    int viewX = course->viewOrigin(at.x - 40, at.y).x;
    firstSpring = lastSpring = 0;
    selectSprings(viewX);
    for (auto spawn : course->mushrooms) {
        auto &m = mushrooms.emplace_back(spawn);
        // During the entrance the visible mushrooms advance once
        // before the first player-controlled frame.
        if (m.inRange(viewX, 0, false, (roomRules.cloud || roomRules.treetops) ? 304 : 320)) {
            m.active = true;
            // World 3-2 runs that update during its entrance step.
            if (!roomRules.treetops) {
                m.advance();
            }
        }
    }
    // These groups are fixed at placement. Include all lift spawns,
    // even those still waiting to enter an autoscrolling view.
    roomRules.movingPlatforms =
        (course->waveFloor ? hasWaveFloor : noPlatforms) |
        (!drawbridges.empty() ? hasDrawbridge : noPlatforms) | (!course->snake.cells.empty() ? hasSnake : noPlatforms) |
        (!course->wavePath.empty() ? hasPathWiggler : noPlatforms) | (course->shaftLift ? hasShaftLift : noPlatforms) |
        (course->shiftingShaft() ? hasShiftingLift : noPlatforms) |
        (!course->decks.empty() ? hasSwingDeck : noPlatforms) |
        (!seesaws.empty() || !swings.empty() ? hasSeesaw : noPlatforms) |
        (!cloudPlatforms.empty() ? hasCloudPlatform : noPlatforms) |
        (!mushrooms.empty() ? hasRockingMushroom : noPlatforms) | (!pulleys.empty() ? hasPulley : noPlatforms) |
        (!ropes.empty() ? hasRope : noPlatforms) | (!course->lifts.empty() ? hasLift : noPlatforms) |
        (!wheels.empty() ? hasWheel : noPlatforms) | (!squares.empty() ? hasSquareLift : noPlatforms) |
        (!hoppers.empty() ? hasBlockhopper : noPlatforms) | (!course->pulses.empty() ? hasPulse : noPlatforms) |
        (course->snow ? hasSnow : (course->flyingCoin || !course->flyingRow.empty()) ? hasMovingBlocks : noPlatforms) |
        (!heightMushrooms.empty() ? hasHeightMushroom : noPlatforms) |
        (course->tiltPlatform ? hasTilt : noPlatforms) | (!islets.empty() ? hasIslets : noPlatforms) |
        (!rollingLogs.empty() || course->poison ? hasLogs : noPlatforms);
    // Models may be resident for the entire replay. Skip whole groups
    // of draws based on this room's spawns, including delayed ones.
    roomRules.mushroomPlatforms = !cloudPlatforms.empty() || !swings.empty() || !pulleys.empty() || !springs.empty() ||
                                  !mushrooms.empty() || !heightMushrooms.empty() || !course->pulses.empty();
    // The side room can release a Boo from a block even with no placed
    // ghosts. Scatter coin sources join this group when reserving the pool.
    roomRules.pipeModels = course->bellows || !course->cannons.empty();
    roomRules.shotSourcesOrSigns = course->hasPlantShots() || !brothers.empty() || !course->rightSigns.empty();
    roomRules.courseSprites = !turntables.empty() || !balloons.empty() || !boos.empty() || course->ghostSideRoom() ||
                              !course->placedCoins.empty() || !snails.empty() || course->webs ||
                              !course->wigglers.empty() || course->hasBombs() || !ceilingSpinies.empty() ||
                              !drawbridges.empty();
    roomRules.lavaOrSwitches = course->lava || course->ring || !toggles.empty();
    roomRules.timedTerrain = !sandButtons.empty() || !dunes.empty() || !dipFloor.empty() || !fingerAngles.empty();
    roomRules.rightStop = course->cameraFence && (course->wheelRoom() || course->ghostHouse() || course->dryHall());
    roomRules.chute = roomRules.sewer || course->redSwitch;
    roomRules.sewerActors = !barrels.empty() || roomRules.chute || !course->beetles.empty() || !swoopers.empty() ||
                            course->waterSwitch || roomRules.timedTerrain || !groundPlants.empty() ||
                            !growingBlocks.empty();
    roomRules.desert = !course->platforms.empty() || !course->lifts.empty() || course->boomerangBro ||
                       !brothers.empty() || !hoppers.empty() || !spiked.empty();
    chainChomps.clear();
    chainChomps.reserve(course->posts.size());
    for (auto post : course->posts) {
        chainChomps.push_back({post});
    }
    snake = {};
    secondSnake = {};
    if (!course->snake.cells.empty()) {
        const auto &first = course->snake;
        size_t cells = first.cells.size() + (first.second ? first.second->cells.size() : 0);
        changes.reserve(changes.size() + 2 * cells + 64);
        auto start = [&](SnakeBlock &chain, const auto &path) {
            chain.head = (retryRoom == course ? path.checkpoint : 0) + path.length - 1;
            for (unsigned i = 0; i < path.length - 1; ++i) {
                auto at = path.cells[chain.head - i];
                replace(at.x * unit, at.y * unit, path.tile);
            }
        };
        start(snake, first);
        if (first.second) {
            start(secondSnake, *first.second);
        }
    }
    spikeBalls.assign(course->spikeBalls.size(), {});
    burners.assign(course->burners.size(), {});
    firebars.assign(course->firebars.size(), {});
    region = {};
    roomRules.skewers = !course->skewers.empty();
    roomRules.mechanisms = (!course->snake.cells.empty() ? SnakeBlocks : 0u) |
                           (!chainChomps.empty() ? ChainPosts : 0u) | (!firebars.empty() ? Firebars : 0u) |
                           (!burners.empty() ? Burners : 0u) |
                           (course->snow || course->flyingCoin || !course->flyingRow.empty() || course->shaftLift || course->shiftingShaft() ||
                                    course->jumpBoard ||
                                    !squares.empty() || roomRules.chains
                                ? SnowAndLifts
                                : 0u) |
                           (!batteries.empty() ? CannonMounts : 0u) |
                           (!thwomps.empty() || roomRules.skewers || !course->whomps.empty() || course->whompPatrol ||
                                    !course->ironBalls.empty()
                                ? Crushers
                                : 0u) |
                           (!wheels.empty() || !seesaws.empty() || !course->stones.empty() || !course->launchers.empty()
                                ? WheelsAndLaunchers
                                : 0u);
    // Only test room-wide spawn data here. The per-frame pass still
    // evaluates the live state of each group in its original order.
    roomRules.contacts = (eruption ? EruptionContact : 0u) |
                         ((hasMechanisms(Firebars | Burners) || !spikeBalls.empty()) ? FireContact : 0u) |
                         (!swoopers.empty() || !groundPlants.empty() ? SewerContact : 0u) |
                         (!ceilingSpinies.empty() ? CeilingContact : 0u) | (course->hasBombs() ? BombContact : 0u) |
                         (!course->wigglers.empty() ? WigglerContact : 0u) | (course->webs ? WebContact : 0u) |
                         (!course->tornadoes.empty() ? TornadoContact : 0u) | (!clouds.empty() ? RiderContact : 0u) |
                         (!plants.empty() ? PlantContact : 0u) | (course->boomerangBro ? BoomerangContact : 0u) |
                         (!brothers.empty() ? BrotherContact : 0u) | (!snails.empty() ? SnailContact : 0u) |
                         (!course->beetles.empty() ? BeetleContact : 0u) | (!spiked.empty() ? SpikeContact : 0u);
    roomRules.funnelModels = roomRules.funnels || (roomRules.contacts & TornadoContact);
    starCoins.clear();
    starCoinBands = 0;
    spinningTurn = movingCoins = 0;
    ring = {};
    const unsigned remembered = rememberedStars();
    for (auto coin : course->starCoins) {
        if (!(starCoinMask & gStarCoinBitByIndex[coin.index])) {
            auto &spawn = starCoins.emplace_back(StarCoin{coin, coin.y * unit});
            spawn.remembered = remembered & gStarCoinBitByIndex[coin.index];
            // Cover either player form and a kicked shell. This interval
            // spans at most two bands, even at a fractional player X.
            constexpr int reach = gStarCoinColliderParams.halfWidth +
                                  std::max({gPowerBoundsRectRow0.halfWidth, gPowerBoundsRectRows1256.halfWidth,
                                            gKoopaTroopaColliderParams.halfWidth});
            static_assert(!gStarCoinColliderParams.x && !gPowerBoundsRectRow0.x && !gPowerBoundsRectRows1256.x);
            static_assert(2 * reach < 128 * unit && reach % unit == 0);
            starCoinBands |= pickupBand(coin.x - reach / unit) | pickupBand(coin.x + reach / unit);
        }
    }
    transit = {};
    goal = {};
    pound = {};
    cameraX = at.x - 40;
    cameraY = at.y - 176;
    if (!roomRules.lead) {
        // A pipe can leave the camera pinned. Restore the initial
        // fractional view for riders outside lead-camera rooms.
        cameraLead = 0;
        leadLimited = false;
    }
    sinking = sandJump = false;
    // The surface entrance accepts input before the first clock tick.
    entranceStep = (roomRules.lead || course->sewerCourse()) && course->address.area == 1 && entry && entry->type == 0;
    if (entranceStep) {
        cameraLead = 32 * unit;
        cameraX = at.x - 96;
        leadLimited = cameraX <= course->left;
    }
    if (entranceStep && course->spikeTower() && (entry->cameraOrigin.x || entry->cameraOrigin.y)) {
        cameraX = entry->cameraOrigin.x;
        cameraY = entry->cameraOrigin.y;
    }
    if (roomRules.opening && entranceStep) {
        // The view already advanced once against the left stop before
        // the first controllable step. The course clock is running.
        cameraLead -= unit / 2;
        entranceStep = false;
    }
    if ((course->liftTower() || course->mushroomRun() || course->switchbackCourse() || course->tideClouds()) &&
        !course->scrollPath.empty()) {
        if (course->retrySegment && entry && course->checkpoint && entry->id == course->checkpoint->entry) {
            scroll.segment = course->retrySegment;
        }
        const auto &start = course->scrollPath[scroll.segment];
        cameraX = std::max(course->left, start.x - 128);
        cameraY = std::max(course->top, start.y - 96);
        selectHeightMushrooms(cameraX);
        scroll.x.pos = cameraX * unit;
        scroll.y.pos = cameraY * unit;
        scroll.select(course->scrollPath);
    }
    if (course->volcanoShaft()) {
        upperFollow = course->walking.upper * unit;
        lowerFollow = course->walking.lower * unit;
        // Surface::TryInitLava places the remembered surface at the
        // bottom of the checkpoint view after the initial update.
        cameraY = entry && entry->id ? entry->cameraOrigin.y : course->top + course->height - 192;
        if (entry && entry->id) {
            nextLavaHeight = (cameraY + 192) * unit;
        }
    }
    if (roomRules.launchCamera) {
        cameraY = course->top + course->height - 192;
        upperFollow = course->walking.upper * unit;
        lowerFollow = course->walking.lower * unit;
    }
    if (course->ironHall() || (course->beachCourse() && entranceStep)) {
        cameraY = course->top + course->height - 192;
    }
    if (!course->ironBalls.empty()) {
        ironBalls.reserve(course->ironBalls.size());
    }
    if (course->ironHall()) {
        advanceIronBalls(viewOrigin().x);
    }
    activeBatteries.clear();
    activeBatteries.reserve(batteries.size());
    batteryMinX = 0;
    batteryMaxX = -1;
    if (!batteries.empty()) {
        int right = viewOrigin().x + 312;
        for (unsigned i = 0; i < batteries.size(); ++i) {
            if (course->batteries[i].x <= right) {
                batteries[i].timer = 48;
                activeBatteries.push_back(i);
            }
        }
    }
    if (course->wheelRoom() || course->ghostHouse()) {
        cameraY = at.y - 128;
        for (auto &w : wheels) {
            w.active = w.hub.x <= cameraX + 448 && w.hub.y >= cameraY - 192;
        }
    }
    if (course->bridge || course->netArena() || course->liftArena() || course->tiltPlatform) {
        cameraX = course->left;
        cameraLead = 0;
        leadLimited = true;
    }
    stones.assign(course->stones.size(), {});
    activeStones.clear();
    activeStones.reserve(stones.size());
    stoneWindow = {};
    skewers = {};
    if (!course->skewers.empty()) {
        advanceSkewers(viewOrigin(), false);
    }
    guard = {};
    whomps.assign(course->whomps.size(), {});
    scatterCoins.clear();
    auto scatterLimit = clouds.size() + 3 * chainChomps.size() + 4 * (whomps.size() + course->whompPatrol.has_value());
    scatterCoins.reserve(scatterLimit);
    roomRules.courseSprites |= scatterLimit != 0;
    dryBones.assign(course->dryBones.size(), {});
    if (!stones.empty()) {
        cameraY = at.y - 128;
        upperFollow = course->walking.upper * unit;
        lowerFollow = course->walking.lower * unit;
        if (!ropes.empty()) {
            cameraLead = 32 * unit;
            cameraX = at.x - 96;
            leadLimited = cameraX <= course->left;
            cameraY = course->top + course->height - 192;
        }
        // A pipe exit starts inside the solid pipe. The lip becomes
        // a floor only when advancePipe finishes moving the player.
        if (entry && entry->pipe() != Pipe::None) {
            player.grounded = false;
        }
        advanceStones(viewOrigin(), player, 0, true);
    }
    if (!dryBones.empty()) {
        advanceBones(viewOrigin().y, false);
    }
    if ((roomRules.sewer || roomRules.battery || course->mummyRoom() || course->skipperRoom() || course->peteyRoom() ||
         course->tankRoom() || course->kuriboRoom() || course->thunderRoom()) &&
        entry && !entry->slideEntry()) {
        facing = at.x <= course->left + course->width / 2 ? 1 : -1;
        cameraX = at.x - 128;
        cameraY = at.y - course->walking.upper;
        cameraLead = 0;
        leadLimited = true;
    }
    if (entry && entry->slideEntry()) {
        // The first simulation step runs on the last frame of the
        // reveal. The entry drops with a fixed-point speed of one
        // before gravity takes over and the floor initiates the slide.
        entranceStep = true;
        slideDrop = 8;
        player.vy = 1;
        player.grounded = false;
        cameraX = at.x - 128;
        cameraY = at.y - course->walking.upper;
        cameraLead = 0;
        leadLimited = true;
    }
    if (entry && entry->type == 21 && course->vineRoom()) {
        // StartPeaPlantEntrance creates the height-limited trail at the
        // entry and locks normal controls until the climb has finished.
        net.entrance = 60 + 95;
        net.vineX = at.x;
        net.tip = at.y;
        net.stop = at.y - 128;
        player.grounded = false;
        cameraX = course->left;
        cameraY = course->top + course->height - 192;
    }
    if (entry && entry->type == 20) {
        // SetupEntranceRise launches from below the room. No tile or
        // player contacts until the first falling step.
        transit.rising = true;
        player.grounded = false;
        cameraX = entry->cameraOrigin.x;
        cameraY = entry->cameraOrigin.y;
        // A rise with no camera override can start several screens
        // from the origin. Frame the exit before the iris reopens.
        if (!cameraX && !cameraY && (at.x >= 256 || at.y > 192 + 64)) {
            cameraX = at.x - 128;
            cameraY = at.y - 96;
        }
    } else if (entry && course->seesawCourse() && entry->y < course->top) {
        cameraX = at.x - 128;
        cameraY = course->top;
        player.grounded = false;
        entranceStep = false;
    } else if (entry && course->graveyard() && entry->y < course->top) {
        cameraX = entry->cameraOrigin.x;
        cameraY = entry->cameraOrigin.y;
        player.grounded = false;
        entranceStep = false;
    }
    if (entry && entry->type == 10) {
        player.grounded = false;
        cameraY = course->top;
        cameraX = at.x - 128;
    }
    if (entry && entry->type == 8) {
        // Ground-pound entrance. The lead-in has already taken two halt
        // steps when the course clock starts at the top of the shaft.
        player.x += 2 * unit;
        player.y += 15 * unit;
        player.vy = 1;
        pound = {GroundPound::Phase::Halt, 1, 0, true};
    }
    if (entry && entry->pipe() != Pipe::None) {
        startPipeExit(*entry);
        cameraLead = 0;
        leadLimited = true;
        cameraX = at.x - 128;
        cameraY = entry->y - (roomRules.cloud ? course->walking.lower : 144);
        if (Transit::upperExit(*course) || course->treetopBonus()) {
            cameraY = course->top + course->height - 192;
        }
        if (course->secondTower() && (entry->cameraOrigin.x || entry->cameraOrigin.y)) {
            cameraX = entry->cameraOrigin.x;
            cameraY = entry->cameraOrigin.y;
        }
        if (transit.mouth == Pipe::Down) {
            cameraY = entry->y - course->downPipeCameraOffset();
        }
    }
    if (course->eelCourse() && !course->scrollPath.empty()) {
        // PathScrollMarker selects point 1 at the saved checkpoint.
        // On return from the bonus pipe, resume at the exit's X. A
        // scroll reset to point zero would pull the swimmer through tiles.
        bool retry = entry && course->checkpoint && entry->id == course->checkpoint->entry;
        auto &path = course->scrollPath;
        scroll.segment = retry ? course->retrySegment : 0;
        cameraX = retry ? path[scroll.segment].x - 128 : std::max(course->left, at.x - 128);
        cameraY = path.front().y - 96;
        while (scroll.segment + 2 < path.size() && path[scroll.segment + 1].x <= cameraX + 128) {
            ++scroll.segment;
        }
        scroll.x.pos = cameraX * unit;
        scroll.y.pos = cameraY * unit;
        scroll.select(path);
    }
    if (roomRules.opening || (course->beachCourse() && course->goal)) {
        cameraY = course->top + course->height - 192;
    }
    if (!course->wavePath.empty()) {
        cameraX = course->left;
    }
    // Spawn records are sorted by X. At a mid-course entrance the
    // camera can uncover new records on either side of the player.
    const auto &walkers = course->walkers;
    firstWalker = next =
        std::lower_bound(walkers.begin(), walkers.end(), viewOrigin().x - (roomRules.opening ? 56 : 64),
                         [](const auto &p, int edge) { return p.x < edge; }) -
        walkers.begin();
    spawn(viewOrigin());
    if (!currents.empty()) {
        int left = viewOrigin().x;
        firstCurrent = lastCurrent =
            std::ranges::lower_bound(course->currents, left - 144, {}, &Course::Current::x) - course->currents.begin();
        selectCurrents(viewOrigin());
        for (size_t i = firstCurrent; i < lastCurrent; ++i) {
            currents[i].ready = currents[i].inRange(viewOrigin());
        }
    }
    if (!course->angledCoins.empty()) {
        spawnAngledCoins(viewOrigin());
    }
    if (!course->kelp.empty()) {
        selectKelp(viewOrigin().x);
    }
    if (!boos.empty()) {
        spawnBoos(viewOrigin());
    }
    if (!course->bloopers.empty()) {
        spawnBloopers(viewOrigin());
    }
    if (roomRules.aquatic) {
        spawnFish(viewOrigin().x);
    }
}

bool Stage::enterPassage(Controls input) {
    if (!level) {
        return false;
    }
    int dx = input.direction;
    if (!dx || dx * horizontalFrames < 0) {
        horizontalFrames = 0;
    }
    horizontalFrames = std::clamp(horizontalFrames + dx, -SLOT_PLAYER_HORIZONTAL_KEY_FRAMES_LIMIT,
                                  SLOT_PLAYER_HORIZONTAL_KEY_FRAMES_LIMIT);
    bool side = player.grounded && std::abs(horizontalFrames) == SLOT_PLAYER_HORIZONTAL_KEY_FRAMES_LIMIT;
    if (!input.vertical && !side) {
        return false;
    }

    Vector pos{player.x, -player.y, 0}, target{};
    auto bounds = standingBounds(form);
    TileContact contact{*course, &pos, bounds, bounds + 1, bounds + 2};
    contact.tiny = form == Form::Mini;
    // The tile determines the direction of travel into the opening.
    // The destination record selects the direction of the exit.
    Pipe mouth;
    if (input.vertical > 0 && player.grounded && contact.ProbePipeEntranceBelow(&target)) {
        mouth = Pipe::Up;
    } else if (input.vertical < 0 && contact.ProbePipeEntranceAbove(&target)) {
        mouth = Pipe::Down;
    } else if (side && contact.ProbePipeEntranceSide(&target, dx < 0)) {
        mouth = dx < 0 ? Pipe::Right : Pipe::Left;
    } else if (input.vertical < 0 && !dx && wasGrounded && player.grounded && !(player.y & 0xf000)) {
        // The exit action locks out re-entry for its first 14 active ticks.
        if ((door.house || (door.paired && course->secondTower())) &&
            exitProtection > SLOT_PLAYER_EXIT_INVULNERABLE_TIMER - 14) {
            return false;
        }
        contact.door = true;
        if (!contact.ProbeDoorEntrance(&target)) {
            return false;
        }
        mouth = Pipe::None;
    } else {
        return false;
    }
    return beginPassage(*contact.source, mouth, target.x, -target.y);
}

// ResolveFlagEntranceContact runs after ground movement. Unlike a tile
// door it accepts Up with a horizontal direction, including the step
// that first brings the player into the collider.
bool Stage::enterTimedDoor(const Body &before) {
    if (!level || !before.grounded || !player.grounded || skidding || turnTicks || landing >= 0) {
        return false;
    }
    // The flag actor enables on cap contact four, one tick before
    // the stair relay. The final two pre-step timer values are too late.
    const auto &button = sandButtons[*course->stairs.doorSwitch];
    bool pressing = button.contacts == 3 || button.contacts == 4;
    if (!pressing && button.remaining <= 2) {
        return false;
    }
    constexpr auto box = gFlagEntranceColliderParams;
    auto body = playerRect(form);
    for (auto index : course->passages) {
        const auto &entry = course->entrances[index];
        if (!entry.timed) {
            continue;
        }
        auto at = entry.position();
        int dx = player.x + body.x - (at.x * unit + box.x);
        int dy = player.y - body.y - (at.y * unit - box.y);
        if (std::abs(dx) <= box.halfWidth + body.halfWidth && std::abs(dy) <= box.halfHeight + body.halfHeight) {
            followHall(player.x, before.x, player.vx);
            return beginPassage(entry, Pipe::None, at.x * unit, at.y * unit);
        }
    }
    return false;
}

bool Stage::beginPassage(const Course::Entrance &source, Pipe mouth, int x, int y) {
    auto destination = level->destination(source.targetArea, source.targetId, source.door());
    if (!destination) {
        return false;
    }
    exitShell();
    fireMotion = {};
    transit.mouth = mouth;
    transit.destination = destination;
    transit.swapScreens = source.flags & 0x10;
    transit.fromBottom = source.flags & 1;
    transit.exit = destination->find(source.targetId);
    transit.pathIndex = source.pathStart;
    transit.pathSteps = source.pathSteps;
    transit.targetX = x;
    transit.targetY = y;
    if (source.door()) {
        door.entering = true;
        door.house = destination->wheelBonus() || course->turntableHouse() || course->winterHouse() ||
                     course->fingerHouse() ||
                     course->ghostHouse() || course->ghostSideRoom() || course->ghostStairwell();
        door.drop =
            (roomRules.battery && destination->mummyRoom()) || (course->skewerHall() && destination->skipperRoom()) ||
            (course->iceCastleHall() && destination->peteyRoom()) || (course->tankHall() && destination->tankRoom());
        door.passage = door.drop || (course->swingHall() && destination->kuriboRoom()) ||
                       (course->snakeHall() && destination->thunderRoom()) ||
                       (course->ironHall() && destination->batteryHall());
        door.bridge = destination->bridge.has_value();
        door.arena = door.bridge || destination->towerBoss.has_value();
        door.schedule(std::max(0, std::abs(player.x - x) / unit - 3), roomRules.nets);
        // Paging the larger corridor back in takes one more tick.
        if (destination->wheelBonus()) {
            // Same paired-door reveal as a house. The clean A2DE boot
            // spends 110 steps after closing before the room changes.
            door.transferAt += 16;
        } else if (course->wheelBonus() && destination->squareRoom()) {
            // The upper exit reloads the switch room. On A2DE it
            // takes 118 updates from the end of the fade to arrival.
            door.transferAt = door.closeAt + 118;
        } else if (course->ghostSideRoom()) {
            ++door.transferAt;
        } else if (destination->ghostExit()) {
            // Paging in the short outdoor view takes two fewer updates.
            door.transferAt -= 2;
        }
    }
    transit.sceneStep = !source.door();
    transit.aligning = mouth == Pipe::Up || mouth == Pipe::Down;
    transit.narrow = source.shortPipe();
    transit.edge = source.edge(mouth);
    player.vx = player.vy = 0;
    // On the large door's entry tick the player is already safe,
    // but the ball still completes its last step before the freeze.
    if (door.house && !lifts.empty()) {
        advanceLifts(cameraX, player.y);
    }
    if (roomRules.housePatrols) {
        advanceHousePatrols(viewOrigin(), false);
    }
    if (!boos.empty()) {
        advanceBoos(viewOrigin(), false);
    }
    if (roomRules.nets && door.entering) {
        advanceNetKoopas(viewOrigin(), false);
    } else if (door.drop) {
        advanceIronBalls(viewOrigin().x);
    } else if (chomp.phase != CheepChomp::Waiting) {
        advanceChomp(viewOrigin().x);
    }
    return true;
}

// SegmentChain uses a solid 32x64 body. Only the vertical launch
// setting has no moving side wall. The rim can be reached from a jump.
int Stage::touchCannon(int oldX, int oldY, Controls input) {
    auto &p = player;
    for (const auto &rim : course->cannons) {
        int top = rim.y * unit, x = rim.x * unit;
        if (p.y < top || p.y - height() >= top + 64 * unit || std::abs(p.x - x) > 25 * unit) {
            continue;
        }
        if (p.vy >= 0 && oldY <= top && p.x + 4 * unit >= x - tileSize && p.x - 5 * unit <= x + tileSize) {
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = true;
            // The pipe tests the feet after this tick's horizontal
            // motion, including the final step of a running approach.
            if (input.vertical > 0 && pound.phase == GroundPound::Phase::None && p.x - 5 * unit > x - tileSize &&
                p.x + 4 * unit < x + tileSize) {
                cannon = {Cannon::Align, &rim};
                carryTarget = oldY;
                p.vx = p.vy = 0;
                p.grounded = false;
                groundTimer = jumpChain = turnTicks = turned = 0;
                jumping = false;
            }
        } else if (p.y >= top + 4 * unit) {
            int side = oldX < x ? 1 : -1;
            p.x = x - side * 25 * unit;
            p.vx = 0;
            return side;
        }
    }
    return 0;
}

int Course::LaunchPipe::bend() const {
    return (0x4000 - launchPipes[variant].angle) / 0x100;
}

// SegmentChain::AdvanceAngleToTarget moves one step per tick. Hold
// through the zoom and squash, then straighten after the eight-tick recoil.
int Stage::Cannon::bend() const {
    int target = pipe->bend();
    int amount = std::abs(target);
    if (phase == Carry) {
        amount = std::clamp(int(frame) - 16, 0, amount);
    } else if (phase == Launch) {
        amount = std::max(0, amount - std::max(0, int(frame) - 8));
    } else {
        return 0;
    }
    return target < 0 ? -amount : amount;
}

void Stage::advanceCannon() {
    auto &p = player;
    int x = cannon.pipe->x * unit, top = cannon.pipe->y * unit;
    SlotPlayer motion{{p.x, -p.y, 0}, {x, -top, 0}};
    switch (cannon.phase) {
        case Cannon::Align:
            if (motion.ApproachTargetPosX(unit / 2)) {
                cannon.phase = Cannon::Sink;
            }
            p.x = motion.mPos.x;
            break;
        case Cannon::Sink:
            if (motion.ApproachTargetPosYWithOffset(unit / 2, -32 * unit)) {
                cannon.phase = Cannon::Carry;
            }
            p.y = -motion.mPos.y;
            break;
        case Cannon::Carry: {
            const auto &shot = launchPipes[cannon.pipe->variant];
            unsigned settle = std::max(1, std::abs(cannon.pipe->bend()));
            ++cannon.frame;
            // Four eight-pixel shaft segments and half the rim, measured
            // up from the base. The vertical variant recentres on squash.
            int tilt = cannon.bend();
            p.x = x + (tilt || cannon.frame <= 46 + settle ? 8 * unit : 0);
            p.y = top + 26 * unit;
            if (course->wrapMask != -1 && shot.facing < 0) {
                // PlaceAtOffsetFromPointWithAngles mirrors the eight-pixel
                // carry offset for leftward shots. Rotating that offset
                // keeps the launch clear of the overhang in 8-6.
                auto [dx, dy] = turnAt(-tilt * 256);
                p.x = x - 8 * dx;
                p.y += 8 * dy;
            }
            if (tilt) {
                for (int i = 1; i <= 4; ++i) {
                    auto [dx, dy] = turnAt(0x4000 - tilt * 64 * i);
                    p.x += 8 * dx;
                    p.y += 8 * (unit - dy);
                }
            }
            // 16 to hold, at least one to settle, 30 for zoom, 8 to squash.
            if (cannon.frame == 54 + settle) {
                cannon.phase = Cannon::Launch;
                cannon.frame = 0;
                facing = shot.facing < 0 ? -1 : 1;
                auto [dx, dy] = turnAt(shot.angle);
                p.vx = scaled(shot.speed, dx);
                p.vy = -scaled(shot.speed, dy);
            }
            break;
        }
        case Cannon::Launch:
            if (++cannon.frame >= unsigned(launchPipes[cannon.pipe->variant].hold)) {
                p.vy -= gVerticalAccelerationTables[0][2];
                // The default chain launches use the fall target from
                // SlotPlayer::UpdateTargetVerticalSpeed. The four legacy
                // chain routes still use their original uncapped descent.
                if (cannon.pipe->variant >= 4) {
                    p.vy = std::min(p.vy, -gVerticalTargetTables[0][0]);
                }
            }
            // Only quarter-turn launches release at the apex.
            if (cannon.pipe->bend() ? p.grounded || (!p.vx && cannon.frame >= 4) : p.vy >= 0) {
                cannon = {};
            }
            break;
        case Cannon::Free:
            break;
    }
}

std::array<Stage::Dune::Point, 12> Stage::Dune::profile(bool trough) {
    std::array<Point, 12> points{};
    for (size_t i = 0; i < points.size(); ++i) {
        const auto &p = (trough ? gPointsNegativeY : gPointsPositiveY)[i];
        points[i] = {p.mX - 128 * unit, p.mTargetY - p.mY};
    }
    return points;
}

int Stage::Dune::bottom(bool trough) {
    return -gFillBottomYs[trough];
}

int Stage::Dune::line(int localX, int *angle, bool carried) const {
    if (!fraction && !carried) {
        return 0;
    }
    int x = localX + 128 * unit;
    const auto &points = trough ? gPointsNegativeY : gPointsPositiveY;
    for (size_t i = 1; i < std::size(points); ++i) {
        const auto &a = points[i - 1], &b = points[i];
        if (x < b.mX || (!trough && x == b.mX)) {
            int slope = carried ? previous : fraction;
            int y0 = scaled(a.mTargetY, slope), y1 = scaled(b.mTargetY, slope);
            // PointLine carries the rider by the motion of the left
            // endpoint after resolving the previous slope.
            int origin = carried ? scaled(a.mTargetY, fraction) : y0;
            if (angle) {
                if (trough) {
                    // TwoPointLine uses FX_Atan2Idx, with X always positive.
                    int dx = b.mX - a.mX, dy = std::abs(y1 - y0);
                    int index = pixelRatio(std::min(dx, dy), std::max(dx, dy)) >> 5;
                    int tilt = FX_AtanIdxTable_[index];
                    if (dy > dx) {
                        tilt = 0x4000 - tilt;
                    }
                    *angle = y1 < y0 ? -tilt : tilt;
                } else {
                    *angle = ComputeAngleFromComponents(y1 - y0, b.mX - a.mX);
                }
            }
            // The 80px bottom of a trough is horizontal.
            if (y0 == y1) {
                return origin;
            }
            // Every sloped span in the cartridge profile is a
            // power of two. Round to the nearest fixed-point unit.
            int span = b.mX - a.mX;
            if (trough) {
                // TrySnapToSlopedLine rounds the multiply before FX_Div.
                int pixels = span / unit;
                return origin + ((scaled(x - a.mX, y1 - y0) + pixels / 2) >> std::countr_zero(unsigned(pixels)));
            }
            return origin + int((std::int64_t(y1 - y0) * (x - a.mX) + span / 2) >> std::countr_zero(unsigned(span)));
        }
    }
    return 0;
}

void Stage::setBlueTiles(bool active) {
    blueActive = active;
    for (auto cell : course->blueTiles) {
        auto from = blueActive ? cell.normal : cell.active;
        if (course->terrain.cells[cell.row][cell.column] == from) {
            replace(cell.column * tileSize, cell.row * tileSize, blueActive ? cell.active : cell.normal);
        }
    }
}

// Draw each door with six resident tiles. Its trigger is a separate
// collider, so the display delay costs no actor submissions.
void Stage::setTimedDoors(bool visible) {
    timedDoors = visible;
    unsigned doorIndex = 0;
    for (auto index : course->passages) {
        const auto &entry = course->entrances[index];
        if (!entry.timed) {
            continue;
        }
        const auto &background = course->doorBackgrounds[doorIndex++];
        for (unsigned i = 0; i < 6; ++i) {
            unsigned col = entry.x / 16 + i % 2;
            unsigned row = entry.y / 16 - 2 + i / 2;
            course->terrain.cells[row][col] = std::uint16_t(visible ? 0x3a + i : background[i]);
            dirty.push_back({std::uint16_t(col), std::uint16_t(row)});
        }
    }
}

void Stage::setStairs(bool raised, unsigned step) {
    stairs = {step, 0, raised};
    for (auto cell : course->stairs.cells) {
        auto id = !raised && step == 3 ? cell.original : Course::Stairs::panel(raised, step, cell.index);
        course->terrain.cells[cell.row][cell.column] = std::uint16_t(id);
        dirty.push_back({cell.column, cell.row});
    }
}

// The event changes collision immediately. AdvanceFlagFadeImagesAndBg3Cycle
// holds the previous image for the first step, then fades in either direction.
void Stage::advanceStairs(bool raised) {
    if (raised != stairs.raised) {
        setStairs(raised, stairs.step);
    } else if (stairs.step != (raised ? 0u : 3u) && ++stairs.age >= course->stairs.duration[stairs.step]) {
        setStairs(raised, raised ? stairs.step - 1 : stairs.step + 1);
    }
}

// ov118 DippingSurface. A pound drives the nearest pair of segments
// down together. Their rebound clocks continue independently thereafter.
void Stage::advanceDippingSurface(const Body &before, bool diving) {
    const auto &surface = *course->dippingSurface;
    const int left = surface.x * unit, top = surface.y * unit;
    const int count = int(dipFloor.size());
    const int previous = (before.x - left) >> 16;
    auto inside = [count](int i) { return unsigned(i) < unsigned(count); };
    int oldFloor = inside(previous) ? top + dipFloor[previous].depth : top;
    int gap = dip.target - dip.depth;
    if (gap > 0) {
        // Mirror the arithmetic shift of the negative gap in Dip::AdvanceEaseToLowestY.
        dip.depth += std::min({gap, 0x2000, ((gap + 7) >> 3) + 0x200});
    }
    for (int i = 0; i < count; ++i) {
        auto &s = dipFloor[i];
        if (s.hold) {
            --s.hold;
            s.depth = std::max(0, s.depth - 0x200);
        } else if (s.depth) {
            s.rise = std::min(0x2800, s.rise + 0x500);
            s.depth = std::max(0, s.depth - std::min(s.rise, (s.depth >> 4) + 0x200));
        }
        if (gap > 0 && (i == dip.first || i == dip.first + 1)) {
            s = {std::max(s.depth, dip.depth), 0x200, 0x60};
        }
    }

    auto &p = player;
    int index = (p.x - left) >> 16;
    if (!inside(index)) {
        return;
    }
    // Keep a rider in the trough until a jump clears the adjacent wall.
    // Walking off a higher lip still starts a normal fall.
    if (previous != index && inside(previous) && before.y > top + dipFloor[index].depth) {
        p.x = left + (index > previous ? index * tileSize - 1 : previous * tileSize);
        p.vx = 0;
        index = previous;
    }
    int floor = top + dipFloor[index].depth;
    bool carried = before.grounded && before.y == oldFloor && previous == index;
    // The room can have a solid tile floor above the maximum dip depth.
    if (before.vy < 0 || (p.grounded && p.y < floor) ||
        (!carried && (before.y > std::max(oldFloor, floor) || p.y < floor))) {
        return;
    }
    p.y = floor;
    p.vy = 2 * unit;
    p.grounded = true;
    if (diving && gap <= 0) {
        dip.first = (p.x - left - 0x8800) >> 16;
        dip.depth = floor - top;
        dip.target = std::min(dip.depth + 32 * unit, (int(surface.depth) - 8) * unit);
    }
}

void Stage::advanceSand(const Body &before, bool lowering) {
    constexpr unsigned duration = 0x36 * 10;
    auto &p = player;
    std::bitset<256> events;
    // The visible door trails the stair relay by one update. Read its
    // previous value before advancing the cap, even on the expiry tick.
    if (auto index = course->stairs.doorSwitch) {
        bool visible = sandButtons[*index].remaining != 0;
        if (timedDoors != visible) {
            setTimedDoors(visible);
        }
    }
    for (size_t i = 0; i < sandButtons.size(); ++i) {
        auto &state = sandButtons[i];
        const auto &at = course->sandSwitches[i];
        int x = at.x * unit + state.shift;
        if (state.spent) {
            continue;
        }
        if (state.speed) {
            // A downward bump releases the cap on the far side of
            // the block. AdvanceFallUntilGrounded carries it to the floor.
            state.speed = std::min(state.speed + 0x480, 2 * unit);
            state.drop += state.speed;
            int foot = (at.y + 16) * unit + state.drop;
            if (flags(x + 8 * unit, foot) & solid) {
                state.drop -= foot & (tileSize - 1);
                state.speed = 0;
            }
        }
        // Dormant switches have no timer or pending event. Reject the
        // whole swept interval before testing the cap and both sides.
        if (!state.contacts && (std::max(before.x, p.x) < x - 8 * unit || std::min(before.x, p.x) > x + 25 * unit)) {
            continue;
        }
        if (at.hidden && !state.revealed) {
            continue;
        }
        bool overlap = p.x >= x - 4 * unit && p.x < x + 21 * unit;
        int surface = at.y + (state.drop >> 12) + (!at.hidden && !at.inverted && !course->ghostStairwell());
        if (state.remaining && !at.permanent && !--state.remaining) {
            state.contacts = 0;
            if (at.retracts && (at.blue || !course->stripBlocks.empty())) {
                state.spent = true;
                if (!strips.empty()) {
                    // gStripTimerValues staggers retraction after flag expiry.
                    CourseRandom random{ticks};
                    for (auto &strip : strips) {
                        strip.delay = 7 + 8 * ((random.advance() >> 16) & 3);
                    }
                }
                continue;
            }
            // The returning cap launches a rider from its lowered height.
            // Motion starts next update, after gravity has been applied.
            if (!at.inverted && !at.retracts && (!at.hidden || course->ghostHouse()) && overlap && before.grounded &&
                before.y == (surface + 12) * unit && p.vy >= 0) {
                p.y = before.y;
                p.vy = -6 * unit;
                p.grounded = false;
                groundTimer = 0;
                startFall = false;
                continue;
            }
        }
        bool pressed = state.contacts >= 2;
        if (pressed && state.contacts < 5 && ++state.contacts == 5) {
            if (course->mirrorChamber() || course->burnerHall()) {
                castleSwitches |= 1u << course->viewId;
                state.spent = true;
                if (course->mirrorChamber()) {
                    door.mirror = 1;
                }
                continue;
            }
            state.remaining = duration;
            hubOpen |= at.permanent;
            if (!course->stripBlocks.empty()) {
                stripSwitchSpent = true;
                strips.resize(course->stripBlocks.size());
                roomRules.movingPlatforms |= hasMovingBlocks;
            }
        }
        // The lowering surface switches states on the event tick.
        // Displacement starts on its next update.
        if (state.remaining && (!roomRules.battery || state.remaining < duration)) {
            events.set(at.event);
        }
        if (at.retracts && state.remaining && state.remaining <= duration - 8) {
            continue;
        }
        int top = (surface + (pressed ? 12 : 0)) * unit;
        // A vertical landing on the returning switch stays in the
        // fall handler as the cap drops. Keep accumulated gravity when
        // the ground contact timer expires.
        if (pressed && overlap && startFall && !p.vx && !at.inverted && !at.retracts && !at.hidden && p.y < top &&
            p.y >= top - 12 * unit) {
            startFall = false;
        }
        if (!at.inverted && overlap && p.vy >= 0 && before.y < top + 4 * unit && p.y >= top) {
            if (pressed && !before.grounded && p.vx && !at.hidden && !at.retracts) {
                facing = p.vx > 0 ? 1 : -1;
            }
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = true;
            // The switch retracts in two steps. On the first step
            // the player drops immediately onto the moving cap.
            groundTimer = roomRules.battery && !pressed ? 1 : SLOT_PLAYER_GROUND_CONTACT_FRAMES;
            startFall = false;
            if (!pressed) {
                ++state.contacts;
            }
        } else if (at.inverted && overlap && p.vy < 0 && before.y - height() >= (at.y + 16) * unit &&
                   p.y - height() <= (at.y + 16) * unit) {
            p.y = (at.y + 16) * unit + height();
            p.vy = 0;
            if (!pressed) {
                state.contacts = 2;
            }
        } else {
            if (!pressed) {
                state.contacts = 0;
            }
            // The extended switch has a moving collider, including its
            // sides. The raised Ghost House cap also stops a grounded
            // run. Jump onto its top to trigger the return switch.
            if (!at.inverted && p.y > top + 3 * unit && p.y - height() < top + tileSize &&
                (!p.grounded || pressed || course->stairs.event)) {
                int side = p.vx > 0 ? 1 : -1;
                int edge = x + (side > 0 ? -8 : course->stairs.event ? 25 : 24) * unit;
                if (pressed && before.x >= x + 17 * unit && before.x <= x + 25 * unit && p.y >= top + 4 * unit &&
                    p.vx > 0) {
                    p.x = std::max(p.x, x + 25 * unit);
                } else if ((before.x - edge) * side <= 0 && (p.x - edge) * side >= 0 && p.vx) {
                    p.x = edge;
                    p.vx = 0;
                    if (p.vy > 0 && !wallCooldown) {
                        slideSide = side;
                        wallGrace = 2;
                    }
                }
            }
        }
    }
    // The first rectangle follows the switch. AdvanceWriteFlagSequence
    // emits each subsequent flag after a full period, even after the
    // switch expires. Use the normal tile undo and Vulkan damage paths.
    const auto &seq = course->bricks;
    if (brickStep < seq.steps.size() && (brickStep ? !--brickDelay : events[seq.first])) {
        if (!brickStep) {
            sandButtons.front().spent = true;
        }
        const auto &rect = seq.steps[brickStep++];
        brickDelay = seq.period;
        for (int y = rect.row; y < rect.row + rect.height; ++y) {
            for (int x = rect.column; x < rect.column + rect.width; ++x) {
                replace(x * tileSize, y * tileSize, Course::BrickSequence::tile);
            }
        }
    }
    // No flag uses bit zero. Both P Switches keep it asserted while
    // active. Rewrite only on transitions and preserve pickups and hits.
    if (!course->blueTiles.empty() && blueActive != events[0]) {
        setBlueTiles(events[0]);
    }
    if (!fingerAngles.empty()) {
        auto &block = snow.flying.body;
        for (size_t i = 0; i < fingerAngles.size(); ++i) {
            auto at = course->fingers[i];
            s16 angle = ComputeAngleFromComponents(block.y - (at.y + 12) * unit, at.x * unit - block.x) - 0x4000;
            ApproachTargetAngleByDivisor(&fingerAngles[i], angle, 16, 0x2000, 0x100);
        }
    }
    if (course->stairs.event) {
        auto index = course->stairs.doorSwitch;
        bool raised = events[course->stairs.event] || (index && sandButtons[*index].remaining);
        if (!lowering || raised) {
            advanceStairs(raised);
        }
    }
    for (size_t i = 0; i < dunes.size(); ++i) {
        auto &dune = dunes[i];
        auto at = course->dunes[i];
        bool active = events[at.event];
        dune.previous = dune.fraction;
        if (dune.fraction != (active ? unit : 0)) {
            int local = p.x - at.x * unit;
            bool carry =
                p.grounded && local >= -128 * unit && local <= 144 * unit && p.y == at.y * unit - dune.line(local);
            ApproachTargetValueByFraction(&dune.fraction, active ? unit : 0, 0x80, 0x100, 16);
            if (carry) {
                p.y = at.y * unit - dune.line(local, nullptr, dune.trough);
            }
            // The root follows the same surface as a rider. Update
            // its mesh and jaw collider together only during motion.
            for (size_t j = 0; j < groundPlants.size(); ++j) {
                auto root = course->groundPlants[j];
                int offset = root.x - at.x;
                if (root.y == at.y && offset >= -128 && offset <= 144) {
                    groundPlants[j].base.y = at.y * unit - dune.line(offset * unit);
                }
            }
        }
    }
}

// TileContact::ProbeBodyCornerTiles uses two columns and rounds the
// upward-positive DS coordinates down before negating the row.
bool Stage::touchesNet(int x, int y) const {
    constexpr auto half = gPowerBoundsSetRow0[3].mThirdValues[0];
    static_assert(half == gPowerBoundsSetRows1256[3].mThirdValues[0]);
    int left = x - half - unit, right = x + half;
    int row = y + unit - 1;
    auto grip = [&](int column) {
        auto tile = flags(column, row);
        return net.vine ? tile == 0x4000000 : Course::isNet(tile);
    };
    return grip(left) || ((left >> 16) != (right >> 16) && grip(right));
}

static int netReach(Form form) {
    return standingBounds(form)[3].mFirst;
}

// RotatedStrip::ProjectRotatedPoint projects from 256 pixels away.
// Round the signed fixed12 result of FX_Div, including negative offsets.
static Body projectNet(Course::Spawn pivot, int dx, int dy, int z, std::uint16_t angle) {
    auto [c, s] = fixedTurn(angle);
    int depth = 256 * unit + scaled(dx, s) - scaled(z, c);
    auto project = [depth](int offset) { return int((((std::int64_t(offset) << 32) / depth) + 0x800) >> 12); };
    return {pivot.x * unit + project(scaled(dx, c) + scaled(z, s)), pivot.y * unit + project(dy)};
}

bool Stage::advanceVine(Controls input) {
    if (net.tip > net.stop) {
        // ContentObject::AdvanceGrowTileTrail moves one pixel per update.
        // Commit one alternating map tile per crossed row. The two forms
        // use the same panels, with a height limit on the entrance plant.
        int y = --net.tip;
        if (y <= net.stop || flags(net.vineX * unit, (y - 16) * unit) == 0x23) {
            net.tip = net.stop;
        } else if (!(y & 15)) {
            int x = net.vineX * unit, row = (y - 16) * unit;
            if (flags(x, row) & solid) {
                net.tip = net.stop;
            } else {
                replace(x, row, (y & 16) ? 0x17 : 0x16);
            }
        }
    }
    if (net.entrance) {
        // AdvancePeaPlantEntrance waits 60 ticks, then climbs 95 pixels.
        if (net.entrance <= 95) {
            player.y -= unit;
            net.frame += 12;
        }
        if (!--net.entrance) {
            net.active = true;
        }
        held = input.jump;
        runHeld = input.run;
        return true;
    }
    return false;
}

// AdvanceNetOrPeaPlantMove and AdvanceNetAttack. Up catches the net
// on the descent. Pressing Run strikes it. Holding Run climbs faster.
bool Stage::advanceNet(Controls input, bool pressed) {
    auto &p = player;
    if (net.release) {
        net.release = false;
        p.vy = 0;
    }
    if (!net.active) {
        if (input.vertical >= 0 || p.vy < 0 || (!p.vy && !p.grounded && !(flags(p.x, p.y - height()) & solid)) ||
            !touchesNet(p.x, p.y - netReach(form))) {
            net.brake = p.grounded ? 0 : flatAcceleration(p.vx, input, false);
            return false;
        }
        net.active = true;
        net.grab = net.vine ? 19 : 0;
        stompChainCount = 0;
        jumpChain = groundTimer = turnTicks = turned = 0;
        wallLaunch = wallRising = jumping = false;
        p.vx = p.vy = 0;
    } else if (net.turning) {
        // AdvanceFlip counts angular travel. A small frame crosses
        // the half turn on step 22, a strip hits it exactly on step 64.
        int next = int(std::int16_t(net.angle)) + net.step;
        net.angle = std::abs(next) >= 0x8000 ? 0x8000 : std::uint16_t(next);
        auto pivot = course->netPanels[std::countr_zero(net.turning)];
        if (course->smallNet) {
            // PlaceRotatedAroundCenter keeps Y fixed. Only the draw
            // scale changes with depth on the small frame.
            p.x = pivot.x * unit + scaled(net.dx, fixedTurn(net.angle)[0]);
        } else {
            p = projectNet(pivot, net.dx, net.dy, 0, net.angle);
        }
        if (net.angle == 0x8000) {
            net.behind = !net.behind;
            net.flipped ^= net.turning;
            net.turning = 0;
            net.angle = 0;
        }
        return true;
    } else if (!net.vine && (net.punch || (input.run && !runHeld))) {
        p.vx = p.vy = 0;
        if (++net.punch == 14) {
            auto box = playerRect(form);
            for (unsigned i = 0; i < course->netPanels.size(); ++i) {
                auto pivot = course->netPanels[i];
                int dx = p.x - pivot.x * unit, dy = p.y - pivot.y * unit;
                auto panel = course->panelBounds();
                if (std::abs(dx) + box.halfWidth <= panel.halfWidth * unit &&
                    std::abs(dy - box.y - panel.offsetY * unit) + box.halfHeight <= panel.halfHeight * unit) {
                    net.turning = 1u << i;
                    net.dx = dx;
                    net.dy = dy;
                    int step = course->smallNet ? 0x600 : 0x200;
                    net.step = (dx < 0) == net.behind ? step : -step;
                    break;
                }
            }
            net.punch = 0;
        }
        return true;
    } else if (pressed || (p.grounded && input.vertical >= 0) ||
               (!touchesNet(p.x, p.y - netReach(form)) && !touchesNet(p.x, p.y - unit))) {
        net.active = false;
        net.frame = 0;
        if (pressed) {
            // A sideways launch uses the same speed row as a ground jump.
            p.vy = -(stats.mJumpSpeed + gJumpSpeedAddBySpeedRow[(std::abs(p.vx) >> 11) & 15]);
        }
        net.release = !pressed;
        jumping = pressed;
        return false;
    }
    if (net.vine) {
        // AdvanceNetOrPeaPlantMove allows horizontal motion only with
        // neither vertical key held. Run never punches a pea plant.
        if (net.grab) {
            --net.grab;
        }
        p.vx = input.vertical ? 0 : input.direction * (input.run ? 0xb00 : 0x800);
    } else {
        p.vx = input.direction * ((input.run ? 0x1400 : 0xe00) - net.brake);
    }
    if (p.vx && (flags(p.x + input.direction * 8 * unit, p.y - 4 * unit) & solid)) {
        p.vx = 0;
    }
    p.vy = input.vertical * (input.run ? 0x1800 : unit);
    p.grounded = false;
    net.frame = p.vx || p.vy ? net.frame + (input.run ? 15 : 12) : 0;
    return true;
}

void Stage::resolveNet() {
    auto &p = player;
    int reach = netReach(form);
    if (p.vy < 0 && !touchesNet(p.x, p.y - reach) && touchesNet(p.x, p.y - unit)) {
        p.y = ((p.y - reach + tileSize - 1) & -tileSize) + reach;
    }
}

Body Stage::sparkPosition(const Course::Spark &spark) const {
    Body at{spark.x * unit, spark.y * unit};
    if (!spark.panel) {
        return at;
    }
    auto pivot = course->netPanels[std::countr_zero(spark.panel)];
    bool behind = net.flipped & spark.panel;
    if (behind) {
        at.x = 2 * pivot.x * unit - at.x;
    }
    if (net.turning == spark.panel) {
        return projectNet(pivot, at.x - pivot.x * unit, at.y - pivot.y * unit, (behind ? -20 : 20) * unit, net.angle);
    }
    return at;
}

// NetNokonoko changes collider depth at the top, then jumps over the
// edge. The same fixed12 arc applies to both speeds and both faces.
static void climbNet(Stage::NetKoopa &k, const Course::NetKoopa &at, bool paused) {
    using Koopa = Stage::NetKoopa;
    using Motion = Koopa::Motion;
    constexpr int unit = Body::unit;
    static constexpr auto arc = [] {
        std::array<std::int16_t, 21> delta{};
        int y = 0, velocity = -0x2000;
        for (auto &step : delta) {
            velocity += 0x300;
            step = std::min(velocity, -y);
            y += step;
        }
        return delta;
    }();
    unsigned rate = at.red ? 12 : 9;
    if (paused) {
        unsigned end = Koopa::duration(k.motion);
        k.frame = k.motion == Motion::Climb ? (k.frame + rate) % end : std::min(k.frame + rate, end - 1);
        return;
    }
    if (k.motion == Motion::Climb) {
        int next = k.y - k.facing * (at.red ? 0xc00 : 0x800);
        if (next > at.high * unit) {
            k.facing = 1;
        } else {
            k.y = next;
            if (next <= at.low * unit) {
                k.facing = -1;
                k.behind = !k.behind;
                k.motion = Motion::Windup;
                k.frame = 0;
                return;
            }
        }
        k.frame += rate;
        if (k.frame >= Koopa::duration(Motion::Climb)) {
            k.frame -= Koopa::duration(Motion::Climb);
        }
    } else if (k.motion == Motion::Windup) {
        k.frame += rate;
        if (k.frame >= Koopa::duration(Motion::Windup)) {
            k.motion = Motion::Jump;
            k.frame = k.air = 0;
        }
    } else {
        if (k.turning()) {
            int step = at.red ? 0x800 : 0x400;
            k.angle += k.behind ? step : -step;
        }
        if (k.air < arc.size()) {
            k.y += arc[k.air++];
            if (k.air < arc.size()) {
                return;
            }
        }
        // The landing animation starts on the first clamped step.
        k.frame += rate;
        if (k.frame >= Koopa::duration(Motion::Jump)) {
            k.motion = Motion::Climb;
            k.frame = 0;
        }
    }
}

bool Stage::advanceNetKoopas(Course::ViewOrigin view, bool diving) {
    // The original camera zooms out during the vertical pipe launch.
    // Apply the extra 28 pixels to activation only, keeping the native view.
    int top = view.y - (cannon.phase == Cannon::Launch ? 28 : 0);
    bool hit = false;
    auto box = playerRect(form);
    for (size_t i = 0; i < netKoopas.size(); ++i) {
        auto &k = netKoopas[i];
        const auto &at = course->netKoopas[i];
        if (k.defeated) {
            continue;
        }
        if (!k.facing) {
            if (at.y + 48 <= top || at.y >= top + 240 || at.x < view.x - 80 || at.x >= view.x + 336) {
                continue;
            }
            k.x = at.x * unit;
            k.y = at.y * unit;
            k.behind = at.behind;
            k.angle = at.behind ? 0 : 0x8000;
            k.motion = at.vertical ? NetKoopa::Motion::Climb : NetKoopa::Motion::Traverse;
            k.facing = (at.vertical ? player.y > k.y : player.x < k.x) ? -1 : 1;
            continue;
        }
        if (k.y > (top + 480) * unit || k.y < (top - 288) * unit) {
            k = {};
            continue;
        }
        if (at.vertical) {
            climbNet(k, at, net.turning != 0);
        } else {
            bool turning = k.turning();
            if (!net.turning) {
                if (turning) {
                    int step = at.red ? 0x800 : 0x400;
                    k.angle += k.facing * (k.behind ? -step : step);
                } else {
                    int next = k.x + k.facing * (at.red ? 0xc00 : 0x800);
                    if (next < at.low * unit || next >= at.high * unit) {
                        k.facing = -k.facing;
                        k.behind = !k.behind;
                    } else {
                        k.x = next;
                    }
                }
            }
            // Entering or leaving a turn holds the pose for one update.
            // The collider is live on both transitions. A panel flip
            // freezes movement while the animation continues.
            if (turning == k.turning()) {
                k.frame += turning ? (at.red ? 12 : 9) : (at.red ? 9 : 6);
                if (k.frame >= NetKoopa::duration(NetKoopa::Motion::Traverse)) {
                    k.frame -= NetKoopa::duration(NetKoopa::Motion::Traverse);
                }
            }
        }
        if (hit || net.turning || net.behind != k.behind || std::abs(player.x - k.x) >= box.halfWidth + 8 * unit ||
            std::abs(player.y - box.y - (k.y - 11 * unit)) >= box.halfHeight + 11 * unit) {
            continue;
        }
        int overlap = player.y - (k.y - 22 * unit);
        if (star || diving || (!net.active && !player.grounded && overlap > 1 && overlap < gStompReachLimits[0][4])) {
            k.defeated = true;
            if (star) {
                advanceChain(starChainCount);
            } else if (!diving) {
                scoreStomp();
                bounceFromEnemy();
            }
        } else if (!protection && !exitProtection) {
            // Resolve only the first damaging contact. Later patrols still
            // complete this update before the scene freezes.
            hit = true;
        }
    }
    if (hit) {
        // The camera follows the last movement before the death pose
        // shifts the player two pixels upward.
        followTower(view.y, false);
        net.active = false;
        if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = 60;
        }
    }
    return hit;
}

bool Stage::touchSparks() {
    if (net.turning || protection || exitProtection || star) {
        return false;
    }
    auto box = playerRect(form);
    if (player.y - box.y - box.halfHeight >= net.lowest) {
        return false;
    }
    for (const auto &spark : course->sparks) {
        if (std::abs(player.y - box.y - spark.y * unit) >= box.halfHeight + 10 * unit ||
            net.behind != bool(net.flipped & spark.panel)) {
            continue;
        }
        if (std::abs(player.x - sparkPosition(spark).x) < box.halfWidth + 10 * unit) {
            net.active = false;
            player.vx = player.vy = 0;
            net.shock = !largeBody(form) ? 30 : 60;
            return true;
        }
    }
    return false;
}

void Stage::followTower(int previous, bool guided) {
    // Use the high follow lines while climbing a net.
    // SegmentChain switches follow records after the 16 carry steps
    // and one angle step. Keep the launch limits on the zero-speed
    // apex tick, when advanceCannon has just released the player.
    bool alternate = net.active || (cannon.phase == Cannon::Carry && cannon.frame >= 17) ||
                     cannon.phase == Cannon::Launch || (guided && cannon.phase == Cannon::Free);
    auto lines = alternate ? course->launching : course->walking;
    auto approach = [](int &current, int pixels) {
        current += std::clamp(pixels * unit - current, -unit / 2, unit / 2);
    };
    approach(upperFollow, lines.upper);
    approach(lowerFollow, lines.lower);

    // On landing, ease the last few pixels to the rim from the
    // previous foot position. Keep the rim target while sinking.
    int target = player.y;
    if (cannon.phase == Cannon::Align || cannon.phase == Cannon::Sink || cannon.phase == Cannon::Carry) {
        if (cannon.phase != Cannon::Carry || !cannon.frame) {
            target = cannon.pipe->y * unit;
        }
        int gap = target - carryTarget;
        carryTarget += std::min(gap, std::max(unit, gap / 8));
        target = carryTarget;
    }
    // Both the player and the follow lines move by fractions of a
    // pixel. Round after subtraction, including during the descent.
    cameraY = std::clamp(previous, (target - lowerFollow) >> 12, (target - upperFollow) >> 12);
}

// TileMapView uses two preparation states, 0x100 angle units per update
// and a final layout switch. The ROM supplies both sets of tiles.
// Only copy the changed cells at the end of the half-turn.
void Stage::advanceMirror() {
    if (++door.mirror <= 130) {
        return;
    }
    door.mirror = 0;
    const auto &tiles = course->terrain.cells;
    constexpr int stride = 512 / 16; // full view before the scroll stops
    for (int y = course->top / 16; y < (course->top + course->height) / 16; ++y) {
        for (int x = course->left / 16; x < (course->left + course->width) / 16; ++x) {
            if (tiles[y][x] != tiles[y][x + stride]) {
                replace(x * tileSize, y * tileSize, tiles[y][x + stride]);
            }
        }
    }
    player.grounded = false;
    groundTimer = 0;
    startFall = true;
}

void Stage::advanceDoor() {
    if (door.exitWait) {
        // The scroll and player arrive one update before the destination
        // actors. Patrols then hold their spawn pose until the door closes.
        if (roomRules.nets && door.exitWait == door.netReveal()) {
            advanceNetKoopas(viewOrigin(), false);
        }
        if (!--door.exitWait) {
            if (door.drop) {
                player.vy = 0;
                return;
            }
            if (door.bridge) {
                exitProtection = SLOT_PLAYER_EXIT_INVULNERABLE_TIMER;
                return;
            }
            if (door.arena) {
                // The first drop step precedes the world clock.
                player.vy = gravity(form, 0, false);
                player.y += player.vy;
                return;
            }
            auto surface = flags(player.x, player.y);
            bool crest = door.house && (surface & 0x2000ff) == 0x20000a;
            player.grounded = crest || (surface & solid) != 0;
            if (crest) {
                floorShape = 10;
            }
            player.vy = player.grounded && !crest ? 2 * unit : 0;
            doorStartup = player.grounded ? 0 : 4;
            exitProtection = SLOT_PLAYER_EXIT_INVULNERABLE_TIMER;
            if (roomRules.housePatrols) {
                advanceHousePatrols(viewOrigin(), false);
            }
            if (!lifts.empty()) {
                advanceLifts(cameraX, player.y);
            }
            if (!boos.empty()) {
                advanceBoos(viewOrigin(), false);
            }
            if (door.paired && roomRules.nets) {
                advanceNetKoopas(viewOrigin(), false);
            }
        }
        return;
    }
    // The room clock stops one step before the moving blocks.
    if (!door.age) {
        ++ticks;
        advanceStones(viewOrigin(), player);
    }
    if (++door.age == door.transferAt) {
        const bool upperExit = course->wheelBonus() && transit.destination->squareRoom();
        bool passage = door.passage || upperExit;
        bool house = door.house;
        bool paired = transit.exit->door();
        bool behind = net.behind;
        int direction = facing;
        transfer();
        door.passage = passage;
        door.house = house;
        door.paired = paired;
        door.drop = upperExit || (passage && (course->mummyRoom() || course->skipperRoom() ||
                                               course->peteyRoom() || course->tankRoom()));
        door.bridge = course->bridge.has_value();
        door.arena = door.bridge || course->towerBoss.has_value();
        door.exitWait = door.arena ? 77 : upperExit ? 76 : door.passage ? 74 : Door::reveal;
        if (upperExit) {
            // The first controllable drop step belongs to the end of
            // the reveal, not the first update after transfer.
            entranceStep = false;
        }
        cameraX = player.column() - 128;
        if (door.drop) {
            player.vy = 1;
        } else if (door.bridge || door.passage || course->ghostStairwell()) {
            player.grounded = true;
            player.vy = 2 * unit;
        }
        cameraY = player.row() - (course->towerShaft() ? course->walking.upper : 128);
        if (course->ghostStairwell()) {
            // This arrival has no second opening animation.
            door.exitWait = Door::reveal + 40;
        } else if (paired || roomRules.nets) {
            door.exitWait = door.netReveal() - course->ghostExit();
            // A Ghost House door resets the player to face right. Carrying
            // the entry direction across the door can freeze a pursuing Boo.
            if (!house) {
                facing = direction;
            }
        }
        if (house) {
            cameraLead = 0;
            leadLimited = false;
            // Seed visible lifts now. The first movement step shares
            // the end of the door reveal with the enemy patrols.
            // The door populates one extra column before the reveal.
            spawnPumpkins(viewOrigin(), 328);
            spawnBroozers(viewOrigin(), 328);
            if (!lifts.empty()) {
                advanceLifts(cameraX, player.y);
            }
        } else if (paired) {
            // The destination keeps the player on the same face of the net.
            net.behind = behind;
        } else if (roomRules.nets) {
            // A standing door exit has no initial 32-pixel look-ahead.
            // Keep its first simulation step for the end of the reveal.
            cameraLead = 0;
            leadLimited = true;
            entranceStep = false;
        }
    } else if (door.age > Door::opening && door.age <= door.closeAt) {
        int dx = std::clamp(transit.targetX - player.x, -unit, unit);
        if (door.drop && dx) {
            facing = dx < 0 ? -1 : 1;
        }
        player.x += dx;
    }
}

void Stage::startPipeExit(const Course::Entrance &entry) {
    transit.mouth = entry.pipe();
    transit.edge = entry.edge(transit.mouth);
    transit.targetX = player.x;
    transit.targetY = player.y;
    // StartExitPipeByCode always selects the long exit for a path.
    const bool shortExit = entry.shortPipe() && !entry.pathSteps;
    switch (transit.mouth) {
        case Pipe::Up:
            transit.targetY -= (shortExit ? 16 : 32) * unit;
            player.y += 2 * unit; // SetupExitPipeUp offsets the starting position only.
            break;
        case Pipe::Down:
            transit.targetY += form == Form::Mini    ? 12 * unit
                               : form == Form::Small ? 20 * unit
                                                     : powerRecord(form).mHeight;
            player.y -= 2 * unit; // SetupExitPipeDown
            break;
        case Pipe::Left:
            transit.targetX -= (shortExit ? 12 : 24) * unit;
            facing = -1;
            break;
        case Pipe::Right:
            transit.targetX += (shortExit ? 12 : 24) * unit;
            facing = 1;
            break;
        default:
            break;
    }
}

// StartMoveToFirstPathPoint and FollowPath. Most segments are axial,
// but the entry probe allows four pixels of lateral misalignment.
// Quantize the distance to whole pixels before computing the two-pixel
// step. Only the first, off-centre leg needs a square root.
void Stage::startPipeSegment() {
    transit.pathIndex += transit.pathSteps < 0 ? -1 : 1;
    auto next = course->pipePoints[transit.pathIndex];
    int dx = next.x * unit - player.x, dy = player.y - next.y * unit;
    int distance = dx && dy ? int(std::sqrt(double(dx) * dx + double(dy) * dy)) : std::abs(dx) + std::abs(dy);
    distance &= -unit;
    transit.pathTicks = distance / (2 * unit);
    if (transit.pathTicks) {
        transit.pathDx = 2 * divideFixed(dx, distance);
        transit.pathDy = -2 * divideFixed(dy, distance);
    }
}

void Stage::followPipe() {
    if (transit.pathTicks) {
        --transit.pathTicks;
        player.x += transit.pathDx;
        player.y += transit.pathDy;
    } else {
        // Snapping to a bend consumes a separate tick. Stay in this
        // Stage so the checkpoint, actors and spent tiles survive.
        auto next = course->pipePoints[transit.pathIndex];
        player.x = next.x * unit;
        player.y = next.y * unit;
        transit.pathSteps += transit.pathSteps < 0 ? 1 : -1;
        if (transit.pathSteps) {
            startPipeSegment();
        } else {
            auto exit = transit.exit;
            transit = {};
            ++transfers;
            startPipeExit(*exit);
        }
    }
    cameraX = std::clamp(cameraX, player.column() - 144, player.column() - 112);
    cameraY = std::clamp(cameraY, player.row() - 128, player.row() - 80);
}

// World 1-1 swaps screens. World 1-2 keeps the same display during
// its return to the surface, with a different close and reveal length.
void Stage::advancePipe() {
    // As for doors, the scene advances once after the clock stops.
    if (transit.sceneStep) {
        ++ticks;
        transit.sceneStep = false;
    } else {
        // Music continues while the pipe transition pauses the course clock.
        ++musicDelay;
    }
    if (insidePipe()) {
        followPipe();
        return;
    }
    if (transit.wait) {
        if (!--transit.wait) {
            if (transit.destination) {
                transfer();
            } else if (course->towerPipeExit() && transit.mouth == Pipe::Up) {
                // The same-area exit resets the two-pixel setup offset
                // when the iris opens. Snap to the lip on the final step.
                player.y += 2 * unit;
            }
        }
        return;
    }
    SlotPlayer motion{{player.x, -player.y, 0}, {transit.targetX, -transit.targetY, 0}};
    if (transit.aligning) {
        int tolerance = transit.narrow ? 0 : SLOT_PLAYER_PIPE_ENTER_HALF_WIDTH;
        transit.aligning = !motion.ApproachTargetPosXWithinRange(unit, tolerance);
        player.x = motion.mPos.x;
        return;
    }
    bool horizontal = transit.mouth == Pipe::Left || transit.mouth == Pipe::Right;
    int offset = transit.destination ? (transit.mouth == Pipe::Up ? -2 : 2) * unit : 0;
    if (transit.pathSteps) {
        // Path probes leave a floor opening at the player's feet and
        // already account for the rim of a ceiling opening.
        offset = transit.mouth == Pipe::Up ? -34 * unit : 0;
    }
    bool done = horizontal ? motion.ApproachTargetPosX(SLOT_PLAYER_PIPE_DISTANCE_PER_CALL)
                           : motion.ApproachTargetPosYWithOffset(SLOT_PLAYER_PIPE_DISTANCE_PER_CALL, offset);
    player.x = motion.mPos.x;
    player.y = -motion.mPos.y;
    if (!transit.destination && !course->scrollPath.empty() && !course->eelCourse()) {
        // The pipe starts the path when the camera centre reaches its first marker.
        cameraX = std::min(player.column(), course->scrollPath.front().x) - 128;
    }
    if (!transit.destination && course->towerPipeExit() && transit.mouth == Pipe::Up &&
        player.y <= transit.targetY + 2 * unit) {
        player.y = transit.targetY;
        done = true;
    }
    if (!done) {
        return;
    }
    if (transit.pathSteps) {
        player.grounded = false;
        startPipeSegment();
        cameraLead = 0;
        leadLimited = true;
    } else if (transit.destination) {
        if (transit.swapScreens || transit.destination != course) {
            transit.wait = transit.timing(*transit.destination).close;
        } else {
            transfer();
        }
    } else {
        player.grounded = (flags(player.x, player.y) & solid) != 0;
        if ((transit.mouth == Pipe::Up || horizontal) && player.grounded) {
            player.vy = 2 * unit;
        }
        transit = {};
        // The entry reveal advances visible fish once before the
        // player regains control. The course clock is still paused.
        for (auto &f : fish) {
            f.advance(ticks, player);
        }
        for (auto &b : bloopers) {
            moveBlooper(b);
        }
        for (size_t i = firstKelp; i < lastKelp; ++i) {
            --kelp[i].start; // The reveal advances actors before the clock resumes.
        }
        if (course->skyLiftCourse() && course->goal) {
            // The visible vertical platforms take their first step on
            // the last exit tick, before the player regains control.
            for (auto &lift : lifts) {
                if (lift.origin.x <= viewOrigin().x + 304) {
                    lift.active = true;
                    lift.advance();
                }
            }
        }
        if (!course->scrollPath.empty() && !course->eelCourse()) {
            // RiderStartedQuad attaches on the last exit step. The
            // first carry is on the first tick with player control.
            advanceLifts(cameraX, player.y);
            auto start = course->scrollPath.front();
            // The pipe scroll crosses the trigger half a pixel beyond it.
            scroll.x.pos = (start.x - 128) * unit + unit / 2;
            scroll.y.pos = (start.y - 96) * unit;
            scroll.select(course->scrollPath);
            scroll.advance(*course);
            cameraX = scroll.x.pos >> 12;
        }
        // Pipe exits grant brief protection without the damage blink.
        exitProtection = SLOT_PLAYER_EXIT_INVULNERABLE_TIMER;
    }
}
bool Stage::enterZone() {
    if (!level) {
        return false;
    }
    const auto &box = playerRect(form);
    const int y = player.y - box.y;
    for (auto &zone : course->entranceZones) {
        // EntranceCollider::TryStartOnPlayerContact rejects a plain
        // jump through the top of a pea-plant entrance.
        if (zone.climbing && !net.active) {
            continue;
        }
        if (player.x <= zone.left * unit - box.halfWidth || player.x >= zone.right * unit + box.halfWidth ||
            y <= zone.top * unit - box.halfHeight || y >= zone.bottom * unit + box.halfHeight) {
            continue;
        }
        auto target = level->destination(zone.area, zone.entry, zone.standing);
        if (target) {
            transit.destination = target;
            transit.exit = target->find(zone.entry);
            transit.sideExit = true;
            // EntranceCollider condition 3 ignores the immediate bit.
            // Its timer starts at 88 during shoot flight or 10 otherwise
            // and transfers on the update that reaches one.
            unsigned delay = zone.timedShot ? (cannon.phase == Cannon::Launch ? 87u : 9u) : zone.immediate ? 0u : 9u;
            transit.wait = transit.sideDelay() + delay;
            player.vx = player.vy = 0;
            return true;
        }
    }
    return false;
}
void Stage::transfer() {
    // Resolve in-flight bumps before leaving, so a return never shows
    // an invisible but solid block. The progress counters stay live.
    for (auto &b : bumps) {
        replace(b.body.x, b.homeY - tileSize, b.result);
    }
    bool changeRoom = course != transit.destination;
    if (changeRoom) {
        if (region.pending) {
            setRegionLoop(false);
        }
        if (redTicks) {
            setRedTiles(false);
        }
        // The switch timer belongs to this room. Restore surviving tiles
        // before leaving so a return trip never sees a permanent swap.
        if (blueActive) {
            setBlueTiles(false);
        }
        if (timedDoors) {
            setTimedDoors(false);
        }
        if (stairs.raised || stairs.step != 3) {
            setStairs(false, 3);
        }
        for (auto cell : outlines) {
            replace(cell.x, cell.y, 0x22);
        }
        outlines.clear();
        dirty.clear();
    }
    course = transit.destination;
    if (door.entering) {
        ++doors;
    } else if (transit.sideExit) {
        ++sideExits;
    } else {
        ++transfers;
    }
    bool swap = transit.swapScreens, bottom = transit.fromBottom;
    place(transit.exit);
    if (changeRoom && (slideDrop || course->brickCave() || course->seesawCourse())) {
        transit.wait = transit.timing(*course).open;
    } else if ((swap || changeRoom) && transit.mouth != Pipe::None) {
        transit.swapScreens = swap;
        transit.fromBottom = bottom;
        transit.wait = transit.timing(*course).open;
        cueClock.start(course->music, transit.wait);
    }
}
g3::Camera Stage::camera(bool collision) const {
    auto view = course->camera(cameraX, cameraY, ticks, collision);
    // Apply vibration after the arena clamps the normal follow camera.
    view.x += worm.shakeX;
    view.y += worm.shakeY;
    // Counters share their word with the wipe and iris. Most frames
    // have neither a door animation nor a pending pipe transition.
    if (warp.phase == WorldCannon::Hidden && warp.age >= 2) {
        view.setWipe(false, std::min(warp.age - 1, g3::Camera::blackPhase));
        return view;
    }
    if (door.mirror > 2) {
        view.setRotation(door.mirror - 2);
        return view;
    }
    if (!door.entering && !door.exitWait && !transit.wait) {
        view.setCounters(coins, seconds());
        return view;
    }
    if ((door.arena || door.passage || door.house) && door.entering && door.age >= door.closeAt + 43) {
        // Some exits latch the camera one tick before transferring
        // the player, including the stairwell and the pumpkin room.
        if (door.age + 1 == door.transferAt &&
            (door.passage || transit.destination->secondTower() || roomRules.nets ||
             transit.destination->ghostStairwell() ||
             (transit.destination->ghostSideRoom() && transit.destination->viewId == 2))) {
            auto at = transit.exit->position();
            view = transit.destination->camera(at.x - 128, at.y - 128, ticks, collision);
        }
        view.setIris(std::min(door.age - door.closeAt - 37, g3::Camera::blackPhase));
        return view;
    }
    if (door.entering && door.transferAt - door.age <= 33) {
        unsigned left = door.transferAt - door.age;
        view.setIris(g3::Camera::blackPhase - std::min(left, g3::Camera::blackPhase - 1));
        return view;
    }
    unsigned hold = door.revealHold();
    auto wait = door.exitWait > hold ? door.exitWait - hold : 0;
    if (wait) {
        view.setIris(std::min(wait, g3::Camera::blackPhase));
        return view;
    }
    if (transit.sideExit && transit.wait) {
        if (roomRules.zones && transit.wait > transit.sideDelay()) {
            return view;
        }
        unsigned phase = transit.destination ? transit.sideDelay() - transit.wait : transit.wait;
        if (phase) {
            if (transit.swapScreens && transit.destination && transit.wait == 1) {
                // The destination scroll registers latch a frame before
                // the player changes rooms, with the screen fully dark.
                auto at = transit.exit->position();
                auto &target = *transit.destination;
                int y = Transit::upperExit(target) ? target.top + target.height - 192 : transit.exit->y - 144;
                view = target.camera(at.x - 128, y, ticks, collision);
            }
            view.setIris(std::min(phase, g3::Camera::blackPhase));
            return view;
        }
    } else if (transit.wait) {
        bool closing = transit.destination != nullptr;
        const auto &target = closing ? *transit.destination : *course;
        if (target.firstTower() && target.viewId == 0) {
            // A same-area pipe keeps the screen and reopens the iris
            // in the new view before the first step out of the pipe.
            unsigned phase = closing ? transit.timing(target).close - transit.wait : transit.wait;
            if (phase) {
                view.setIris(std::min(phase, g3::Camera::blackPhase));
                return view;
            }
        }
        int phase = closing ? int(transit.timing(target).close - transit.wait) : int(transit.wait) - 35;
        if (closing && transit.wait == 1) {
            // These exits latch the new scroll registers during the
            // last fully black frame before the player changes rooms.
            if (target.openingCourse() || (target.coastCourse() && target.goal) || target.treetopBonus() ||
                Transit::skywayExit(target)) {
                view =
                    target.camera(transit.exit->position().x - 128, target.top + target.height - 192, ticks, collision);
            } else if (target.blockCourse() || (target.skyLiftCourse() && target.goal)) {
                int offset = target.downPipeCameraOffset();
                view = target.camera(transit.exit->position().x - 128, transit.exit->y - offset, ticks, collision);
            }
        }
        if (phase >= 2) {
            view.setWipe(closing || !transit.swapScreens ? transit.fromBottom : !transit.fromBottom,
                         std::min(unsigned(phase), g3::Camera::blackPhase));
            return view;
        }
    }
    view.setCounters(coins, seconds());
    return view;
}
void Stage::advanceWalker(Walker &e) {
    bool dunes = roomRules.dune;
    if (e.winged) {
        advanceWinged(e);
    } else {
        int speed = e.vx;
        e.vy = std::min(e.vy + 0x300, 4 * unit);
        if (e.turn) {
            e.vx = 0;
        }
        if (roomRules.treetops || !islets.empty()) {
            walkOnPlatform(e, e.groundAngle);
            if (roomRules.treetops && treetopsBeat() && e.grounded) {
                e.vy = -2 * unit;
            }
        } else {
            move<Probes::BothFeet>(e);
            if (!course->wavePath.empty()) {
                pathWiggler.carry(e, (course->top + course->height) * unit);
            }
            if (roomRules.opening && e.grounded) {
                e.hopping = musicCue;
                if (musicCue) {
                    e.vy = -goombaHop;
                }
            }
        }
        if (e.turn) {
            --e.turn;
            e.vx = speed;
        } else if (dunes) {
            // Goomba::AdvanceStopFlipSequence pauses for the turn.
            if (speed != e.vx) {
                e.turn = 5;
            }
            if (speed > 0) {
                for (const auto &plant : plants) {
                    if (plant.rim.direction != Pipe::Left || plant.extension() != 32 || plant.defeated) {
                        continue;
                    }
                    int dx = plant.rim.x * unit - e.x;
                    if (dx > 0 && dx <= 32 * unit && std::abs(plant.rim.y * unit - e.y) <= 16 * unit) {
                        e.x -= speed;
                        e.vx = -speed;
                        e.turn = 6;
                        break;
                    }
                }
            }
        }
    }
}

// Goomba::AdvanceFacingMove integrates the previous vertical speed
// before gravity. Four short hops alternate with a walking interval.
void Stage::advanceWinged(Walker &e) {
    if (e.wait) {
        --e.wait;
    }
    if (e.turn) {
        e.vy = std::min(e.vy + 0x300, 4 * unit);
        move<Probes::BothFeet>(e);
        if (!--e.turn) {
            e.facingFrames = e.wait = e.hops = 0;
        }
        return;
    }
    auto speed = e.vx;
    move<Probes::BothFeet>(e);
    ++e.facingFrames;
    if (e.grounded) {
        if (speed != e.vx || (!(e.facingFrames & 63) && (player.x < e.x) != (speed < 0))) {
            e.vx = -speed;
            e.turn = 12;
            return;
        }
        if (!e.wait) {
            e.vy = -unit;
            if (++e.hops == 4) {
                e.hops = 0;
                e.wait = 0x50;
            }
        }
    } else {
        e.vy = std::min(e.vy + 0x300, 4 * unit);
    }
    e.animation = (e.animation + (e.wait ? 1 : 2)) % 32;
}

void Whirlpool::advance(Course::ViewOrigin view) {
    ++age;
    switch (phase) {
        case Waiting:
            if (at.x + 16 >= view.x && at.x - 16 <= view.x + 256 && at.y >= view.y && at.y - 96 <= view.y + 192) {
                timer = 210;
                phase = Pulling;
            }
            break;
        case Pulling:
            if (!--timer) {
                phase = Shrinking;
            }
            break;
        case Shrinking:
            if (!ApproachTargetValueByFraction(&scale, at.hides ? 0 : 0x200, 0x200, 0x1000, 0x10)) {
                timer = 240;
                phase = Resting;
            }
            break;
        case Resting:
            if (!--timer) {
                phase = Growing;
            }
            break;
        case Growing:
            if (!ApproachTargetValueByFraction(&scale, full, 0x200, 0x1000, 0x10)) {
                phase = Waiting;
            }
            break;
    }
}

std::array<int, 2> Whirlpool::pull(const Body &player) const {
    int dx = player.x - at.x * unit;
    int height = at.y * unit - player.y;
    if (!active() || std::abs(dx) > 24 * unit + scaled(std::max(0, height), 0x500)) {
        return {};
    }
    return {dx < 0 ? 0xe00 : -0xe00, height < 16 * unit ? 0x3000 : 0x1b00};
}

void Stage::advanceWhirlpools(Course::ViewOrigin view, const Body &before) {
    // The object spans 17 tile columns. Keep the simulation and draw
    // ranges together, resetting a discarded instance on re-entry.
    while (firstWhirlpool && whirlpools[firstWhirlpool - 1].at.x >= view.x - 136) {
        --firstWhirlpool;
    }
    while (lastWhirlpool < whirlpools.size() && whirlpools[lastWhirlpool].at.x <= view.x + 392) {
        ++lastWhirlpool;
    }
    while (firstWhirlpool < lastWhirlpool && whirlpools[firstWhirlpool].at.x < view.x - 160) {
        auto &w = whirlpools[firstWhirlpool++];
        w = {w.at};
    }
    while (lastWhirlpool > firstWhirlpool && whirlpools[lastWhirlpool - 1].at.x > view.x + 416) {
        auto &w = whirlpools[--lastWhirlpool];
        w = {w.at};
    }
    int half = crouchHalfHeight(form);
    for (size_t i = firstWhirlpool; i < lastWhirlpool; ++i) {
        auto &w = whirlpools[i];
        w.advance(view);
        if (std::abs(before.x - w.at.x * unit) < 86 * unit &&
            std::abs(before.y - half - (w.at.y - 80) * unit) < 144 * unit + half) {
            auto pull = w.pull(player);
            if (pull[1]) {
                suction = pull;
            }
        }
    }
}

void Fish::advance(unsigned ticks, const Body &player) {
    if (phase != Ordinary) {
        pursue(ticks, player);
        return;
    }
    ++age;
    body.x += body.vx;
    if (!large) {
        return;
    }
    bob(ticks);
}

void Fish::bob(unsigned ticks) {
    // BigPukupuku::AdvanceVelocityYFromTablesAndMove uses the
    // shared course clock, including fish activated mid-cycle.
    if (!(ticks & 7)) {
        body.vy += rising ? -0x100 : 0x100;
        if (std::abs(body.vy) == 0x400) {
            rising = !rising;
        }
    }
    body.y += body.vy;
    if (phase == Turning || phase == Homing) {
        return;
    }
    // At a fixed half pixel per step there are only nine possible
    // slopes. Use the same turn table as the platform code.
    int target = FX_AtanIdxTable_[std::abs(body.vy) >> 4];
    if (body.vy < 0) {
        target = -target;
    }
    int step = large ? 0x40 : 0x100;
    angle += std::clamp(target - angle, -step, step);
}

void WaterCurrent::advance(CourseRandom &random) {
    if ((++age & 15) == 0) {
        bubbles[2] = bubbles[1];
        bubbles[1] = bubbles[0];
        bubbles[0] = {std::uint8_t(random.choose(24)), std::uint8_t(random.choose(49))};
    }
}

Body WaterCurrent::particle(unsigned index, unsigned ticks) const {
    // CurrentParticle decelerates by 0x700 until the first step
    // with reversed velocity. Sideways bubbles drift back towards the pipe.
    static constexpr auto travel = [] {
        std::array<int, 21> offsets{};
        int speed = gParticleStartSpeedsVertical[0];
        for (size_t i = 1; i < offsets.size(); ++i) {
            offsets[i] = offsets[i - 1] + speed;
            speed -= 0x700;
        }
        return offsets;
    }();
    unsigned t = (age & 15) + driftTicks + index * 16;
    const auto &bubble = bubbles[index];
    auto offset = gParticleStartOffsets[origin.direction];
    int lateral = bubble.column + gParticleSwayOffsets[(ticks >> 2) & 3];
    int distance = travel[std::min(t, 20u)];
    int drift = 0;
    if (t > 20) {
        // Count increments with (phase & 0x30) set. A 40-tick
        // lifetime can only cross the interval [16,63] once.
        int phase = bubble.drift;
        drift = (std::clamp(phase + int(t) - 20, 15, 63) - std::max(phase, 15)) * unit;
    }
    if (origin.horizontal()) {
        int dx = origin.direction == Course::Current::Right ? distance - drift : drift - distance;
        return {origin.x * unit + offset[0] + dx, (origin.y - lateral) * unit - offset[1]};
    }
    int dy = origin.direction == Course::Current::Down ? distance : -distance;
    return {(origin.x + lateral) * unit + offset[0], origin.y * unit - offset[1] + dy - drift};
}

bool WaterCurrent::inRange(Course::ViewOrigin view) const {
    // The eight-by-two tile bounds are centred two tiles downstream.
    // Creation uses a 48 x 32 margin with open left and top edges.
    // IsBoundsOutsideViewPadded retains a live jet out to 80 x 256.
    int x = origin.x - view.x, y = origin.y - view.y;
    bool sideways = origin.horizontal();
    if (sideways) {
        x += origin.direction == Course::Current::Right ? 32 : -32;
    } else {
        y += origin.direction == Course::Current::Down ? 32 : -32;
    }
    int mx = (ready ? 80 : 48) + (sideways ? 64 : 16);
    int my = (ready ? 256 : 32) + (sideways ? 16 : 64);
    return x >= -mx + !ready && x <= 256 + mx && y >= -my + !ready && y <= 192 + my;
}

void Stage::selectCurrents(Course::ViewOrigin view) {
    int left = view.x;
    // Only inspect origins close enough for the longest sideways jet.
    while (firstCurrent && currents[firstCurrent - 1].origin.x >= left - 144) {
        --firstCurrent;
    }
    while (lastCurrent < currents.size() && currents[lastCurrent].origin.x <= left + 400) {
        ++lastCurrent;
    }
    while (firstCurrent < lastCurrent && currents[firstCurrent].origin.x < left - 176) {
        auto &jet = currents[firstCurrent++];
        jet.age = 0;
        jet.ready = false;
    }
    while (lastCurrent > firstCurrent && currents[lastCurrent - 1].origin.x > left + 432) {
        auto &jet = currents[--lastCurrent];
        jet.age = 0;
        jet.ready = false;
    }
}

// Block::AdvanceActivate depresses the cap after two contacts, then
// clears the first flag while the player drops onto the lowered cap.
void Stage::advanceCurrentSwitch(const Body &before) {
    auto at = *course->waterSwitch;
    if (currentPause && !--currentPause) {
        switchContacts = 0;
    }
    bool pressed = switchContacts >= 2;
    if (pressed && switchContacts < 5 && ++switchContacts == 4) {
        currentPause = currentPauseTicks;
    }
    if (at.inverted) {
        hitCeilingSwitch(before, at.x, at.y, switchContacts);
        return;
    }
    auto &p = player;
    int x = at.x * unit;
    int top = (at.y + (pressed ? 13 : 1)) * unit;
    if (p.vy >= 0 && p.x >= x - 4 * unit && p.x < x + 21 * unit && before.y < top + 4 * unit && p.y >= top) {
        p.y = top;
        p.vy = 2 * unit;
        p.grounded = true;
        groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
        startFall = false;
        if (!pressed) {
            ++switchContacts;
        }
    } else if (!pressed) {
        switchContacts = 0;
        if (p.y > top + 3 * unit && p.y - height() < top + tileSize) {
            int edge = x + (p.vx > 0 ? -8 : 24) * unit;
            if ((p.vx > 0 && before.x <= edge && p.x > edge) || (p.vx < 0 && before.x >= edge && p.x < edge)) {
                p.x = edge;
                p.vx = 0;
            }
        }
    }
}

void Stage::advanceCurrents(Course::ViewOrigin view, const Body &before, int centre) {
    auto box = playerRect(form);
    if (swimming) {
        box.y = box.halfHeight = crouchHalfHeight(form);
    }
    selectCurrents(view);
    // The switch takes effect on the next actor update.
    const unsigned pausedEvent = currentPause && currentPause != currentPauseTicks ? course->waterSwitch->event : 0;
    for (size_t i = firstCurrent; i < lastCurrent; ++i) {
        auto &jet = currents[i];
        bool active = jet.ready;
        jet.ready = jet.inRange(view);
        if (!active) {
            continue;
        }
        // WaterCurrent advances existing bubbles even when its event
        // is off. Freeze the emission phase and age out the last three
        // bubbles without sampling the random stream or applying force.
        // The reef switch suppresses its currents. In the cistern the
        // switch enables the matching jet while its flag is set.
        bool off = pausedEvent && jet.origin.event == pausedEvent;
        if (jet.origin.event && course->water) {
            off = !course->waterSwitch || jet.origin.event != course->waterSwitch->event ||
                  waterTimer <= course->waterSwitch->resetDelay;
        }
        if (off) {
            if (!jet.ready) {
                jet.age = 0;
            } else if (jet.age >= 16 && ++jet.driftTicks >= 40) {
                jet.age &= 15;
            }
            continue;
        }
        jet.driftTicks = 0;
        jet.advance(underwaterRandom);
        if (!jet.ready) {
            jet.age = 0;
            continue;
        }
        auto [x, y, direction, event] = jet.origin;
        if (jet.origin.horizontal()) {
            bool right = direction == Course::Current::Right;
            if (std::abs(before.y - box.y - y * unit) < 14 * unit + box.halfHeight &&
                std::abs(before.x - (x + (right ? 48 : -48)) * unit) < 48 * unit + box.halfWidth &&
                std::abs(player.vx) < 2 * unit) {
                int distance = std::abs(player.x - (x + (right ? 32 : 0)) * unit) / tileSize;
                int push = gPushByDistance[std::min(distance, 7)];
                player.vx += right ? -push : push;
            }
            continue;
        }
        bool down = direction == Course::Current::Down;
        // Contact is latched before movement. The impulse changes
        // velocity for the next update, with distance sampled now.
        if (std::abs(before.x - x * unit) >= 14 * unit + box.halfWidth ||
            std::abs(before.y - box.y - (y + (down ? 48 : -48)) * unit) >= 48 * unit + box.halfHeight ||
            std::abs(player.vy) > 2 * unit) {
            continue;
        }
        int distance = std::abs(player.y - centre - (y + (down ? 32 : 0)) * unit) / tileSize;
        int push = gPushByDistance[std::min(distance, 7)];
        if (!down && before.grounded && player.grounded && !swimming) {
            // TryForceSwim cancels the downward contact velocity before
            // applying the upward impulse on the first wading update.
            player.grounded = false;
            swimming = true;
            player.vy = 0;
            groundTimer = 0;
        }
        player.vy += down ? -push : push;
    }
}

namespace {
// Course records are sorted by X. Keep only the indices still below
// the camera so a deep placement never delays the next shallow one.
// Test the camera from before movement, just like horizontal activation.
template <class T, class Spawn>
void enterWaterView(const std::vector<T> &records, size_t &next, std::vector<size_t> &pending, Course::ViewOrigin view,
                    int margin, int bottom, Spawn spawn) {
    auto enter = [&](size_t index) {
        const auto &at = records[index];
        if (at.x < view.x - margin) {
            return true;
        }
        if (at.y > view.y + bottom || at.x > view.x + 256 + margin) {
            return false;
        }
        spawn(at);
        return true;
    };
    if (!pending.empty()) {
        advanceAndErase(pending, enter);
    }
    while (next < records.size() && records[next].x <= view.x + 256 + margin) {
        if (!enter(next)) {
            pending.push_back(next);
        }
        ++next;
    }
}
} // namespace

void Stage::spawnAngledCoins(Course::ViewOrigin view) {
    enterWaterView(course->angledCoins, nextAngledCoin, pendingCoins, view, 56, 240, [&](const auto &at) {
        int vx = at.x * unit > player.x ? -at.speedX : at.speedX;
        bool horizontal = underwaterRandom.choose(2);
        angledCoins.push_back({{at.x * unit, at.y * unit, vx, at.speedY}, 0, horizontal, at.trail});
    });
}

static bool touchesCoin(const Body &player, const Body &b, const TileBoundsRecord *bounds) {
    // The player tests the coin's previous bounds before its movement.
    // Use the same probes as coinContacts, translated into coin space
    // so fractional positions survive all the way to the contact test.
        int dx = player.x - b.x, dy = player.y - b.y;
        if (std::abs(dx) <= 17 * unit && dy >= -tileSize && dy <= 27 * unit) {
            auto hit = [&](int x, int y) {
                return std::abs(dx + x) <= 8 * unit && unsigned(dy - y + tileSize) < tileSize;
            };
            auto probe = [&](const TileBoundsRecord &row) {
                return hit(row.mFirst, row.mThirdValues[0]) || hit(row.mSecond, row.mThirdValues[0]);
            };
            auto side = [&](int x) { return hit(x, bounds[2].mFirst) || hit(x, bounds[2].mSecond); };
            int reach = bounds[2].mThirdValues[0];
            if (probe(bounds[0]) || probe(bounds[1]) || side(reach) || side(-unit - reach)) {
                return true;
            }
        }
        return false;
}

void Stage::advanceAngledCoins(Course::ViewOrigin view) {
    int left = view.x;
    auto bounds = crouched                          ? squatBounds(form)
                  : swimming && form == Form::Small ? gSwimBoundsSetRow0
                                                    : standingBounds(form);
    bool emit = false;
    advanceAndErase(angledCoins, [&](MovingCoin &coin) {
        auto &b = coin.body;
        if (b.x < (left - 128) * unit || b.x > (left + 384) * unit ||
            b.y > (course->top + course->height + 64) * unit) {
            return true;
        }
        if (touchesCoin(player, b, bounds)) {
            addCoin();
            return true;
        }
        b.x += b.vx;
        b.y += b.vy;
        ++coin.age;
        emit |= coin.trail && coin.age <= 2;
        return false;
    });
    if (emit) {
        // AdvanceAngledMoveWithTrail creates one coin on each of the
        // first two updates. Keep the birth positions fixed relative
        // to the original spawn and leave new coins still for one tick.
        for (size_t i = 0, count = angledCoins.size(); i < count; ++i) {
            const auto &coin = angledCoins[i];
            if (!coin.trail || coin.age > 2) {
                continue;
            }
            const auto &b = coin.body;
            int direction = b.vx < 0 ? -1 : 1;
            int age = int(coin.age);
            int x = b.x - age * (b.vx + direction * 24 * unit);
            int y = b.y - age * b.vy - (age == 1 ? tileSize : 0);
            int vx = direction * (age == 1 ? 1892 : 2048);
            bool horizontal = underwaterRandom.choose(2);
            angledCoins.push_back({{x, y, vx, age == 1 ? 784 : 0}, 0, horizontal});
        }
    }
    spawnAngledCoins(view);
}

namespace {
// Nitro VEC_Normalize truncates the reciprocal and square root separately.
// Negate Y around the rounded products to retain the DS tie direction.
std::array<int, 2> swimDirection(int x, int y) {
    auto length2 = std::int64_t(x) * x + std::int64_t(y) * y;
    if (!length2) {
        return {};
    }
    auto root = std::int64_t(std::sqrt(double(length2 * 4)));
    auto factor = ((std::int64_t{1} << 56) / length2) * root;
    auto scale = [factor](int v) { return int((factor * v + (std::int64_t{1} << 44)) >> 45); };
    return {scale(x), -scale(-y)};
}

void aimChomp(CheepChomp &fish, int dx, int dy, int step) {
    int target = ComputeAngleFromComponents(dx, fish.left ? dy : -dy) + (fish.left ? 0x4000 : -0x4000);
    fish.pitch = std::int16_t(fish.pitch + std::clamp<int>(std::int16_t(target - fish.pitch), -step, step));
}

bool withinSwimRadius(int x, int y, int pixels) {
    // The DS rounds the two squared components separately.
    return std::abs(x) <= pixels * unit && std::abs(y) <= pixels * unit &&
           scaled(x, x) + scaled(y, y) <= pixels * pixels * unit;
}
} // namespace

void CheepChomp::turn() {
    int target = left ? -0x4000 : 0x4000;
    yaw += std::clamp(target - yaw, -0x200, 0x200);
}

void CheepChomp::patrol(unsigned ticks) {
    auto &b = body;
    if (!(ticks & 7)) {
        b.vy += rising ? -0x100 : 0x100;
        if (std::abs(b.vy) == 0x400) {
            rising = !rising;
        }
    }
    auto [dx, dy] = swimDirection(b.vx, b.vy);
    aimChomp(*this, dx, dy, 0x40);
    bool reverse = (patrolLeft ? center - b.x : b.x - center) >= 96 * unit;
    int target = patrolLeft ? -0x800 : 0x800;
    if (reverse) {
        left = !patrolLeft;
        if (!b.vx) {
            patrolLeft = left;
        }
        target = 0;
    }
    int step = reverse ? 0x40 : 0x80;
    b.vx += std::clamp(target - b.vx, -step, step);
    b.x += b.vx;
    b.y += b.vy;
    turn();
}

void CheepChomp::chase(const Body &player, bool lockAim) {
    if (!lockAim) {
        aimX = player.x - body.x;
        aimY = player.y - body.y - 6 * unit;
    }
    // GetNearestHorizontalSignBit compares whole columns, even when
    // the player and the pursuing fish are fractions of a pixel apart.
    if (!lockAim && left != (player.column() < body.column())) {
        left = !left;
    } else {
        aimChomp(*this, aimX, aimY, 0x200);
    }
    auto [x, y] = swimDirection(aimX, aimY);
    body.vx = scaled(x, speed);
    body.vy = -scaled(-y, speed);
    body.x += body.vx;
    body.y += body.vy;
    turn();
}

// Bakubaku uses the previous draw's root as the contact center. The
// pitch and yaw also drive the separate collider ahead of its mouth.
void Stage::advanceChomp(int left) {
    using C = CheepChomp;
    auto &f = chomp;
    auto &b = f.body;
    const auto &spawns = course->chomps;
    // The camera activates an entry 72 pixels beyond the LCD. Only
    // one instance may pursue the player across subsequent placements.
    if (f.phase == C::Waiting) {
        while (nextChomp < spawns.size() && spawns[nextChomp].x <= left + 328) {
            auto at = spawns[nextChomp++];
            if (at.x >= left - 72) {
                f = {};
                f.phase = C::Patrol;
                f.center = at.x * unit;
                b = {f.center, at.y * unit};
                f.left = f.patrolLeft = player.column() < b.column();
                f.yaw = f.left ? -0x4000 : 0x4000;
                break;
            }
        }
        return;
    }
    if (f.phase == C::Lost) {
        if (!--f.timer) {
            respawn();
        }
        return;
    }
    // Half of the 256-pixel end bounds plus the normal 80-pixel pad.
    if (!f.caught && (b.x < (left - 208) * unit || b.x > (left + 464) * unit)) {
        f = {};
        return;
    }

    int nodeX = b.x, nodeY = b.y;
    if (f.phase == C::Bite) {
        auto [x, y, z] = course->bitePath[f.frame];
        auto [c, s] = turnAt(f.pitch);
        auto [cy, sy] = turnAt(f.yaw);
        constexpr int size = 0x1400;
        nodeX += (scaled(cy, size) * x + scaled(scaled(s, sy), size) * y + scaled(scaled(c, sy), size) * z) >> 12;
        nodeY -= (scaled(c, size) * y - scaled(s, size) * z) >> 12;
    }
    bool open = false;
    switch (f.phase) {
        case C::Patrol:
            f.patrol(ticks);
            if (std::abs(f.yaw) == 0x4000 && !star &&
                withinSwimRadius(player.x - b.x, player.y - b.y - 6 * unit, 120)) {
                f.phase = C::Pursue;
            } else if (std::abs(f.yaw) != 0x4000) {
                f.frame += 2;
            }
            break;
        case C::Pursue:
            f.speed = 0x1400;
            f.chase(player, false);
            if (std::abs(f.yaw) == 0x4000 && withinSwimRadius(f.aimX, f.aimY, 80)) {
                f.phase = C::Bite;
                f.speed = 0xc00;
                f.frame = 0;
                f.inMouth = false;
            }
            break;
        case C::Bite: {
            // The animation tests a one-based key before advancing.
            // Hold key 33 for 16 extra updates as the lunge begins.
            unsigned key = 1 + f.frame / 2;
            if (f.hold) {
                --f.hold;
            } else if (f.frame == 64) {
                f.hold = 16;
            }
            f.speed = key >= 33 && key <= 37 ? std::min(0x2000, f.speed + 0x800) : std::max(0x800, f.speed - 0x1000);
            f.chase(player, key >= 20);
            open = key >= 18 && key <= 44;
            if (open && f.inMouth && f.touched && !star && !protection && !exitProtection) {
                f.caught = true;
            }
            if (f.caught) {
                if (key >= 42) {
                    f.hidden = true;
                    f.phase = C::Swallow;
                    f.timer = 65;
                } else if (!f.hidden) {
                    int dx = nodeX - player.x, dy = nodeY - player.y;
                    f.hidden = std::abs(dx) <= 12 * unit && std::abs(dy) <= 12 * unit;
                    auto [x, y] = swimDirection(dx, dy);
                    player.x += 2 * x;
                    player.y += 2 * y;
                }
                player.vx = player.vy = 0;
            } else if (key >= 64) {
                f.phase = C::Glide;
                f.timer = 90;
                f.frame = 0;
            }
            break;
        }
        case C::Glide:
            // The lunge finished with a fixed heading and minimum speed.
            b.x += b.vx;
            b.y += b.vy;
            if (!--f.timer) {
                f.phase = C::Pursue;
            }
            break;
        case C::Swallow:
            f.speed = std::max(0x800, f.speed - 0x200);
            f.chase(player, false);
            if (!--f.timer) {
                f.phase = C::Lost;
                f.timer = C::lostTicks;
                deathTicks = 1;
                f.frame = 0;
                ++deaths;
            }
            break;
        default:
            return;
    }
    if (!f.hold) {
        f.frame = f.biting() ? std::min(f.frame + 1, 159u) : (f.frame + 1) % 60;
    }
    if (f.caught || transit.mouth != Pipe::None) {
        return;
    }
    auto box = playerRect(form);
    if (swimming) {
        box.y = box.halfHeight = crouchHalfHeight(form);
    }
    int dx = player.x - nodeX, dy = player.y - box.y - nodeY;
    int reach = 16 * unit + (box.halfWidth + box.halfHeight) / 2;
    f.touched = std::abs(dx) <= reach && std::abs(dy) <= reach &&
                std::int64_t(dx) * dx + std::int64_t(dy) * dy <= std::int64_t(reach) * reach;
    if (open) {
        auto [c, s] = turnAt(f.pitch);
        int mx = b.x + scaled(c * 16, turnAt(f.yaw)[1]);
        int my = b.y + s * 16;
        f.inMouth |= std::abs(player.x - mx) < 12 * unit + box.halfWidth &&
                     std::abs(player.y - box.y - my) < 12 * unit + box.halfHeight;
    } else {
        f.inMouth = false;
        if (f.touched) {
            if (star) {
                advanceChain(starChainCount);
                f = {};
            } else {
                hitHazard();
            }
        }
    }
}

void Stage::selectKelp(int left) {
    // Only set the phase on entry. A wider retirement margin keeps
    // plants swaying continuously if the player reverses near an edge.
    while (firstKelp && kelp[firstKelp - 1].at.x >= left - 64) {
        kelp[--firstKelp].start = ticks;
    }
    while (lastKelp < kelp.size() && kelp[lastKelp].at.x <= left + 320) {
        kelp[lastKelp++].start = ticks;
    }
    while (firstKelp < lastKelp && kelp[firstKelp].at.x < left - 128) {
        ++firstKelp;
    }
    while (lastKelp > firstKelp && kelp[lastKelp - 1].at.x > left + 384) {
        --lastKelp;
    }
}

// ov071/balloon_teresa.cpp, image variant. The vertical wave moves
// both the OBJ and its collider, independently of the pursuit target.
void Boo::advance(const Body &player, int direction, int center) {
    phase = (phase + 1) & 63;
    bob = 3 * turnAt(phase << 10)[1];
    if (turn) {
        --turn;
    }
    if (stop) {
        --stop;
    }
    int dx = (player.x - body.x) >> 12;
    // The nearest-player query truncates each coordinate before
    // subtracting. The one-pixel stop band uses the full difference.
    int nearest = player.column() < body.column() ? -1 : 1;
    int toward = dx < 0 ? -1 : 1;
    if (!dx || nearest != direction) {
        body.vx = body.vy = 0;
        stop = 16;
        pose = 3;
        return;
    }
    if (stop) {
        return;
    }
    if (facing != toward && !rotating) {
        rotating = true;
        turn = 16;
        frame = 0;
    }
    if (rotating) {
        if (!turn) {
            // The turn sequence advances before selecting an image.
            if (++frame == 6) {
                facing = -facing;
                rotating = false;
                frame = pose = 0;
            } else {
                pose = 5 + facing * (int(frame / 2) - 1);
            }
        }
        return;
    }
    // Horizontal acceleration is inclusive at the cap. Vertical
    // pursuit stops in a four-pixel band around the selected height.
    int speed = toward * body.vx;
    body.vx = toward * (speed <= 0xa00 ? speed + 0x20 : 0xa00);
    int dy = (body.y - player.y + center + (targetOffset - 8) * unit) >> 12;
    body.vy = std::abs(dy) < 4 ? 0 : std::clamp(body.vy + (dy < 0 ? 0x20 : -0x20), -0xa00, 0xa00);
    body.x += body.vx;
    body.y += body.vy;
    constexpr std::uint8_t flight[]{0, 1, 2, 1};
    frame = (frame + 1) & 31;
    pose = flight[frame >> 3];
}

void Stage::wakeBoo(Boo &boo, int x, int y) {
    constexpr std::int8_t offsets[]{0, 8, 16, -8, 12, -16, 8, -4};
    boo = {};
    boo.state = Boo::Active;
    boo.body = {x, y};
    boo.facing = player.column() < boo.body.column() ? -1 : 1;
    boo.targetOffset = offsets[nextBooTarget];
    nextBooTarget = (nextBooTarget + 1) & 7;
}

// Crow follows horizontal camera motion, then arcs for three quarters
// of a turn before deciding whether it has room to dive at the player.
void Stage::advanceCrows(Course::ViewOrigin view, bool contact, bool diving) {
    const auto &box = playerRect(form);
    for (size_t i = 0; i < crows.size(); ++i) {
        auto &c = crows[i];
        if (c.phase == Crow::Gone) {
            continue;
        }
        auto &b = c.body;
        if (c.phase == Crow::Dormant) {
            const auto &at = course->crows[i];
            if (at.x < view.x - 64 || at.x > view.x + 320) {
                continue;
            }
            b = {at.x * unit, at.y * unit};
            c.direction = b.x > player.x ? -1 : 1;
            b.vx = gVelocityXOrMoveSpeedByFacing[c.direction < 0];
            c.phase = Crow::Fly;
            c.camera = view.x;
            continue;
        }
        auto face = c.direction < 0;
        auto flight = [&](Crow::Phase phase) {
            c.phase = phase;
            c.age = 0;
        };
        ++c.age;
        b.x += (view.x - c.camera) * unit;
        c.camera = view.x;
        if (c.phase == Crow::Fly) {
            b.x += b.vx;
            if (c.direction * (b.x - (view.x + 128) * unit) > 32 * unit) {
                flight(Crow::Arc);
                c.speed = gVelocityXOrMoveSpeedByFacing[face];
            }
        } else if (c.phase == Crow::Arc || c.phase == Crow::Exit) {
            c.angle = std::min(c.angle + 0x100, 0x10000u);
            c.speed += std::clamp(gMoveSpeedOrTargetByFacing[face] - c.speed, -0x20, 0x20);
            auto [cosine, sine] = turnAt(c.angle);
            b.x += b.vx = scaled(c.speed, cosine);
            b.y += b.vy = -scaled(0x600, sine);
            if (c.phase == Crow::Arc && c.angle >= 0xc000) {
                int gap = player.y - b.y;
                if (gap >= 40 * unit) {
                    c.dive = std::clamp((gap - 48 * unit) >> 16, 0, 7);
                    flight(Crow::Dive);
                } else {
                    flight(Crow::Exit);
                }
            }
        } else if (c.phase == Crow::Dive) {
            if (c.angle < 0x10000) {
                c.angle += gCrowDiveAnglePerCall[c.dive];
            }
            auto angle = std::min(0x8000u, c.age * gCrowDiveVelocityYAnglePerCall[c.dive]);
            b.x += b.vx = scaled(c.speed, turnAt(c.angle)[0]);
            b.y += b.vy = scaled(gCrowDiveSpeedY[c.dive], turnAt(angle)[1]);
            if (c.direction * (b.x - player.x) > 16 * unit) {
                flight(Crow::Rise);
            }
        } else {
            b.x += b.vx;
            b.y += b.vy;
            b.vx += std::clamp(gCrowTargetVelocityXByFacing[face] - b.vx, -0x100, 0x100);
            b.vy = std::max(b.vy - 0x300, -4 * unit);
        }
        if (b.x < (view.x - 112) * unit || b.x > (view.x + 368) * unit || b.y < (view.y - 96) * unit) {
            flight(Crow::Gone);
            continue;
        }
        if (!contact || std::abs(player.x - b.x) >= box.halfWidth + 8 * unit ||
            std::abs(player.y - box.y - b.y) >= box.halfHeight + 4 * unit) {
            continue;
        }
        if (star || diving ||
            (!player.grounded && player.vy > 0 && player.y - b.y + 4 * unit < gStompReachLimits[1][0])) {
            flight(Crow::Gone);
            if (star) {
                advanceChain(starChainCount);
            } else if (!diving) {
                scoreStomp();
                bounceFromEnemy();
            }
        } else if (hitHazard()) {
            return;
        }
    }
}

void Stage::advanceHousePatrols(Course::ViewOrigin view, bool contact, bool diving) {
    if (!crows.empty()) {
        advanceCrows(view, contact, diving);
    }
    if (!pumpkins.empty()) {
        advancePumpkins(view, contact, diving);
    }
    if (!broozers.empty()) {
        advanceBroozers(view, contact, diving);
    }
}

void Broozer::start(State next, CourseRandom &random) {
    state = next;
    body.vx = body.vy = 0;
    if (next == Turn) {
        left = !left;
        return; // keep advancing the previous clip while turning
    }
    frame = 0;
    speed = Body::unit;
    switch (next) {
        case Patrol:
            clip = Walk;
            body.vx = gCrasherVelocityXByFacing[left];
            timer = 96 + (random.advance() & 63);
            break;
        case Look:
            clip = Wait;
            speed = 0x800;
            scan = timer = 0;
            break;
        case Jump:
            clip = Punch;
            body.vy = -0x2000;
            break;
        case Charge:
            clip = Punch;
            speed = pause = 0;
            break;
        case Stunned:
        case Falling:
            clip = Hurt;
            speed = 0x800;
            timer = 64;
            if (next == Falling) {
                yaw = 0;
            }
            break;
        default:
            break;
    }
}

bool Broozer::rotate() {
    int target = gFacingAngleY[left];
    yaw += gRotateYawPerCallByFacing[left];
    if (left ? yaw > target : yaw < target) {
        return false;
    }
    yaw = target;
    rotating = false;
    return true;
}

void Broozer::animate() {
    frame += speed;
    int end = length[clip] * Body::unit;
    if (frame >= end) {
        frame = state == Stunned ? end - Body::unit : frame - end;
    }
    if (contactWait) {
        --contactWait;
    }
}

void Stage::spawnBroozers(Course::ViewOrigin view, int reach) {
    for (size_t i = 0; i < broozers.size(); ++i) {
        auto &e = broozers[i];
        auto at = course->broozers[i];
        if (e.state != Broozer::Dormant || at.x <= view.x - 56 || at.x > view.x + reach || at.y <= view.y - 32 ||
            at.y > view.y + 248) {
            continue;
        }
        e = {};
        e.centre = e.body.x = at.x * unit;
        e.body.y = at.y * unit;
        e.left = player.x < e.body.x;
        e.yaw = gFacingAngleY[e.left];
        e.start(Broozer::Patrol, underwaterRandom);
    }
}

// ov108 Crasher advances the floor line before the attacking side span.
// A punch hits every breakable row along that span in the same update.
void Stage::moveBroozer(Broozer &e, Course::ViewOrigin view) {
    using B = Broozer;
    auto &b = e.body;
    auto start = [&](B::State next) { e.start(next, underwaterRandom); };
    auto near = [&] { return std::abs(player.x - b.x) < 128 * unit && std::abs(player.y - b.y) < 160 * unit; };
    bool left = player.x < b.x;
    if (e.state == B::Charge) {
        if (left != e.left && !e.delay) {
            int x = b.column() - view.x, y = b.row() - view.y;
            e.delay = x < -32 || x > 288 || y < 0 || y > 320 ? 1 : 32;
        }
        if (e.pause) {
            --e.pause;
        }
        if (!e.pause) {
            e.speed = std::min(e.speed + 0x300, 0x1800);
        }
    }
    if (e.state == B::Jump || (e.state == B::Charge && e.delay && !--e.delay)) {
        e.rotating |= left != e.left;
        e.left = left;
    }
    if (e.state == B::Charge && !e.pause) {
        b.vx += std::clamp(gCrasherTargetVelocityXByFacing[e.left] - b.vx, -0x80, 0x80);
    }
    b.vy = std::min(b.vy + 0x300, 4 * unit);
    if (e.state == B::Falling) {
        b.y += b.vy;
        return;
    }
    int oldY = b.y;
    b.y += b.vy;
    if (b.grounded && b.vx) {
        auto slope = flags(b.x, oldY);
        if ((slope & 0x2000ff) == 0x20000a) {
            slope = flags(b.x, oldY - tileSize);
        }
        if ((slope & 0x200000) && (slope & 255) < std::size(slopeSteps)) {
            auto step = slopeSteps[slope & 255];
            b.x += scaled(b.vx, step.cosine);
            b.y -= scaled(b.vx, step.sine);
        } else {
            b.x += b.vx;
        }
    } else {
        b.x += b.vx;
    }
    bool grounded = b.grounded;
    b.grounded = false;
    if (b.vy >= 0) {
        int row = b.y & -tileSize;
        auto floor = flags(b.x, row);
        if ((floor & 0x2000ff) == 0x20000a || (grounded && b.y - row < 4 * unit)) {
            auto above = flags(b.x, row - tileSize);
            if ((above & 0x200000) && (above & 255) != 10) {
                floor = above;
                row -= tileSize;
            }
        }
        if ((floor & 0x200000) && (floor & 255) < std::size(gTopSlopeProfiles)) {
            int surface = row + ComputeTopSlopeDepth(floor, b.x);
            if (surface >= oldY - 6 * unit && surface <= b.y + (grounded ? 6 * unit : 0)) {
                b.y = surface;
                b.grounded = true;
            }
        } else if (row >= oldY - 2 * unit) {
            // Flat one-way landings support a foot crossing from above.
            // The adjacent slope keeps its own depth test at the centre.
            auto supports = [&](unsigned tile) {
                return (tile & solid) || (row >= oldY && (tile & 0x80200000) == 0x80000000);
            };
            if (supports(floor) || supports(flags(b.x - 8 * unit, row)) || supports(flags(b.x + 8 * unit, row))) {
                b.y = row;
                b.grounded = true;
            }
        }
        if (b.grounded) {
            b.vy = 0;
        }
    } else if (e.state == B::Jump && (flags(b.x, b.y - 32 * unit) & solid)) {
        b.y = (b.y & -tileSize) + tileSize;
        b.vy = 0x2000;
    }

    bool wall = false;
    if (e.state != B::Stunned) {
        // ProbeSideTileSpan mirrors the column by one whole pixel.
        int edge = b.x + (b.vx < 0 ? -13 : 12) * unit;
        int previous = -1;
        for (int height : {2, 18, 28}) {
            int y = b.y - height * unit;
            if ((y >> 16) == previous) {
                continue;
            }
            previous = y >> 16;
            auto tile = flags(edge, y);
            if (e.state == B::Charge && (tile & 0x1c0000) && !(tile & 0x20000000)) {
                replace(edge, y, 0);
                e.pause = 8;
                e.speed = 0;
                wall = true;
            } else if (tile & solid) {
                int boundary = (edge & -tileSize) + (b.vx < 0 ? 28 : -12) * unit;
                b.x += std::clamp(boundary - b.x, -2 * unit, 2 * unit);
                wall = true;
            }
        }
    }
    switch (e.state) {
        case B::Patrol: {
            int limit = std::clamp(b.x, e.centre - 48 * unit, e.centre + 48 * unit);
            if (wall) {
                start(B::Turn);
            } else if (near()) {
                start(B::Jump);
            } else if (std::abs(limit - e.centre) == 48 * unit) {
                start(B::Turn);
            } else if (e.timer) {
                --e.timer;
            } else {
                start(B::Look);
            }
            b.x = limit;
            break;
        }
        case B::Turn:
            if (e.rotate()) {
                start(B::Patrol);
            }
            break;
        case B::Look:
            // Align, scan right then left. Only the returning half of
            // each sweep can trigger a jump toward the player.
            if (e.timer) {
                --e.timer;
            } else if (!e.scan) {
                e.yaw -= std::clamp(e.yaw, -0x400, 0x400);
                if (!e.yaw) {
                    e.scan = 1;
                    e.timer = 8;
                }
            } else if (e.scan > 64) {
                if (e.scan == 66) {
                    e.rotating = true;
                    start(B::Jump);
                } else {
                    start(B::Turn);
                    e.left = !e.left;
                }
            } else {
                int phase = e.scan & 31;
                bool negative = e.scan++ > 32;
                e.yaw = (negative ? -1 : 1) * std::min(phase, 32 - phase) * 0x400;
                if (!phase) {
                    e.timer = 16;
                } else if (phase > 16 && near() && left == negative) {
                    e.scan = 66;
                    e.timer = 32;
                    e.yaw = 0;
                }
            }
            break;
        case B::Jump:
            if (b.grounded) {
                start(B::Charge);
            }
            if (e.rotating) {
                e.rotate();
            }
            break;
        case B::Charge:
            if (wall) {
                b.vx = 0;
            }
            if (e.rotating) {
                e.rotate();
            } else if (!near()) {
                start(B::Patrol);
                e.centre = b.x;
            }
            break;
        case B::Stunned:
            if (!--e.timer) {
                start(B::Charge);
            }
            break;
        default:
            break;
    }
}

void Stage::advanceBroozers(Course::ViewOrigin view, bool contact, bool diving) {
    using B = Broozer;
    constexpr int width = scaled(gCrasherColliderParams.halfWidth, B::scale);
    constexpr int height = scaled(gCrasherColliderParams.y + gCrasherColliderParams.halfHeight, B::scale);
    for (auto &e : broozers) {
        if (!e.visible()) {
            continue;
        }
        moveBroozer(e, view);
        e.animate();
        auto &b = e.body;
        int x = b.column() - view.x, y = b.row() - view.y;
        if (x < -208 || x > 464 || y < -192 || y > 512) {
            e.state = e.state == B::Falling ? B::Gone : B::Dormant;
            continue;
        }
        if (!contact || e.state == B::Falling) {
            continue;
        }
        if (!shots.empty()) {
            auto shot = std::ranges::find_if(shots, [&](const Body &s) {
                return std::abs(s.x - b.x) < width + 4 * unit &&
                       std::abs(s.y - 4 * unit - (b.y - height / 2)) < height / 2 + 4 * unit;
            });
            if (shot != shots.end()) {
                shots.erase(shot);
                e.start(B::Falling, underwaterRandom);
                continue;
            }
        }
        if (e.contactWait) {
            continue;
        }
        const auto &bounds = playerRect(form);
        int overlap = player.y - (b.y - height);
        if (std::abs(player.x - b.x) >= bounds.halfWidth + width || overlap <= 0 ||
            player.y - bounds.y - bounds.halfHeight >= b.y) {
            continue;
        }
        e.contactWait = 5;
        if (star || (diving && !exitProtection && !transform)) {
            if (star) {
                advanceChain(starChainCount);
            }
            e.start(B::Falling, underwaterRandom);
        } else if (!exitProtection && !transform && !player.grounded && overlap > 1 &&
                   overlap < gStompReachLimits[player.vy >= 0 || afterStomp][0]) {
            scoreStomp();
            e.start(++e.hits >= 3 ? B::Falling : B::Stunned, underwaterRandom);
            bounceFromEnemy();
            player.vx = player.x < b.x ? -unit : unit;
        } else if (takeEnemyHit()) {
            if (e.state == B::Turn) {
                e.start(B::Patrol, underwaterRandom);
            }
            b.vx = 0;
            e.left = player.x < b.x;
            e.yaw = gFacingAngleY[e.left];
        }
    }
    spawnBroozers(view);
}

void Stage::spawnPumpkins(Course::ViewOrigin view, int reach) {
    for (size_t i = 0; i < pumpkins.size(); ++i) {
        auto &p = pumpkins[i];
        auto at = course->pumpkins[i];
        if (p.state != Pumpkin::Dormant || at.x <= view.x - 56 || at.x > view.x + reach || at.y <= view.y - 32 ||
            at.y > view.y + 248) {
            continue;
        }
        bool left = player.x < at.x * unit;
        p = {};
        p.body = {at.x * unit, at.y * unit, left ? -0x800 : 0x800};
        // Re-entering the camera can wake a pumpkin under a crest. Start
        // it on the current line so the next sweep can carry it.
        if (auto &floor = course->waveFloor) {
            int x = p.body.x - floor->x * unit;
            if (unsigned(x) <= 256 * unit) {
                int y = floor->y * unit - waveFloor.heightAt(x);
                if (p.body.y >= y) {
                    p.body.y = y;
                    p.body.grounded = true;
                }
            }
        }
        p.yaw = gKabochanAngleYTable[left];
        p.state = Pumpkin::Walking;
    }
}

void Pumpkin::turn() {
    if (state == Walking) {
        body.vx = -body.vx;
        state = Turning;
    }
}

void Pumpkin::animate() {
    if (contactWait) {
        --contactWait;
    }
    // Kabochan::AdvanceFlipFacingAndRotateYaw pauses only horizontal
    // motion. The rig keeps walking at the current speed.
    if (state == Turning) {
        bool left = body.vx < 0;
        yaw += gKabochanAngleYPerCallByFacing[left];
        if (yaw == gKabochanAngleYTable[left]) {
            state = Walking;
        }
    }
    frame = (frame + (cracked ? 2 : 1)) % frames;
    scale = Body::unit;
    if (pulse) {
        // UpdatePulse decays the step *before* every eighth sample.
        --pulse;
        int decay = ((32 - pulse) / 8) * 0x30;
        int offset = 4 - std::abs(int(pulse & 7) - 4);
        scale += decay + offset * (0x120 - decay);
    }
}

bool Stage::takeEnemyHit() {
    if (exitProtection || transform || protection || deathTicks) {
        return false;
    }
    if (!largeBody(form)) {
        die();
    } else {
        pound = {};
        requested = Form::Small;
        growthDelay = 3;
        protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
    }
    return true;
}

// ov091 WaveSurface::ComputeWaveValues. Reuse the matching fixed12
// turn table for both collision and drawing. No per-frame point array.
std::array<std::int16_t, 4> WaveFloor::samples() const {
    auto a = turnAt(phase << 9);
    auto b = turnAt((phase << 9) + 0x2000);
    return {a[1], b[1], a[0], b[0]};
}

int WaveFloor::height(unsigned point) const {
    unsigned edge = std::min(point, 32 - point);
    if (edge <= 1) {
        return 48 * unit;
    }
    int sample = turnAt((phase << 9) + (point - 1) * 0x2000)[1];
    // The difference is divisible by 16, so the quarter weights are exact.
    return 48 * unit + (sample - unit) * int(std::min(edge - 1, 4u)) * 4;
}

int WaveFloor::heightAt(int offset) const {
    constexpr int span = 8 * unit;
    unsigned i = unsigned(offset) / span;
    int a = height(i);
    int fraction = offset & (span - 1);
    if (!fraction) {
        return a;
    }
    return a + int((std::int64_t(height(i + 1) - a) * fraction) >> 15);
}

bool WaveFloor::land(Course::Spawn origin, const Body &before, Body &body) const {
    int x = body.x - origin.x * unit;
    if (unsigned(x) > 256 * unit || before.vy < 0) {
        return false;
    }
    int y = origin.y * unit - heightAt(x);
    int oldX = std::clamp(before.x - origin.x * unit, 0, 256 * unit);
    WaveFloor previous{std::uint8_t((phase + 127) & 127)};
    int oldY = origin.y * unit - previous.heightAt(oldX);
    // Sweep against the previous and current lines. Once attached,
    // follow the descending side even when it outruns the foot sensor.
    if (before.y > oldY || (body.y < y && !(before.grounded && before.y == oldY))) {
        return false;
    }
    body.y = y;
    body.vy = 2 * unit;
    body.grounded = true;
    return true;
}

void Stage::advancePumpkins(Course::ViewOrigin view, bool contact, bool diving) {
    constexpr auto box = gKabochanColliderParams;
    // During a door transition the patrols still tick without a player step.
    if (!contact && course->waveFloor) {
        waveFloor.advance();
    }
    for (auto &p : pumpkins) {
        if (!p.active()) {
            continue;
        }
        auto &b = p.body;
        bool turning = p.state == Pumpkin::Turning;
        p.animate();
        b.vy = std::min(b.vy + 0x300, 8 * unit);
        int speed = b.vx;
        int direction = speed < 0 ? -1 : 1;
        if (turning) {
            b.vx = 0;
        } else if (b.grounded) {
            auto floor = flags(b.x, b.y);
            if ((floor & 0x2000ff) == 0x20000a) {
                floor = flags(b.x, b.y - tileSize);
            }
            unsigned shape = floor & 255;
            if ((floor & 0x200000) && shape < std::size(slopeSteps)) {
                b.vx = scaled(speed, slopeSteps[shape].cosine);
            }
        }
        const auto before = b;
        move<Probes::CenterFoot>(b);
        if (course->waveFloor) {
            waveFloor.land(*course->waveFloor, before, b);
        }
        b.vx = speed;
        if (!turning && (flags(b.x + direction * box.halfWidth - (direction < 0 ? unit : 0), b.y - box.y) & solid)) {
            p.turn();
        }
        if (b.x < (view.x - 88) * unit || b.x > (view.x + 344) * unit || b.y > (view.y + 456) * unit) {
            p.state = Pumpkin::Dormant;
        }
    }
    // All contacts use the completed movement pass. A cracked pumpkin
    // can catch the one in front without making it reverse as well.
    for (size_t i = 0; i < pumpkins.size(); ++i) {
        auto &p = pumpkins[i];
        if (!p.active()) {
            continue;
        }
        auto &b = p.body;
        for (size_t j = 0; j < i; ++j) {
            auto &other = pumpkins[j];
            if (!other.active() || std::abs(b.x - other.body.x) >= 2 * box.halfWidth ||
                std::abs(b.y - other.body.y) >= 2 * box.halfHeight) {
                continue;
            }
            if ((other.body.x - b.x) * std::int64_t(b.vx) > 0) {
                p.turn();
            }
            if ((b.x - other.body.x) * std::int64_t(other.body.vx) > 0) {
                other.turn();
            }
        }
        if (!contact || p.contactWait) {
            continue;
        }
        const auto &bounds = playerRect(form);
        int overlap = player.y - (b.y - box.y - box.halfHeight);
        if (std::abs(player.x - b.x) >= bounds.halfWidth + box.halfWidth || overlap <= 0 ||
            player.y - bounds.y - bounds.halfHeight >= b.y) {
            continue;
        }
        // ResolveEnemyOrPlayerContact blocks repeat hits on this actor,
        // even when the player is invulnerable on the first overlap.
        p.contactWait = 5;
        if (star) {
            advanceChain(starChainCount);
            p.state = Pumpkin::Defeated;
        } else if (!exitProtection && !transform &&
                   (diving || (!player.grounded && overlap > 1 &&
                               overlap < gStompReachLimits[player.vy >= 0 || afterStomp][0]))) {
            scoreStomp();
            if (!diving) {
                bounceFromEnemy();
            }
            if (p.cracked || diving) {
                p.state = Pumpkin::Defeated;
            } else {
                p.cracked = true;
                p.pulse = 32;
                b.vx *= 2;
            }
        } else if (takeEnemyHit()) {
            bool left = player.x < b.x;
            int speed = p.state == Pumpkin::Turning ? 0x800 : std::abs(b.vx);
            b.vx = left ? -speed : speed;
            p.yaw = gKabochanAngleYTable[left];
            p.state = Pumpkin::Walking;
        }
    }
    spawnPumpkins(view);
}

// WTurntable::AdvanceRotateNodesAndFlip winds the arm for four
// updates, holds two, then rotates by 0x200 per update. The empty
// return skips the wind-up and restores the level cup.
unsigned Stage::Turntable::tilt() const {
    if (phase <= 4) {
        return phase;
    }
    if (phase <= release + 1) {
        return 4;
    }
    return phase == release + 2 ? 2 : 0;
}
int Stage::Turntable::yaw() const {
    int ticks = std::clamp(int(phase) - int(windup), 0, int(flip));
    ticks -= std::max(0, int(phase) - int(release) - 3);
    return ticks * 0x200;
}
// The base's 89 degree rotation cancels the arm's rest angle.
// Transform node 3's (-16,10) joint offset after the 56-pixel arm.
int Stage::Turntable::reach() const {
    int c = turnAt(tilt() * 0x100 - 0xb0)[0];
    return int((std::int64_t(-56 * c - 16 * unit) * turnAt(yaw())[0]) >> 12);
}
int Stage::Turntable::rise() const {
    return 10 * unit - 56 * turnAt(tilt() * 0x100 - 0xb0)[1];
}

bool Stage::rideTurntable(Controls input) {
    for (size_t i = 0; i < turntables.size(); ++i) {
        auto &table = turntables[i];
        if (!table.phase) {
            continue;
        }
        auto at = course->turntables[i];
        if (ridingTable != i + 1) {
            if (table.phase == Turntable::release + 1 && player.grounded &&
                std::abs(player.x - at.x * unit - table.reach()) < 18 * unit &&
                std::abs(player.y - at.y * unit + table.rise()) < 2 * unit) {
                continue;
            }
            if (++table.phase >= Turntable::release + 3 + Turntable::flip) {
                table.phase = 0;
            }
            continue;
        }
        held = input.jump;
        runHeld = input.run;
        player.x = at.x * unit + table.reach();
        player.y = at.y * unit - table.rise();
        player.vx = 0;
        player.vy = 2 * unit;
        player.grounded = true;
        groundTimer = 4;
        // Keep the walking look-ahead through the flip. The cup moves
        // at most four pixels per tick. Ease over the initial offset
        // from landing near the edge instead of snapping to its centre.
        int target = (player.x + cameraLead - 128 * unit) >> 12;
        cameraX += std::clamp(target - cameraX, -4, 4);
        cameraY = std::clamp(cameraY, player.row() - course->walking.lower, player.row() - course->walking.upper);
        if (table.phase++ == Turntable::release) {
            ridingTable = 0;
            facing = -facing;
        }
        return true;
    }
    return false;
}

void Stage::landOnTurntable(const Body &before) {
    if (player.vy < 0) {
        return;
    }
    for (size_t i = 0; i < turntables.size(); ++i) {
        auto &table = turntables[i];
        if (table.phase && table.phase != Turntable::release + 1) {
            continue;
        }
        auto at = course->turntables[i];
        int y = at.y * unit - table.rise();
        if (before.y > y || player.y < y || std::abs(player.x - at.x * unit - table.reach()) >= 18 * unit) {
            continue;
        }
        player.y = y;
        player.vy = 2 * unit;
        player.grounded = true;
        groundTimer = 4;
        if (!table.phase) {
            ridingTable = i + 1;
            table.phase = 1;
            player.vx = 0;
        }
        break;
    }
}

// BalloonTeresa::UpdateApproachInsideRect. The five zone rectangles
// are resolved once at load time. A ghost outside the player's zone
// waits at its current size until the player returns.
void Stage::advanceBalloons() {
    const auto &box = playerRect(form);
    for (size_t i = 0; i < balloons.size(); ++i) {
        auto &b = balloons[i];
        if (b.defeated) {
            continue;
        }
        const auto &a = course->balloons[i];
        auto &p = b.body;
        if (!b.facing) {
            p = {a.origin.x * unit, a.origin.y * unit};
            b.facing = player.x < p.x ? -1 : 1;
            b.yaw = b.facing * 0x2000;
        }
        int offset = int((std::int64_t(course->balloonHeights[b.pose()]) * b.scale + 0x800) >> 12) - 6 * unit;
        auto last = b.scale;
        int sign = player.column() < p.column() ? -1 : 1;
        if (player.column() < a.left || player.column() >= a.right || player.row() < a.top ||
            player.row() >= a.bottom) {
            p.vx = p.vy = 0;
        } else if (sign != facing || !((player.x - p.x) >> 12)) {
            p.vx = p.vy = 0;
            b.scale = std::min(0x3000, b.scale + 0x10);
        } else {
            b.facing = sign;
            b.scale = std::max(0xc00, b.scale - 0x40);
            int limit = p.vy ? 0xc00 : 0x1000;
            p.vx = sign * (p.vx * sign <= limit ? p.vx * sign + 0xc0 : limit);
            int dy = player.y - (!largeBody(form) ? 0 : 8 * unit) - p.y;
            p.vy = std::abs(dy) < 4 * unit ? 0 : std::clamp(p.vy + (dy > 0 ? 0x40 : -0x40), -0x800, 0x800);
            p.x = std::clamp(p.x + p.vx, a.left * unit, a.right * unit);
            p.y = std::clamp(p.y + p.vy, a.top * unit, a.bottom * unit);
        }
        b.yaw += std::clamp(b.facing * 0x2000 - b.yaw, -0x400, 0x400);
        unsigned clip = last == b.scale || b.scale == 0xc00 || b.scale == 0x3000 ? 0 : b.scale > last ? 2 : 1;
        b.frame = clip == b.clip ? (b.frame + 1) % (2 * Course::Balloon::lengths[clip]) : 0;
        b.clip = clip;
        int dx = player.x - p.x, dy = player.y - box.y - p.y + offset;
        int radius = 18 * b.scale + (box.halfWidth + box.halfHeight) / 2;
        if (std::abs(dx) <= radius && std::abs(dy) <= radius &&
            std::int64_t(dx) * dx + std::int64_t(dy) * dy <= std::int64_t(radius) * radius) {
            if (star) {
                advanceChain(starChainCount);
                b.defeated = true;
            } else {
                takeEnemyHit();
            }
        }
    }
}

void Stage::spawnBoos(Course::ViewOrigin view) {
    for (size_t i = 0; i < course->boos.size(); ++i) {
        auto at = course->boos[i];
        auto &boo = boos[i];
        if (boo.state == Boo::Dormant && at.x > view.x - 56 && at.x <= view.x + 312 && at.y > view.y - 32 &&
            at.y <= view.y + 248) {
            wakeBoo(boo, at.x * unit, at.y * unit);
        }
    }
}

void Stage::advanceBoos(Course::ViewOrigin view, bool contact) {
    const auto &box = playerRect(form);
    int radius = 9 * unit + (box.halfWidth + box.halfHeight) / 2;
    for (auto &boo : boos) {
        if (boo.state == Boo::Emerging) {
            // A block creates its actor after the last movement pass.
            boo.state = Boo::Active;
            continue;
        }
        if (boo.state != Boo::Active) {
            continue;
        }
        boo.advance(player, facing, (!largeBody(form) ? 8 : 16) * unit);
        int x = boo.body.x - view.x * unit, y = boo.body.y - view.y * unit;
        if (x < -88 * unit || x > 344 * unit || y < -264 * unit || y > 456 * unit) {
            boo.state = Boo::Dormant;
            continue;
        }
        int dx = player.x - boo.body.x, dy = player.y - box.y - boo.drawY();
        if (!contact || std::abs(dx) > radius || std::abs(dy) > radius ||
            std::int64_t(dx) * dx + std::int64_t(dy) * dy > std::int64_t(radius) * radius) {
            continue;
        }
        if (star) {
            advanceChain(starChainCount);
            boo.state = Boo::Defeated;
        } else {
            takeEnemyHit();
        }
    }
    spawnBoos(view);
}

void Stage::spawnBloopers(Course::ViewOrigin view) {
    // A returning camera can uncover a retired placement from either
    // side. Keep a cursor on the first nearby column. Deep placements
    // wait independently and a defeated enemy stays defeated.
    const auto &records = course->bloopers;
    while (firstBlooper && records[firstBlooper - 1].x > view.x - 72) {
        --firstBlooper;
    }
    while (firstBlooper < records.size() && records[firstBlooper].x <= view.x - 72) {
        ++firstBlooper;
    }
    for (size_t i = firstBlooper; i < records.size() && records[i].x <= view.x + 328; ++i) {
        const auto &at = records[i];
        if (!spawnedBloopers[i] && at.y <= view.y + 248) {
            auto &b = bloopers.emplace_back();
            b.body = {at.x * unit, at.y * unit};
            b.source = std::uint16_t(i);
            spawnedBloopers[i] = 1;
        }
    }
}

// ov025/gesso.cpp, AdvanceSink and AdvanceRise. Positive Y is down
// here. The ascent reverses its acceleration at full speed, then
// changes animation once its upward velocity has decayed to zero.
void Stage::moveBlooper(Blooper &b) {
    constexpr int radius = 8 * unit, acceleration = 0x200, peak = 0x2400, fall = 0x800;
    auto &p = b.body;
    b.scaleY += (ticks & 32) ? 32 : -32;
    p.vx += std::clamp(b.targetX - p.vx, -acceleration, acceleration);
    int targetY = b.targetX ? -peak : fall;
    p.vy += std::clamp(targetY - p.vy, -acceleration, acceleration);
    p.x += p.vx;
    p.y += p.vy;
    // AdvanceSink checks only the floor. AdvanceRise checks the
    // underside instead, even during its initial downward drift.
    bool landed = b.motion != Blooper::Rise && (flags(p.x, p.y + radius) & solid);
    if (landed) {
        p.y = ((p.y + radius) & -tileSize) - radius;
        if (!p.grounded && b.motion == Blooper::Sink) {
            b.motion = Blooper::Rest;
            b.halfFrame = 0;
        }
    } else if (b.motion == Blooper::Rise && (flags(p.x, p.y - radius + unit) & solid)) {
        p.y = ((p.y - radius + unit) & -tileSize) + tileSize + radius - unit;
    }
    p.grounded = landed;
    if (p.vx) {
        int reach = p.vx > 0 ? radius - unit : -radius;
        int edge = p.x + reach;
        if (flags(edge, p.y) & solid) {
            p.x = (edge & -tileSize) + (p.vx > 0 ? -1 : tileSize) - reach;
        }
    }
    if (b.motion == Blooper::Rise) {
        if (!b.targetX && p.vy >= 0) {
            b.motion = Blooper::Sink;
            b.sinkTimer = 18;
            b.riseTimer = 32;
            b.halfFrame = 0;
            return;
        }
        if (p.vy == -peak) {
            b.targetX = 0;
        }
    } else if (!p.vx && p.vy == fall) {
        if (b.sinkTimer) {
            --b.sinkTimer;
        } else {
            if (!landed) {
                b.riseTimer = 32;
            } else if (b.riseTimer) {
                --b.riseTimer;
            }
            // Approximate the raised player joint from the body. The
            // simulation stays independent of the rendered player pose.
            int distance = player.y - p.y;
            // GetSlotPlayerNodePosRaised adds eight pixels to the
            // head joint. AdvanceSink compares another 16 above it.
            // Wading lowers the small player's joint from its idle
            // height. Swimming lowers it further.
            int head = 16 * unit;
            if (!largeBody(form)) {
                head =
                    swimming ? 9 * unit + (player.vy > 0 ? 5 : 1) * unit / 8 : 10 * unit + (player.vx ? 0 : unit / 2);
            }
            if (distance < head + 24 * unit || (!b.riseTimer && std::abs(distance) < 48 * unit)) {
                // Gesso::AdvanceRise samples facing at the start of each
                // ascent. Only the tracking variant draws a random third turn.
                bool left = facing < 0;
                if (!course->bloopers[b.source].followFacing) {
                    left = player.x < p.x;
                    if (++b.rises == 3) {
                        b.rises = 0;
                        left = underwaterRandom.choose(2);
                    }
                }
                b.targetX = left ? -peak : peak;
                b.motion = Blooper::Rise;
                b.halfFrame = 0;
                return;
            }
        }
    }
    if (b.halfFrame + 1u < 2 * Blooper::frames[b.motion]) {
        ++b.halfFrame;
    }
}

void Stage::advanceBloopers(Course::ViewOrigin view) {
    int left = view.x;
    auto box = playerRect(form);
    if (swimming) {
        box.y = box.halfHeight = crouchHalfHeight(form);
    }
    constexpr int radius = 8 * unit;
    advanceAndErase(bloopers, [&](Blooper &b) {
        auto &p = b.body;
        int offset = p.column() - left;
        if (offset < -96 || offset > 352) {
            int spawn = course->bloopers[b.source].x - left;
            if (spawn > -72 && spawn <= 328) {
                return false;
            }
            spawnedBloopers[b.source] = 0;
            return true;
        }
        moveBlooper(b);
        if (!shots.empty()) {
            auto shot = std::ranges::find_if(shots, [&](const Body &s) {
                return std::abs(s.x - p.x) < 11 * unit && std::abs(s.y - 4 * unit - p.y) < 11 * unit;
            });
            if (shot != shots.end()) {
                shots.erase(shot);
                return true;
            }
        }
        if (std::abs(player.x - p.x) >= radius + box.halfWidth ||
            std::abs(player.y - box.y - p.y) >= radius + box.halfHeight) {
            return false;
        }
        if (star) {
            advanceChain(starChainCount);
            return true;
        }
        hitHazard();
        return false;
    });
    spawnBloopers(view);
}

// Both sizes use the same fixed-point chase, with different release
// distances. Keep facing through the turn, even on an overshoot.
void Fish::pursue(unsigned ticks, const Body &player) {
    int dir = left ? -1 : 1;
    int dx = player.x - body.x, dy = player.y - body.y;
    int near = large ? 0 : 13 * unit;
    if (phase == Homing) {
        int target = ComputeAngleFromComponents(dx, left ? dy : -dy) + dir * -0x4000;
        angle = std::int16_t(angle + std::clamp<int>(std::int16_t(target - angle), -0x100, 0x100));
        auto [x, y] = swimDirection(dx, dy);
        body.vx = scaled(x, 0xc00);
        body.vy = -scaled(-y, 0xc00);
        body.x += body.vx;
        body.y += body.vy;
        dx = player.x - body.x;
        if (std::abs(dx) < 2 * unit && std::abs(player.y - body.y) < 2 * unit) {
            delay = 8;
        }
        if (delay || (left ? -dx < near : dx <= near) || (large && (left ? -dx >= 96 * unit : dx > 96 * unit))) {
            phase = Turning;
            body.vx = dir * 0x800;
            body.vy = 0;
            rising = false;
            age = 0;
        }
    } else {
        if (delay) {
            --delay;
        }
        if (phase == Turning) {
            angle -= std::clamp(angle, -0x100, 0x100);
            if (!angle) {
                phase = Cruise;
            }
        }
        if (!delay && dir * dx >= near && dir * dx <= 104 * unit && std::abs(dy) <= 96 * unit) {
            phase = Homing;
            age = 0;
        }
        bob(ticks);
        body.x += body.vx;
    }
    age += phase == Homing ? 4 : 1;
}

void Stage::advanceChaseSchools(int left, int top) {
    for (size_t i = 0; i < chaseSchools.size(); ++i) {
        auto &s = chaseSchools[i];
        auto &zone = course->chaseZones[i];
        auto spawn = [&](bool pair) {
            int column = underwaterRandom.choose(4), row = underwaterRandom.choose(9);
            // The only multi-child run is a pair. Pick the preceding
            // free column and row on a repeat, with wraparound.
            if (s.pending) {
                if (column == s.lastColumn) {
                    column = (column + 3) % 4;
                }
                if (row == s.lastRow) {
                    row = (row + 8) % 9;
                }
            }
            // The third pick and speed bit are consumed even though
            // variant seven resets its bob kind and horizontal speed.
            underwaterRandom.advance();
            if (pair) {
                underwaterRandom.advance();
            }
            auto &f = fish.emplace_back();
            f.phase = Fish::Cruise;
            f.left = facing > 0;
            int x = left + (f.left ? 264 + column * 16 : -16 - column * 16);
            f.body = {x * unit, (top + 32 + row * 16) * unit, f.left ? -0x800 : 0x800};
            s.lastColumn = column;
            s.lastRow = row;
            s.pending = pair;
            if (!pair) {
                ++s.runs;
            }
        };
        if (s.pending) {
            if (s.delay) {
                --s.delay;
            } else {
                spawn(false);
            }
        }
        int travel = player.x - s.previousX;
        s.previousX = player.x;
        if (travel < 0) {
            continue;
        }
        bool inside = player.x >= zone.left * unit && player.x <= zone.right * unit && player.y >= zone.top * unit &&
                      player.y <= zone.bottom * unit;
        if (inside) {
            s.travel += travel;
        }
        if (--s.timer && s.travel <= 128 * unit) {
            continue;
        }
        s.timer = 320 + ((underwaterRandom.advance() >> 16) & 63);
        s.travel = 0;
        if (inside) {
            static constexpr unsigned delays[]{56, 24, 40, 8};
            s.delay = delays[underwaterRandom.choose(4)];
            s.pending = false;
            spawn((s.runs & 7) == 5);
        }
    }
}

void Stage::spawnFish(int left) {
    auto &records = course->fish;
    while (nextFish < records.size() && records[nextFish].x <= left + swimSpawnAhead) {
        auto at = records[nextFish++];
        bool ahead = at.x * unit > player.x;
        if (at.x >= left - 56 && (ahead || !at.large || at.chase)) {
            fish.push_back({{at.x * unit, at.y * unit, ahead ? -at.speed : at.speed, 0}, 0, 0, at.large});
            if (at.chase) {
                fish.back().phase = Fish::Cruise;
                fish.back().left = ahead;
            }
        }
    }
}

void Stage::advanceSchools(int left, int top) {
    for (unsigned i = 0; i < fishSchools.size(); ++i) {
        const auto &zone = course->fishZones[i];
        if (player.x < zone.left * unit || player.x > zone.right * unit || player.y < zone.top * unit ||
            player.y > zone.bottom * unit) {
            continue;
        }
        auto &school = fishSchools[i];
        if (--school.timer) {
            continue;
        }
        school.timer = 31;
        // Check ownership only at a spawn attempt. Despawns, fireballs
        // and star hits all return their slot by removing the child.
        unsigned id = i + 1;
        if (std::ranges::count(fish, id, &Fish::school) >= Course::fishPerZone) {
            continue;
        }
        bool slow = player.vx > -0x800 && underwaterRandom.choose(2);
        unsigned row = underwaterRandom.choose(8);
        if (row == school.previousRow) {
            row = (row + 2) & 7;
        }
        school.previousRow = row;
        auto &child = fish.emplace_back();
        child.school = id;
        child.body = {(left + 264) * unit, (top + 32 + int(row) * 16) * unit, slow ? -0x400 : -0x800};
    }
}

void SurfaceFish::aim(int step) {
    const int pitch = ComputeAngleFromComponents(body.vy, std::abs(body.vx));
    angle += std::clamp<int>(std::int16_t(pitch - angle), -step, step);
}

void Stage::advanceFish(int left, int top) {
    auto box = playerRect(form);
    if (swimming) {
        box.y = box.halfHeight = crouchHalfHeight(form);
    }
    // Large fish have the widest reach. Reject on X before testing
    // either shape, unless a projectile can still hit this fish.
    int largeRange = 22 * unit + (box.halfWidth + box.halfHeight) / 2;
    advanceAndErase(fish, [&](Fish &f) {
        auto &b = f.body;
        int offset = b.column() - left;
        if (f.school && (b.x < (left - 96) * unit || b.x > (left + 352) * unit)) {
            return true;
        }
        if (offset < -160 || offset > 416) {
            return true;
        }
        // Keep recently passed fish available for backtracking but
        // stop animating and probing them outside their update bounds.
        if (offset < -(f.large ? 113 : 97)) {
            return false;
        }
        f.advance(ticks, player);
        if (roomRules.funnels && !f.large && f.phase != Fish::Homing) {
            for (auto &w : activeWhirlpools()) {
                if (w.active() && std::abs(w.at.x * unit - b.x) < 88 * unit &&
                    std::abs((w.at.y - 80) * unit - b.y + 2 * unit) < 150 * unit) {
                    f.age += 3;
                    break;
                }
            }
        }
        int dx = std::abs(player.x - b.x);
        if (dx > largeRange && shots.empty()) {
            return false;
        }
        int radius = (f.large ? 22 : 8) * unit;
        int y = b.y - (f.large ? 0 : 2 * unit);
        if (!shots.empty()) {
            auto shot = std::ranges::find_if(shots, [&](const Body &s) {
                return std::abs(s.x - b.x) < radius + 3 * unit && std::abs(s.y - 4 * unit - y) < radius + 3 * unit;
            });
            if (shot != shots.end()) {
                shots.erase(shot);
                return true;
            }
        }
        int dy = std::abs(player.y - box.y - y);
        if (f.large) {
            // IsCenterDistanceWithinSizes averages each collider's half
            // extents. Reject distant fish before squaring, with no sqrt.
            if (dx > largeRange || dy > largeRange ||
                std::int64_t(dx) * dx + std::int64_t(dy) * dy > std::int64_t(largeRange) * largeRange) {
                return false;
            }
        } else if (dx >= radius + box.halfWidth || dy >= box.halfHeight + 6 * unit) {
            return false;
        }
        if (star) {
            advanceChain(starChainCount);
            return true;
        }
        hitHazard();
        return false;
    });
    spawnFish(left);
    if (!fishSchools.empty()) {
        advanceSchools(left, top);
    }
    if (!chaseSchools.empty()) {
        advanceChaseSchools(left, top);
    }
}

void Stage::spawn(Course::ViewOrigin view) {
    auto walker = [&](const auto &p) {
        if (p.x >= course->left && p.x < course->left + course->width && p.y >= course->top &&
            p.y <= course->top + course->height) {
            auto &enemy = enemies.emplace_back(p.x * unit, p.y * unit, gVelocityXByDirection[player.x < p.x * unit]);
            enemy.origin = unsigned(&p - course->walkers.data());
            enemy.winged = p.winged;
        }
    };
    // The opening course checks both edges of the previous view.
    // The fallback follow camera uses the player's approach from the left.
    // Both shafts span one screen horizontally. Its spawn cursors
    // advance up the shaft as the top of the camera reaches each row.
    bool climb = course->volcanoShaft() || course->shiftingShaft();
    if (climb) {
        nextClimbY = std::numeric_limits<int>::min();
    }
    int left = roomRules.opening ? view.x - 56 : player.column() - 208;
    while (firstWalker && course->walkers[firstWalker - 1].x >= left) {
        walker(course->walkers[--firstWalker]);
    }
    // With a known left margin the reverse cursor can be checked
    // independently. Otherwise a spawn behind us depends on the player.
    nextActorX = firstWalker && !roomRules.opening ? std::numeric_limits<int>::min() : std::numeric_limits<int>::max();
    // Actors created after the walk pass include the 56-pixel boundary.
    int walkerReach = 256 + (roomRules.deferredSpawn ? 56 : (roomRules.dune ? 56 : 64) - 1);
    while (next < course->walkers.size()) {
        auto &at = course->walkers[next];
        if (climb && at.y < view.y - 64) {
            nextClimbY = at.y + 64;
            break;
        }
        if (climb && at.y > view.y + 256) {
            ++next;
            continue;
        }
        int edge = at.x - walkerReach + (at.winged ? 2 : 0);
        if (view.x < edge) {
            nextActorX = std::min(nextActorX, edge);
            break;
        }
        walker(at);
        ++next;
    }
    // Activate when the inner edge of the spawn reaches the view margin.
    while (nextKoopa < course->koopas.size()) {
        const auto &p = course->koopas[nextKoopa];
        // In the dunes the red ledge patrols enter the active list
        // one tile closer to the viewport than the flying patrols.
        int margin = (roomRules.dune && p.red && !p.winged) ? 48 : 64;
        if (climb && p.y < view.y - 64) {
            nextClimbY = std::max(nextClimbY, p.y + 64);
            break;
        }
        if (climb && p.y > view.y + 256) {
            ++nextKoopa;
            continue;
        }
        if (p.buzzy && p.y < view.y - 64) {
            nextActorX = std::numeric_limits<int>::min();
            break;
        }
        if (course->slideChute) {
            // The vertical passage orders Koopas by row instead.
            if (p.y >= view.y + 192 + 62) {
                nextActorX = std::numeric_limits<int>::min();
                break;
            }
        } else {
            int reach = roomRules.deferredSpawn ? 56 : margin + (p.winged ? wingWidth / unit : 4);
            int edge = p.x - 256 - reach;
            if (view.x < edge) {
                nextActorX = std::min(nextActorX, edge);
                break;
            }
        }
        ++nextKoopa;
        if (p.x >= view.x - 64) {
            bool left = player.x < p.x * unit;
            if (p.buzzy) {
                // Met::AdvanceUpsideDownUntilRecovered shares the 511
                // tick countdown, gravity and kick rules of a resting shell.
                using Spawn = Course::KoopaSpawn;
                int direction = left ? -1 : 1;
                auto phase = p.buzzy == Spawn::Shell     ? Koopa::Phase::Rest
                             : p.buzzy == Spawn::Ceiling ? Koopa::Phase::Ceiling
                                                         : Koopa::Phase::Walk;
                int speed = p.buzzy == Spawn::Shell ? 0 : direction * 0x800;
                koopas.push_back({{p.x * unit, p.y * unit, speed}, false, direction, phase});
                koopas.back().buzzy = true;
                continue;
            }
            using Spawn = Course::KoopaSpawn;
            if (!p.vertical && p.direction != Spawn::Nearest) {
                left = p.direction == Spawn::LeftOrDown;
            }
            if (p.horizontal || p.vertical) {
                int direction = left ? -1 : 1;
                auto phase = p.horizontal ? Koopa::Phase::Horizontal : Koopa::Phase::Vertical;
                koopas.push_back({{p.x * unit, p.y * unit}, p.red, direction, phase});
                // Direction 1 means up on the vertical axis. Facing
                // still follows the player horizontally in that mode.
                bool down = p.direction == Spawn::Nearest ? player.y > p.y * unit : p.direction == Spawn::LeftOrDown;
                koopas.back().startFlight(p.horizontal ? direction : (down ? 1 : -1), p.accelerate);
                continue;
            }
            int vx = p.winged ? gJumpVelocityXByDirection[left] : gGroundVelocityXByDirection[left];
            koopas.push_back({{p.x * unit, p.y * unit, vx},
                              p.red,
                              left ? -1 : 1,
                              p.winged ? Koopa::Phase::Hop : Koopa::Phase::Walk});
        }
    }
}
static unsigned cellFlags(const Course &room, int column, int row, unsigned id) {
    // The original GoalFlag supplies a separate 32 x 16 solid base.
    if ((id == 0x37 || id == 0x38) && room.goal) {
        auto &pole = *room.goal;
        if (std::abs(column * 16 + 8 - pole.x) < 16 && row * 16 == pole.y + 16) {
            return solid;
        }
    }
    return id < 0x600 ? room.terrain.flags[id] : 0;
}
int Stage::beltSpeed(const Body &body) const {
    if (!body.grounded) {
        return 0;
    }
    auto floor = flags(body.x, body.y);
    switch (floor & 0xf000) {
        case 0x4000:
            return beltLeft[floor & 1];
        case 0x5000:
            return beltRight[floor & 1];
        default:
            return 0;
    }
}

int Stage::height() const {
    if (crouched) {
        return squatBounds(form)[1].mThirdValues[0];
    }
    return standingBounds(form)[1].mThirdValues[0];
}
unsigned Stage::flags(int x, int y) const {
    x &= course->wrapMask;
    if (unsigned(x) >= 512 * tileSize || unsigned(y) >= 256 * tileSize) {
        return 0;
    }
    // The cartridge uses tile zero for empty space. Check its flags
    // before bypassing the goal and quadrant rules for custom tilesets.
    auto id = course->terrain.cells[y >> 16][x >> 16];
    if (!id && !course->terrain.flags[0]) {
        return 0;
    }
    auto info = cellFlags(*course, x >> 16, y >> 16, id);
    // GetTileBitsAtWrappedPos numbers the four 8 px
    // quadrants from top left. Retain the seam even on an empty side.
    // Outside Mini passages, keep the existing vertical split probes.
    if ((info & ~15u) == halfTile &&
        (course->miniMaze || info == (halfTile | 5) || info == (halfTile | 10))) {
        unsigned quadrant = ((x >> 15) & 1) | ((y >> 14) & 2);
        return halfTile | ((info & (1u << quadrant)) ? 0x10000u : 0u);
    }
    return info;
}
void Stage::replace(int x, int y, std::uint16_t value) {
    x &= course->wrapMask;
    int column = x >> 16, row = y >> 16;
    changes.push_back({course, column, row, course->terrain.cells[row][column]});
    course->storeTile(column, row, value);
    dirty.push_back({column, row});
}

// LineRider tests the head and feet at eight-pixel intervals along
// the old line. Project onto that segment before changing its length.
bool Stage::Pendulum::attach(const Body &p, int centre) {
    if (std::abs(p.x - points[0].x) > total + 4 * unit) {
        return false;
    }
    unsigned segment = 0;
    int passed = 0;
    for (int distance = 4 * unit; distance <= total - 4 * unit; distance += 8 * unit) {
        int angle = angles[segment];
        while (segment < 2 && distance - passed >= lengths[segment]) {
            passed += lengths[segment++];
            angle += angles[segment];
        }
        auto [c, s] = turnAt(angle);
        int x = points[segment].x - p.x, y = p.y - points[segment].y;
        int gap = y - scaled(distance - passed, c);
        if (std::abs(x + scaled(distance - passed, s)) > 4 * unit ||
            (std::abs(gap) > 4 * unit && std::abs(gap - 2 * centre) > 4 * unit)) {
            continue;
        }
        auto [rc, rs] = turnAt(-angle);
        int depth = passed + scaled(x, rs) + scaled(y + centre, rc) - centre;
        if (depth < 2 * centre || depth > total + centre) {
            continue;
        }
        grip = depth;
        heldTicks = 0;
        if (amplitude <= 0x2000) {
            int impulse = scaled(scaled(p.vx, turnAt(angles[0])[0]), 0x500);
            int half = scaled(impulse, 0x2000 - amplitude) >> 1;
            amplitude = std::abs(angles[0]) + std::abs(half);
            phase = ComputeAngleFromSineRatio(angles[0], amplitude);
            if (half < 0) {
                phase = 0x8000 - phase;
            }
        }
        return true;
    }
    return false;
}

// Use the same signed gain rounding and 32-entry history as the game.
void Stage::Pendulum::swing(int direction) {
    int target = std::clamp(grip + 4 * unit, 32 * unit, total);
    ApproachTargetValueByFraction(&lengths[0], target, 0x100, 0x8000, 16);
    lengths[1] = (total - lengths[0]) / 2;
    lengths[2] = total - lengths[0] - lengths[1];
    phase += step;
    bool opposed = (std::int16_t(phase + 0x4000) ^ direction) < 0;
    int gain = direction == 0 ? decay : opposed ? opposedPush : push;
    amplitude += ((unit - turnAt(phase & 0x7fff)[1]) * gain) >> 12;
    if (amplitude < 0x400 && direction) {
        phase += step + step / 2;
    }
    amplitude = std::clamp(amplitude, 0x400, 0x3c00);
    history[cursor] = (turnAt(phase)[1] * amplitude) >> 12;
    angles = {history[cursor], history[(cursor - 11) & 31], history[(cursor - 23) & 31]};
    cursor = (cursor + 1) & 31;
    for (unsigned i = 0; i < 3; ++i) {
        auto [c, s] = turnAt(angles[i]);
        points[i + 1] = {points[i].x + scaled(lengths[i], s), points[i].y + scaled(lengths[i], c)};
    }
}

void Stage::advancePendulum(int viewX, const Body &before, Controls input) {
    auto advance = [&](Pendulum &line, const Course::Pendulum &anchor) {
        if (line.active && !line.grip && line.points[0].x != anchor.x * unit) {
            line = {};
        }
        if (!line.grip && (viewX < anchor.x - 432 || viewX > anchor.x + 256)) {
            if (line.active) {
                line = {};
            }
            return;
        }
        if (!line.active) {
            line.active = true;
            // PendulumChain derives the period and fixed-point gains from
            // the number of links. Negative gains round toward minus infinity.
            int count = anchor.units;
            line.total = count * tileSize;
            line.step = 0x200 - (count - 4) * 32;
            line.push = 1024 / count;
            line.opposedPush = -(1024 + count - 1) / count;
            line.decay = -(512 + count - 1) / count;
            line.lengths[0] = 32 * unit;
            line.lengths[1] = line.lengths[2] = (line.total - line.lengths[0]) / 2;
            line.points[0] = {anchor.x * unit, anchor.y * unit};
            for (unsigned i = 0; i < 3; ++i) {
                line.points[i + 1] = {line.points[i].x, line.points[i].y + line.lengths[i]};
            }
            return;
        } else if (line.cooldown) {
            --line.cooldown;
        } else if (!pendulum.grip && !player.grounded && pound.phase == GroundPound::Phase::None &&
                   line.attach(player, powerRecord(form).mHeight / 2)) {
            line.viewX = before.x;
            line.viewY = before.y;
            line.following = true;
            player.vx = player.vy = 0;
            jumping = false;
            forcedRise = jumpChain = groundTimer = 0;
        }
        // Select the grip on the old split, then carry it on the new line.
        int distance = line.grip;
        unsigned segment = 0;
        while (segment < 2 && distance > line.lengths[segment]) {
            distance -= line.lengths[segment++];
        }
        line.swing(line.grip ? input.direction : 0);
        if (line.grip) {
            while (segment && !line.lengths[segment]) {
                --segment;
                distance = line.grip;
            }
            ++line.heldTicks;
            line.riderAngle = line.angles[segment];
            auto [c, s] = turnAt(line.riderAngle);
            player.x = line.points[segment].x + scaled(distance, s);
            player.y = line.points[segment].y + scaled(distance, c);
            line.dx = player.x - before.x;
        }
        if (line.following) {
            int x = ApproachTargetValueByFraction(&line.viewX, player.x, 0x800, 0x8000, 0x2000);
            int y = ApproachTargetValueByFraction(&line.viewY, player.y, 0x800, 0x8000, 0x2000);
            line.following = x || y;
        }
    };
    if (!vines.empty()) {
        for (unsigned i = 0; i < vines.size(); ++i) {
            auto &line = i == riderVine ? pendulum : vines[i];
            advance(line, course->vines[i]);
            if (line.grip && i != riderVine) {
                // Switch slots only on a new grab. Each line still
                // advances exactly once in cartridge order.
                vines[riderVine] = pendulum;
                pendulum = line;
                line = {};
                riderVine = i;
            }
        }
        return;
    }
    auto anchor = *course->pendulum;
    // The two activation windows in 8-Castle are disjoint. Reuse the
    // same three segments even when the player doubles back.
    if (course->rails && course->rails->second.units && viewX >= course->rails->second.x - 432) {
        anchor = course->rails->second;
    }
    advance(pendulum, anchor);
}

// AdvanceWallWalk and AdvanceHang share the scaled speed target. A jump
// from a ledge keeps that cap in flight (mFixedJumpFlag).
void Stage::moveOnLedge(Controls input, bool pressed) {
    auto &p = player;
    auto &phase = ledge.phase;
    auto &frame = ledge.frame;
    if (phase == Ledge::Walk && input.vertical > 0) {
        ledge = {Ledge::Lower};
    } else if (phase == Ledge::Walk && pressed) {
        ledge = {Ledge::Jump};
        p.vy = -0x3008;
        jumping = true;
        landing = -1;
        jumpChain = jumpStage = 0;
    } else if (phase == Ledge::Hang && input.vertical < 0) {
        ledge = {Ledge::Up};
    } else if (phase == Ledge::Lower || phase == Ledge::Catch || phase == Ledge::Up) {
        // Jump_hang transfers after frame 9. Hang_up plays at 3x.
        if (++frame == (phase == Ledge::Catch ? 10u : 12u)) {
            ledge = {phase == Ledge::Up ? Ledge::Walk : Ledge::Hang};
        }
    } else if (phase != Ledge::Jump) {
        // gWallAnimationSpeeds and gHangAnimationSpeeds, 30-frame cycle.
        int speed = std::abs(p.vx) >> 8;
        frame = speed ? (frame + std::max(8, speed + 2)) % (30 * 8) : 0;
    }
    int limit = input.run ? 0x1400 : unit;
    p.vx = std::clamp(accelerate(p.vx, input, phase != Ledge::Jump, flat), -limit, limit);
    if (input.direction) {
        facing = input.direction;
    }
    p.vy = phase == Ledge::Jump ? gravity(form, p.vy, input.jump) : 2 * unit;
}

Course::HangTracks::Point Stage::hangOffset() const {
    const auto &tracks = *course->hangTracks;
    auto t = ledge.frame;
    auto offset = ledge.phase == Ledge::Catch   ? tracks.grab[t]
                  : ledge.phase == Ledge::Up    ? tracks.up[t]
                  : ledge.phase == Ledge::Lower ? tracks.lower[t]
                                                : (player.vx < 0   ? tracks.left
                                                   : player.vx > 0 ? tracks.right
                                                                   : tracks.wait)[t / 8];
    int scale = form == Form::Mini ? 0xa00 : form == Form::Small ? 0x1200 : 0x2000;
    return {scaled(offset.x, scale), scaled(offset.y, scale)};
}

void Stage::landOnLedge(const Body &before) {
    auto &p = player;
    if (!p.grounded) {
        if (ledge.attached()) {
            ledge = {};
        }
        return;
    }
    // TileContact tests bit 10 for one-way support and SlotPlayer
    // tests the surface kind in bits 12..15. Edge caps retain both.
    if ((flags(p.x, p.y) & 0xf400) != 0x9400) {
        ledge = {};
    } else if (!ledge.attached()) {
        // TryLandFromFall catches the edge unless this was the short
        // fixed jump. Walking in from solid ground stays upright.
        ledge = {before.grounded || ledge.phase == Ledge::Jump ? Ledge::Walk : Ledge::Catch};
        p.vx = std::clamp(p.vx, -0x1400, 0x1400);
        skidding = false;
        turnTicks = turned = 0;
    } else if (ledge.phase == Ledge::Hang && before.vx && !p.vx) {
        ledge = {Ledge::Up};
    }
}

// The base of a KillerCannon is one pixel inside the supporting tile.
// Its top and side contacts inhibit firing while the player is touching it.
int Stage::touchBatteries(const Body &before) {
    auto &p = player;
    for (unsigned i : activeBatteries) {
        const auto &mount = course->batteries[i];
        int dx = p.x - mount.x * unit, top = mount.top() * unit;
        int reach = mount.magnum ? 40 : 16;
        if (dx < -reach * unit || dx > (reach + 1) * unit || p.y < top || p.y - height() >= mount.base * unit) {
            continue;
        }
        if (before.y <= top && p.vy >= 0 && dx >= (4 - reach) * unit && dx < (reach - 3) * unit) {
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = true;
            groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
            startFall = false;
        } else if (p.y - 4 * unit >= top && p.y - 4 * unit < mount.base * unit &&
                   std::abs(before.x - mount.x * unit) >= reach * unit) {
            int side = dx < 0 ? 1 : -1;
            p.x = (mount.x - (side > 0 ? reach : -reach - 1)) * unit;
            p.vx = 0;
            batteries[i].touch();
            return side;
        } else {
            continue;
        }
        batteries[i].touch();
    }
    return 0;
}

std::array<std::int16_t, 2> Stage::Bullet::roll(unsigned tick) const {
    // At one pixel per tick from x=264 the shot is past the left
    // clip edge by tick 280, even without the forward camera motion.
    static constexpr auto frames = [] {
        std::array<std::array<std::int16_t, 2>, 281> turns{};
        Killer missile;
        for (auto &turn : turns) {
            turn = turnAt(missile.mRotation.mAngleZ);
            missile.AdvanceTiltBetweenLimits();
        }
        return turns;
    }();
    return frames[std::min(tick - rollStart, unsigned(frames.size() - 1))];
}

// ObjRotCannon increments the angle by 0x400 per tick. Keep only the
// elapsed phase and compute yaw for visible segments at submission.
int Stage::Battery::yaw(const Course::Battery &mount, unsigned i) const {
    int start = ((mount.facing ^ flipped) >> i) & 1 ? -0x4000 : 0x4000;
    int steps = std::max(0, int(phase[i]) - int(turn));
    return start + steps * ((mount.reverse >> i) & 1 ? -0x400 : 0x400);
}

void Stage::turnColumn(size_t index, int viewY) {
    auto &state = batteries[index];
    const auto &mount = course->batteries[index];
    // AdvanceCurrentFunc runs bottom to top. Supports watch the first
    // barrel above, or the closest below if there is none above. The
    // latter has already advanced by the time we sample it.
    for (int i = 0; i < mount.segments; ++i) {
        auto &phase = state.phase[i];
        // SetCurrentFunc runs the new handler's initialization immediately.
        if (phase >= Battery::turn) {
            if (phase < Battery::settled) {
                ++phase;
            } else if (!state.contact) {
                state.flipped ^= 1u << i;
                phase = 0;
            }
        } else if ((mount.followers >> i) & 1) {
            if (state.phase[mount.leader[i]] >= Battery::turn) {
                phase = Battery::turn;
            }
        } else if (++phase == 32) {
            // The 32-tick shot and 64-tick wait advance even when the
            // muzzle is offscreen or ten small shots already exist.
            int y = mount.base - 16 * i - 8;
            if (y > viewY - 8 && y < viewY + 200 && bullets.size() < 10) {
                bool left = ((mount.facing ^ state.flipped) >> i) & 1;
                bullets.push_back({mount.x * unit, y * unit, left ? -1 : 1});
            }
        }
    }
    state.contact = false;
}

// Retain ROM order for collision and the shared shot limit. The camera
// can move inside this interval without crossing any wake or sleep edge.
void Stage::selectBatteries(int viewX) {
    activeBatteries.clear();
    batteryMinX = INT_MIN;
    batteryMaxX = INT_MAX;
    for (unsigned i = 0; i < batteries.size(); ++i) {
        int x = course->batteries[i].x;
        auto &state = batteries[i];
        if (state.timer >= 0 && (viewX < x - 344 || viewX > x + 88)) {
            state = {};
        }
        if (state.timer < 0 && viewX < x - 312) {
            batteryMaxX = std::min(batteryMaxX, x - 313);
        } else if (state.timer < 0 && viewX > x + 56) {
            batteryMinX = std::max(batteryMinX, x + 57);
        } else {
            activeBatteries.push_back(i);
            batteryMinX = std::max(batteryMinX, x - 344);
            batteryMaxX = std::min(batteryMaxX, x + 88);
        }
    }
}

void Stage::advanceBatteries(int viewX, int viewY, bool diving) {
    const auto &p = player;
    const auto &box = playerRect(form);
    for (auto &shot : bullets) {
        if (shot.fall) {
            shot.y += std::min(shot.fall++ * 0x300, 4 * unit);
            continue;
        }
        shot.x += shot.direction * unit;
        int dx = shot.x + (shot.magnum ? 0 : shot.direction * 2 * unit) - p.x;
        int radius = (shot.magnum ? 28 : 7) * unit;
        int dy = p.y - box.y - shot.y;
        if (ledge.below()) {
            auto offset = hangOffset();
            dx -= offset.x;
            dy = p.y + offset.y - shot.y;
        }
        if (std::abs(dx) >= box.halfWidth + (shot.magnum ? 21 : 12) * unit || std::abs(dy) >= box.halfHeight + radius) {
            continue;
        }
        if (star || diving || (!p.grounded && p.vy > 0 && p.y - shot.y + radius < gStompReachLimits[1][0])) {
            shot.fall = 1;
            if (star) {
                advanceChain(starChainCount);
            } else {
                scoreStomp();
                if (!diving) {
                    bounceFromEnemy();
                }
            }
        } else if (hitHazard()) {
            return;
        }
    }
    std::erase_if(bullets, [&](const Bullet &shot) {
        return shot.x < (viewX - 112) * unit || shot.x > (viewX + 368) * unit ||
               shot.y > (course->top + course->height + 96) * unit;
    });
    if (viewX < batteryMinX || viewX > batteryMaxX) {
        selectBatteries(viewX);
    }
    for (unsigned i : activeBatteries) {
        auto &state = batteries[i];
        const auto &mount = course->batteries[i];
        if (state.timer < 0) {
            state.timer = 48; // Start counting on the following tick.
        } else if (mount.segments) {
            turnColumn(i, viewY);
        } else if (state.pulse > 0) {
            --state.pulse;
        } else if (state.timer) {
            --state.timer;
        } else {
            state.timer = 192;
            if (mount.magnum || bullets.size() < 10) {
                state.pulse = mount.magnum ? 25 : 31;
                int x = mount.x * unit;
                int y = mount.magnum ? mount.base - 48 : mount.top() + 9;
                int direction = mount.fixedDirection ? mount.fixedDirection : p.x < x ? -1 : 1;
                bullets.push_back({x, y * unit, direction, 0, 0, mount.magnum});
            }
        }
    }
    // AdvanceCreateWhilePlayerInRect pauses each timer independently.
    // Only a shot consumes the room-local random stream. Heading 3
    // travels left at one pixel per tick, independent of camera speed.
    for (size_t i = 0; i < barrageDelays.size(); ++i) {
        const auto &creator = course->bulletZones[i];
        const auto &zone = creator.bounds;
        if (p.x < zone.left * unit || p.x > zone.right * unit || p.y < zone.top * unit || p.y > zone.bottom * unit ||
            --barrageDelays[i]) {
            continue;
        }
        barrageDelays[i] = 240 + ((barrageRandom.advance() >> 16) & 63);
        int y = zone.altitude * unit;
        if (creator.aimAtPlayer) {
            // ComputeHalfHeightOffset uses the power record even while
            // crouching. Capture it once, without tracking the player.
            y = p.y - powerRecord(form).mHeight / 2;
        } else {
            barrageRandom.advance(); // Fixed-height spread sample.
        }
        bullets.push_back({(viewX + 264) * unit, y, -1, 0, creator.aimAtPlayer ? ticks : 0});
    }
}

// IronBall and BigIronBall share the same flat-floor motion. Keep
// velocity even while grounded. A fall or wall hit starts the original
// series of half-speed bounces, stopping below 3/16 pixel per tick.
void Stage::advanceIronBalls(int viewX) {
    enum Contact : unsigned { Empty = 0, Stopped = 1, Broken = 2 };
    auto terrain = [&](int x, int y, bool shatter) {
        auto tile = flags(x, y);
        if (shatter && (tile & brick)) {
            replace(x, y, 0);
            return Broken;
        }
        return (tile & solid) ? Stopped : Empty;
    };
    auto land = [&](IronBall &ball) {
        auto &p = ball.body;
        const auto &foot = ball.large ? gBigIronBallTopBounds : gIronBallTopBounds;
        unsigned hit = 0;
        for (int i = (p.x + foot.mFirst) >> 16; i <= (p.x + foot.mSecond) >> 16; ++i) {
            hit |= terrain(i * tileSize, p.y, ball.large);
        }
        // Breaking through a block counts as a contact but does not
        // move the ball back to the top of the destroyed tile.
        ball.incline = 0;
        if (!hit && roomRules.battery) {
            for (size_t i = 0; i < dunes.size(); ++i) {
                auto at = course->dunes[i];
                int local = p.x - at.x * unit;
                if (local < -128 * unit || local >= 144 * unit) {
                    continue;
                }
                int incline = 0;
                int surface = at.y * unit - dunes[i].line(local, &incline, true);
                if (p.y >= surface - (p.grounded ? 6 * unit : 0) && p.y <= surface + 8 * unit) {
                    p.y = surface;
                    ball.incline = incline;
                    return true;
                }
            }
        }
        if (hit & Stopped) {
            p.y &= -tileSize;
        } else if (!hit && course->liftTower() && !lifts.empty()) {
            const auto &lift = lifts.front();
            int x = p.x - lift.left();
            if (lift.active && x >= 0 && x <= lift.origin.width * unit && p.y - p.vy <= lift.previousTop + unit &&
                p.y >= lift.top()) {
                p.y = lift.top();
                return true;
            }
        }
        return hit != 0;
    };
    const auto &box = playerRect(form);
    for (auto &ball : ironBalls) {
        auto &p = ball.body;
        if (ball.group) {
            // IronBallStarter samples the tile at its centre. The Snake
            // Block writes a solid tile here as it passes. Until then
            // the ball settles on the floor without rolling or bouncing.
            auto at = course->snake.starters[ball.group - 1];
            if (!(flags(at.x * unit, at.y * unit) & 0x10000)) {
                if (!p.grounded) {
                    p.vy = std::min(p.vy + 0x300, 4 * unit);
                    p.y += p.vy;
                    if ((p.grounded = land(ball))) {
                        p.vy = 0;
                    }
                }
                continue;
            }
            ball.group = 0;
        }
        bool floor = p.grounded;
        if (floor) {
            unsigned slope = ball.incline ? GetSlopeClassForAngle(ball.incline) : 0;
            int step = (ball.large ? gBigIronBallSpeedPerCallTable : gIronBallSpeedPerCallTable)[slope];
            if (slope && !ball.large) {
                ball.target = gVelocityXByIndexAndSide[3][ball.incline > 0];
            }
            p.vx += std::clamp(ball.target - p.vx, -step, step);
        }
        p.vy = std::min(p.vy + 0x300, 4 * unit);
        if (ball.incline && p.vx) {
            auto [c, s] = turnAt(ball.incline);
            p.x += scaled(p.vx, c);
            p.y += p.vy - scaled(p.vx, s);
        } else {
            p.x += p.vx;
            p.y += p.vy;
        }
        p.grounded = p.vy >= 0 && land(ball);
        if (p.grounded) {
            if (ball.decay) {
                p.vy = -scaled(p.vy, 0x800);
                if (p.vy > -0x300) {
                    p.vy = 0;
                    ball.decay = false;
                }
            }
            p.vy = std::min(p.vy, 2 * unit);
            if (!floor) {
                ball.decay = true;
            }
        }
        const auto &side = ball.large ? gBigIronBallSideBounds : gIronBallSideBounds;
        int extent = side.mThirdValues[0];
        // The left probe includes the pixel before the leading edge.
        int edge = p.x + (p.vx > 0 ? extent : -extent - unit);
        bool wall = false;
        for (int i = (p.y - side.mSecond) >> 16; i <= (p.y - side.mFirst) >> 16; ++i) {
            wall |= terrain(edge, i * tileSize, true) == Stopped;
        }
        if (wall) {
            int face = edge & -tileSize;
            p.x = p.vx > 0 ? face - extent : std::max(p.x, face + tileSize + extent);
            ball.decay |= p.grounded;
            p.vx = ball.elastic ? -p.vx : -p.vx >> 1;
            ball.target = -ball.target;
        }
        ball.angle -= p.vx >> (ball.large ? 4 : 2);
        if (p.vx) {
            ball.drawHeight = std::min(ball.drawHeight + 0x400, 14 * unit);
        }
        int radius = (ball.large ? 26 : 12) * unit;
        int dx = p.x - player.x, dy = p.y - radius - player.y + box.y;
        int reach = radius + (box.halfWidth + box.halfHeight) / 2;
        if (!door.entering && !star && !protection &&
            std::int64_t(dx) * dx + std::int64_t(dy) * dy <= std::int64_t(reach) * reach) {
            pendulum.grip = 0;
            if (!largeBody(form)) {
                die();
            } else {
                pound = {};
                changeForm(Form::Small);
                protection = 60;
            }
            return;
        }
    }
    bool rising = course->liftTower() || course->snakeTower();
    std::erase_if(ironBalls, [&](const IronBall &ball) {
        if (rising && ball.body.row() > cameraY + 304) {
            return true;
        }
        // IsBoundsOutsideViewPadded adds 80 pixels to the half-width.
        if (ball.group) {
            return false;
        }
        int pad = 80 + (ball.large ? 144 : 128);
        return ball.body.x < (viewX - pad) * unit || ball.body.x > (viewX + 256 + pad) * unit;
    });
    int margin = course->snakeTower() ? 224 : 64;
    while (nextBall < course->ironBalls.size() && (rising ? course->ironBalls[nextBall].y + margin >= cameraY
                                                          : course->ironBalls[nextBall].activationX() <= viewX)) {
        const auto &spawn = course->ironBalls[nextBall++];
        int speed = (spawn.large ? gBigIronBallVelocityXByRow : gVelocityXByIndexAndSide)[spawn.speed][!spawn.right];
        auto &ball = ironBalls.emplace_back(IronBall{{spawn.x * unit, spawn.y * unit, speed}, speed, spawn.large});
        ball.elastic = spawn.elastic;
        ball.group = spawn.group;
        ball.body.grounded = land(ball);
        ball.decay = !ball.body.grounded;
    }
}

// A Pokey probes the wall at the midline of its bottom segment and
// keeps its scalar walking speed on a slope.
void Stage::walkPokey(Body &b) {
    auto floor = flags(b.x, b.y);
    unsigned shape = floor & 255;
    int vx = b.vx;
    if (b.grounded && (floor & 0x200000) && shape < std::size(slopeSteps)) {
        b.vx = scaled(vx, slopeSteps[shape].cosine);
    }
    int side = b.x + b.vx + (vx < 0 ? -8 : 8) * unit;
    bool wall = flags(side, b.y - 8 * unit) & solid;
    if (wall) {
        b.vx = 0;
    }
    move<Probes::CenterFoot>(b);
    b.vx = wall || ((b.vx < 0) != (vx < 0)) ? -vx : vx;
}

// Axis-separated tile probes. Normal speeds are below one tile per tick.
// Side sensors leave room for the feet to clear a step during a jump.
// The caller knows which sensors are present. Specialize the shared
// collision rules so walkers and items never run player-only checks.
template <Stage::Probes kind, typename Actor> bool Stage::move(Actor &b) {
    constexpr bool controlled = kind == Probes::Player;
    constexpr bool flung = kind == Probes::Flung;
    constexpr bool centerFoot = kind == Probes::CenterFoot || flung;
    const bool mini = controlled && form == Form::Mini;
    const bool maze = mini && course->miniMaze;
    const int side = (mini ? 3 : flung ? 8 : centerFoot ? 6 : 7) * unit, foot = (mini ? 2 : 5) * unit;
    const int rightFoot = foot - unit;
    const int leftSide = mini ? 4 * unit : 8 * unit;
    int height = controlled ? this->height() : 16 * unit;
    int upper = controlled && crouched          ? squatBounds(form)[2].mSecond
                : controlled && largeBody(form) ? gPowerBoundsSetRows1256[2].mSecond
                : mini                          ? gPowerBoundsSetRow4[2].mSecond
                : controlled && swimming        ? gSwimBoundsSetRow0[2].mSecond
                                                : gPowerBoundsSetRow0[2].mSecond;
    int dx = b.vx < 0 ? -1 : 1;
    // WorldObject::AdvancePosAlongAngle projects the step, preserving
    // the scalar speed for the next tick and for jump-speed selection.
    int x = b.x + b.vx, y = b.y + b.vy;
    if constexpr (std::is_same_v<Actor, Walker>) {
        // ReactiveObject::AdvancePositionByAngle uses the previous
        // ground contact. Keep the original speed for wall reversals.
        if (b.groundAngle) {
            x = b.x + scaled(b.vx, turnAt(b.groundAngle)[0]);
            b.groundAngle = 0;
        }
    }
    // TileContact supplies a separate surface velocity in quicksand.
    // Apply it once, including on the tick the player jumps out.
    if (controlled && sinking) {
        y += 0x360;
        sinking = false;
    }
    bool onSlope = controlled && b.grounded && floorShape != flat;
    if (controlled) {
        if (riding && b.grounded) {
            // AdvancePosAlongAngle uses the previous contact, even
            // on takeoff or a nearly horizontal moving line.
            auto [cosine, sine] = turnAt(boardAngle);
            x = b.x + scaled(b.vx, cosine);
            y -= scaled(b.vx, sine);
        } else if (onSlope) {
            auto step = slopeSteps[floorShape];
            x = b.x + scaled(b.vx, step.cosine);
            y -= scaled(b.vx, step.sine);
        }
        // Extra velocity is a single displacement, independent of
        // stroke speed. Let the normal wall and floor probes resolve it.
        if (suction[1]) {
            x += suction[0];
            y += suction[1];
            dx = x < b.x ? -1 : 1;
            suction = {};
        }
        floorShape = flat;
    }
    // TileContact::SnapToUndersideSlope tests the centre before
    // the side correction. A low slide can brush a slanted ceiling
    // even on the downward part of the trajectory.
    if (controlled && slideFall) {
        int head = y - (height - 4 * unit);
        auto info = flags(x, head);
        unsigned i = info & 255;
        if ((info & 0x400000) && i < std::size(gUndersideProfiles)) {
            auto profile = gUndersideProfiles[i];
            int depth = profile.mLeftDepth + scaled(x & (tileSize - 1), profile.mDepthSlope);
            if ((head & (tileSize - 1)) < depth) {
                y += depth - (head & (tileSize - 1)) + 1;
            }
        }
    }
    // The mirrored player probe ends on the first free pixel at
    // the left wall. The right edge is exclusive at subpixel precision.
    int probe = controlled && dx < 0 ? -leftSide : dx * side - (dx < 0);
    // The raised pedestal has an eight-pixel clearance on both sides.
    bool pedestal = controlled && dx > 0 && course->goal && (x + 8 * unit) / tileSize * 16 == course->goal->x - 16 &&
                    (y - 4 * unit) / tileSize * 16 == course->goal->y + 16;
    if (pedestal) {
        probe = 8 * unit;
    }
    // Leaving a ledge during a rise can bring the trailing shoulder
    // into the opposite wall. Preserve the velocity away from the wall.
    if (controlled && b.vy < 0 && b.vx < 0 && (roomRules.sewer || roomRules.dune) &&
        (flags(x + side, y - upper) & solid) && !(flags(x, y - upper) & solid)) {
        int right = ((x + side) & -tileSize) - side - 1;
        x = std::max(right, (x & -unit) - unit - 1);
    }
    // When rising past a ledge, the trailing shoulder under
    // the ledge pushes right by at most two pixels. The leading
    // sensor still samples the position before that displacement.
    int pushed = 0;
    if (controlled && b.vy < 0 && b.vx > 0 && (sandJump || roomRules.pushRight || net.active) &&
        (flags(x - 8 * unit, y - upper) & solid) && !(flags(x, y - upper) & solid)) {
        int left = ((x - 8 * unit) & -tileSize) + tileSize + 8 * unit;
        pushed = std::min(left, (x & -unit) + 2 * unit) - x;
        x += pushed;
    }
    int edge = x + probe;
    int lowerY = y - (flung ? 2 : 4) * unit, upperY = y - (flung ? 13 * unit : upper);
    auto lowerFlags = flags(edge, lowerY);
    int sideShift = (lowerFlags & halfTile) ? 15 : 16;
    auto upperFlags = (upperY >> sideShift) == (lowerY >> sideShift) ? lowerFlags : flags(edge, upperY);
    bool lowerWall = lowerFlags & solid;
    bool upperWall = upperFlags & solid;
    // Keep the raw result. A later corner correction can suppress
    // a solid wall without changing the original terrain sample.
    bool clearSide = !(lowerWall || upperWall);
    // A slight overlap with a ledge belongs to the leading foot.
    // Below one full pixel the landed-step animation is skipped.
    int depth = b.y & (tileSize - 1);
    bool corner = lowerWall && !upperWall && controlled && (!b.grounded || (stairs.raised && landing >= 0)) &&
                  b.vy > 0 &&
                  depth < (stairs.raised                             ? 4
                           : roomRules.dune || course->blockCourse() ? 2
                                                                     : 1) *
                              unit &&
                  (y & -tileSize) == (b.y & -tileSize) && (flags(x + (dx > 0 ? rightFoot : -foot), y) & solid);
    if (corner) {
        lowerWall = false;
    }
    bool wall = lowerWall || upperWall;
    // A vertical dive can cross the four-pixel side probe before the foot
    // probe lands. Only horizontal movement needs a sideways correction.
    // When the leading edge is already under an overhang, an upward
    // step can enter it with both the side and head sensors. Resolve
    // the underside without snapping the player back out of the column.
    if (wall && controlled && b.vy < 0 && ((b.x + probe) & -tileSize) == (edge & -tileSize) &&
        (flags(x, y - height) & solid) && ((y - upper) & -tileSize) == ((y - height) & -tileSize)) {
        wall = false;
    }
    // The forced dive can break the middle brick of a shaft and
    // touch an adjacent brick before horizontal control is unlocked.
    if (wall && (b.vx || (controlled && pound.entrance && pound.phase == GroundPound::Phase::Break))) {
        int trial = x;
        auto contact = lowerWall ? lowerFlags : upperFlags;
        int span = contact & halfTile ? tileSize / 2 : tileSize;
        x = (edge & -span) + (dx < 0 ? span + (controlled ? leftSide : side) : -side - 1);
        if (pedestal) {
            x = (edge & -tileSize) - probe;
        }
        // ProbeSideTile limits each push to the horizontal step or
        // two pixels. A rising corner can touch only the upper probe.
        if (controlled && b.vy < 0 && !lowerWall && trial != b.x) {
            int limit = std::max(2 * unit, std::abs(trial - b.x));
            int column = trial & -unit;
            x = dx < 0 ? std::min(x, column + limit) : std::max(x, column + unit - 1 - limit);
        }
        if (controlled && blueShell.active && std::abs(b.vx) > 0x400) {
            if (contact & (brick | block)) {
                strike(edge, lowerWall ? lowerY : upperY, contact);
            }
            b.vx = -b.vx;
        } else {
            b.vx = controlled ? 0 : -b.vx;
        }
    }
    if (course->wrapMask != -1) {
        x &= course->wrapMask;
    } else if (controlled) {
        int left = course->left * unit + side;
        int right = std::max(left, (course->left + course->width) * unit - side - 1);
        if ((x < left || x > right) && level && !course->sideExits.empty()) {
            for (auto &exit : course->sideExits) {
                // Use the feet before gravity. The floor correction
                // below has not run yet on a grounded step.
                if (b.y <= exit.top * unit || b.y > (exit.top + exit.height) * unit) {
                    continue;
                }
                if (exit.left) {
                    left = course->left * unit;
                } else {
                    right = (course->left + course->width - 1) * unit;
                }
            }
        }
        if (x < left || x > right) {
            b.vx = 0;
        }
        x = std::clamp(x, left, right);
    }
    // A sideways step just after the apex can bring the head probe
    // under a lip without touching either side probe. Move down to
    // the last solid pixel for terrain, but clear a block or brick
    // completely as on the upward pass. Preserve fall velocity.
    if (controlled && !b.grounded && b.vy > 0 && b.vx && !wall) {
        int tip = b.vx < 0 ? -2 * unit : unit;
        int head = y - height;
        if (((x + tip) & -tileSize) != ((b.x + tip) & -tileSize) &&
            (head & (tileSize - 1)) >= tileSize - (height - upper) && (flags(x + tip, head) & solid)) {
            int inset = (flags(x + tip, head) & (block | brick)) ? 0 : unit;
            y = std::max(y, (head & -tileSize) + tileSize - inset + height);
        }
    }
    if (controlled && !toggles.empty()) {
        for (auto &block : toggles) {
            if (!block.roulette()) {
                block.advance();
            }
            auto [cx, bottom, flag] = block.origin;
            int left = (cx - 9) * unit, right = (cx + 8) * unit;
            int edge = bottom * unit + (block.down ? block.offset : -block.offset);
            if (b.vy < 0 && x >= left - unit && x < right + 2 * unit && y - height <= edge &&
                b.y - height >= edge - unit) {
                y = edge + height;
                b.vy = 0;
                if (!block.velocity && !block.offset) {
                    liftFlags ^= flag;
                    block.down = false;
                    block.velocity = 2 * unit;
                }
            } else if (y - 4 * unit >= edge - tileSize && y - upper < edge) {
                // Tower switches catch the full side probe on the first
                // crossing. Rail switches keep their narrower entry test.
                const bool tower = course->squareRoom();
                const int rightReach = (tower ? 9 : 4) * unit;
                const int leftReach = (tower ? 8 : 4) * unit;
                if (b.vx < 0 && (x < right + rightReach || b.x == right + 9 * unit) && b.x >= right) {
                    x = right + 9 * unit;
                    b.vx = 0;
                } else if (b.vx > 0 && (x > left - leftReach || b.x == left - 8 * unit) && b.x <= left) {
                    x = left - 8 * unit;
                    b.vx = 0;
                }
            }
        }
    }
    b.x = x;
    bool grounded = b.grounded;
    b.grounded = false;
    if (controlled && !dunes.empty()) {
        riding = false;
    }
    if (b.vy >= 0) {
        // Shape 10 fills the row below a slope. Where the surface
        // above ends, its own zero-depth profile is the flat landing.
        // A projected uphill step can end just above a flat crest.
        // Start the floor search in the previous row in that case.
        int row = (onSlope ? std::max(y, b.y) : y) & -tileSize;
        auto shape = flags(x, onSlope ? row : y);
        if ((shape & 0x2000ff) == 0x20000a || (grounded && (y - row) < 4 * unit)) {
            auto above = flags(x, row - tileSize);
            if ((above & 0x200000) && (above & 255) != 10) {
                row -= tileSize;
                shape = above;
            }
        }
        // Mini can land halfway down a cell in the pipe mazes.
        int floor = y & -(maze ? tileSize / 2 : tileSize);
        auto supported = [&] {
            if (floor < b.y - 4 * unit) {
                return false;
            }
            unsigned mask = solid | (floor >= b.y ? 0x80000000u : 0u);
            // The previous slope search may have changed the row.
            auto centre = row == (y & -tileSize) ? shape : flags(x, y);
            if (controlled && roomRules.ledges && (centre & 0xf400) == 0x9400 && floor >= b.y) {
                return true;
            }
            if (centerFoot) {
                return bool(centre & mask);
            }
            auto support = [mask](unsigned info) {
                // A sloping one-way cap has no flat top past its lip.
                return bool(info & ((info & 0x200000) ? solid : mask));
            };
            // The feet span less than a tile, so one always shares
            // the centre tile. Probe only the neighbour across a seam.
            if (support(centre)) {
                return true;
            }
            if (centre & halfTile) {
                return support(flags(x - foot, y)) || support(flags(x + rightFoot, y));
            }
            int offset = x & (tileSize - 1);
            if (offset < foot) {
                return support(flags(x - foot, y));
            }
            return offset >= tileSize - rightFoot && support(flags(x + rightFoot, y));
        };
        if (controlled && (shape & 0x8000f000u) == 0x80003000u) {
            sinking = b.grounded = true;
            b.vy = 0;
        } else if ((shape & 0x200000) && (shape & 255) < std::size(gTopSlopeProfiles)) {
            int surface = row + ComputeTopSlopeDepth(shape, x);
            // The lower half of a steep profile can project through
            // the flat filler at the foot of a slide. Land on its top.
            if (controlled && slipping && surface > row + tileSize && (flags(x, row + tileSize) & solid)) {
                surface = row + tileSize;
                shape = flat;
            }
            if (surface >= b.y - 6 * unit && surface <= y + (grounded ? 6 * unit : 0)) {
                y = surface;
                if constexpr (std::is_same_v<Actor, Walker>) {
                    if (roomRules.opening) {
                        b.groundAngle = slopeAngles[shape & 255];
                    }
                }
                if (controlled) {
                    floorShape = shape & 255;
                    // SlotPlayer::TryStartSlip. Type 7 forces a slide
                    // even with no down input. Each contact renews it.
                    if ((shape & 0xf000) == 0x7000) {
                        slipDelay = SLOT_PLAYER_END_CHECK_DELAY_FRAMES;
                        setSlipping(true);
                    }
                }
                b.grounded = true;
                b.vy = 0;
            }
        } else if (supported()) {
            int approach = y;
            y = floor;
            // While running across a narrow opening, the leading foot
            // catches the opposite edge a pixel below the surface. The
            // next grounded step snaps flush without interrupting the run.
            if (controlled && (!grounded || landing >= 0) && stairs.raised && approach > b.y &&
                !(flags(x, y) & solid)) {
                // TileContact snaps a foot on a narrow step from a
                // whole pixel, with a two-pixel minimum correction
                // limit. A grazing landing can settle in two updates.
                int limit = std::max(2 * unit, approach - b.y + unit);
                y = std::max(y, (approach & -unit) - limit);
            } else if (controlled && !grounded && groundTimer && !(flags(x, y) & solid) &&
                       (flags(x + (dx > 0 ? rightFoot : -foot), y) & solid)) {
                y += unit;
            }
            b.vy = controlled ? 0x2000 : 0;
            b.grounded = true;
        }
        if (!b.grounded) {
            for (auto &platform : course->platforms) {
                int top = platform.y * unit;
                int reach = (platform.halfWidth - 2 + (centerFoot ? 0 : 4)) * unit;
                if (b.y <= top && y >= top && course->horizontalDistance(x - platform.x * unit) <= reach) {
                    y = top;
                    b.vy = controlled ? 0x2000 : 0;
                    b.grounded = true;
                    break;
                }
            }
        }
        // Only a player triggers the spring. Ground enemies and items
        // walk across its fixed attachment line, including joined caps.
        if (!controlled && !b.grounded && firstSpring != lastSpring) {
            for (auto &s : activeSprings()) {
                if (s.catches(x, b.y, y)) {
                    y = s.y * unit;
                    b.vy = 0;
                    b.grounded = true;
                    break;
                }
            }
        }
    } else {
        // A foot can cross a ledge just before the apex. Correct a
        // subpixel overlap without ending the rise or starting the
        // landing animation until the first descending step.
        if (controlled && (y & (tileSize - 1)) < unit && ((flags(x - foot, y) | flags(x + 4 * unit, y)) & solid)) {
            y &= -tileSize;
        }
        int top = y - height;
        for (int probe : {x, x - 2 * unit, x + unit}) {
            // Only a neighbouring column can differ from the centre.
            int shift = maze ? 15 : 16;
            if (probe != x && (probe >> shift) == (x >> shift)) {
                continue;
            }
            auto info = flags(probe, top);
            // The castle overhang occupies the upper half of its tile.
            if (controlled && info == 0x08000003 && roomRules.battery && (top & (tileSize - 1)) < 8 * unit) {
                y = std::max(y, (top & -tileSize) + 7 * unit + height);
                b.vy = 0;
                break;
            }
            // TileContact allows hidden blocks only on the upward pass.
            if (!(info & solid) && !(controlled && (info & 0x20040000u) == 0x20040000u)) {
                continue;
            }
            int span = maze && (info & halfTile) ? tileSize / 2 : tileSize;
            int stop = (top & -span) + span + height;
            // A spent block has plain break-table contact. Without an
            // active strike it allows the same one-pixel inset as a ceiling.
            bool inset = controlled && (info == 0x80000 || (roomRules.insetProbes && !(info & (block | brick))));
            y = inset ? std::max(y, stop - unit) : stop;
            b.vy = 0;
            // The inverted spike strips over the moving blocks hurt
            // only on contact with the underside (TileContact damage kind 3).
            if (controlled && info == 0x10010003 &&
                (course->snakeTower() || course->snakeHall() || course->burnerHall()) && !star && hitHazard()) {
                // Report an interrupted move through the exceptional contact
                // path. Ordinary steps need no second damage-state probe.
                b.y = y;
                return true;
            }
            if (controlled && course->wheelRoom() && (info & 0xf000) == 0x6000 &&
                pound.phase == GroundPound::Phase::None) {
                hanging = true;
                stompChainCount = 0;
                handFrame = 0;
                jumping = false;
            }
            if (controlled && cannon.phase == Cannon::Launch && !cannon.pipe->bend()) {
                // The cannon stops on the last pixel inside the head sensor.
                // Allow Up to enter an overhead pipe on the next tick.
                y -= unit;
                cannon = {};
            }
            if (controlled && (info & (block | brick))) {
                // An underside strike sets the player's surface flag
                // for the next swim update, even if the tile changes.
                swimRebound = swimming;
                clearSide = false; // A strike can replace a sampled tile.
                strike(probe, top, info);
                // A wide underside contact can break both plain bricks
                // at a seam. A question block still gets only one strike.
                if (largeBody(form) && (info & (brick | 63)) == brick) {
                    for (int side : {x - 2 * unit, x + unit}) {
                        if ((side & -tileSize) != (probe & -tileSize)) {
                            auto adjacent = flags(side, top);
                            if ((adjacent & (brick | 63)) == brick) {
                                strike(side, top, adjacent);
                            }
                        }
                    }
                }
            }
            break;
        }
    }
    if (!b.grounded && !dunes.empty()) {
        for (size_t i = 0; i < dunes.size(); ++i) {
            auto at = course->dunes[i];
            int local = x - at.x * unit;
            if (local < -128 * unit || local > 144 * unit) {
                continue;
            }
            int angle = 0;
            int top = at.y * unit - dunes[i].line(local, &angle);
            // The trough's line catches a falling foot within half a
            // pixel. A grounded runner can follow a two-pixel drop,
            // but loses contact when the next span falls away faster.
            int snap = dunes[i].trough ? (grounded ? 2 * unit : unit / 2) : (grounded ? 6 * unit : 0);
            if (b.y > top + 6 * unit || y < top - (b.vy >= 0 ? snap : 0)) {
                continue;
            }
            // During a rise the feet may brush an uphill segment.
            // Correct the overlap but retain takeoff velocity.
            y = top;
            if (b.vy >= 0) {
                b.grounded = true;
                if (controlled) {
                    boardAngle = angle;
                    floorShape = boardShape(angle);
                    riding = true;
                }
                b.vy = controlled && !GetSlopeClassForAngle(angle) ? 2 * unit : 0;
            }
            break;
        }
    }
    if (controlled && b.vy >= 0 && !toggles.empty()) {
        for (auto &block : toggles) {
            auto [cx, bottom, flag] = block.origin;
            int top = (bottom - 16) * unit + (block.down ? block.offset : -block.offset);
            if (b.y <= top + (grounded ? 2 * unit : 0) && y >= top && x >= (cx - 13) * unit && x < (cx + 13) * unit) {
                y = top;
                b.grounded = true;
                b.vy = 2 * unit;
                if (pound.phase == GroundPound::Phase::Dive && !block.velocity && !block.offset) {
                    liftFlags ^= flag;
                    block.down = true;
                    block.velocity = 2 * unit;
                }
            }
        }
    }
    b.y = y;
    if (controlled) {
        // RefreshContactFlags resets horizontal speed within the side probe
        // even when no position correction is required.
        // A full-width sensor would brake Mini on the far side of a
        // one-quadrant passage before reaching the next turn.
        int sensor = x - pushed + (maze ? probe : (dx < 0 ? -9 : 8) * unit);
        // Reuse a clear pair only when the final sensors still touch
        // the same two cells after movement and floor corrections.
        // Each eight-pixel half of a step can have a different mask.
        int shift = ((lowerFlags | upperFlags) & halfTile) ? 15 : 16;
        bool sameWall = clearSide && (edge >> shift) == (sensor >> shift) && (lowerY >> shift) == ((y - 4 * unit) >> shift) &&
                        (upperY >> shift) == ((y - upper) >> shift);
        if (b.vx && !sameWall && ((flags(sensor, y - 4 * unit) | flags(sensor, y - upper)) & solid)) {
            // The wider sensor can touch a wall one update before the
            // correction probe. A shell keeps its speed until that probe
            // resolves the strike and reversal. Never cancel a rebound.
            if (!blueShell.active) {
                b.vx = 0;
            }
        }
        if (wall || b.vy < 0) {
            if (wall && !b.grounded && b.vy > 0 && groundTimer && course->stairs.event) {
                startFall = true;
            }
            groundTimer = 0;
        } else if (b.grounded) {
            groundTimer = b.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        } else if (onSlope && grounded && !riding) {
            startFall = true;
        } else if (groundTimer) {
            if (--groundTimer) {
                b.vy = 0;
            } else {
                startFall = !slideFall;
            }
        }
    }
    return corner && depth < unit;
}

// The cloud and desert simulations also use the centre foot probe.
template bool Stage::move<Stage::Probes::CenterFoot>(Body &);

Course::Stone::Stone(int x, int y, unsigned settings) : x(x), y(y) {
    spikes = gDamagingEdgeQuadBits[(settings >> 24) & 7];
    scan = (settings >> 29) & 3;
    width = 16 * std::max(int(settings & 15) + 1, 2 + std::popcount(spikes & (Right | Left)));
    height = 16 * std::max(int((settings >> 4) & 15) + 1, 1 + std::popcount(spikes & (Top | Bottom)));
    int count = (settings >> 12) & 7;
    bool negative = settings & 0x8000;
    int distance = count * (negative ? -16 : 16);
    dx = (settings & 0x10000000) ? distance : 0;
    dy = dx ? 0 : -distance;
    auto row = gDamagingEdgeSpeedRows[(settings >> 8) & 3];
    ramp = row.ramp;
    step = row.step;
    duration = 2 * ramp + (count - 1) * row.frames;
    int low = (((settings >> 16) & 15) + 1) * 16;
    int high = (((settings >> 20) & 15) + 1) * 16;
    reverse = duration + (negative ? high : low);
    cycle = 2 * duration + low + high;
}

// The ungated HorizontalMover and VerticalMover use the same nine-part
// faces and bounds as an unspiked block, with a different velocity law.
Course::Stone::Stone(int x, int y, unsigned settings, bool vertical)
    : maxSpeed((vertical ? gVerticalMoverMaxSpeeds : gHorizontalMoverMaxSpeeds)[(settings >> 24) & 1]), x(x), y(y),
      width(16 * std::max(2, int(settings & (vertical ? 7 : 15)) + 1)), height(16 << ((settings >> 12) & 3)), dx(0),
      dy(0), spikes(0), scan(0), ramp(0), step(0), duration(0), reverse(0), cycle(0) {
    int travel = (settings >> 8 & 15) * 16;
    if (settings & 0x10000) {
        travel = -travel;
    }
    (vertical ? dy : dx) = vertical ? -travel : travel;
}

bool Course::Stone::intersects(int left, int top, int right, int bottom) const {
    return x + std::min(0, dx) < right && x + std::max(0, dx) + width > left && y + std::min(0, dy) < bottom &&
           y + std::max(0, dy) + height > top;
}

void MovingStone::travel(const Course::Stone &s, unsigned tick) {
    if (s.maxSpeed) {
        // These platforms start at the placed endpoint when they enter
        // the active window. Clamp before reversing, even on a short trip.
        if (phase < 0) {
            x = s.x * unit;
            y = s.y * unit;
            phase = 0;
            return;
        }
        int &pos = s.dx ? x : y;
        int start = (s.dx ? s.x : s.y) * unit;
        int end = start + (s.dx + s.dy) * unit;
        int target = phase ? start : end;
        int remaining = std::abs(target - pos);
        int edge = std::min(std::abs(start - pos), std::abs(end - pos));
        int speed = std::min((edge >> 4) + 0x200, s.maxSpeed);
        if (remaining <= speed) {
            pos = target;
            phase ^= 1;
        } else {
            pos += pos < target ? speed : -speed;
        }
        return;
    }
    x = s.x * unit;
    y = s.y * unit;
    if (!s.dx && !s.dy) {
        phase = 0;
        return;
    }
    // On creation the DS integrates the area under the velocity curve
    // up to the scene tick. Subsequent steps use the *new* velocity.
    // This difference of half a step persists until the next pause.
    if (phase < 0) {
        pause = 0;
        phase = tick % s.cycle;
        int t = phase >= s.reverse ? phase - s.reverse : phase;
        adjustment = s.step * std::max(0, std::min({t, s.ramp, s.duration - t})) / 2;
    }
    if (++phase == s.cycle) {
        phase = 0;
    }
    bool returning = phase >= s.reverse;
    int t = returning ? phase - s.reverse : phase;
    int distance = std::abs(s.dx + s.dy) * unit;
    int offset = distance;
    if (t < s.ramp) {
        offset = s.step * t * (t + 1) / 2;
    } else if (t < s.duration - s.ramp) {
        offset = s.step * s.ramp * (2 * t - s.ramp + 1) / 2;
    } else if (t < s.duration) {
        int left = s.duration - t;
        offset -= s.step * left * (left - 1) / 2;
    } else {
        adjustment = 0;
        // At reverse the return leg has zero displacement. At the end
        // of the cycle leave the wrap to the ordinary increment above.
        pause = (returning ? s.cycle - 1 : s.reverse) - phase;
    }
    offset -= adjustment;
    if (returning) {
        offset = distance - offset;
    }
    if (s.dx) {
        x += s.dx < 0 ? -offset : offset;
    } else {
        y += s.dy < 0 ? -offset : offset;
    }
}

bool Stage::advanceStones(Course::ViewOrigin view, const Body &before, int wallDirection, bool entrancePass) {
    auto [viewX, viewY] = view;
    int oldX = before.x, oldY = before.y, approachSpeed = before.vx;
    // Every swept rectangle ends on a tile boundary. Rounding the
    // window out to whole tiles preserves the half-open intersection
    // test. Reuse the list for walking enemies and draw submission.
    // In the hall the spawn check includes the far edge of the
    // 416-pixel window. A new stone starts moving on the next tick.
    int rightEdge = viewX + 576;
    if (course->lava) {
        rightEdge = (entrancePass ? viewX : stoneSpawnX) + 417;
        stoneSpawnX = viewX;
    }
    std::array window{(viewX - 320) & ~15, (viewY - 400) & ~15, (rightEdge + 15) & ~15, (viewY + 576 + 15) & ~15};
    if (window != stoneWindow) {
        stoneWindow = window;
        activeStones.clear();
        for (unsigned i = 0; i < stones.size(); ++i) {
            if (course->stones[i].intersects(window[0], window[1], window[2], window[3])) {
                activeStones.push_back(i);
            } else {
                stones[i].phase = -1;
            }
        }
    }
    auto &p = player;
    bool lifted = false;
    bool hurt = false, floor = p.grounded, carried = false, ceiling = false, left = false, right = false;
    int approach = p.x;
    int slide = 0;
    const int bodyHeight = height();
    // The entrance pass runs before scene tick zero. Actors created
    // by scrolling start at the current scene tick instead.
    const unsigned stoneTick = ticks && !entrancePass ? ticks - 1 : ticks;
    for (unsigned i : activeStones) {
        auto &m = stones[i];
        auto &s = course->stones[i];
        int prevX = m.phase < 0 ? s.x * unit : m.x;
        int prevY = m.phase < 0 ? s.y * unit : m.y;
        m.advance(s, stoneTick);
        m.shift = m.x - prevX;
        // The active window extends well above and below the player.
        // Reject other rows before calculating the side probes.
        int top = m.y, base = m.y + (s.height - 1) * unit;
        if (p.y + 3 * unit < top || p.y - bodyHeight > base + 3 * unit) {
            continue;
        }
        int x0 = m.x + unit, x1 = m.x + (s.width - 2) * unit;
        if (p.x + 11 * unit < x0 || p.x - 11 * unit > x1) {
            continue;
        }
        if (s.spikes & Course::Stone::Bottom) {
            // SetupBodyCorners excludes the spike row. Its contact
            // strip pushes the player out at either end, with damage
            // only beyond eight pixels of horizontal overlap.
            const int leftEdge = m.x - 4 * unit, rightEdge = m.x + (s.width + 4) * unit;
            if (p.y - bodyHeight + 4 * unit < base && p.y > base - 16 * unit && p.x > leftEdge && p.x < rightEdge) {
                if (p.x - leftEdge <= 8 * unit) {
                    // ResolveEdgeColliderContact doubles the truncated
                    // half-overlap, retaining the low fixed-point bit.
                    p.x = leftEdge + ((p.x - leftEdge) & 1);
                    p.vx = std::min(p.vx, 0);
                } else if (rightEdge - p.x <= 8 * unit) {
                    p.x = rightEdge - ((rightEdge - p.x) & 1);
                    p.vx = std::max(p.vx, 0);
                } else {
                    hurt = true;
                }
            }
            base -= 16 * unit;
        }
        bool spawnRider = !ticks && oldY == prevY;
        // FindTopContacts tests the platform before applying its pending
        // horizontal shift. A foot just below the edge can still attach
        // as the platform slides underneath on the following tick.
        // A rising platform can catch a falling player at its corner
        // up to one full fall step below the previous surface.
        int reach = m.y < prevY ? 4 * unit : 2 * unit;
        if (!carried && s.scan != 1 && p.vy >= 0 && oldY <= prevY + reach && (p.y >= top || spawnRider) &&
            p.x + 4 * unit >= x0 - m.shift && p.x - 5 * unit <= x1 - m.shift) {
            if (ticks) {
                p.x += m.x - prevX;
            }
            p.y = top;
            p.vy = 2 * unit;
            p.grounded = floor = carried = true;
            lifted = m.y < prevY;
            startFall = false;
            groundTimer = 0;
            floorShape = flat;
            hurt |= (s.spikes & Course::Stone::Top) != 0;
        } else if (s.scan != 2 && oldY - bodyHeight >= base + prevY - m.y - unit && p.y - bodyHeight <= base &&
                   p.x + unit >= x0 && p.x - 2 * unit <= x1) {
            p.y = base + bodyHeight;
            p.vy = 0;
            ceiling = true;
            hurt |= (s.spikes & Course::Stone::Bottom) != 0;
        } else if (s.scan != 1 && p.y - 4 * unit >= top &&
                   p.y - bodyHeight + 5 * unit <= base + ((s.spikes & Course::Stone::Bottom) ? prevY - m.y : 0)) {
            // The side probes use the previous bounds. When jumping
            // through a one-way stair, an inward push that starts inside
            // its side also carries the player through the pending shift.
            int side = 0;
            if (oldX <= prevX && p.x + 7 * unit >= prevX) {
                p.x = prevX - 7 * unit;
                if (s.scan == 2 && p.vx > 0 && oldX > p.x && m.shift < 0) {
                    p.x += m.shift;
                }
                p.vx = std::min(0, p.vx);
                right = true;
                side = 1;
                hurt |= (s.spikes & Course::Stone::Left) != 0;
            } else if (oldX >= prevX + (s.width - 2) * unit && p.x - 7 * unit <= prevX + s.width * unit) {
                p.x = prevX + (s.width + 7) * unit;
                if (s.scan == 2 && p.vx < 0 && oldX < p.x && m.shift > 0) {
                    p.x += m.shift;
                }
                p.vx = std::max(0, p.vx);
                left = true;
                side = -1;
                hurt |= (s.spikes & Course::Stone::Right) != 0;
            }
            // A moving, solid side supports a wall kick while the player
            // leans into it. Exclude one-way stairs and the spike strip.
            if (side && side == wallDirection && !s.scan && p.y - 4 * unit <= base && p.y - bodyHeight >= top) {
                slide = side;
            }
        }
    }
    // Keep the grounded boss on the same sliding surface as the
    // player. The first sample places the floor at its scene phase.
    if (course->stoneArena() && !entrancePass && boss.body.y == boss.floor && !boss.body.vy) {
        boss.body.x += stones.front().shift;
    }
    if (!ropes.empty() && !entrancePass) {
        followHall(left || right || carried ? p.x : approach, oldX, approachSpeed);
    }
    if ((floor && ceiling) || (left && right) || (left && (flags(p.x + 6 * unit, p.y - 4 * unit) & solid)) ||
        (right && (flags(p.x - 7 * unit, p.y - 4 * unit) & solid)) || (ceiling && (flags(p.x, p.y - 1) & solid)) ||
        (floor && (flags(p.x, p.y - bodyHeight) & solid))) {
        die();
    } else if (hurt && !star && !protection) {
        if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = 60;
        }
    }
    if (slide && !hurt && !floor && !ceiling && !deathTicks && !(flags(p.x, p.y + tileSize) & solid)) {
        slideSide = slide;
        wallGrace = 1;
    }
    return lifted;
}

// The short ease table includes a trailing zero outside the 27-frame
// stroke. Keep the original order of fixed-point truncation on return.
int Course::Skewer::extension(unsigned age) const {
    constexpr int full = 256 * unit;
    unsigned rise = shortCycle ? shortStrokeFrames : std::size(gMediumEaseTable);
    unsigned fall = shortCycle ? shortStrokeFrames : skewerReturnFrames;
    unsigned phase = (age + (startRetracted ? 0 : delay)) % (delay + rise + hold + fall);
    if (phase < delay) {
        return 0;
    }
    phase -= delay;
    int offset = full;
    if (phase < rise) {
        offset = (shortCycle ? gShortEaseTable[phase] : gMediumEaseTable[phase]) * unit;
    } else if (phase >= rise + hold) {
        unsigned frame = phase - rise - hold;
        offset -= shortCycle ? gShortEaseTable[frame] * unit : int(frame) * (full / int(skewerReturnFrames));
    }
    return offset * int(travel) / 16;
}

bool Course::Skewer::touches(int tip, int playerX, int feet, int halfWidth, int height) const {
    constexpr auto shaft = gITestKuiCase0FirstColliderParams;
    // Rotate the player box into stroke coordinates before testing the
    // shaft and the sloping point. Horizontal tips use a narrower box.
    int cross = horizontal ? std::abs(feet - height / 2 - axis * unit) - height / 2
                           : std::abs(playerX - axis * unit) - halfWidth;
    if (cross >= shaft.halfWidth) {
        return false;
    }
    int end = horizontal ? playerX + halfWidth : feet;
    int length = horizontal ? 2 * halfWidth : height;
    int depth = negative ? end - tip : tip - (end - length);
    if (depth <= 0 || depth - length >= shaft.y + shaft.halfHeight) {
        return false;
    }
    if (depth > shaft.y - shaft.halfHeight) {
        return true;
    }
    int radius =
        horizontal ? gITestKuiCase3SecondColliderParams.halfHeight : gITestKuiCase0SecondColliderParams.halfWidth;
    return cross < radius && (cross - unit) * 16 < depth * 15;
}

void Stage::advanceSkewers(Course::ViewOrigin view, bool contact) {
    auto &group = skewers;
    const auto &spawns = course->skewers;
    // The small bonus room mixes both axes and fits inside the padded
    // view. Other rooms can slide a single window along the sorted axis.
    bool mixed = course->mixedSkewers;
    bool horizontal = spawns.front().horizontal;
    int start = horizontal ? view.y : view.x;
    int end = start + (horizontal ? 192 : 256);
    int margin = 32 + (horizontal ? 256 : viewPaddingX / unit);
    while (group.first && spawns[group.first - 1].axis >= start - margin) {
        --group.first;
    }
    while (!mixed && group.first < spawns.size() && spawns[group.first].axis < start - margin) {
        ++group.first;
    }
    group.count = 0;
    unsigned loaded = 0, running = group.started;
    for (unsigned i = 0; i < 2; ++i) {
        group.age[i] += (running >> i) & 1;
    }
    bool hit = false;
    auto &body = playerRect(form);
    for (size_t i = group.first; i < spawns.size() && group.count < group.tips.size(); ++i) {
        const auto &spawn = spawns[i];
        if (!mixed && spawn.axis > end + margin) {
            break;
        }
        unsigned bit = 1u << spawn.shortCycle;
        loaded |= bit;
        if (mixed || (spawn.axis + 32 >= start && spawn.axis - 32 <= end)) {
            group.started |= bit;
        }
        int offset = (running & bit) ? spawn.extension(group.age[spawn.shortCycle]) : 0;
        int tip = spawn.home * unit + (spawn.negative ? -offset : offset);
        group.tips[group.count++] = tip;
        if (contact && !hit) {
            hit = spawn.touches(tip, player.x, player.y, body.halfWidth, 2 * body.halfHeight);
        }
    }
    // ITestKuiGroup forgets its start stamp when its last member leaves.
    group.started &= loaded;
    for (unsigned i = 0; i < 2; ++i) {
        if (!(loaded & (1u << i))) {
            group.age[i] = 0;
        }
    }
    if (hit && !protection && !exitProtection && !transform && !star) {
        if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
            recovery = 2;
        }
    }
}

void Whomp::advance(int distance) {
    static_assert(tiltSteps * whompTilt == BATTAN_TILT_ANGLE_LIMIT);
    static_assert(riseSteps * whompRise == BATTAN_TILT_ANGLE_LIMIT);
    switch (phase) {
        case Waiting:
            if (distance < whompRange) {
                phase = Jump;
                vy = -whompJump;
            }
            return;
        case Jump:
            if (tick == 2 * jumpFrames) {
                phase = Tilt;
                tick = 0;
                return;
            }
            // Hold at the apex until the takeoff animation finishes.
            if (vy <= 0 && tick <= unsigned(whompJump / whompGravity)) {
                vy += whompGravity;
                offset += vy;
                vy = std::min(0, vy);
            }
            ++tick;
            return;
        case Tilt:
            if (offset < 0) {
                vy += whompGravity;
                offset = std::min(0, offset + vy);
            }
            if (++tick == tiltSteps) {
                phase = Down;
                tick = 0;
                vy = 0;
            }
            return;
        case Down:
            if (++tick > whompWait) {
                phase = Rise;
                tick = 0;
            }
            return;
        case Rise:
            if (++tick > 2 * riseFrames) {
                phase = Waiting;
                tick = 0;
            }
            return;
        case Broken:
            return;
    }
}

bool Whomp::solid() const {
    return phase == Down || (phase == Tilt && tick * whompTilt >= BATTAN_TILT_ANGLE_FAR_ENOUGH);
}

int Whomp::pose() const {
    switch (phase) {
        case Jump:
            return 1 + std::min(tick / 2, jumpFrames - 1);
        case Tilt:
            return tiltBase - 1 + tick;
        case Down:
            if (whompWait - tick < 0x22 && (tick & 1)) {
                return flat + ((tick & 2) ? 1 : 2);
            }
            return flat;
        case Rise:
            return riseBase +
                   (tick < riseSteps ? tick : riseSteps + std::min(tick / 2, riseFrames - 1) - riseSteps / 2);
        default:
            return 0;
    }
}

int Whomp::drawOffset() const {
    return phase == Rise ? -2 * pitch() : offset - pitch() * whompScale / unit;
}

int Whomp::pitch() const {
    if (phase == Rise) {
        return std::max(0, BATTAN_TILT_ANGLE_LIMIT - tick * whompRise);
    }
    return phase == Down ? BATTAN_TILT_ANGLE_LIMIT : phase == Tilt ? tick * whompTilt : 0;
}

void WhompPatrol::start(int origin, int playerX) {
    state = Walk;
    x = origin;
    left = playerX < x;
    yaw = gFacingAngleY[left];
}

int WhompPatrol::velocity() const {
    return state == Walk ? gBattanVelocityByFacing[left] : state == Chase ? gBattanFastVelocityByFacing[left] : 0;
}

void WhompPatrol::advance(int playerX, bool edge) {
    if (state == Attack) {
        motion.advance(std::abs(playerX - x));
        if (motion.phase == Whomp::Waiting) {
            state = Walk;
            walk = 0;
        }
        return;
    }
    if (state == Turn) {
        yaw += gRotateYawPerCallByFacing[left];
        if (yaw >= gFacingAngleY[0] || yaw <= gFacingAngleY[1]) {
            yaw = gFacingAngleY[left];
            state = chaseAfterTurn ? Chase : Walk;
            if (state == Walk) {
                walk = 0;
            }
            chaseAfterTurn = false;
        }
    } else {
        if (!edge) {
            x += velocity();
        }
        int distance = std::abs(playerX - x);
        bool reverse = edge;
        if (state == Walk) {
            if (++steps >= patrolFrames) {
                steps = 0;
                reverse = true;
            }
            if (!reverse && distance < patrolRange) {
                if (left == (playerX < x)) {
                    state = Chase;
                } else {
                    reverse = chaseAfterTurn = true;
                }
            }
        } else if (distance < gBattanPlayerDistanceByIndex[1]) {
            state = Attack;
            motion.advance(0);
            return;
        }
        if (reverse) {
            state = Turn;
            left = !left;
        }
    }
    walk = (walk + (state == Chase ? 4 : 1)) % (2 * walkFrames);
}

bool ScatterCoin::visible() const {
    int left = COIN_LIFETIME_FRAMES - age;
    return left >= COIN_BLINK_START_FRAMES ||
           ((COIN_BLINK_START_FRAMES - 1 - left) / (COIN_BLINK_INTERVAL_FRAMES + 1)) % 2;
}

// ov057/wanwan.cpp places the collider one radius forward of the
// model's pivot. Turning changes the reach as well as the drawing.
std::array<int, 2> ChainChomp::centre() const {
    auto [c, s] = turnAt(-pitch);
    return {pivot.x + scaled(scaled(gWanwanColliderDistance, c), turnAt(yaw)[1]),
            pivot.y - scaled(gWanwanColliderDistance, s)};
}
void ChainChomp::release() {
    phase = Released;
    age = 0;
    left = pivot.x < at.x * unit;
    pivot.vx = gWanwanAwayVelocityXByFacing[left];
    pivot.vy = -0x4000;
    targetPitch = 0;
    trail.fill(pivot.y);
}
void ChainChomp::advance(const Body &player, CourseRandom &random) {
    int home = at.x * unit, base = at.y * unit;
    auto patrol = [&] {
        phase = Patrol;
        age = 0;
        targetPitch = 0;
        pivot.vx = gWanwanMaxVelocityXByFacing[left];
        pivot.vy = -0xa00;
    };
    if (phase == Dormant) {
        left = player.x < home;
        ground = base - gWanwanGroundOffsetY;
        pivot = {home, base - gWanwanStartOffsetY};
        for (auto &link : links) {
            link = {home, base - gWanwanAnchorOffsetY};
        }
        patrol();
        return;
    }
    ++age;
    if (phase == Lunge) {
        if (!taut) {
            int x = pivot.x + pivot.vx, y = pivot.y + pivot.vy;
            int dx = x - home, dy = y - (base - gWanwanAnchorOffsetY);
            // Reject the whole step that would exceed the 60-pixel tether.
            if (scaled(dx, dx) + scaled(dy, dy) > 0xe10000) {
                taut = true;
                wave = 0x8000;
                waveAngle = 0;
                pivot.vx = pivot.vy = 0;
            } else {
                pivot.x = x;
                pivot.y = y;
            }
        }
        if (age >= 0x80) {
            phase = Recover;
            age = 0;
            targetPitch = 0;
            hops = 0;
        }
    } else {
        bool returning = phase == Recover;
        if (returning) {
            pivot.vx = std::clamp(pivot.vx + gWanwanAccelerationXByFacing[left], gWanwanMaxVelocityXByFacing[1],
                                  gWanwanMaxVelocityXByFacing[0]);
        }
        pivot.vy = std::min(pivot.vy + (returning || phase == Released ? 0x300 : 0x80), 0x8000);
        pivot.x += pivot.vx;
        pivot.y += pivot.vy;
        if ((phase == Patrol || returning) && std::abs(pivot.x - home) > 0x3c000) {
            pivot.x -= pivot.vx;
            pivot.vx = -pivot.vx;
            left = !left;
        }
        if (pivot.y > ground && pivot.vy > 0) {
            pivot.y = ground;
            if (phase == Released) {
                pivot.vy = -0x4000;
                ground -= 0x20000;
            } else if (phase == Aim) {
                // Two complete hops once the jaws face the target.
                if (std::abs(yaw) >= 0x3e00 && !--hops) {
                    auto [c, s] = turnAt(angle);
                    pivot.vx = c * 8;
                    pivot.vy = -s * 8;
                    phase = Lunge;
                    age = 0;
                    taut = false;
                } else {
                    pivot.vy = -0xa00;
                }
            } else if (returning && !hops) {
                left = pivot.x < home;
                pivot.vx = left ? -std::abs(pivot.vx) : std::abs(pivot.vx);
                pivot.vy = -0x2000;
                ++hops;
            } else {
                pivot.vy = returning ? -0x2000 : -0xa00;
                int progress = left ? home - pivot.x : pivot.x - home;
                if (progress >= (returning ? 0x8000 : 0)) {
                    int target = std::uint16_t(ComputeAngleFromComponents(pivot.y - player.y, player.x - pivot.x));
                    target = target > 0xc000 ? 0 : std::min(0x8000, target);
                    if (target <= 0xe38 || target >= 0x71c8) {
                        target += (target <= 0xe38 ? 1 : -1) * int(random.choose(2)) * 0x1000;
                    }
                    if ((left ? target > 0x4000 : target < 0x4000) || (!returning && chosen)) {
                        angle = left ? std::max(0x5800, target) : std::min(0x2800, target);
                        targetPitch = left ? angle - 0x8000 : -angle;
                        pivot.vx = 0;
                        pivot.vy = -0xa00;
                        phase = Aim;
                        age = 0;
                        hops = 2;
                    } else {
                        left = !left;
                        chosen = true;
                        if (returning) {
                            patrol();
                        } else {
                            pivot.vx = -pivot.vx;
                        }
                    }
                }
            }
        }
    }
    yaw =
        std::clamp(yaw + gWanwanYawPerCallByFacing[left], int(gWanwanEndYawByFacing[1]), int(gWanwanEndYawByFacing[0]));
    pitch += std::clamp(targetPitch - pitch, -0x200, 0x200);
    moveChain();
}
void ChainChomp::moveChain() {
    int x = pivot.x, y = pivot.y;
    int floor = at.y * unit - gWanwanAnchorOffsetY;
    if (phase == Lunge) {
        if (taut) {
            if (wave) {
                int amplitude = scaled(wave, turnAt(waveAngle)[1]);
                int theta = 0x924;
                for (auto &link : links) {
                    link.y = link.vy - scaled(amplitude, turnAt(theta)[1]);
                    theta += 0x1249;
                }
                waveAngle += 0x2000;
                wave = std::max(0, wave - (wave >> 4) - 0x200);
                if (!wave) {
                    for (auto &link : links) {
                        link.y = link.vy;
                    }
                }
            }
            return;
        }
        auto [c, s] = turnAt(ComputeAngleFromComponents(floor - y, at.x * unit - x));
        int gap = 4;
        for (auto &link : links) {
            x += gap * c;
            y += gap * s;
            link.x = x;
            link.y = std::min(floor, y);
            link.vy = link.y; // Keep the resting position during the wave.
            gap = 8;
        }
        return;
    }
    if (phase == Recover && !age) {
        for (auto &link : links) {
            link.vy = 0;
        }
    }
    int spacing = (phase == Released ? 4 : 8) * unit;
    int reach = spacing / 2;
    unsigned index = age;
    if (phase == Released) {
        trail[index & 15] = pivot.y;
    }
    for (auto &link : links) {
        link.x = std::clamp(link.x, x - reach, x + reach);
        if (phase == Released) {
            link.y = trail[(index - 1) & 15];
            index -= 2;
        } else {
            link.vy = std::min(link.vy + 0x300, 0x8000);
            link.y += link.vy;
            int bottom = std::min(floor, y + reach);
            if (link.y > bottom) {
                link.y = bottom;
                link.vy = 0;
            }
        }
        x = link.x;
        y = link.y;
        reach = spacing;
    }
}

void Stage::advanceChainChomps(Course::ViewOrigin view, const Body &before, bool diving) {
    advanceScatterCoins();
    for (auto &h : chainChomps) {
        if (h.phase == ChainChomp::Gone) {
            continue;
        }
        int x = h.at.x * unit, y = h.at.y * unit;
        // The anchor owns both models. Keep a sunken post's progress
        // across despawn without advancing a distant character.
        bool nearby = h.at.x >= view.x - 248 && h.at.x <= view.x + 256 + 248 && h.at.y >= view.y - 140 &&
                      h.at.y <= view.y + 192 + 140 + 54;
        if (!nearby && h.phase != ChainChomp::Released && !(h.sink % 8)) {
            if (h.visible()) {
                auto sink = h.sink;
                h = {h.at};
                h.sink = sink;
            }
            continue;
        }
        if (h.phase != ChainChomp::Released) {
            int top = h.postTop();
            // WanwanAnchor::RefreshBoundsFromHeight changes just the
            // upper face. A normal pound lowers it 16 px over eight ticks.
            if (h.sink % 8 && ++h.sink == 24) {
                h.release();
                for (unsigned i = 0; i < 3; ++i) {
                    auto bits = underwaterRandom.advance() >> 16;
                    int speed = bits & 0xfff;
                    int vy = -gScatterVelocityYByRandom[(bits >> 4) & 7] - 2 * unit;
                    scatterCoins.push_back({{x, y, bits & 1 ? -speed : speed, vy}});
                }
            } else if (player.x > x - 14 * unit && player.x < x + 13 * unit && player.y >= top &&
                       player.y - height() < y + 15 * unit) {
                if (before.y <= top && player.vy >= 0) {
                    player.grounded = true;
                    player.vy = 2 * unit;
                    player.y = h.postTop();
                    floorShape = flat;
                    if (diving && !(h.sink % 8)) {
                        ++h.sink;
                    }
                } else if (before.x <= x - 14 * unit || before.x >= x + 13 * unit) {
                    player.x = before.x < x ? x - 14 * unit : x + 13 * unit;
                    player.vx = 0;
                } else if (before.y - height() >= y + 15 * unit && player.vy < 0) {
                    player.y = y + 15 * unit + height();
                    player.vy = 0;
                }
            }
        }
        h.advance(player, underwaterRandom);
        if (h.phase == ChainChomp::Released &&
            (std::abs(h.pivot.x - x) > 512 * unit || h.pivot.y < (course->top - 256) * unit)) {
            h.phase = ChainChomp::Gone;
            continue;
        }
        auto [cx, cy] = h.centre();
        int dx = std::max(0, std::abs(cx - player.x) - 6 * unit);
        int dy = std::max(0, std::abs(cy - (player.y - height() / 2)) - height() / 2);
        constexpr int radius = 12 * unit;
        if (!star && dx < radius && dy < radius &&
            std::int64_t(dx) * dx + std::int64_t(dy) * dy < std::int64_t(radius) * radius && takeEnemyHit()) {
            return;
        }
    }
}

void Stage::advanceScatterCoins() {
    if (!scatterCoins.empty()) {
        auto bounds = standingBounds(form);
        advanceAndErase(scatterCoins, [&](ScatterCoin &coin) {
            // Coin::AdvanceScatter initializes the vertical drop on entry.
            // Gravity, collection and the lifetime start on the next step.
            if (coin.entering) {
                coin.entering = false;
                return false;
            }
            auto &b = coin.body;
            if ((coin.landings || b.vy >= 0) && touchesCoin(player, b, bounds)) {
                addCoin();
                return true;
            }
            b.vy = std::min(8 * unit, b.vy + 0x280);
            bool rising = b.vy < 0;
            move<Probes::Flung>(b);
            if (b.grounded) {
                if (coin.landings < 3) {
                    b.vy = -gLandingVelocityY[++coin.landings];
                } else {
                    b.vx = 0;
                }
            } else if (rising && !b.vy) {
                b.vy = 2 * unit;
            }
            return ++coin.age == COIN_LIFETIME_FRAMES || b.row() > course->top + course->height + 64;
        });
    }
}
void Stage::advanceWhomps(int viewX, const Body &before, bool diving) {
    advanceScatterCoins();
    auto &p = player;
    auto hurt = [&] {
        if (!protection && !exitProtection && !transform && !deathTicks) {
            if (!largeBody(form)) {
                die();
            } else {
                pound = {};
                changeForm(Form::Small);
                protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
                recovery = 2;
            }
        }
    };
    auto contact = [&](Whomp &w, int x, int floor, bool large, bool left) {
        // Battan resolves the previous frame's contacts before moving.
        int feet = floor + w.offset;
        auto &bounds = playerRect(form);
        if (w.solid()) {
            int centre = x + (large ? (left ? -28 : 28) * unit : 0);
            int width = (large ? 48 * unit : 14 * whompScale) + bounds.halfWidth;
            int top = feet - (large ? 20 * unit : 9 * whompScale);
            int dx = p.x - centre;
            if (std::abs(dx) < width && p.y >= top && p.y - 2 * bounds.halfHeight < feet - (large ? 0 : whompScale)) {
                bool above = before.y <= top && p.vy >= 0;
                if (star || (above && diving)) {
                    if (star) {
                        advanceChain(starChainCount);
                    }
                    w.phase = Whomp::Broken;
                    w.tick = 0;
                } else if (above) {
                    p.y = top;
                    p.vy = 0;
                    p.grounded = true;
                } else if (w.phase == Whomp::Tilt) {
                    hurt();
                } else {
                    p.x = centre + (dx < 0 ? -width : width);
                    p.vx = 0;
                }
            }
        } else if (large && (w.phase == Whomp::Waiting || w.phase == Whomp::Tilt) &&
                   std::abs(p.x - x) < 32 * unit + bounds.halfWidth && p.y >= feet - 92 * unit &&
                   p.y - 2 * bounds.halfHeight < feet) {
            // AdvanceJumpThenTiltToLimit and the recovery clip suppress damage.
            if (star) {
                advanceChain(starChainCount);
                w.phase = Whomp::Broken;
                w.tick = 0;
            } else {
                hurt();
            }
        }
        if (w.phase == Whomp::Broken && w.tick < 4) {
            unsigned bits = underwaterRandom.advance() >> 16;
            int speed = bits & 0xfff;
            int vy = -gScatterVelocityYByRandom[(bits >> 4) & 7] - unit;
            scatterCoins.push_back(
                {{x + gBattanCoinOffsetXByFacing[left], feet - 4 * unit, bits & 1 ? -speed : speed, vy}});
            ++w.tick;
        }
    };
    for (size_t i = 0; i < whomps.size(); ++i) {
        auto &w = whomps[i];
        const auto &at = course->whomps[i];
        if (w.solid() || w.phase == Whomp::Broken) {
            contact(w, at.x * unit, at.y * unit, false, true);
        }
        w.advance(std::abs(p.x - at.x * unit));
    }
    if (!course->whompPatrol) {
        return;
    }
    const auto &at = *course->whompPatrol;
    if (guard.state == WhompPatrol::Hidden) {
        constexpr int margin = 32 + viewPaddingX / unit;
        if (at.x >= viewX - margin && at.x <= viewX + 256 + margin) {
            guard.start(at.x * unit, p.x);
        }
        return;
    }
    if (guard.motion.phase == Whomp::Broken && guard.motion.tick == 4) {
        return;
    }
    if (guard.x < (viewX - 192) * unit || guard.x > (viewX + 448) * unit) {
        guard = {};
        return;
    }
    int floor = at.y * unit;
    contact(guard.motion, guard.x, floor, true, guard.left);
    if (guard.motion.phase != Whomp::Broken) {
        int vx = guard.velocity();
        bool edge = vx && !flags(guard.x + vx + gBattanTileOffsetXByFacing[guard.left], floor + 4 * unit);
        guard.advance(p.x, edge);
    }
}

void DryBones::advanceShake() {
    shakeKaron(*this);
    if (!shaking()) {
        mNodeAngle = 0;
    }
}

void Stage::advanceBones(int viewY, bool diving) {
    auto &p = player;
    const int right = cameraX + 256 + (ropes.empty() ? 64 : 48);
    for (size_t i = 0; i < dryBones.size(); ++i) {
        auto &k = dryBones[i];
        auto &b = k.body;
        auto spawn = course->dryBones[i];
        if (k.removed) {
            continue;
        }
        if (!k.direction) {
            if (viewY >= spawn.y + 32 || viewY + 256 < spawn.y || cameraX > spawn.x + 64 || right <= spawn.x - 8) {
                continue;
            }
            k.direction = p.column() < spawn.x ? -1 : 1;
            b = {spawn.x * unit, spawn.y * unit};
            if (ticks) {
                continue;
            }
        }
        if (b.row() > viewY + 512 || b.row() < viewY - 320 || b.column() < cameraX - 320 ||
            b.column() >= cameraX + 576) {
            k = {};
            continue;
        }
        auto old = b;
        ++k.age;
        if (k.down && !--k.down) {
            k.age = 0;
        }
        int drift = roomRules.conveyors ? beltSpeed(b) : 0;
        bool waiting = k.turn || k.down || k.shaking();
        // Karon retains the belt velocity on leaving a moving edge.
        int walk = roomRules.conveyors && !b.grounded && k.age > 1 ? b.vx : gKaronVelocityXByFacing[k.direction < 0];
        b.vx = drift + (waiting ? 0 : walk);
        int step = b.vx;
        b.vy = std::min(4 * unit, b.vy + 0x300);
        move<Probes::CenterFoot>(b);
        if (!b.grounded && course->liftTower()) {
            landOnLift(b, old.y, false);
        }
        // Karon has a single floor sensor and turns in place when
        // the next step would take it off the supporting line.
        if (!b.grounded) {
            for (unsigned j : activeStones) {
                auto &m = stones[j];
                auto &s = course->stones[j];
                if (old.y < m.y - 2 * unit || old.y > m.y + (old.grounded ? 2 : 32) * unit || s.scan == 1 ||
                    b.x < m.x - m.shift + unit || b.x > m.x - m.shift + (s.width - 2) * unit) {
                    continue;
                }
                b.x += m.shift;
                b.y = m.y;
                b.vy = 0;
                b.grounded = true;
                break;
            }
        }
        if (k.shaking()) {
            k.advanceShake();
        } else if (k.turn) {
            --k.turn;
        } else if (old.grounded && !b.grounded && drift) {
            b.vx = drift;
        } else if (!k.down && ((old.grounded && !b.grounded) || b.vx != step)) {
            b = old;
            k.direction = -k.direction;
            k.turn = 0x2000 / gKaronRotateYawPerCallByFacing[0];
        }
        const auto &box = spawn.large ? gLargeKaronColliderParams : gKaronColliderParams;
        int top = b.y - box.y - box.halfHeight;
        if (k.down || !ticks || std::abs(b.x - p.x) >= 6 * unit + box.halfWidth || p.y <= top ||
            p.y - b.y >= height() - unit) {
            continue;
        }
        if (star) {
            advanceChain(starChainCount);
            k.removed = true;
        } else if (diving || (p.vy > 0 && !p.grounded && p.y - top < gStompReachLimits[1][0])) {
            ++stomps;
            // A regular bounce on a giant Dry Bones skips chain scoring.
            if (!spawn.large || diving) {
                advanceChain(stompChainCount);
            }
            if (spawn.large && !diving) {
                // A second stomp restarts the sequence at its current angle.
                k.mNodeAngleIndex = 0;
                b.vx = b.vy = 0;
            } else {
                k.turn = k.age = 0;
                k.mNodeAngleIndex = 12;
                k.mNodeAngle = 0;
                // Collapse and reassembly clips run at half speed.
                int hold = diving && !spawn.large ? bonePoundHold : boneHold;
                k.down = 2 * 50 + hold + 2 * 70;
            }
            if (!diving) {
                startFall = jumping = false;
                groundTimer = 0;
                afterStomp = true;
                p.vy = -(stats.mJumpSpeed + boneBounce);
            }
        } else if (!protection && !exitProtection) {
            pound = {};
            if (!largeBody(form)) {
                die();
            } else {
                changeForm(Form::Small);
                protection = 60;
            }
            return;
        }
    }
}

void Seesaw::advance(int riderSide) {
    advanceBoard(angle, speed, acceleration, -2 * riderSide);
    turn = turnAt(angle);
}

namespace {
// AngleLine::SetupFromArgs attaches a 264-pixel line eight pixels
// above the pivot. Its local X axis runs along the tilted platform.
constexpr int boardHalf = 132;
int boardLeft(const Seesaw &s) {
    return s.pivot.x * unit - boardHalf * s.turn[0] - 8 * s.turn[1];
}
int boardTop(const Seesaw &s) {
    return s.pivot.y * unit + boardHalf * s.turn[1] - 8 * s.turn[0];
}

struct Line {
    int left, top, dx, dy, angle;
};

// LineAttachment::TrySnapToRotatedLine, for ordinary single-player
// boards. Angle truncation must follow negation for the inverse turn.
template <bool deep = false> int snap(const Line &line, const Body &p, int oldX, int oldY) {
    auto [left, top, dx, dy, angle] = line;
    auto [c, sn] = turnAt(-angle);
    int x = p.x - left, y = top - p.y;
    int d = scaled(x, c) - scaled(y, sn);
    int depth = scaled(x, sn) + scaled(y, c);
    if (d < 0 || depth > unit || depth < -(deep ? 16 : 8) * unit || (p.grounded && depth >= 0)) {
        return -1;
    }
    int span = scaled(dx, c) - scaled(dy, sn);
    if (d >= span || (!deep && scaled(oldX - left, sn) + scaled(top - oldY, c) <= -unit)) {
        return -1;
    }
    return d;
}

// LineAttachment::TrySnapToSlopedLine projects vertically, then holds
// the distance along the segment through the next rotation. Preserve the
// fixed12 intermediate rounding, even for nearly horizontal platforms.
bool projectSloped(const Line &line, const Body &p, int &rise) {
    int x = p.x - line.left;
    if (x < 0 || x >= line.dx) {
        return false;
    }
    rise = line.dy ? divideFixed(scaled(x, line.dy), line.dx) : 0;
    int depth = p.y - (line.top - rise);
    return depth >= -unit && depth <= 8 * unit && (!p.grounded || depth > 0);
}

int snapSloped(const Line &line, const Body &p) {
    int x = p.x - line.left, rise;
    if (!projectSloped(line, p, rise)) {
        return -1;
    }
    // At rest the contact distance is just the horizontal offset.
    if (!rise) {
        return x;
    }
    return int(std::sqrt(double(x) * x + double(rise) * rise) + 0.5);
}
} // namespace

std::array<std::int16_t, 2> fixedTurn(std::uint16_t angle) {
    return turnAt(angle);
}

// TogeMetBody compares two points 56 quarter-pixel steps apart and
// positions the feet halfway along that path. A 14-pixel span on the
// cave's tile edges can cross at most one corner. Keep its two runs
// instead of copying all 64 samples of the original circular buffer.
namespace {
// Only 55 intermediate tilts occur. Resolve the decomp's
// seven-bit FX_Atan2Idx ratio at compile time.
constexpr auto beetleTilt = [] {
    std::array<int, 56> result{};
    for (int p = 1; p < 56; ++p) {
        int q = 56 - p;
        int tilt = FX_AtanIdxTable_[128 * std::min(p, q) / std::max(p, q)];
        result[p] = p > q ? 0x4000 - tilt : tilt;
    }
    return result;
}();
constexpr int beetleStep = Body::unit / 4;
constexpr int alongX[]{beetleStep, 0, -beetleStep, 0};
constexpr int alongY[]{0, -beetleStep, 0, beetleStep};
} // namespace
void SpikyBeetle::reverse() {
    int previous = (side - turn) & 3;
    headX -= direction * (alongX[side] * progress + alongX[previous] * (56 - progress));
    headY -= direction * (alongY[side] * progress + alongY[previous] * (56 - progress));
    direction = -direction;
    side = previous;
    if (turn) {
        turn = -turn;
        progress = 56 - progress;
    }
    pause = 16;
}
void Stage::advanceBeetles(int viewX, int halfWidth, int halfHeight) {
    auto &spawns = course->beetles;
    while (firstBeetle && spawns[firstBeetle - 1].x >= viewX - 48) {
        --firstBeetle;
    }
    while (firstBeetle < spawns.size() && spawns[firstBeetle].x < viewX - 48) {
        ++firstBeetle;
    }
    for (size_t i = firstBeetle; i < spawns.size() && spawns[i].x <= viewX + 304; ++i) {
        if (beetleSpawned[i]) {
            continue;
        }
        const auto [x, y, side, dir] = spawns[i];
        int hx = x * unit + dir * 28 * alongX[side], hy = y * unit + dir * 28 * alongY[side];
        beetleSpawned[i] = true;
        if (flags(hx - alongY[side], hy + alongX[side]) & 0x08190000) {
            auto &a = beetles.emplace_back();
            a.headX = hx;
            a.headY = hy;
            a.side = side;
            a.direction = dir;
            a.spawn = i;
        }
    }
    std::erase_if(beetles, [&](SpikyBeetle &a) {
        if (a.pause) {
            --a.pause;
        } else {
            int dir = a.direction;
            int dx = alongX[a.side], dy = alongY[a.side];
            if (!((dx ? a.headX : a.headY) & (tileSize - 1))) {
                // Test the outside cell first for an inside corner, then
                // wrap around the end of the support if the next cell is air.
                int x = a.headX + dir * dx, y = a.headY + dir * dy;
                if (flags(x + dy, y - dx) & 0x08190000) {
                    a.turn = dir;
                } else if (!(flags(x - dy, y + dx) & 0x88b90000)) {
                    a.turn = -dir;
                }
                a.side = (a.side + a.turn) & 3;
                dx = alongX[a.side];
                dy = alongY[a.side];
            }
            a.headX += dir * dx;
            a.headY += dir * dy;
            if (a.turn && ++a.progress == 56) {
                a.progress = a.turn = 0;
            }
            int previous = (a.side - a.turn) & 3;
            int back = std::max(0, 28 - a.progress);
            a.body.x = a.headX - dir * (dx * (28 - back) + alongX[previous] * back);
            a.body.y = a.headY - dir * (dy * (28 - back) + alongY[previous] * back);
            if (a.body.column() < viewX - 64 || a.body.column() > viewX + 320) {
                beetleSpawned[a.spawn] = false;
                return true;
            }
            int angle = previous * 0x4000;
            angle += a.turn * beetleTilt[a.progress];
            a.rotation = turnAt(angle);
            a.centerX = a.body.x - 8 * a.rotation[1];
            a.centerY = a.body.y - 8 * a.rotation[0];
        }
        if (++a.frame == 30) {
            a.frame = 0;
        }
        if (std::abs(player.x - a.centerX) < halfWidth + 6 * unit && player.y > a.centerY - 6 * unit &&
            player.y - 2 * halfHeight < a.centerY + 6 * unit) {
            if (star) {
                advanceChain(starChainCount);
                return true;
            }
            if (!deathTicks && !transform) {
                hitHazard();
            }
        }
        return false;
    });
    for (size_t i = 0; i < beetles.size(); ++i) {
        auto &a = beetles[i];
        for (size_t j = 0; j < i; ++j) {
            auto &b = beetles[j];
            int dx = b.centerX - a.centerX, dy = b.centerY - a.centerY;
            if (std::abs(dx) >= 12 * unit || std::abs(dy) >= 12 * unit) {
                continue;
            }
            auto approaching = [&](const SpikyBeetle &e) {
                return e.direction *
                       ((e.side & 1) ? dy * (alongY[e.side] / beetleStep) : dx * (alongX[e.side] / beetleStep));
            };
            if (!a.pause && approaching(a) > 0) {
                a.reverse();
            }
            if (!b.pause && approaching(b) < 0) {
                b.reverse();
            }
        }
    }
}

// TileMapView::AdvanceToNextPathPoint projects the current node's
// rates onto the next segment. Resolve the direction once per bend.
void PathScroll::select(std::span<const Course::ScrollPoint> points) {
    auto a = points[segment], b = points[segment + 1];
    // FX_Atan2Idx uses seven fractional bits for the slope, unlike
    // the more precise angle lookup used by the player and enemies.
    int dx = b.x - a.x, dy = b.y - a.y;
    int ax = std::abs(dx), ay = std::abs(dy);
    // The loader rejects coincident nodes. Reflect the angle before
    // the 16-bit table lookup so negative slopes round the same way.
    int index = std::min(ax, ay) * 128 / std::max(ax, ay);
    int angle = gAngleByRatioTable[index * 8];
    if (ax < ay) {
        angle = 0x4000 - angle;
    }
    if (dx < 0) {
        angle = 0x8000 - angle;
    }
    auto [c, s] = turnAt(dy < 0 ? -angle : angle);
    auto project = [&](Axis &axis, int factor) {
        axis.target = scaled(a.speed, factor);
        if (axis.target) {
            axis.step = scaled(a.acceleration, factor);
        }
    };
    project(x, c);
    project(y, s);
}

void PathScroll::Axis::advance(int limit) {
    velocity = target ? std::min(velocity + step, target) : std::max(velocity - step, 0);
    pos = std::min(pos + velocity, limit);
}

void PathScroll::advance(const Course &room) {
    // Keep subpixel positions through every bend.
    auto &path = room.scrollPath;
    if (segment + 1 == path.size()) {
        return;
    }
    auto point = path[segment + 1];
    if (room.liftTower()) {
        // The tower's nine path points drive the camera independently
        // of the lift, which only moves after its first rider lands.
        int rate = std::abs(y.step);
        y.velocity += std::clamp(y.target - y.velocity, -rate, rate);
        y.pos = std::max(y.pos + y.velocity, room.top * unit);
        if (y.pos > (point.y - 96) * unit) {
            return;
        }
    } else if (room.switchbackCourse()) {
        // AdvancePathOffset keeps the previous signed acceleration
        // while braking on the axis that has stopped driving the view.
        auto reached = [](Axis &axis, int start, int end, int goal) {
            if (axis.target) {
                int v = axis.velocity + axis.step;
                axis.velocity = axis.target > 0 ? std::min(v, axis.target) : std::max(v, axis.target);
            } else {
                int v = axis.velocity - axis.step;
                axis.velocity = axis.step > 0 ? std::max(v, 0) : std::min(v, 0);
            }
            axis.pos = std::clamp(axis.pos + axis.velocity, start * unit, end * unit);
            return !axis.step || (axis.step > 0 ? axis.pos >= goal * unit : axis.pos <= goal * unit);
        };
        bool horizontal = reached(x, room.left, room.left + room.width - 256, point.x - 128);
        bool vertical = reached(y, room.top, room.top + room.height - 192, point.y - 96);
        if (!horizontal || !vertical) {
            return;
        }
    } else {
        x.advance((room.left + room.width - 256) * unit);
        y.advance((room.top + room.height - 192) * unit);
        if (x.pos < (point.x - 128) * unit || y.pos < (point.y - 96) * unit) {
            return;
        }
    }
    ++segment;
    if (segment + 1 < path.size()) {
        select(path);
    }
}

void GroundPlant::advance(int column, int centerRow) {
    // Pakkun starts turning one tick after activation. A single ratio
    // lookup gives the target yaw, including near-vertical approaches.
    if (++age == 0) {
        return;
    }
    if (shooting) {
        // Attack and recovery take 100 and 12 frames at half speed.
        age %= 2 * cycleFrames;
        int target = age < 2 * attackFrames ? (column < base.column() ? -0x2000 : 0x2000) : 0;
        yaw += std::clamp(target - yaw, -0x200, 0x200);
        return;
    }
    age %= 180;
    int target = ComputeAngleFromComponents(column - base.column(), std::abs(centerRow - base.row()));
    ApproachTargetAngleByDivisorNoMin(&yaw, target, 16, 0x200);
}

std::array<std::int16_t, 2> Stage::slideTurn() const {
    // The actor shader mirrors the pose after the rotation.
    auto slope = slopeSteps[floorShape];
    return {std::int16_t(slope.cosine), std::int16_t(facing * slope.sine)};
}

void Stage::advanceLaunchers(int oldX, int oldY) {
    auto &p = player;
    spin.driven = false;
    // FrameCycles holds each quarter turn for twelve frames, then
    // advances it for three eight-frame intervals.
    unsigned phase = ticks % 36;
    auto target = std::int16_t((ticks / 36) * 0x4000 + (phase < 12 ? 0 : (phase - 11) * 0x2aa));
    spin.idleAngle = target;
    for (auto &pad : launchers) {
        int center = pad.top.x * unit, dx = p.x - center;
        // Idle pads share the frame-cycle angle. The first contact tick
        // initializes angle and speed before the rider can drive the pad.
        // Finish any pending return or compression even off camera.
        if (std::abs(dx) > 20 * unit && !pad.returning && !pad.occupied && !pad.timer && !pad.depression) {
            continue;
        }
        // The contact pass records a rider before the next platform
        // update. A stationary rider then follows its driven position.
        bool driven = pad.driving, occupied = pad.occupied;
        int speed = pad.speed;
        rotatePad(pad, target, phase >= 12);
        if (pad.timer) {
            --pad.timer;
        }
        pad.depression = pad.timer ? std::min(0x6d36, pad.depression + unit) : std::max(0, pad.depression - 3 * unit);
        pad.occupied = pad.driving = false;
        int top = pad.top.y * unit + pad.depression, bottom = (pad.top.y + 17) * unit;
        if (std::abs(dx) > 20 * unit) {
            continue;
        }
        if (std::abs(dx) < 17 * unit && p.vy >= 0 && oldY <= top + unit && p.y >= top - unit) {
            pad.occupied = spin.driven = p.grounded = true;
            pad.driving = occupied;
            pad.timer = 8;
            p.y = top;
            p.vy = 2 * unit;
            floorShape = flat;
            groundTimer = 0;
            if (driven && !p.vx) {
                if (speed) {
                    p.x = center + scaled(dx, turnAt(0x1000)[0]);
                }
                spin.angle += speed + 0x600;
            }
        } else if (std::abs(dx) < 17 * unit && p.vy < 0 && oldY - height() >= bottom && p.y - height() <= bottom) {
            p.y = bottom + height();
            p.vy = 0;
        } else if (p.y > top + 4 * unit &&
                   p.y - (form == Form::Mini    ? 6
                          : form == Form::Small ? 11
                                                : 19) *
                               unit <
                       bottom &&
                   std::abs(oldX - center) >= 20 * unit) {
            p.x = center + (dx < 0 ? -20 : 20) * unit;
            p.vx = 0;
        }
    }
}

// ResolveSandTornadoContact locks lateral input in the 128 x 112
// collider. Store the original signed radius so the orbit contracts
// independently of the player's projected X each tick.
void Stage::touchTornado(int halfWidth) {
    auto &p = player;
    if (cannon.phase != Cannon::Free || pipe() != Pipe::None || dying()) {
        return;
    }
    for (const auto &at : course->tornadoes) {
        int offset = p.x - at.x * unit;
        if (std::abs(offset) >= 64 * unit + halfWidth || p.y < (at.y - 112) * unit || p.y - height() >= at.y * unit) {
            continue;
        }
        spin = {};
        spin.active = true;
        spin.tornado = &at;
        spin.offset = offset;
        spin.liftDelay = 9; // Contact decrements the initial ten once.
        p.vx = p.vy = 0;
        p.grounded = sinking = sandJump = jumping = startFall = false;
        pound = {};
        forcedRise = jumpStage = jumpChain = turnTicks = turned = groundTimer = 0;
        landing = -1;
        return;
    }
}

void Stage::advanceSpin(Controls input) {
    auto &p = player;
    if (auto at = spin.tornado) {
        if (p.y < (at->y - 112) * unit) {
            // AdvanceGuidedThenSpinJump supplies a different launch
            // velocity and turn rate from a spinning platform.
            spin.tornado = nullptr;
            p.vy = -0x5800;
            p.vx = spin.exitSpeed;
            spin.speed = 0x1000;
        } else {
            spin.angle += 0x800;
            int amount = std::clamp(std::abs(spin.offset) / 2, 0x100, 0x2000);
            spin.offset -= std::clamp(spin.offset, -amount, amount);
            int x = at->x * unit + scaled(spin.offset, turnAt(spin.angle)[0]);
            spin.exitSpeed = x < p.x ? -0x800 : 0x800;
            p.x = x;
            if (spin.liftDelay) {
                --spin.liftDelay;
            }
            p.vy = spin.liftDelay ? 0 : -unit;
        }
        return;
    }
    if (!spin.active) {
        spin.active = true;
        spin.speed = spinSpeed;
        p.vy = -spinLaunch;
        jumpStage = jumpChain = turnTicks = turned = groundTimer = 0;
        jumping = startFall = false;
        landing = -1;
    }
    if (input.direction) {
        facing = input.direction;
    }
    p.vx = accelerate(p.vx, input, false, flat, 0, true);
    if (!spin.diving && !input.direction && input.vertical > 0 && p.vy > 0) {
        spin.diving = true;
        p.vx = 0;
    }
    if (spin.diving) {
        spin.speed = std::min(spin.speed + 0x400, 0x6000);
    }
    spin.angle += spin.speed;
    if (forcedRise) {
        --forcedRise;
    } else {
        const auto &a = gVerticalAccelerationTables[0];
        int delta = p.vy < 0 ? -a[8] : spin.diving ? 0x400 : -a[7];
        p.vy = std::min(p.vy + delta, spin.diving ? 0x4000 : 0xc00);
    }
}

// The ROM stores the caps out of order. After sorting at load, only
// advance either end of the interval as the camera crosses a cap.
// Include the full enemy activation margin and the longest half-line.
void Stage::selectSprings(int viewX) {
    int left = viewX - 144, right = viewX + 256 + 144;
    while (firstSpring && springs[firstSpring - 1].x >= left) {
        --firstSpring;
    }
    while (firstSpring < springs.size() && springs[firstSpring].x < left) {
        auto &s = springs[firstSpring++];
        s.amplitude = s.displacement = 0;
    }
    while (lastSpring < springs.size() && springs[lastSpring].x <= right) {
        ++lastSpring;
    }
    while (lastSpring && springs[lastSpring - 1].x > right) {
        auto &s = springs[--lastSpring];
        s.amplitude = s.displacement = 0;
    }
}

void Stage::advanceSprings(int oldY, bool pressed) {
    auto &p = player;
    if (pressed) {
        recentJump = springBoost;
    } else if (recentJump) {
        --recentJump;
    }
    for (size_t i = firstSpring; i < lastSpring; ++i) {
        auto &s = springs[i];
        if (s.amplitude) {
            s.angle += 0x2000;
            s.amplitude -= 0x100;
            s.displacement = scaled(s.amplitude, -turnAt(s.angle)[1]);
        }
        // The attachment line stays fixed while the mesh oscillates.
        if (p.vy < 0 || !s.catches(p.x, oldY, p.y)) {
            continue;
        }
        s.amplitude = 0x4000;
        s.angle = s.displacement = 0;
        p.y = s.y * unit;
        p.vy = -0x4000;
        p.grounded = riding = startFall = spin.diving = false;
        if (spin.active) {
            // A spring ends a dive. Resume the ordinary platform spin
            // instead of carrying the accelerated turn into the rebound.
            spin.speed = spinSpeed;
        }
        groundTimer = 0;
        forcedRise = springFrames - 1;
        boostWindow = spin.active ? 0 : springBoost;
        springRise = !spin.active;
        boost = recentJump != 0;
        pound = {};
    }
    if (boostWindow) {
        boost |= pressed;
        if (!--boostWindow && boost) {
            p.vy = -0x4c00;
            forcedRise = springFrames - 1;
        }
    }
}

RockingMushroom::RockingMushroom(Course::Mushroom spawn) : spawnY(spawn.y) {
    auto settings = decodeCap(spawn.settings);
    x = spawn.x * unit;
    minimum = settings.oscillating ? settings.minimum : gMinHeights[0] + settings.extra;
    base = (spawn.y + 12) * unit + minimum + (settings.oscillating ? settings.extra : 0);
    halfWidth = (16 * settings.width + 14) * unit;
    width = settings.width;
    texture = settings.texture;
    heightAmplitude = settings.oscillating ? settings.extra / 2 : 0;
    angleAmplitude = settings.amplitude;
    // Signed six-bit rate multiplied by 64 in DS angle units.
    waveStep = (int((spawn.settings & 63) ^ 32) - 32) * 64;
    waitForRider = spawn.travels || (spawn.settings & 0x80000);
    if (spawn.travels) {
        travel.home = x;
        travel.speed = (int(spawn.settings >> 24 & 15) + 1) * 0x400;
        travel.fullHeight = heightAmplitude;
        travel.fullAngle = angleAmplitude;
    }
    reset();
}

void RockingMushroom::reset() {
    previousHeight = 0;
    phase = angle = 0;
    if (travel.speed) {
        x = travel.home;
        travel.velocity = 0;
        travel.positive = false;
        travel.cycle = 0;
        phase = 0x8000;
        heightAmplitude = 8 * unit;
        angleAmplitude = 0x300;
    }
    height = minimum;
    turn = turnAt(0);
    active = false;
    rocking = !waitForRider;
}

void RockingMushroom::advance(bool occupied) {
    if (!rocking) {
        rocking = occupied;
        return;
    }
    phase += waveStep;
    refresh();
}

void RockingMushroom::advanceTravel(CourseRandom &random) {
    auto &t = travel;
    if (t.velocity >= 0) {
        t.velocity = std::min(t.velocity + 0x200, t.speed);
    } else {
        t.velocity = std::max(t.velocity - 0x200, -t.speed);
    }
    x += t.velocity;
    phase += waveStep;
    if (t.positive ? phase >= 0x8000 : phase > 0 && phase < 0x8000) {
        unsigned bits = random.advance() >> 16;
        t.positive = bits & 16;
        phase = t.positive ? 0 : 0x8000;
        // Here each half wave lasts 74 ticks, longer than both
        // 16-tick hold periods in TravelingRockingMushroom.
        if (t.cycle == 0) {
            angleAmplitude += 0x40;
            heightAmplitude += 4 * unit;
            ++t.cycle;
        } else if (t.cycle == 1) {
            angleAmplitude = t.fullAngle;
            heightAmplitude = t.fullHeight / 2;
            ++t.cycle;
        } else {
            angleAmplitude = (bits & 256) ? t.fullAngle * 2 : t.fullAngle;
            heightAmplitude = (bits & 2) ? t.fullHeight : t.fullHeight / 2;
        }
    }
    refresh();
}

void RockingMushroom::refresh() {
    if (heightAmplitude) {
        height = minimum + heightAmplitude + scaled(heightAmplitude, turnAt(phase * 2 + 0x8000)[0]);
    }
    angle = (angleAmplitude * turnAt(phase)[1]) >> 12;
    turn = turnAt(angle);
}

namespace {
// RockingMushroom::RefreshLines constructs a flat crown and two
// descending lips. Coordinates are fixed12 with positive Y down in the
// course. The stored line displacement uses the original upward Y axis.
Line capLine(const RockingMushroom &m, int side) {
    auto [c, sn] = m.turn;
    int half = m.height / 2, rise = half + 12 * unit;
    int x = m.x - scaled(rise, sn);
    int y = m.base - half - scaled(rise, c);
    int dx = scaled(m.halfWidth, c), dy = scaled(m.halfWidth, sn);
    if (!side) {
        return {x - dx, y + dy, 2 * dx, 2 * dy, m.angle};
    }
    int angle = m.angle - side * 0x12e4;
    auto [ec, es] = turnAt(angle);
    int ex = scaled(0x14330, ec), ey = scaled(0x14330, es);
    return {x + side * dx - (side < 0 ? ex : 0), y - side * dy + (side < 0 ? ey : 0), ex, ey, angle};
}

// Keep the distance along the previous line as its cap turns and rises.
void carryOnCap(Body &rider, const RockingMushroom &m, int side, int distance) {
    auto line = capLine(m, side);
    auto [c, sn] = turnAt(line.angle);
    rider.x = line.left + scaled(distance, c);
    rider.y = line.top - scaled(distance, sn);
    rider.grounded = true;
}
} // namespace

bool Stage::treetopsBeat() const {
    // Opening phrase of the surface track. Three equally spaced cues
    // are followed by a long rest. The entrance frame precedes tick 1.
    return ticks == 214 || ticks == 341 || ticks == 468;
}

#include "ride_height.inc"

RideHeightMushroom::RideHeightMushroom(Course::Mushroom spawn) {
    x = spawn.x * unit;
    halfWidth = ((spawn.settings & 15) * 8 + 6) * unit;
    start = (((spawn.settings >> 4) & 15) + 1) * tileSize;
    ridden = (((spawn.settings >> 8) & 15) + 1) * tileSize - unit;
    base = (spawn.y + 32) * unit + start;
    mHeight = start;
    previousTop = top = (spawn.y - 1) * unit;
}

void RideHeightMushroom::advance(bool rider, bool touched) {
    previousTop = top;
    if (rider != engaged) {
        // The collider holds the ridden state until the player clears
        // the cap. A state change itself takes one stationary tick.
        if (!rider && touched) {
            mHeightSpeed = 0;
        } else {
            engaged = rider;
        }
    } else if (rider || mHeight != start || mHeightSpeed || top != base - start - 33 * unit) {
        AdvanceHeightToward(rider ? ridden : start);
    }
}

// This path always advances to the right. Only the caps near the view
// participate in collision, animation and rendering, even on a retry.
void Stage::selectHeightMushrooms(int viewX) {
    int left = (viewX - 96) * unit, right = (viewX + 352) * unit;
    while (lastHeight < heightMushrooms.size() && heightMushrooms[lastHeight].x <= right) {
        ++lastHeight;
    }
    while (firstHeight < lastHeight && heightMushrooms[firstHeight].x < left) {
        ++firstHeight;
    }
}

Controls Controls::brickRun(unsigned tick) {
    static constexpr Run inputs[] = {{16, 1},
                                     {72, 1, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {32, 1},
                                     {16, -1},
                                     {8, 1},
                                     {203, 0, false, 1},
                                     {70, 1},
                                     {50, 1, true},
                                     {10, 1},
                                     {90, 1, true},
                                     {10, 1},
                                     {210, 1, true},
                                     {20, -1},
                                     {570, 1, true},
                                     {10, 1},
                                     {30, 1, true},
                                     {30, -1, true},
                                     {100, 1, true},
                                     {10, 1},
                                     {110, 1, true},
                                     {10, 1},
                                     {50, 1, true},
                                     {10, -1, true},
                                     {10, 1},
                                     {70, 1, true},
                                     {10, 1},
                                     {40, 1, true},
                                     {8, 1},
                                     {104, 1, true},
                                     {16, -1},
                                     {24, 1},
                                     {8, -1, true},
                                     {32, 1},
                                     {64, 1, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {24, 1},
                                     {64, 1, true},
                                     {32, -1, true},
                                     {24, 0, true},
                                     {16, -1},
                                     {192, 0, true},
                                     {1336, 0},
                                     {24, 1},
                                     {80, 1, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {24, 1},
                                     {8, 1, true},
                                     {40, 1},
                                     {56, 1, true},
                                     {8, -1, true},
                                     {8, 0},
                                     {48, 1, true},
                                     {8, -1},
                                     {110, 1, true},
                                     {4, 1, false, -1},
                                     {16, 1, true, -1},
                                     {360, 1},
                                     {467, 1, true}};
    return sprint<inputs>(tick);
}

// World 4-5. Stomp the first pipe spawn and release Run to set it
// down. Move clear of the blast, then cross the six drawbridges.
Controls Controls::bombBridges(unsigned tick) {
    static constexpr Run inputs[] = {{358, 1},
                                     {45, 1, true},
                                     {9, 1},
                                     {9, 1, true},
                                     {45, 1},
                                     {45, 1, true},
                                     {9, 1},
                                     {36, 1, true},
                                     {9, 1},
                                     {1, 1, true},
                                     {20, -1, true},
                                     {1, 1},
                                     {1, 1, false, 0, false},
                                     {28, -1},
                                     {214, 0},
                                     {9, 1, true},
                                     {117, 1},
                                     {54, 1, true},
                                     {9, 1},
                                     {9, 1, true},
                                     {63, 1},
                                     {18, 1, true},
                                     {139, 1},
                                     {140, 1, true},
                                     {10, 1},
                                     {90, 1, true},
                                     {10, 1},
                                     {100, 1, true},
                                     {10, 1},
                                     {90, 1, true},
                                     {10, 1},
                                     {20, 1, true},
                                     {10, -1},
                                     {10, 1},
                                     {70, 1, true},
                                     {10, 0},
                                     {40, 0, true},
                                     {67, 1},
                                     {125, 1, true},
                                     {354, 1},
                                     {62, 1, true},
                                     {10, 1},
                                     {40, 1, true},
                                     {4, 1},
                                     {85, 1, true},
                                     {5, 1},
                                     {475, 1, true}};
    return sprint<inputs>(tick);
}

// World 4-4. Bounce through the passage under the first Star
// Coin, climb the two vines, then wall jump out of the last pit.
Controls Controls::wigglerTrail(unsigned tick) {
    static constexpr Run inputs[] = {{14, 1},
                                     {63, 1, true},
                                     {28, 1},
                                     {7, 1, true},
                                     {21, 1},
                                     {84, 1, true},
                                     {63, 1},
                                     {133, 1, true},
                                     {12, 1},
                                     {5, 1, true},
                                     {15, 1},
                                     {5, -1},
                                     {5, 1, true},
                                     {25, 1},
                                     {10, 1, true},
                                     {15, 1},
                                     {5, 1, true},
                                     {35, 1},
                                     {3, 1, true},
                                     {9, -1},
                                     {3, 1, true},
                                     {6, 0, true},
                                     {12, -1, true},
                                     {9, 1, true},
                                     {3, -1, true},
                                     {6, 0},
                                     {9, -1},
                                     {3, -1, true},
                                     {32, 1},
                                     {28, 1, true},
                                     {12, 1},
                                     {4, 1, true},
                                     {20, 0},
                                     {20, 0, true},
                                     {8, -1},
                                     {4, -1, true},
                                     {4, 0},
                                     {16, 0, true},
                                     {4, -1},
                                     {24, 1, true},
                                     {4, 1},
                                     {4, 1, true},
                                     {20, 1},
                                     {8, 0},
                                     {16, 1, true},
                                     {28, 1},
                                     {165, 1, true},
                                     {5, 1},
                                     {45, 1, true},
                                     {5, 1},
                                     {10, 1, true},
                                     {24, -1, false, -1},
                                     {42, -1, true, -1},
                                     {6, 1, false, -1},
                                     {162, 1, true, -1},
                                     {6, 1, false, -1},
                                     {10, -1},
                                     {20, -1, true},
                                     {5, 0},
                                     {20, -1, true},
                                     {10, 0},
                                     {10, -1, true},
                                     {5, -1},
                                     {5, 0, true},
                                     {5, 1, true},
                                     {30, 1, false, -1},
                                     {25, 1, true, -1},
                                     {33, 1, false, -1},
                                     {16, -1},
                                     {44, -1, true},
                                     {6, 1},
                                     {72, 1, true},
                                     {6, 1},
                                     {60, 1, true},
                                     {6, 1},
                                     {84, 1, true},
                                     {36, 1},
                                     {48, 1, true},
                                     {15, 1},
                                     {9, -1},
                                     {6, 1},
                                     {6, -1},
                                     {6, 0},
                                     {6, -1, true},
                                     {6, 0, true},
                                     {6, 1, true},
                                     {3, 1},
                                     {3, 1, true},
                                     {3, 1},
                                     {3, 1, true},
                                     {9, 1},
                                     {3, 0},
                                     {3, -1},
                                     {9, 1, true},
                                     {27, 1},
                                     {33, 1, true},
                                     {38, 1},
                                     {15, 1, true},
                                     {319, 1},
                                     {516, 1, true},
                                     {10, 1}};
    return sprint<inputs>(tick);
}

// World 4-3. Swim to the ceiling switch, then take the bonus
// pipe for the last Star Coin. Split the replay at the switch
// so both sections use byte indices.
Controls Controls::eelCrossing(unsigned tick) {
    static constexpr Run crossing[] = {{10, 1, true, 1}, {65, 1, false, 1},
                                       {5, 1, true, 1},  {15, 1, false, 1},
                                       {5, 1, true, 1},  {5, 1, false, 1},
                                       {291, 1},         {11, 1, true},
                                       {11, 1},          {121, 1, true},
                                       {11, 1},          {11, 1, true},
                                       {11, 1},          {77, 1, true},
                                       {11, 0},          {11, 1, true},
                                       {11, 1},          {165, 1, true},
                                       {22, 1},          {11, 1, true},
                                       {11, -1},         {11, 0, true},
                                       {11, 0},          {187, 1, true},
                                       {11, 1},          {11, 1, true},
                                       {11, -1},         {11, 1, true},
                                       {11, -1},         {11, 0, true},
                                       {11, 1},          {110, 1, true},
                                       {11, 1},          {11, 1, true},
                                       {11, -1},         {11, 1, true},
                                       {11, -1},         {11, 1, true},
                                       {11, 1},          {33, 1, true},
                                       {11, -1},         {154, 0, true},
                                       {11, 1},          {11, 0, true},
                                       {11, 0},          {11, 1, true},
                                       {11, -1},         {33, 0, true},
                                       {11, 1},          {98, 1, true},
                                       {7, 1},           {14, 1, true},
                                       {7, 1},           {21, 1, true},
                                       {7, 1},           {84, 1, true},
                                       {7, 1},           {7, -1, true},
                                       {7, 0},           {35, 0, true},
                                       {7, -1, true},    {14, 1, true},
                                       {7, -1},          {35, 0},
                                       {54, -1},         {10, -1, true},
                                       {5, 1},           {15, -1, true},
                                       {10, 0},          {5, -1, true},
                                       {10, 0},          {5, 1, true},
                                       {40, 1},          {14, -1},
                                       {14, 1},          {21, 1, true},
                                       {14, 1},          {7, 1, true},
                                       {7, 1},           {7, 1, true},
                                       {7, -1},          {28, 1, true},
                                       {7, -1},          {21, 1, true},
                                       {7, -1},          {28, 1, true},
                                       {7, 1},           {28, 1, true},
                                       {7, -1, true},    {30, 1, true},
                                       {24, 1},          {156, 1, true},
                                       {6, 1},           {6, -1, true},
                                       {6, 0},           {6, 0, true},
                                       {6, 0},           {42, 1, true},
                                       {6, -1},          {240, 1, true},
                                       {6, 1},           {6, 0, true},
                                       {6, 1, true},     {8, 0},
                                       {232, 1, true},   {8, -1},
                                       {8, 1, true},     {8, 1},
                                       {88, 1, true},    {8, 1},
                                       {8, 1, true},     {8, -1},
                                       {8, 0, true},     {8, 0},
                                       {32, 0, true},    {32, 1},
                                       {24, 1, true},    {8, -1},
                                       {96, 1, true},    {8, 1},
                                       {8, 1, true},     {8, -1},
                                       {8, 0, true},     {8, 0},
                                       {24, 0, true},    {32, 1, true},
                                       {8, 1},           {56, 1, true},
                                       {40, 1},          {8, 1, true},
                                       {9, -1},          {9, 0, true},
                                       {9, 0},           {18, 1, true},
                                       {9, 1},           {18, 1, true},
                                       {9, 1},           {144, 1, true},
                                       {9, 1},           {27, 1, true},
                                       {9, 1},           {135, 1, true},
                                       {9, 1},           {18, 1, true},
                                       {9, 1},           {9, -1, true},
                                       {18, 1},          {9, -1, true},
                                       {9, 1},           {9, 1, true},
                                       {27, 1},          {45, 1, true},
                                       {9, -1},          {45, 0, true},
                                       {9, -1},          {63, 0, true},
                                       {9, -1},          {18, 0, true},
                                       {9, -1},          {18, -1, true},
                                       {9, 1},           {9, 1, true},
                                       {9, 1},           {45, 0, true},
                                       {9, 0},           {72, 0, true},
                                       {6, 1},           {6, 1, true},
                                       {6, 1},           {12, 1, true},
                                       {6, 1},           {6, 1, true},
                                       {6, 1},           {18, 1, true},
                                       {6, 1},           {6, -1, true},
                                       {6, 1, true},     {6, 1}};
    static constexpr Run bonus[] = {{8, -1, false, 1},
                                    {48, 1, false, 1},
                                    {96, 1, true, 1},
                                    {8, 1, false, 1},
                                    {8, -1, true, 1},
                                    {228, 1, true, 1},
                                    {70, 0},
                                    {30, 1, false, 1},
                                    {126, 0},
                                    {70, 1},
                                    {21, -1},
                                    {21, -1, true},
                                    {7, 1},
                                    {7, -1, true},
                                    {7, 1, true},
                                    {14, -1, true},
                                    {14, 0},
                                    {7, 1},
                                    {7, -1, true},
                                    {14, 1},
                                    {7, -1, true},
                                    {35, 0, true},
                                    {21, 1},
                                    {42, 1, true},
                                    {6, -1, true},
                                    {12, 1},
                                    {42, 0},
                                    {18, 1},
                                    {5, 1, true, -1},
                                    {5, 0, false, -1},
                                    {25, 1, false, -1},
                                    {5, 1, true, -1},
                                    {5, 1, false, -1},
                                    {10, 0, true, -1},
                                    {5, 0, false, -1},
                                    {10, 1, true, -1},
                                    {5, 1, false, -1},
                                    {5, 1, true, -1},
                                    {5, -1, false, -1},
                                    {5, -1, true, -1},
                                    {5, -1, false, -1},
                                    {10, 0, true, -1},
                                    {5, 1, false, -1},
                                    {5, 1, true, -1},
                                    {193, 0},
                                    {126, 1, false, -1},
                                    {90, 1, true, -1},
                                    {9, 1, false, -1},
                                    {18, 1, true, -1},
                                    {9, 1, false, -1},
                                    {27, 1, true, -1},
                                    {9, 1, false, -1},
                                    {72, 1, true, -1},
                                    {18, 1, false, -1},
                                    {18, 1, true, -1},
                                    {9, 1, false, -1},
                                    {9, 1, true, -1},
                                    {9, -1, false, -1},
                                    {32, 1, true},
                                    {8, -1},
                                    {8, 0, true},
                                    {8, 1},
                                    {8, -1, true},
                                    {8, -1},
                                    {16, 1, true},
                                    {8, 1},
                                    {16, 1, true},
                                    {8, 1},
                                    {24, 1, true},
                                    {8, 1},
                                    {136, 1, true},
                                    {8, 1},
                                    {8, 1, true},
                                    {8, 1},
                                    {8, -1, true},
                                    {8, 0},
                                    {192, 1, true},
                                    {8, 1},
                                    {8, -1, true},
                                    {8, 0},
                                    {32, 0, true},
                                    {8, -1},
                                    {56, 0, true},
                                    {8, -1},
                                    {16, 0, true},
                                    {8, 0},
                                    {70, 1, false, -1},
                                    {21, 1, true, -1},
                                    {7, 1, false, -1},
                                    {35, 1, true, -1},
                                    {7, 1, false, -1},
                                    {14, 1, true, -1},
                                    {7, 1, false, -1},
                                    {7, 1, true, -1},
                                    {7, -1, true, -1},
                                    {12, 0},
                                    {6, 0, true},
                                    {6, 0},
                                    {6, 1, true},
                                    {6, 1},
                                    {36, 1, true},
                                    {6, 1},
                                    {6, -1, true},
                                    {180, 1, true},
                                    {6, -1},
                                    {18, 1, true},
                                    {24, 0, false, -1},
                                    {84, 1, true, -1},
                                    {66, 1, false, -1},
                                    {6, -1, true, -1},
                                    {32, 0},
                                    {24, 1},
                                    {32, 0, true},
                                    {8, -1},
                                    {48, -1, true},
                                    {8, -1},
                                    {8, -1, true},
                                    {6, 1, false, -1},
                                    {18, 1, true, -1},
                                    {6, 1, false, -1},
                                    {78, 1, true, -1},
                                    {6, 1, false, -1},
                                    {24, 1, true, -1},
                                    {6, -1, false, -1},
                                    {6, 1, true, -1},
                                    {234, 1},
                                    {56, 1, true},
                                    {7, 0},
                                    {21, 1, true},
                                    {28, -1},
                                    {7, -1, true},
                                    {7, 0},
                                    {63, 1, true},
                                    {7, 1},
                                    {518, 1, true},
                                    {12, 1}};
    return tick < 4724 ? sprint<crossing>(tick) : sprint<bonus>(tick - 4724);
}

// World 4-2. Cross the seesaw mushrooms, grow both vines and
// return through the pipe with all three Star Coins.
Controls Controls::cloudClimb(unsigned tick) {
    static constexpr Run inputs[] = {{54, 1, true},
                                     {6, 1},
                                     {6, 1, true},
                                     {54, 1},
                                     {84, 1, true},
                                     {6, 1},
                                     {66, 1, true},
                                     {6, 1},
                                     {12, 1, true},
                                     {42, 1},
                                     {78, 1, true},
                                     {6, 1},
                                     {42, 1, true},
                                     {6, 0},
                                     {6, 1},
                                     {72, 1, true},
                                     {6, 1},
                                     {36, 1, true},
                                     {6, 1},
                                     {18, 1, true},
                                     {48, 1},
                                     {30, 1, true},
                                     {3, 1},
                                     {3, 1, true},
                                     {12, 1},
                                     {59, 1, true},
                                     {4, 1},
                                     {16, 1, true},
                                     {4, -1, true},
                                     {4, -1},
                                     {4, 1},
                                     {4, -1},
                                     {4, 1, true},
                                     {4, 1},
                                     {8, 1, true},
                                     {4, 1},
                                     {4, 1, true},
                                     {24, 0},
                                     {8, -1},
                                     {4, 1},
                                     {16, 0},
                                     {4, 1},
                                     {78, 1, true},
                                     {6, 1},
                                     {6, 1, true},
                                     {48, 1},
                                     {48, 1, true},
                                     {6, 1},
                                     {12, 1, true},
                                     {42, 1},
                                     {6, 1, true},
                                     {78, 1},
                                     {18, 1, true},
                                     {12, 1},
                                     {6, 1, true},
                                     {4, 1},
                                     {24, 1, true},
                                     {24, -1},
                                     {23, 1},
                                     {5, 1, true},
                                     {10, 1},
                                     {5, 0, true},
                                     {30, -1},
                                     {6, 0},
                                     {9, -1},
                                     {21, -1, true},
                                     {15, 0, true},
                                     {9, 1},
                                     {3, -1, true},
                                     {3, 1, true},
                                     {9, 0, true},
                                     {6, -1, true},
                                     {12, 0, true},
                                     {3, -1},
                                     {3, 0, true},
                                     {3, 1},
                                     {25, 1, false, -1},
                                     {25, -1, true, -1},
                                     {5, 0, true, -1},
                                     {65, 1, true, -1},
                                     {5, 1, false, -1},
                                     {192, 0},
                                     {4, 1},
                                     {28, 1, true},
                                     {4, 1},
                                     {12, 1, true},
                                     {8, 1},
                                     {10, 1, false, -1},
                                     {35, -1, false, -1},
                                     {5, -1, true, -1},
                                     {5, 0, true, -1},
                                     {20, -1, true, -1},
                                     {10, 1, true, -1},
                                     {5, 1, false, -1},
                                     {10, 1, true, -1},
                                     {5, -1, true, -1},
                                     {10, -1, false, -1},
                                     {5, 1, true, -1},
                                     {10, -1, true, -1},
                                     {5, -1, false, -1},
                                     {5, 1, false, -1},
                                     {146, 0, false, -1},
                                     {5, -1},
                                     {25, -1, true},
                                     {5, -1},
                                     {15, -1, true},
                                     {10, 0, true},
                                     {5, 1},
                                     {12, -1, false, 1},
                                     {36, 1, false, 1},
                                     {6, 1, true, 1},
                                     {54, 1, false, 1},
                                     {42, -1, true, 1},
                                     {6, -1, false, 1},
                                     {6, 1, false, 1},
                                     {118, 0},
                                     {120, 1},
                                     {72, 1, true},
                                     {8, -1},
                                     {16, 1, true},
                                     {24, -1},
                                     {24, 1},
                                     {32, 0, true},
                                     {32, 1},
                                     {16, -1, true},
                                     {16, 0},
                                     {8, 1},
                                     {48, 1, true},
                                     {8, 1},
                                     {16, 1, true},
                                     {16, 1},
                                     {504, 1, true},
                                     {10, 1}};
    return sprint<inputs>(tick);
}

// World 4-6. Kick the first shell into the next Koopa, then release
// Jump for one tick to jump over the returning shell. Boost Dorrie
// three times and dismount for the dive.
// Jump onto the ledge above the two crossing Paratroopas, then
// drop back onto Dorrie. Use the switches to reach the coins
// in the second half, including the trip through the bonus room.
Controls Controls::deepSwamp(unsigned tick) {
    static constexpr Run inputs[] = {
        {60, 1},          {90, 1, true},     {41, 1},        {40, -1},      {129, 0},
        {12, 0, true},    {34, 0, false, 1}, {484, 0},       {12, 0, true}, {33, 0, false, 1},
        {205, 0},         {40, 1},           {40, 1, true},  {10, 0},       {10, 1, true},
        {30, 1},          {20, -1, true},    {140, 0, true}, {20, 1},       {10, -1, true},
        {100, 0},         {13, -1}, {1, -1, false, 0, false}, {8, -1},          {57, 0, true},  {1, 0},        {20, 0, true},
        {36, 1},          {54, -1},          {36, 1},        {6, -1},       {158, 0},
        {12, 0, true},    {36, 0, false, 1}, {722, 0},       {80, 1, true}, {8, -1},
        {64, 1, true},    {24, -1, true},    {56, 0, true},  {8, 1, true},  {505, 0},
        {77, 1},          {21, 0},           {16, 0, true},  {16, -1},      {112, 0, true},
        {8, 1, true},     {185, 0},          {10, 0, true},  {40, 0},       {54, 1},
        {18, -1},         {6, -1, true},     {6, 1, true},   {12, 0, true}, {48, 1},
        {54, -1, true},   {18, 1, true},     {102, 0, true}, {584, 0},      {40, 0, true},
        {48, 0},          {24, 1},           {176, 0},       {12, 1},       {36, 1, true},
        {18, -1},         {24, -1, true},    {66, 1},        {6, 1, true},  {12, 1},
        {6, 1, true},     {285, 1},          {9, -1, true},  {18, 1, true}, {9, 1},
        {90, 1, true},    {36, 1},           {27, 1, true},  {9, 1},        {15, 1, false, 1},
        {40, 1, true, 1}, {5, 1, false, 1},  {268, 1},       {63, 1, true}, {272, 1},
        {34, 1, true},    {18, 1},           {496, 1, true}};
    return sprint<inputs>(tick);
}

// World 7-5. Carry a Bob-omb to the first Star Coin wall, pass
// the rotating cannons and cross the bricks above the hidden pipe.
Controls Controls::bombBattery(unsigned tick) {
    static constexpr Run inputs[] = {{16, 1},
                                     {80, 1, true},
                                     {8, 0},
                                     {88, 1, true},
                                     {8, -1},
                                     {16, 1, true},
                                     {40, 1},
                                     {79, 1, true},
                                     {50, 1},
                                     {5, 1, true},
                                     {10, -1},
                                     {5, 1, true},
                                     {5, 1},
                                     {140, 1, true},
                                     {75, 0},
                                     {2, 0, false, 0, false},
                                     {33, 0, true, 0, false},
                                     {10, 0},
                                     {20, 1, true},
                                     {5, 1},
                                     {20, 1, true},
                                     {5, 1},
                                     {90, 1, true},
                                     {10, 1},
                                     {50, 1, true},
                                     {10, 1},
                                     {140, 1, true},
                                     {20, 1},
                                     {10, -1, true},
                                     {40, 1},
                                     {20, 1, true},
                                     {50, 1},
                                     {80, 1, true},
                                     {10, 0},
                                     {50, 1, true},
                                     {10, 1},
                                     {60, 1, true},
                                     {50, 1},
                                     {10, 1, true},
                                     {10, 1},
                                     {60, 1, true},
                                     {20, 1},
                                     {10, 1, true},
                                     {145, 1},
                                     {36, 1, true},
                                     {9, 0, true},
                                     {36, 1, true},
                                     {15, 1},
                                     {6, -1},
                                     {12, 0},
                                     {6, 1, true},
                                     {6, -1, true},
                                     {18, 1},
                                     {54, 1, true},
                                     {6, 1},
                                     {12, 1, true},
                                     {12, 1},
                                     {6, 1, true},
                                     {13, 1},
                                     {7, -1, true},
                                     {35, 1},
                                     {77, 1, true},
                                     {7, 1},
                                     {463, 1, true}};
    return sprint<inputs>(tick);
}

// Clear the bricks in three blasts and take the two pipes to the secret flag.
Controls Controls::bombBatterySecret(unsigned tick) {
    constexpr unsigned fork = 1756;
    if (tick < fork) {
        return bombBattery(tick);
    }
    static constexpr Run inputs[] = {{87, 1},
                                     {6, 1, true},
                                     {18, 1},
                                     {6, 0},
                                     {12, 1},
                                     {6, 0},
                                     {6, 1},
                                     {12, 1, true},
                                     {48, 1},
                                     {42, 1, true},
                                     {12, 1},
                                     {6, 1, true},
                                     {16, 1},
                                     {10, 1, true},
                                     {25, 0},
                                     {20, -1},
                                     {8, 1},
                                     {2, 1, false, 0, false},
                                     {42, 0, true, 0, false},
                                     // The first blast knocks the spare Bob-omb away.
                                     // Catch its replacement and clear the next layer.
                                     {48, 1},
                                     {19, 1, true},
                                     {26, -1},
                                     {233, 0},
                                     {1, 1},
                                     {2, 0, false, 0, false},
                                     {45, 0, true, 0, false},
                                     {35, 0},
                                     {21, 1},
                                     {23, -1, true},
                                     {242, 0},
                                     {1, 1},
                                     {2, 0, false, 0, false},
                                     {34, 0, true, 1, false},
                                     {22, 0, false, 1},
                                     {252, 1},
                                     {12, 1, false, -1},
                                     {30, 1, true, -1},
                                     {6, 1, false, -1},
                                     {6, 1, true, -1},
                                     {18, 1, false, -1},
                                     {248, 1},
                                     {54, 1, true},
                                     {6, 1},
                                     {54, 1, true},
                                     {6, 1},
                                     {72, 1, true},
                                     {12, 1},
                                     {475, 1, true}};
    return sprint<inputs>(tick - fork);
}

// World 4 Ghost House. Ride the turntables, draw the Balloon Boos
// away, take the P Switch pipe and wall-jump to the second Star Coin.
Controls Controls::turntableHouse(unsigned tick) {
    static constexpr Run inputs[] = {
        {24, 1},
        {48, 1, true},
        {8, 1},
        {40, 1, true},
        {8, 1},
        {8, 1, true},
        {24, 1},
        {8, 1, true},
        {56, 1},
        {56, 1, true},
        {8, 1},
        {8, 1, true},
        {24, 1},
        {16, 1, true},
        {20, 1},
        {36, -1},
        {12, 1},
        {70, 0},
        {6, 1, true},
        {48, 1},
        {6, 1, true},
        {36, -1},
        {18, 1, true},
        {18, -1, true},
        {18, 1, true},
        {6, 1},
        {71, 0},
        {23, -1},
        {78, 0},
        {112, 1, true},
        {8, 1},
        {8, 1, true},
        {16, 1},
        {79, 0},
        {11, -1},
        {286, 0},
        {60, 1},
        {6, 1, true},
        {24, 1},
        {6, 1, true},
        {24, 1},
        {6, 1, true},
        {18, 1},
        {12, -1},
        {6, 1},
        {7, -1},
        {7, 1, true},
        {14, 1},
        {21, 1, true},
        {7, 0, true},
        {49, -1},
        {28, 0, true},
        {14, 1, true},
        {7, -1, true},
        {7, -1},
        {135, 0},
        {6, 1, true},
        {126, 1},
        {7, -1},
        {14, -1, true},
        {14, -1},
        {7, 1},
        {14, -1, true},
        {14, 0, true},
        {7, 1},
        {7, -1, true},
        {7, 1, true},
        {21, -1},
        {14, -1, true},
        {35, -1},
        {7, 0, true},
        {7, 0},
        {21, -1, true},
        {7, -1},
        {42, 0, true},
        {7, 1},
        {6, -1, false, -1},
        {12, 1, true, -1},
        {78, 1, false, -1},
        {12, 1, true, -1},
        {12, 1, false, -1},
        {6, 1, true, -1},
        {6, 0, false, -1},
        {185, 0},
        {14, -1, true},
        {91, -1},
        {7, 0, true},
        {14, 0},
        {7, 0, true},
        {31, 1},
        {12, 1, true},
        {18, 1},
        {12, 1, true},
        {30, 1},
        {6, 1, true},
        {5, 1, false, -1},
        {10, -1, false, -1},
        {30, 0, true, -1},
        {5, 0, false, -1},
        {10, 0, true, -1},
        {10, 0, false, -1},
        {10, 0, true, -1},
        {10, 0, false, -1},
        {10, -1, true, -1},
        {5, 1, false, -1},
        {12, -1},
        {12, 1},
        {24, 1, true},
        {36, -1},
        {24, 1, true},
        {18, -1, true},
        {6, 1},
        {6, 1, true},
        {105, -1, true},
        {7, 1},
        {88, 0},
        {21, 1},
        {7, 1, true},
        {14, 1},
        {7, 0, true},
        {25, 1},
        {12, 1, true},
        {42, 1},
        {6, 1, true},
        {24, 1},
        {42, 1, true},
        {6, 1},
        {18, -1},
        {12, -1, true},
        {42, -1},
        {36, -1, true},
        {6, 0},
        {12, -1},
        {215, 0},
        {18, -1},
        {12, -1, true},
        {12, 1, true},
        {66, -1, true},
        {6, -1},
        {6, 0, true},
        {6, -1, true},
        {18, 0, true},
        {30, 1},
        {18, 1, true},
        {18, 1},
        {36, -1, true},
        {6, 1},
        {42, 0, true},
        {6, 1},
        {18, 0, true},
        {18, -1},
        {12, 1, true},
        {28, 1, false, -1},
        {14, 1, true, -1},
        {14, 0, false, -1},
        {7, 1, false, -1},
        {168, 0, true, -1},
        {7, 0, false, -1},
        {5, 1},
        {10, 1, true},
        {10, -1},
        {5, 1, true},
        {5, 1},
        {5, -1, true},
        {5, 0},
        {5, -1, true},
        {5, 1},
        {15, 1, true},
        {5, -1, true},
        {5, 1},
        {10, -1},
        {20, 0},
        {15, -1, true},
        {5, 0, true},
        {10, -1},
        {8, 1, false, -1},
        {16, 1, true, -1},
        {136, 1, false, -1},
        {8, 0, false, -1},
        {305, 0},
        {72, 1},
        {504, 1, true},
    };
    return sprint<inputs>(tick);
}

// World 4 Tower. Wall-jump between the stones, turn two frames
// to collect the far Star Coin and return, then stomp the boss.
Controls Controls::frameTower(unsigned tick) {
    static constexpr Run inputs[] = {
        {12, 1},
        {18, 1, true},
        {6, -1},
        {24, 1},
        {18, -1, true},
        {12, 1},
        {24, -1, true},
        {24, 0, true},
        {6, 1},
        {30, 0, true},
        {30, -1},
        {18, 1, true},
        {12, -1, true},
        {24, 1},
        {36, 1, true},
        {6, -1},
        {24, 1, true},
        {6, 1},
        {18, 1, true},
        {10, 1, true, -1},
        {5, -1, false, -1},
        {45, 1, true, -1},
        {5, 0, false, -1},
        {153, 0},
        {7, 1, false, -1},
        {14, 1, true, -1},
        {21, -1, true, -1},
        {7, 1, true, -1},
        {7, 0, false, -1},
        {21, 0, true, -1},
        {7, -1, false, -1},
        {21, 1, true, -1},
        {9, 0, false, -1, false},
        {190, 0, false, -1},
        {24, 1, true, -1},
        {6, -1, false, -1},
        {18, 1, true, -1},
        {12, 1, false, -1},
        {30, -1, true, -1},
        {6, 1, false, -1},
        {30, -1, true, -1},
        {6, 0, false, -1},
        {6, -1, true, -1},
        {6, 1, true, -1},
        {12, 1, false, -1},
        {18, 1, true, -1},
        {6, 1, false, -1},
        {18, 1, true, -1},
        {6, 1, false, -1},
        {12, 1, true, -1},
        {12, 1, false, -1},
        {12, -1, true, -1},
        {6, 1, true, -1},
        {18, 1, true},
        {6, 1},
        {6, 1, true},
        {12, 1},
        {24, -1},
        {18, -1, true},
        {18, 0, true},
        {12, -1},
        {6, 0, true},
        {12, 1, false, -1},
        {18, 0, true, -1},
        {12, -1, false, -1},
        {18, 1, true, -1},
        {12, 1, false, -1},
        {18, -1, true, -1},
        {12, -1, false, -1},
        {84, 1, true, -1},
        {6, 1, false, -1},
        {6, 0, true, -1},
        {12, 1, true, -1},
        {6, 1, false, -1},
        {36, -1, true, -1},
        {6, -1, false, -1},
        {24, 1, true, -1},
        {12, -1, true, -1},
        {6, -1, false, -1},
        {36, -1, true, -1},
        {6, -1, false, -1},
        {12, -1, true, -1},
        {6, 1, false, -1},
        {6, 1, false, -1, false},
        {36, 0, false, -1},
        {12, 1, false, -1},
        {42, 0, true, -1},
        {6, 1, false, -1},
        {6, 1, true, -1},
        {18, 1, false, -1},
        {12, 1, true, -1},
        {6, 1, false, -1},
        {6, 1, true, -1},
        {24, 1, false, -1},
        {18, -1, true, -1},
        {12, -1, false, -1},
        {12, 1, true, -1},
        {6, 1, false, -1},
        {18, -1, false, -1},
        {48, -1, true, -1},
        {6, 0, false, -1},
        {6, -1, false, -1},
        {12, 0, true, -1},
        {6, -1, true, -1},
        {30, 1, false, -1},
        {6, -1, false, -1},
        {6, -1, true, -1},
        {18, 1, true, -1},
        {6, -1, false, -1},
        {12, 1, true, -1},
        {6, -1, true, -1},
        {6, 1, false, -1},
        {30, -1, true, -1},
        {6, 0, false, -1},
        {24, 0, true, -1},
        {6, 0, false, -1},
        {24, 0, true, -1},
        {6, 0, false, -1},
        {12, 0, true, -1},
        {6, 1, true, -1},
        {12, 1, false, -1},
        {48, 1, true, -1},
        {6, 1, false, -1},
        {18, 1, true, -1},
        {6, 1, false, -1},
        {12, -1, false, -1},
        {30, -1, true, -1},
        {6, -1, false, -1},
        {30, 1, true, -1},
        {6, -1, false, -1},
        {18, 1, true, -1},
        {12, 0, false, -1},
        {24, 0, true, -1},
        {6, 0, false, -1},
        {12, 0, true, -1},
        {12, 1, true, -1},
        {5, 1, false, -1},
        {5, 1, true, -1},
        {25, 1, false, -1},
        {5, 1, true, -1},
        {5, 0, false, -1},
        {259, 0},
        {136, 1},
        {32, 1, true},
        {40, 1},
        {24, -1, true},
        {120, 0, true},
        {8, 1},
        {8, 1, true},
        {64, -1},
        {8, 1},
        {112, 0},
        {8, 0, true},
        {24, 1},
        {603, 0},
    };
    return sprint<inputs>(tick);
}

// World 4 Castle. Cross the swinging decks, activate the lifts and
// ground pound the boss three times before collecting the key.
Controls Controls::swingCastle(unsigned tick) {
    static constexpr Run inputs[] = {
        {56, 1},
        {8, 1, true},
        {40, 1},
        {16, 0},
        {24, 1, true},
        {24, 1},
        {8, 1, true},
        {8, 1},
        {24, -1},
        {114, 0},
        {21, 1, true},
        {56, 1},
        {49, 1, true},
        {7, 1},
        {7, 1, true},
        {35, 1},
        {63, 1, true},
        {109, 1},
        {90, 1, true},
        {29, 1},
        {12, -1, true},
        {18, 1, true},
        {6, 1},
        {24, 1, true},
        {6, -1},
        {12, 1, true},
        {18, 1},
        {24, 1, true},
        {6, -1},
        {12, 1, true},
        {12, 1},
        {12, -1, true},
        {6, 1, true},
        {30, 1},
        {144, 1, true},
        {12, 1},
        {12, 1, true},
        {180, 1},
        {6, 0},
        {6, 1, true},
        {34, -1, true},
        {114, 0},
        {8, 1, true},
        {32, 1},
        {8, 1, true},
        {32, 1},
        {8, 1, true},
        {24, 1},
        {16, 1, true},
        {40, 1},
        {8, -1},
        {16, 1, true},
        {40, 1},
        {8, 0},
        {40, 1, true},
        {8, 0},
        {8, 1, true},
        {48, 1},
        {56, 1, true},
        {38, 1},
        {72, -1},
        {18, 1},
        {30, -1},
        {18, 1},
        {6, 0},
        {48, 1},
        {72, 1, true},
        {6, 0},
        {6, 1, true},
        {30, 1},
        {42, -1},
        {35, 1},
        {77, 0},
        {35, -1},
        {21, 0},
        {19, 1},
        {54, -1},
        {18, 1},
        {18, -1},
        {30, 1},
        {6, 0},
        {15, 1, true},
        {25, 1},
        {60, 1, true},
        {10, 1},
        {5, 0, false, -1},
        {252, 0},
        {55, 1, true},
        {5, 1},
        {75, 1, true},
        {5, 1},
        {485, 0},
        {3, 1, true},
        {39, 1},
        {9, -1},
        {6, 1},
        {38, -1},
        {20, -1, true},
        {30, 0},
        {20, 1, true},
        {20, 1},
        {15, -1},
        {10, -1, true},
        {15, 1, false, 1},
        {10, 1, true},
        {10, 1},
        {5, 0, false, 1},
        {10, 1},
        {5, 1, false, 1},
        {5, 1},
        {38, 0},
        {15, -1, true},
        {5, 0, false, 1},
        {35, 1},
        {38, 0},
        {60, -1, true},
        {5, -1},
        {10, -1, true},
        {5, 0, true},
        {20, -1, true},
        {5, -1, false, 1},
        {10, -1, true},
        {20, -1},
        {5, -1, false, 1},
        {5, 0, false, 1},
        {10, 1},
        {5, 1, false, 1},
        {5, 1},
        {285, 0},
        {5, -1, true},
        {75, 1},
        {5, 1, true},
        {155, 1},
        {5, 1, true},
        {508, 0},
    };
    return sprint<inputs>(tick);
}

// World 7 Castle. Ride both block chains and collect the Star Coins.
// Stomp during three swoops, then follow the key to the right.
Controls Controls::thunderCastle(unsigned tick) {
    static constexpr Run hall[] = {
        {24, 1},
        {64, 1, true},
        {8, 1},
        {56, 1, true},
        {8, 1},
        {8, 1, true},
        {94, 1},
        {32, -1},
        {40, 1},
        {32, 0},
        {8, 1},
        {24, 0},
        {24, 1},
        {56, 0},
        {8, 1},
        {8, 0},
        {40, 1},
        {36, -1, true},
        {6, 1, true},
        {6, 1},
        {42, 1, true},
        {60, 0, true},
        {47, 1, true},
        {5, 1},
        {5, 0, true},
        {35, -1, true},
        {45, 0, true},
        {5, -1},
        {31, 0, true},
        {40, -1},
        {16, 1, true},
        {16, -1, true},
        {56, 0, true},
        {24, 1, true},
        {24, -1, true},
        {8, -1},
        {8, -1, true},
        {8, 0},
        {24, 1, true},
        {24, 0, true},
        {40, 1, true},
        {24, 0, true},
        {16, 1, true},
        {32, 0, true},
        {8, 1},
        {8, -1, true},
        {16, 1},
        {24, 0, true},
        {24, 1},
        {24, 0},
        {8, 0, true},
        {48, 1},
        {16, -1},
        {40, 1},
        {40, 0},
        {160, 1},
        {112, 1, true},
        {32, -1, true},
        {112, 1, true},
        {8, 1},
        {8, 1, true},
        {8, -1},
        {16, 1},
        {8, 1, true},
        {224, 1},
        {72, 1, true},
        {48, 1},
        {8, 1, true},
        {36, 1},
        {16, 0},
        {4, 1},
        {10, 1, true},
        {60, 1},
        {50, 1, true},
        {5, 1},
        {4, 1, true},
        {64, 1},
        {6, 1, true},
        {36, 1},
        {6, 0},
        {6, 1},
        {24, -1, true},
        {18, 0},
        {24, 1, true},
        {42, -1, true},
        {36, 1, true},
        {48, 0, true},
        {12, -1, true},
        {60, 1, true},
        {12, 1},
        {24, -1},
        {12, 0, true},
        {18, 1},
        {72, 0, true},
        {18, 1, true},
        {42, -1, true},
        {24, 1, true},
        {18, 0, true},
        {48, -1, true},
        {18, 1, true},
        {60, 0, true},
        {12, 1, true},
        {12, -1, true},
        {54, 1, true},
        {54, 0, true},
        {18, 1, true},
        {10, -1, true},
        {40, 1, true},
        {60, 0, true},
        {5, 0},
        {20, 0, true},
        {40, 1},
        {30, 0, true},
        {15, 1, true},
        {25, -1, true},
        {70, 1, true},
        {25, -1, true},
        {50, 1, true},
        {20, -1, true},
        {5, 0, true},
        {10, 1, true},
        {6, -1},
        {78, -1, true},
        {36, 1, true},
        {66, -1, true},
        {66, 1, true},
        {36, -1},
        {6, 0, true},
        {30, 1},
        {18, -1},
        {12, 1, true},
        {78, 0},
        {62, 1},
        {21, -1},
        {63, 1},
        {7, 0, true},
        {21, 1},
        {35, 0, true},
        {35, 1, true},
        {28, 0, true},
        {35, -1, true},
        {70, 1, true},
        {14, 0},
        {7, -1, true},
        {21, -1},
        {49, 1, true},
        {21, -1},
        {28, 1},
        {7, -1, true},
        {7, 0},
        {14, 1, true},
        {28, -1, true},
        {21, 1, true},
        {63, 0, true},
        {63, 1, true},
        {7, 0},
        {7, -1},
        {70, 0, true},
        {42, 1, true},
        {42, 0, true},
        {14, -1, true},
        {7, 0, true},
        {14, -1, true},
        {28, 1, true},
        {7, 0, true},
        {7, 1},
        {35, 1, true},
        {21, -1, true},
        {14, 0, true},
        {35, 1, true},
        {28, -1, true},
        {63, 1, true},
        {28, -1, true},
        {28, 1, true},
        {35, 0, true},
        {7, 1},
        {7, 1, true},
        {21, 0},
        {28, 0, true},
        {14, -1, true},
        {35, 1, true},
        {14, 0, true},
        {7, -1, true},
        {70, 0, true},
        {28, 1, true},
        {21, 0, true},
        {14, -1, true},
        {14, 1, true},
        {28, 0, true},
        {37, 1},
        {24, -1},
        {24, 1},
        {18, -1},
        {30, 1},
        {24, -1},
        {42, 1},
        {18, -1},
        {24, 1, true},
        {24, -1, true},
        {12, 1, true},
        {6, 1},
        {10, -1},
        {45, 1},
        {20, -1},
        {50, 1},
        {5, -1},
        {30, 0},
        {5, -1},
        {66, 1},
        {16, 1, true},
        {45, 1},
        {3, 1, true},
        {39, 1},
        {6, 1, false, -1},
        {3, 0, false, -1},
    };
    // Dodge the two eggs between the first and second stomps.
    static constexpr Run arena[] = {
        {261, 0},      {28, -1, true}, {7, 1},        {7, -1},  {28, 1, true}, {7, -1},       {21, 0, true},
        {14, 1, true}, {7, 1},         {7, 1, true},  {14, 1},  {7, 0},        {28, 1, true}, {7, 1},
        {14, 1, true}, {23, 1},        {8, 1, true},  {24, 1},  {8, 1, true},  {56, 1},       {8, 1, true},
        {570, 0},      {15, -1},       {28, 0, true}, {279, 0}, {49, -1},      {75, 1},       {34, -1, true},
        {37, 1},       {25, 0},        {19, -1},      {41, 1},  {63, -1},      {42, 1},       {57, -1},
        {70, 0},       {39, -1},       {44, 1},       {40, -1}, {31, 1, true}, {12, -1},      {198, 0},
        {236, 1},      {511, 0},
    };
    constexpr unsigned door = 6415;
    return tick < door ? sprint<hall>(tick) : sprint<arena>(tick - door);
}

// World 7 Ghost House. Follow the hands to the moving switch block,
// start the lifts and take the high door to the P Switch hall.
Controls Controls::fingerHouse(unsigned tick) {
    static constexpr Run inputs[] = {
        {60, 1, true},
        {6, 1},
        {6, 1, true},
        {6, 1},
        {12, -1},
        {6, 0},
        {6, -1},
        {42, -1, true},
        {6, -1},
        {6, 0, true},
        {6, -1},
        {12, 1},
        {6, -1, true},
        {6, 1},
        {55, 1, true, -1},
        {20, -1, true, -1},
        {5, -1, false, -1},
        {5, 1, false, -1},
        {184, 0},
        {18, 1},
        {48, 1, true},
        {6, 1},
        {6, 1, true},
        {6, 1},
        {30, -1},
        {18, -1, true},
        {24, 0, true},
        {24, 1},
        {6, -1, true},
        {6, 0, true},
        {6, -1, true},
        {12, 0, true},
        {6, -1},
        {6, -1, true},
        {18, 1},
        {6, -1},
        {18, 1},
        {66, 1, true},
        {6, 1},
        {60, -1, true},
        {6, 0},
        {24, 1, true},
        {24, -1, true},
        {6, -1},
        {18, 1, true},
        {12, 0},
        {6, 1, true},
        {6, 0, true},
        {6, 1, true},
        {18, 0},
        {6, 1},
        {18, 0, true},
        {42, -1, true},
        {6, -1},
        {18, 1, true},
        {6, -1, true},
        {6, 0},
        {12, -1},
        {24, 1, true},
        {12, -1, true},
        {6, 1},
        {6, 1, true},
        {18, 1},
        {6, -1},
        {6, -1, true},
        {12, -1},
        {10, 1, false, -1},
        {20, -1, true, -1},
        {30, 0, true, -1},
        {5, 0, false, -1},
        {187, 0},
        {15, 1, true},
        {5, 0, true},
        {10, -1},
        {5, -1, true},
        {5, 1},
        {5, -1},
        {5, 1},
        {5, -1, true},
        {158, 1},
        {27, 1, true},
        {18, 1},
        {108, 1, true},
        {9, 1},
        {7, 1, true},
        {21, 1},
        {21, 1, true},
        {28, 1},
        {196, 1, true},
        {7, -1, true},
        {7, 1},
        {10, 1, true},
        {10, 0},
        {150, -1},
        {10, 0},
        {196, 1, false, -1},
        {7, 0, false, -1},
        {311, 0},
        {57, 1},
        {493, 1, true},
    };
    return sprint<inputs>(tick);
}

// Turn left at the P Switch and grow the vine to the secret door.
Controls Controls::fingerSecret(unsigned tick) {
    constexpr unsigned switchTick = 1493;
    static constexpr Run left[] = {
        {56, -1},
        {7, 0},
        {28, -1, true},
        {7, -1},
        {35, 0, true},
        {7, -1},
        {7, 0},
        {7, -1, true},
        {7, 0, true},
        {42, 1},
        {10, 1, true},
        {10, -1, true},
        {20, 1, true},
        {10, -1, true},
        {5, -1},
        {10, -1, true},
        {10, 0, true},
        {17, 0},
        {24, 1},
        {12, 0, true},
        {12, -1, true},
        {24, 1},
        {36, 0, true},
        {6, 1},
        {24, 1, true},
        {6, 1},
        {6, 1, false, -1},
        {12, 1, true, -1},
        {12, 1, false, -1},
        {18, 1, true, -1},
        {11, 1, false, -1},
        {10, 1, true, -1},
        {20, 1, false, -1},
        {5, 1, true, -1},
        {5, 0, false, -1},
        {299, 0},
        {70, 1},
        {496, 1, true},
    };
    return tick < switchTick ? fingerHouse(tick) : sprint<left>(tick - switchTick);
}

// World 7-A. Climb through the connected pipes in the vertical room,
// then leave through the side opening and take the flag.
Controls Controls::skyPipes(unsigned tick) {
    static constexpr Run inputs[] = {
        {7, 1},
        {70, 1, true},
        {7, 1},
        {216, 0},
        {85, 1},
        {38, -1, true},
        {5, -1},
        {33, 1, true},
        {5, -1},
        {42, -1, true},
        {112, -1},
        {42, -1, true},
        {7, -1},
        {17, 1},
        {25, 1, true},
        {75, 1},
        {90, 0},
        {14, 1, true},
        {7, 1},
        {7, 1, true},
        {7, 1},
        {28, -1},
        {7, -1, true},
        {14, -1},
        {7, -1, true},
        {7, -1},
        {99, 0},
        {12, -1},
        {10, -1, true, -1},
        {30, -1, false, -1},
        {5, -1, true, -1},
        {5, -1, false, -1},
        {5, 1, false, -1},
        {108, 0},
        {7, 1, true},
        {28, 1},
        {7, 1, true},
        {7, 1},
        {114, 0},
        {6, 1},
        {18, 1, true},
        {24, 1},
        {12, 1, true},
        {34, 1},
        {32, 1, true},
        {19, 1, false, 1},
        {200, 0},
        {14, 1, false, -1},
        {14, -1, false, -1},
        {14, 0, true, -1},
        {14, -1, true, -1},
        {7, -1, false, -1},
        {7, 1, true, -1},
        {14, 1, false, -1},
        {14, -1, false, -1},
        {7, 1, true, -1},
        {7, 1, false, -1},
        {272, 0},
        {15, 1},
        {35, 1, true},
        {5, 1},
        {15, 1, true},
        {5, 1},
        {5, -1},
        {5, 1, true},
        {5, 1},
        {56, -1, false, -1},
        {7, -1, true, -1},
        {7, 1, false, -1},
        {258, 0},
        {66, -1},
        {4, -1, false, -1},
        {4, 1, true, -1},
        {28, 1, false, -1},
        {16, 1, true, -1},
        {8, 1, false, -1},
        {4, 0, false, -1},
        {12, -1, true, -1},
        {4, -1, false, -1},
        {4, 1, true, -1},
        {8, 1, false, -1},
        {8, -1, false, -1},
        {12, 0, true, -1},
        {4, 1, false, -1},
        {16, 1, true, -1},
        {4, 1, false, -1},
        {4, 1, true, -1},
        {4, -1, false, -1},
        {160, 0},
        {15, -1},
        {5, -1, true},
        {5, 0, true},
        {25, -1, true},
        {5, -1},
        {5, -1, true},
        {5, 0, true},
        {10, -1, true},
        {12, 1},
        {28, -1},
        {21, 1, true},
        {7, 0},
        {42, -1, true},
        {7, -1},
        {7, -1, true},
        {7, -1},
        {7, 1},
        {14, -1, false, -1},
        {7, 0, true, -1},
        {14, 0, false, -1},
        {21, 1, false, -1},
        {7, 1, true, -1},
        {7, -1, true, -1},
        {7, 1, false, -1},
        {114, 0},
        {112, 1, true},
        {7, 1},
        {7, 1, true},
        {14, 1},
        {5, -1},
        {15, -1, true},
        {25, -1},
        {5, -1, true},
        {25, -1},
        {15, 0},
        {25, -1, true},
        {5, 0, true},
        {5, 1},
        {10, -1},
        {10, 1, true},
        {10, 0, true},
        {15, -1},
        {5, 0, true},
        {5, 0},
        {7, 1, true},
        {7, 0},
        {7, -1},
        {21, -1, true},
        {22, 1},
        {20, 1, true},
        {5, 1},
        {5, -1},
        {15, -1, true},
        {5, 1, true},
        {20, 1},
        {10, 1, true},
        {20, 1},
        {10, 1, true},
        {5, 1},
        {15, -1},
        {20, 1, true},
        {20, 1},
        {45, 1, true},
        {36, 1},
        {14, -1},
        {9, 1},
        {11, 0},
        {25, 0, true},
        {5, 0},
        {25, 0, true},
        {5, 0},
        {25, 0, true},
        {6, 0},
        {30, -1, true},
        {6, -1},
        {6, 1, true},
        {6, 0, true},
        {6, 1, true},
        {6, -1},
        {24, 1},
        {30, 1, true},
        {12, 1},
        {215, 0},
        {62, 1},
        {490, 1, true},
    };
    return sprint<inputs>(tick);
}

// World 7-3. Drop off the starting ledge onto the Wiggler,
// then use the final platform to jump into the ceiling pipe.
Controls Controls::waveRide(unsigned tick) {
    static constexpr Run inputs[] = {
        {35, 1, false, 1},
        {14, 1, true, 1},
        {28, 1, false, 1},
        {7, 1, true, 1},
        {35, 1, false, 1},
        {21, 1, true, 1},
        {7, 1, false, 1},
        {253, 0},
        {61, -1},
        {1835, 0},
        {27, 1},
        {18, 1, true},
        {54, 1},
        {9, 1, true},
        {45, -1, true},
        {18, 1},
        {27, 1, true},
        {45, -1, true},
        {9, 1},
        {36, 1, true},
        {9, -1},
        {9, 1},
        {18, 1, true},
        {36, -1, true},
        {9, 1},
        {36, 0, true},
        {9, 0},
        {18, 0, true},
        {9, -1, true},
        {35, 1},
        {20, 1, true},
        {5, -1, true},
        {5, 0},
        {5, -1, true},
        {15, 1, true},
        {10, 1},
        {30, 0},
        {30, 1, true},
        {60, -1},
        {30, 1},
        {15, -1, true},
        {30, 1, true},
        {15, 0},
        {15, 1, true},
        {15, 0, true},
        {30, -1, true},
        {15, 1, true},
        {15, 1},
        {15, 1, true},
        {15, 0, true},
        {60, 1},
        {45, 0, true},
        {45, -1, true},
        {15, 1},
        {30, 1, true},
        {30, -1},
        {30, 0},
        {30, 1, true},
        {15, 0},
        {30, 0, true},
        {45, -1, true},
        {30, 1},
        {60, 1, true},
        {15, 0},
        {60, 1, true},
        {45, -1},
        {45, 0, true},
        {15, 1},
        {45, 0, true},
        {15, 0},
        {30, 1, true},
        {45, -1, true},
        {15, 1},
        {15, 1, true},
        {30, 0, true},
        {15, 1},
        {30, 1, true},
        {15, -1, true},
        {30, 1},
        {75, 0, true},
        {30, -1, true},
        {15, 0},
        {30, 1},
        {45, 1, true},
        {30, -1, true},
        {60, 0},
        {60, 1, true},
        {30, 0},
        {45, 1, true},
        {15, -1},
        {30, 1, true},
        {15, 0},
        {30, 0, true},
        {15, -1, true},
        {45, 0, true},
        {15, 1},
        {45, 0, true},
        {15, 1},
        {60, 0, true},
        {15, 1, true},
        {24, -1},
        {12, 0},
        {6, 1},
        {6, -1},
        {18, 1, true},
        {12, 0, true},
        {12, 1, true},
        {6, 1},
        {30, 1, true},
        {6, 1},
        {48, 1, true},
        {48, 1},
        {6, -1},
        {18, 1, true},
        {24, 0, true},
        {6, -1, true},
        {18, 1, true},
        {12, 0, true},
        {6, 1, true},
        {6, 1},
        {6, 1, true},
        {64, 1, false, -1},
        {8, 0, false, -1},
        {64, 1, true, -1},
        {8, 1, false, -1},
        {48, -1, true, -1},
        {8, 1, false, -1},
        {32, 1, true, -1},
        {16, 0, false, -1},
        {40, 0, true, -1},
        {32, -1, false, -1},
        {16, 0, false, -1},
        {32, 1, true, -1},
        {8, 0, false, -1},
        {8, -1, false, -1},
        {48, 1, true, -1},
        {40, -1, false, -1},
        {8, 0, false, -1},
        {32, 1, true, -1},
        {8, 0, true, -1},
        {8, 0, false, -1},
        {88, 1, true, -1},
        {8, -1, false, -1},
        {8, -1, true, -1},
        {8, 1, true, -1},
        {256, 0},
        {8, 1, true},
        {24, 1},
        {8, 1, true},
        {72, 1},
        {16, 1, true},
        {8, 1},
        {440, 0},
    };
    return sprint<inputs>(tick);
}

// World 7-2. Steer the lift by standing off centre and jump
// through the pipe at the top of the shaft.
Controls Controls::steer(unsigned tick) {
    static constexpr Run inputs[] = {
        {6, 1},
        {72, 1, true},
        {6, 1},
        {54, -1, true},
        {18, 1, true},
        {138, 0, true},
        {6, 0},
        {4, 0, true, -1},
        {4, 1, false, -1},
        {382, 0},
        {20, -1, true},
        {40, -1},
        {30, 1},
        {200, 0},
        {101, 0, true}, {1, 0, true, 0, false}, {8, 0, true},
        {10, 1},
        {96, 0},
        {16, -1},
        {272, 0},
        {32, -1},
        {32, 1, true},
        {112, 0, true},
        {16, 1, true},
        {176, 0, true},
        {16, 0},
        {432, 0, true},
        {32, -1, true},
        {16, 1},
        {352, 0, true},
        {16, 0},
        {48, 0, true},
        {16, 1},
        {16, -1},
        {576, 0},
        {208, 0, true},
        {16, -1, true},
        {48, 0, true},
        {32, 1, true},
        {16, -1, true},
        {352, 0, true},
        {16, -1, true},
        {16, 1, true},
        {384, 0, true},
        {16, 1, true},
        {16, 1},
        {36, -1},
        {156, 0},
        {12, 1},
        {792, 0},
        {12, 1},
        {16, -1},
        {80, 0},
        {464, 0, true},
        {16, 1},
        {48, 0, true},
        {32, -1, true},
        {672, 0, true},
        {16, 1, true},
        {144, 0, true},
        {16, -1, true},
        {224, 0, true},
        {16, 0},
        {16, 1},
        {16, -1},
        {272, 0},
        {16, 1},
        {672, 0},
        {304, 0, true},
        {16, 0},
        {16, 1},
        {50, -1, true},
        {30, 1, true},
        {120, 0, true},
        {10, -1},
        {70, 0, true},
        {30, 1},
        {10, -1},
        {10, -1, true},
        {10, -1},
        {70, 0, true},
        {10, -1},
        {250, 0, true},
        {10, 1},
        {35, 1, false, -1},
        {35, 1, true, -1},
        {7, 1, false, -1},
        {14, 1, true, -1},
        {7, 1, false, -1},
        {260, 0},
        {56, 1},
        {48, 1, true},
        {16, 1},
        {440, 0},
    };
    return sprint<inputs>(tick);
}

// World 7-1. Take the lower rail for Star Coin one. The upper pipe
// leads to the checkpoint and Star Coin three.
Controls Controls::cloudRails(unsigned tick) {
    static constexpr Run inputs[] = {
        {48, 1, true},
        {12, 0},
        {12, 0, true},
        {24, 0},
        {12, 1, true},
        {36, 1},
        {36, -1},
        {670, 0},
        {30, 1},
        {40, 1, true},
        {40, -1, true},
        {40, 0, true},
        {20, -1, true},
        {50, 1, true},
        {40, -1, true},
        {430, 0, true},
        {7, -1},
        {21, 1, true},
        {28, -1},
        {7, 1, true},
        {20, 0, true},
        {20, 1},
        {160, 1, true},
        {10, 1},
        {20, 1, true},
        {30, 1},
        {20, 1, true},
        {45, -1, true},
        {332, 0},
        {21, 1},
        {14, 0},
        {7, 1},
        {7, 0, true},
        {7, 1},
        {14, -1, true},
        {250, 0},
        {29, 1},
        {61, 1, true},
        {24, 1, true, -1},
        {6, 1, false, -1},
        {18, 1, true, -1},
        {262, 0},
        {45, 1},
        {18, 1, true},
        {18, 1},
        {27, 0, true},
        {32, -1, true},
        {620, 0},
        {12, 1, true},
        {24, 1},
        {42, -1},
        {30, 0},
        {31, 1},
        {81, 1, true},
        {7, 1},
        {87, 1, true},
        {60, -1, true},
        {6, 1, true},
        {881, 0},
        {24, 1},
        {16, 1, true},
        {48, 1},
        {72, 1, true},
        {24, 0, true},
        {8, 0},
        {18, 0, true, -1},
        {6, 1, false, -1},
        {304, 0},
        {20, 1},
        {90, 1, true},
        {406, 0},
    };
    return sprint<inputs>(tick);
}

// The lower pipe leads to the swinging rods and Star Coin two.
Controls Controls::cloudRailsBonus(unsigned tick) {
    constexpr unsigned split = 2330;
    if (tick < split) {
        return cloudRails(tick);
    }
    static constexpr Run inputs[] = {
        {230, 0},
        {41, 1},
        {109, 1, true},
        {6, 1, false, -1},
        {12, -1, true, -1},
        {6, 1, false, -1},
        {216, 0},
        {11, -1, false, -1},
        {11, 1, true, -1},
        {11, -1, true, -1},
        {11, -1, false, -1},
        {11, 0, true, -1},
        {11, -1, false, -1},
        {11, 0, true, -1},
        {11, -1, false, -1},
        {11, 0, true, -1},
        {11, -1, false, -1},
        {11, 0, true, -1},
        {22, 1, true, -1},
        {11, 1, false, -1},
        {11, 1, true, -1},
        {11, 1, false, -1},
        {11, 1, true, -1},
        {11, 1, false, -1},
        {48, 1},
        {32, -1, true},
        {22, 0, false, 1},
        {250, 0},
        {27, 1},
        {90, 1, true},
        {9, -1},
        {18, -1, true},
        {9, -1},
        {36, 1},
        {6, 0},
        {36, -1},
        {6, 0},
        {6, 1},
        {897, 0},
        {24, 1},
        {16, 1, true},
        {48, 1},
        {72, 1, true},
        {24, 0, true},
        {8, 0},
        {18, 0, true, -1},
        {6, 1, false, -1},
        {304, 0},
        {20, 1},
        {90, 1, true},
        {406, 0},
    };
    return sprint<inputs>(tick - split);
}

// World 7-7. Ride the first wheel, board the rail lift for the
// switchback, then climb the second wheel to the flag.
Controls Controls::skyRails(unsigned tick) {
    static constexpr Run inputs[] = {
        {48, 1, true},  {204, 0},       {60, 1, true},  {24, -1},       {36, 1, true},  {228, 0, true}, {24, 1},
        {12, 1, true},  {144, 0},       {36, 1},        {144, 0, true}, {12, 0},        {96, 0, true},  {24, 1},
        {12, -1, true}, {264, 0, true}, {72, 1, true},  {48, -1, true}, {60, 1, true},  {48, -1},       {288, 1, true},
        {12, 1},        {156, 1, true}, {276, 0, true}, {192, 1, true}, {12, 1},        {132, 1, true}, {12, 1},
        {36, 0, true},  {36, 1, true},  {348, 0, true}, {24, -1, true}, {912, 0, true}, {12, 1},        {180, 1, true},
        {12, -1},       {48, -1, true}, {12, -1},       {24, -1, true}, {24, 1},        {12, 0, true},  {12, 0},
        {12, -1, true}, {12, 0},        {12, 0, true},  {12, 1},        {24, -1, true}, {60, 1},        {48, -1, true},
        {516, 0, true}, {12, -1},       {12, 1},        {48, 1, true},  {24, 0},        {48, 1, true},  {48, -1},
        {180, 0},       {36, 1},        {48, 0, true},  {24, -1, true}, {192, 0, true}, {24, 1},        {12, 1, true},
        {804, 1},       {12, -1},       {12, 0},        {12, -1},       {12, 1, true},  {24, 1},        {36, 0},
        {12, -1},       {60, 0},        {120, 0, true}, {12, -1, true}, {24, 1, true},  {12, 1},        {12, -1, true},
        {132, 0},       {120, 0, true}, {24, 1},        {24, -1, true}, {84, 0, true},  {36, 1},        {12, -1, true},
        {24, -1},       {24, 1},        {24, 0},        {132, 0, true}, {12, 1},        {156, 0, true}, {12, 0},
        {252, 1, true}, {12, 1},        {468, 1, true}, {15, 1},
    };
    return sprint<inputs>(tick);
}

// World 7 tower. Enter through the ceiling pipe, descend for the
// first Star Coin, then climb the sliding stairs to the checkpoint.
Controls Controls::stoneTower(unsigned tick) {
    static constexpr Run lower[] = {
        {8, 0},
        {56, 1, true},
        {8, 1},
        {16, 1, true},
        {8, -1},
        {24, -1, true},
        {8, 0, true},
        {16, -1},
        {32, 0, true},
        {8, 1},
        {16, 0, true},
        {8, -1, true},
        {8, -1},
        {16, 1, true},
        {8, 1},
        {12, 1, true, -1},
        {6, 1, false, -1},
        {18, -1, false, -1},
        {6, 0, false, -1},
        {12, 0, true, -1},
        {18, -1, false, -1},
        {6, 0, false, -1},
        {6, -1, false, -1},
        {6, 0, true, -1},
        {6, 1, true, -1},
        {6, 1, false, -1},
        {247, 1},
        {42, 1, true},
        {7, 1},
        {21, 0, true},
        {7, 0},
        {14, -1, true},
        {28, 0, true},
        {7, -1},
        {7, 1, true},
        {42, -1},
        {6, -1, true},
        {12, -1},
        {12, 1},
        {13, 1, true},
        {12, -1},
        {24, 1, true},
        {6, 1},
        {18, 1, true},
        {6, 1},
        {6, -1},
        {24, 1, true},
        {6, 1},
        {30, 1, true},
        {12, 1},
        {12, 0, true},
        {12, 1, true},
        {42, -1, true},
        {24, 1, true},
        {6, 1},
        {18, -1},
        {30, 0, true},
        {12, -1},
        {6, 1},
        {24, 1, true},
        {6, 1},
        {6, 1, true},
        {12, 1},
        {6, 1, true},
        {18, 1},
        {12, -1, true},
        {12, 1},
        {24, 1, true},
        {6, -1},
        {24, 1, true},
        {12, -1},
        {18, 1, true},
        {2, -1},
        {12, 1, true},
        {28, -1, true},
        {36, 1, true},
        {16, -1, true},
        {23, 1},
        {48, -1},
        {42, 1, true},
        {72, -1, true},
        {18, 1, true},
        {18, -1},
        {6, -1, true},
        {21, 1},
        {7, -1},
        {14, 0, true},
        {14, -1, true},
        {7, -1},
        {21, 1, true},
        {7, 1},
        {42, 1, true},
        {7, 1},
        {14, -1, true},
        {19, 1, true},
        {6, -1},
        {18, -1, true},
        {42, 1},
        {42, -1, true},
        {6, 1},
        {18, 1, true},
        {36, 1},
        {48, 1, true},
        {6, 1},
        {6, -1, true},
        {12, 1},
        {18, 1, true},
        {18, 1},
        {12, 0},
        {42, 1, true},
        {12, -1, true},
        {6, 1},
        {24, 1, true},
        {6, 0},
        {6, -1},
        {60, 1, true},
        {6, 1},
        {18, 0, true},
        {18, 1},
        {6, -1, true},
        {6, 1, true},
        {12, 1},
        {30, 1, true},
        {6, 1},
        {18, 1, true},
        {12, 1},
        {24, 1, true},
        {6, 1},
        {6, 0, true},
        {6, 1, true},
        {6, 1},
        {78, -1, true},
        {6, -1},
        {12, -1, true},
        {36, 1, true},
        {6, 1},
        {48, 0, true},
        {6, 1},
        {12, 0, true},
        {24, 1, true},
        {6, 1},
        {18, 1, true},
        {6, -1, true},
        {6, 1},
        {6, 1, false, -1},
        {6, 1, true, -1},
        {6, 1, false, -1},
        {6, 0, true, -1},
        {42, -1, false, -1},
        {6, 0, true, -1},
        {24, 0, false, -1},
        {139, 1},
        {12, 1, false, -1},
        {6, 1, true, -1},
        {78, 1, false, -1},
        {6, 0, false, -1},
    };
    // Cross the spike gates, double back for the second Star Coin
    // and pass the shifting walls for the third. Stomp during guard.
    static constexpr Run upper[] = {
        {142, 0},
        {18, 1},
        {6, 1, true},
        {24, -1, true},
        {6, -1},
        {18, 1, true},
        {12, 1},
        {6, 1, true},
        {12, 1},
        {18, 1, true},
        {6, -1},
        {24, 1, true},
        {6, -1},
        {24, 1, true},
        {6, 1},
        {6, 1, true},
        {12, 1},
        {12, 0},
        {24, 1, true},
        {6, 0},
        {30, 0, true},
        {6, 0},
        {24, 0, true},
        {6, -1},
        {30, -1, true},
        {6, 1},
        {12, -1, true},
        {42, -1},
        {18, 1, true},
        {12, -1},
        {10, 1},
        {25, 1, true},
        {5, 1},
        {5, -1, true},
        {20, 1, true},
        {5, -1},
        {5, 1, true},
        {10, 1},
        {25, -1},
        {10, 1, true},
        {5, -1},
        {10, 1},
        {25, 1, true},
        {5, 1},
        {30, 1, true},
        {5, 0},
        {5, 1, true},
        {11, 1},
        {6, 1, true},
        {12, 0},
        {6, -1},
        {6, -1, true},
        {30, 0},
        {6, -1, true},
        {12, 0, true},
        {6, 1},
        {36, 1, true},
        {12, -1},
        {12, -1, true},
        {18, 1},
        {10, -1},
        {78, 1, true},
        {18, 0},
        {18, -1, true},
        {6, 1},
        {24, -1},
        {6, -1, true},
        {60, -1},
        {18, 1, true},
        {18, -1},
        {90, 1, true},
        {18, -1, true},
        {6, -1},
        {20, 1, true},
        {20, -1, true},
        {5, 1},
        {50, 0, true},
        {5, 0},
        {15, 0, true},
        {20, 1, true},
        {15, -1, true},
        {5, -1},
        {5, 0, true},
        {25, 1},
        {15, -1},
        {5, -1, true},
        {5, 1},
        {15, 1, true},
        {5, 0},
        {15, 0, true},
        {5, -1, true},
        {20, 1},
        {5, 0, true},
        {35, 1, true},
        {5, 1},
        {5, 1, true},
        {25, 1},
        {30, 1, true},
        {5, 0},
        {20, 1, true},
        {5, 1},
        {24, -1},
        {42, -1, true},
        {12, 0},
        {18, 1, true},
        {30, 0},
        {144, 0, true},
        {6, 0},
        {18, 0, true},
        {12, 1},
        {6, -1},
        {12, 0, true},
        {12, -1, true},
        {6, -1},
        {6, -1, true},
        {6, 1, true},
        {35, 1, true, -1},
        {5, -1, false, -1},
        {5, 0, true, -1},
        {20, 1, false, -1},
        {5, -1, false, -1},
        {10, 1, true, -1},
        {5, 1, false, -1},
        {10, 1, true, -1},
        {10, 1, false, -1},
        {5, 0, false, -1},
        {366, 0},
        {35, 1},
        {5, 1, true},
        {55, 1},
        {36, -1, true},
        {12, 1, true},
        {6, 1},
        {18, 1, true},
        {12, -1},
        {6, 1, true},
        {18, 1},
        {24, -1},
        {12, 1, true},
        {18, 0},
        {6, -1, true},
        {6, 1},
        {572, 0},
    };
    constexpr unsigned checkpointDoor = 3012;
    return tick < checkpointDoor ? sprint<lower>(tick) : sprint<upper>(tick - checkpointDoor);
}

// World 7-4. Chain the spinning platforms and spring mushrooms,
// collect all three Star Coins and take the normal ceiling pipe.
Controls Controls::skySpin(unsigned tick) {
    static constexpr Run inputs[] = {
        {14, 1},
        {49, 1, true},
        {7, 1},
        {49, 1, true},
        {7, 1},
        {14, 1, true},
        {7, 1},
        {28, -1},
        {98, 0},
        {21, 1},
        {7, 0},
        {216, 1, true},
        {12, -1, true},
        {18, -1},
        {12, -1, true},
        {24, 0},
        {36, 1},
        {18, -1, true},
        {54, 0, true},
        {24, 1, true},
        {18, -1, true},
        {54, 0},
        {9, 1},
        {63, 0, true},
        {18, -1},
        {74, 1},
        {48, -1, true},
        {40, 1},
        {8, -1},
        {28, -1, true},
        {77, 0},
        {35, 1},
        {14, -1, true},
        {35, 0, true},
        {14, 1},
        {45, -1},
        {27, 0, true},
        {15, 1},
        {48, -1},
        {30, 1, true},
        {24, -1},
        {18, 0},
        {36, 1},
        {12, -1},
        {144, 0, true},
        {9, 1},
        {63, 0, true},
        {18, -1},
        {9, 1, true},
        {33, -1, true},
        {8, 0, true},
        {20, 1},
        {30, -1, true},
        {48, 0, true},
        {42, 1, true},
        {30, -1, true},
        {42, 1},
        {6, 1, true},
        {63, 1},
        {56, -1},
        {49, 0, true},
        {14, 1},
        {21, -1},
        {28, 0, true},
        {7, -1},
        {21, -1, true},
        {28, 1},
        {70, 0},
        {7, -1, true},
        {7, 1, true},
        {35, 1},
        {21, 0, true},
        {28, -1},
        {74, 1},
        {12, 0, true},
        {14, -1},
        {28, -1, true},
        {70, 0},
        {28, 1},
        {77, 0, true},
        {12, -1},
        {16, 0},
        {24, 1},
        {4, 1, true},
        {312, 1},
        {30, 1, false, -1},
        {35, -1, true, -1},
        {5, 1, true, -1},
        {5, 1, false, -1},
        {224, 0},
        {12, 1},
        {44, 1, true},
        {32, -1, true},
        {16, 1, true},
        {4, -1},
        {14, 0, true},
        {49, 1, true},
        {28, -1},
        {42, 1, true},
        {21, -1, true},
        {77, 0, true},
        {7, 1, true},
        {7, 0},
        {35, 0, true},
        {77, 1, true},
        {223, 1},
        {475, 1, true},
    };
    return sprint<inputs>(tick);
}

// World 7-6. Open the brick above the vine, climb to the clouds
// and ride the mushroom. Drop back to the main path for the
// second Star Coin and take the lower pipe for the third.
Controls Controls::skyVine(unsigned tick) {
    static constexpr Run inputs[] = {{20, 1, true},
                                     {10, 1},
                                     {50, 1, true},
                                     {10, 1},
                                     {20, 1, true},
                                     {30, 1},
                                     {70, 1, true},
                                     {30, 1},
                                     {140, 1, true},
                                     {10, 0},
                                     {20, 0, true},
                                     {20, 0},
                                     {10, -1},
                                     {20, 1, true},
                                     {30, 0},
                                     {40, 1, true},
                                     {10, 0},
                                     {20, 1, true},
                                     {50, 1},
                                     {60, 1, true},
                                     {10, 1},
                                     {110, 1, true},
                                     {32, 1},
                                     {27, 1, true},
                                     {4, 1},
                                     {12, 1, true},
                                     {52, 1},
                                     {8, 1, true},
                                     {4, -1, true},
                                     {4, 1},
                                     {82, -1},
                                     {5, 1, true},
                                     {15, 0, true},
                                     {40, -1, true},
                                     {20, 1, true},
                                     {5, -1},
                                     {12, 1, true},
                                     {70, 1},
                                     {52, -1},
                                     {14, -1, true},
                                     {70, -1},
                                     {8, 0, true},
                                     {16, 0},
                                     {4, -1},
                                     {16, 1, true},
                                     {4, 1},
                                     {28, -1, true},
                                     {4, 1},
                                     {4, 0, true},
                                     {9, 0, false, -1},
                                     {10, 1},
                                     {325, 0, false, -1},
                                     {48, 1},
                                     {8, 0, true},
                                     {24, 0},
                                     {14, -1, true},
                                     {580, 0},
                                     {50, 1, true},
                                     {120, 1},
                                     {40, 0},
                                     {6, -1, true},
                                     {66, -1},
                                     {30, 1, true},
                                     {88, 1},
                                     {52, -1, true},
                                     {44, 1, true},
                                     {4, 1},
                                     {20, 1, true},
                                     {4, -1, true},
                                     {42, 1},
                                     {6, 0},
                                     {126, 1, true},
                                     {6, 1},
                                     {6, 1, true},
                                     {24, 1},
                                     {6, 0},
                                     {50, 0, false, 1},
                                     {210, 0},
                                     {15, 1, false, -1},
                                     {40, 1, true, -1},
                                     {20, 1, false, -1},
                                     {10, -1, true, -1},
                                     {5, -1, false, -1},
                                     {5, 1, true, -1},
                                     {5, 0, true, -1},
                                     {5, 1, true, -1},
                                     {255, 0},
                                     {18, 1},
                                     {36, 1, true},
                                     {9, 0},
                                     {18, 1, true},
                                     {45, 1},
                                     {9, 1, true},
                                     {99, 1},
                                     {36, 1, true},
                                     {36, -1},
                                     {18, 1},
                                     {9, 1, true},
                                     {90, 1},
                                     {9, 1, true},
                                     {9, 1},
                                     {462, 1, true}};
    return sprint<inputs>(tick);
}

// Take the ceiling pipe instead of dropping through the clouds.
Controls Controls::skyVineSecret(unsigned tick) {
    constexpr unsigned fork = 2470;
    if (tick < fork) {
        return skyVine(tick);
    }
    static constexpr Run inputs[] = {
        {9, 1},   {42, 1, true, -1}, {6, 1, false, -1}, {6, 1, true, -1}, {6, 1, false, -1},
        {248, 1}, {59, 1, true},     {44, 1},           {150, 1, true},   {318, 1}};
    return sprint<inputs>(tick - fork);
}

// World 4-A. Swing between the vines and ride the rolling wheels.
// Enter the high pipe for the P Switch, then wall jump in the
// second bonus room to collect the last Star Coin.
Controls Controls::vineWheels(unsigned tick) {
    static constexpr Run inputs[] = {{30, 1},
                                     {20, 1, true},
                                     {50, 1},
                                     {10, 1, true},
                                     {30, 1},
                                     {40, 1, true},
                                     {10, 1},
                                     {10, 1, true},
                                     {10, 1},
                                     {30, 1, true},
                                     {10, 1},
                                     {70, 1, true},
                                     {10, 1},
                                     {20, 1, true},
                                     {10, 1},
                                     {50, 1, true},
                                     {10, 1},
                                     {10, 1, true},
                                     {10, 1},
                                     {70, 1, true},
                                     {10, 1},
                                     {60, 1, true},
                                     {10, 1},
                                     {20, 1, true},
                                     {10, -1},
                                     {10, 1},
                                     {20, 1, true},
                                     {50, 1},
                                     {10, -1, true},
                                     {30, 1, true},
                                     {60, 1},
                                     {16, -1, true},
                                     {16, 1, true},
                                     {8, 0},
                                     {16, 1, true},
                                     {45, 0, true},
                                     {14, 1, true},
                                     {2, 1},
                                     {20, 1, true},
                                     {56, 1},
                                     {22, 1, true},
                                     {27, 1},
                                     {5, -1},
                                     {5, 0, true},
                                     {50, -1, true},
                                     {5, 1},
                                     {5, 1, true},
                                     {10, -1, true},
                                     {25, 1, true},
                                     {42, 1},
                                     {74, -1},
                                     {81, 1},
                                     {36, 1, true},
                                     {260, 1},
                                     {10, 1, true},
                                     {10, 0, true},
                                     {20, 1},
                                     {45, 1, true},
                                     {5, 1},
                                     {10, 1, true},
                                     {35, 1},
                                     {10, -1},
                                     {5, 1, true},
                                     {15, 1},
                                     {20, -1, true},
                                     {5, 0, true},
                                     {5, 1},
                                     {6, -1},
                                     {12, 1, true},
                                     {54, 1},
                                     {12, 1, true},
                                     {30, 1},
                                     {12, 1, true},
                                     {18, 1},
                                     {6, 1, true},
                                     {6, 1},
                                     {49, 0, false, 1},
                                     {188, 0},
                                     {24, 1},
                                     {18, 1, true},
                                     {36, 1},
                                     {6, 1, true},
                                     {18, 1},
                                     {6, -1},
                                     {6, 1, true},
                                     {18, 1},
                                     {42, 1, true},
                                     {30, 1},
                                     {4, 0},
                                     {8, 1},
                                     {44, 0, true},
                                     {20, -1, true},
                                     {24, 1, true},
                                     {28, -1, true},
                                     {24, 1, true},
                                     {4, -1, true},
                                     {42, 0, false, 1},
                                     {190, 0},
                                     {68, 1},
                                     {32, 1, true},
                                     {4, 1},
                                     {16, 1, true},
                                     {8, 1},
                                     {8, 1, false, -1},
                                     {32, 0, false, -1},
                                     {4, 0, true, -1},
                                     {4, -1, true, -1},
                                     {4, 1, false, -1},
                                     {230, 1},
                                     {75, 1, true},
                                     {305, 1},
                                     {44, 1, true},
                                     {46, 1},
                                     {70, 1, true},
                                     {389, 1}};
    return sprint<inputs>(tick);
}

// World 4-1. Ride across the poison, collect all three Star Coins
// and use a ground pound to accelerate the crossing.
Controls Controls::swampRide(unsigned tick) {
    static constexpr Run inputs[] = {
        {60, 1, true}, {5, 1},         {25, 1, true}, {5, 1},        {15, 1, true},  {55, 1},       {5, 1, true},
        {15, 1},       {70, 1, true},  {5, 1},        {15, 1, true}, {20, 1},        {15, 1, true}, {40, 1},
        {20, 1, true}, {5, 1},         {5, 1, true},  {25, 1},       {50, 1, true},  {30, 1},       {90, 1, true},
        {5, 1},        {5, 1, true},   {20, -1},      {5, 1},        {50, 1, true},  {5, 1},        {35, 1, true},
        {10, -1},      {50, -1, true}, {10, 1},       {20, 1, true}, {10, 0, true},  {620, 0},      {16, 1},
        {4, 1, true},  {24, 1},        {8, -1, true}, {4, 0, true},  {12, -1, true}, {4, 1},        {9, -1},
        {3, 0},        {9, -1},        {6, 0, true},  {3, 0},        {3, 1},         {12, 0, true}, {34, 0, false, 1},
        {1299, 0},     {24, 1},        {54, 1, true}, {24, 1},       {12, 1, true},  {36, 1},       {18, 1, true},
        {6, -1},       {30, 1, true},  {6, 1},        {12, 1, true}, {30, 1},        {6, 1, true},  {48, 1},
        {12, 1, true}, {18, -1},       {12, 1, true}, {30, 1},       {18, 1, true},  {60, 1},       {462, 1, true},
        {6, 1}};
    return sprint<inputs>(tick);
}

// World 6-B. Launch out of the two vertical pipes and transfer
// between the two moving rods above the last wide gap.
Controls Controls::swingPath(unsigned tick) {
    static constexpr Run inputs[] = {{18, 1},       {28, 1, true},     {6, 1},        {36, 1, true}, {31, 1, false, 1},
                                     {312, 1},      {25, 1, true},     {10, 1},       {6, 1, true},  {48, 1},
                                     {6, -1, true}, {36, 1},           {12, 1, true}, {60, 1},       {18, 1, true},
                                     {36, 1},       {72, 1, true},     {6, 1},        {30, 1, true}, {5, 1},
                                     {5, 1, true},  {65, 1},           {5, 1, true},  {25, 1},       {95, 1, true},
                                     {5, 1},        {15, 1, true},     {45, 1},       {5, -1},       {80, 1, true},
                                     {5, 1},        {15, 1, true},     {55, 1},       {5, 0},        {35, 1, true},
                                     {15, -1},      {10, -1, true},    {10, 0, true}, {10, 0},       {5, -1},
                                     {5, -1, true}, {29, 1, false, 1}, {215, 1},      {60, 1, true}, {6, 1},
                                     {84, 1, true}, {156, 1},          {18, -1},      {66, 1, true}, {5, 1},
                                     {7, 1, true},  {29, 1},           {7, 1, true},  {60, 1},
                                     {12, 1, true}, {42, 1},       {18, 1, true},
                                     {24, 1},       {12, 1, true},     {42, 1},       {12, 1, true}, {36, 1},
                                     {18, 1, true}, {18, 1},           {24, 1, true}, {30, 1},       {6, 1, true},
                                     {42, 1},       {6, 1, true},      {64, 1},       {60, 1, true}, {16, -1, true},
                                     {4, 0, true},  {56, 1, true},     {4, -1, true}, {4, 0, true},  {4, -1, true},
                                     {4, 0, true},  {4, -1, true},     {4, 1, true},  {4, 1},        {20, 1, true},
                                     {262, 1},      {54, 1, true},     {6, 1},        {54, 1, true}, {6, 1},
                                     {6, 1, true},  {24, 1},           {36, 1, true}, {6, 1},        {12, 1, true},
                                     {156, 1},      {498, 1, true},    {3, 1}};
    return sprint<inputs>(tick);
}

Controls Controls::sandSpin(unsigned tick) {
    static constexpr Run inputs[] = {
        {60, 1},        {24, 0, true},  {12, 1},       {48, 1, true}, {60, 1},       {12, 1, true}, {60, 1},
        {504, 1, true}, {12, -1, true}, {12, 1, true}, {12, 1},       {60, 1, true}, {12, 1},       {12, 1, true},
        {36, 1},        {12, 1, true},  {36, 1},       {12, 1, true}, {12, 1},       {72, 1, true}, {12, 1},
        {552, 1, true}, {12, 0},        {12, 1, true}, {60, 1},       {36, 1, true}, {12, 1},       {12, -1, true},
        {36, 1},        {84, 1, true},  {12, 1},       {72, 1, true}, {12, 1},       {60, 1, true}, {252, 1},
        {36, 1, true},  {12, -1, true}, {12, 1},       {24, 1, true}, {12, 1},       {72, 1, true}, {12, 1},
        {456, 1, true}, {19, 1}};
    return sprint<inputs>(tick);
}

Controls Controls::vineRoom(unsigned tick) {
    static constexpr Run inputs[] = {{32, 1},
                                     {40, 1, true},
                                     {8, 1},
                                     {56, 1, true},
                                     {8, 1},
                                     {80, 1, true},
                                     {8, 1},
                                     {8, 1, true},
                                     {24, 1},
                                     {104, 1, true},
                                     {8, 1},
                                     {16, 1, true},
                                     {32, 1},
                                     {80, 1, true},
                                     {8, 1},
                                     {16, 1, true},
                                     {8, 1},
                                     {116, 1, true},
                                     {8, -1},
                                     {8, -1, true},
                                     {28, 0},
                                     {8, 1},
                                     {28, 1, true},
                                     {24, -1},
                                     {24, 0, true},
                                     {12, 1, true},
                                     {6, 0},
                                     {34, 1, true},
                                     {16, -1},
                                     {12, 1, true},
                                     {4, 1},
                                     {104, 1, true},
                                     {4, 1},
                                     {4, 1, true},
                                     {12, 1},
                                     {8, 0, true},
                                     {56, 1, true},
                                     {4, 0, true},
                                     {8, 1, true},
                                     {28, 0, true},
                                     {4, 1, true},
                                     {4, 1},
                                     {32, 0, true},
                                     {40, -1},
                                     {4, 1, true},
                                     {24, -1, true, -1},
                                     {36, 1, false, -1},
                                     {6, 1, true, -1},
                                     {6, 1, false, -1},
                                     {18, -1, true, -1},
                                     {6, 1, true, -1},
                                     {6, 0, false, -1},
                                     {6, 0, true, -1},
                                     {6, 1, false, -1},
                                     {12, -1, false, -1},
                                     {18, 1, true, -1},
                                     {320, 0, false, -1},
                                     {10, 1, true},
                                     {65, 0},
                                     {17, 1},
                                     {30, 1, true},
                                     {42, -1, true},
                                     {24, 1},
                                     {230, 0},
                                     {40, -1, true},
                                     {40, 1, true},
                                     {30, -1, true},
                                     {10, 1},
                                     {4, -1},
                                     {4, 1},
                                     {24, 0},
                                     {28, -1},
                                     {4, 0},
                                     {4, 0, true},
                                     {1, -1},
                                     {27, -1, true},
                                     {6, 0},
                                     {9, 1},
                                     {3, 0},
                                     {30, 1},
                                     {48, 1, true},
                                     {20, -1, true},
                                     {4, 0, true},
                                     {32, -1, true},
                                     {28, 1},
                                     {12, 1, true},
                                     {4, 0, true},
                                     {44, 1},
                                     {56, 0, true},
                                     {32, -1},
                                     {40, 1, true},
                                     {96, 1},
                                     {48, 1, true},
                                     {8, 1},
                                     {88, 1, true},
                                     {8, -1},
                                     {72, 1, true},
                                     {8, 1},
                                     {464, 1, true},
                                     {11, 1}};
    return sprint<inputs>(tick);
}

Controls Controls::pulseCaps(unsigned tick) {
    static constexpr Run inputs[] = {
        {32, 1},       {40, 1, true},  {8, 1},  {56, 1, true}, {8, 1},   {80, 1, true},  {8, 1},        {8, 1, true},
        {24, 1},       {104, 1, true}, {8, 1},  {16, 1, true}, {32, 1},  {80, 1, true},  {8, 1},        {16, 1, true},
        {8, 1},        {116, 1, true}, {8, -1}, {8, -1, true}, {28, 0},  {8, 1},         {28, 1, true}, {24, -1},
        {24, 0, true}, {12, 1, true},  {6, 0},  {34, 1, true}, {16, -1}, {12, 1, true},  {4, 1},        {104, 1, true},
        {4, 1},        {136, 1, true}, {8, 1},  {48, 1, true}, {8, 1},   {16, 1, true},  {32, 1},       {72, 1, true},
        {8, 1},        {64, 1, true},  {8, 1},  {8, 1, true},  {32, 1},  {488, 1, true}, {1, 1}};
    return sprint<inputs>(tick);
}

const PulseFrame &PulseFrame::at(unsigned index) {
    static const auto frames = [] {
        std::array<PulseFrame, count> result{};
        for (unsigned i = 0; i < count; ++i) {
            unsigned t = i % (period / 2);
            int angle = i % period >= period / 2 ? 0x8000 : 0;
            if (t >= 128) {
                angle += (t - 128) * 712;
            }
            int amplitude = i >= period ? 24 : 64;
            int c = fixedTurn(angle)[0];
            int halfWidth = 14 * unit + amplitude * (unit - c) / 2;
            if (t >= 80 && t < 112) {
                int s = fixedTurn((t - 80) << 11)[1];
                c = fixedTurn(angle + s + (s >> 2))[0];
            }
            result[i] = {halfWidth, amplitude * (unit - c), 24 * unit + 8 * c};
        }
        return result;
    }();
    return frames[index];
}

namespace {
// Project onto the previous surface, then carry the attachment along the
// new one. Widening scales the whole walkable line including both lips.
// Narrowing pulls riders towards the centre using the extra width alone.
template <typename Angle> bool landOnPulse(const Course &course, unsigned tick, Body &b, Angle &angle) {
    constexpr int radius = 86 * unit, lip = 0xb509;
    auto first = std::ranges::lower_bound(course.pulses, b.x - radius, {}, [](const auto &m) { return m.x * unit; });
    for (auto it = first; it != course.pulses.end() && it->x * unit <= b.x + radius; ++it) {
        int center = it->x * unit, top = it->y * unit;
        int dx = b.x - center;
        int prev = PulseFrame::at(PulseFrame::index(it->settings, tick ? tick - 1 : 0)).halfWidth;
        Line line{center - prev, top, 2 * prev, 0, 0};
        if (dx < -prev || dx >= prev) {
            bool left = dx < 0;
            line = {left ? center - prev - 8 * unit : center + prev, left ? top + 8 * unit : top, 8 * unit,
                    left ? 8 * unit : -8 * unit, std::int16_t(left ? 0x2000 : -0x2000)};
        }
        int d = snapSloped(line, b);
        if (d < 0) {
            continue;
        }
        int next = PulseFrame::at(PulseFrame::index(it->settings, tick)).halfWidth;
        if (prev != next) {
            int oldWidth = prev * 2 - 28 * unit, width = next * 2 - 28 * unit;
            bool narrowing = width < oldWidth && width != 0;
            int offset = narrowing ? 0 : 0x32a12;
            auto scale = (std::int64_t(width + offset) << 32) / std::max(unit, oldWidth + offset);
            int origin = narrowing ? prev : -lip;
            int target = narrowing ? next : -lip;
            if (line.angle > 0) {
                origin = narrowing ? prev + lip : 0;
                target = narrowing ? next + lip : 0;
            } else if (line.angle < 0) {
                origin -= 2 * prev;
                target -= 2 * next;
            }
            d = int((scale * (d - origin) + 0x80000000LL) >> 32) + target;
        }
        if (line.angle) {
            int dir = line.angle > 0 ? -1 : 1;
            int drop = scaled(std::clamp(dir < 0 ? lip - d : d, 0, lip), 2896);
            b.x = center + dir * (next + drop);
            b.y = top + drop;
        } else {
            b.x = center - next + d;
            b.y = top;
        }
        b.grounded = true;
        angle = line.angle;
        return true;
    }
    return false;
}
// The three lines translate together. Choose the face from X once.
// The outer lips have the same pitch as the rocking caps, but are shorter.
inline bool landOnHeight(const RideHeightMushroom &m, int top, Body &b, std::int16_t &angle) {
    int dx = b.x - m.x;
    if (std::abs(dx) > m.halfWidth + 18 * unit) {
        return false;
    }
    Line line{m.x - m.halfWidth, top, 2 * m.halfWidth, 0, 0};
    if (dx < -m.halfWidth || dx >= m.halfWidth) {
        line.angle = dx < 0 ? 0x12e4 : -0x12e4;
        auto [c, sn] = turnAt(line.angle);
        line.dx = scaled(0x1138c, c);
        line.dy = scaled(0x1138c, sn);
        line.left = dx < 0 ? line.left - line.dx : m.x + m.halfWidth;
        if (dx < 0) {
            line.top += line.dy;
        }
    }
    // Carry by movement keeps the horizontal coordinate on a slope.
    int rise;
    if (!projectSloped(line, b, rise)) {
        return false;
    }
    angle = line.angle;
    b.y = line.top - rise;
    b.grounded = true;
    return true;
}
} // namespace

void Stage::advanceHeightMushrooms(int viewX) {
    if (course->kuriboArena && !kuribo.switchTicks) {
        firstHeight = lastHeight = 0;
        return;
    }
    selectHeightMushrooms(viewX);
    auto &p = player;
    for (auto &m : std::span(heightMushrooms).subspan(firstHeight, lastHeight - firstHeight)) {
        std::int16_t angle;
        bool contact = !riding && p.vy >= 0 && landOnHeight(m, m.top, p, angle);
        bool touched = m.engaged && !contact && std::abs(p.x - m.x) < m.halfWidth + (m.rising() ? 9 : 17) * unit &&
                       p.y > m.base - m.mHeight - 37 * unit && p.y - height() < m.base - m.mHeight - 21 * unit;
        m.advance(contact, touched);
        if (contact) {
            p.y += m.top - m.previousTop;
            riding = true;
            boardAngle = angle;
            floorShape = boardShape(boardAngle);
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = p.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        }
    }
}

// SeesawMushroom::RefreshLinesAtAngle uses a central line and two
// independently angled lips. Distances are measured from each line's left end.
static Line seesawLine(const SwingPlatform &s, int half, int side) {
    auto [c, sn] = turnAt(s.angle);
    Line line{s.x - half * c - 62 * sn, s.y + half * sn - 62 * c, 2 * half * c, 2 * half * sn, s.angle};
    if (side) {
        if (side > 0) {
            line.left += line.dx;
            line.top -= line.dy;
        }
        if (side * s.angle >= -0x1800) {
            line.angle -= side * 0x12e4;
        }
        auto [cosine, sine] = turnAt(line.angle);
        line.dx = scaled(0x14330, cosine);
        line.dy = scaled(0x14330, sine);
        if (side < 0) {
            line.left -= line.dx;
            line.top += line.dy;
        }
    }
    return line;
}

bool Stage::walkOnPlatform(Body &b, std::int16_t &angle) {
    int oldX = b.x, oldY = b.y;
    // Project scalar walking speed using the last contact angle, even
    // on the first airborne step. Tile walls can still reverse the walker.
    int v = b.vx;
    if (angle) {
        auto [c, s] = turnAt(angle);
        b.vx = scaled(v, c);
        b.y -= scaled(v, s);
        angle = 0;
    }
    int step = b.vx;
    move<Probes::CenterFoot>(b);
    if (b.vx == step) {
        b.vx = v;
    }
    if (b.grounded || b.vy < 0) {
        return false;
    }
    if (!islets.empty()) {
        return landOnIslet(b, oldX, oldY, angle);
    }
    if (!course->pulses.empty() && landOnPulse(*course, ticks, b, angle)) {
        b.vy = 0;
        return true;
    }
    for (std::size_t i = 0; i < swings.size(); ++i) {
        auto &s = swings[i];
        auto &at = course->swings[i];
        if (!s.direction || !at.mushroom || std::abs(b.x - s.x) > 128 * unit) {
            continue;
        }
        for (int side : {0, 1, -1}) {
            auto line = seesawLine(s, 14 + 16 * at.widthIndex(), side);
            int rise;
            if (projectSloped(line, b, rise)) {
                b.y = line.top - rise;
                b.grounded = true;
                b.vy = 0;
                angle = line.angle;
                return true;
            }
        }
    }
    for (auto &m : activeHeightMushrooms()) {
        if (landOnHeight(m, m.previousTop, b, angle)) {
            b.y += m.top - m.previousTop;
            b.vy = 0;
            return true;
        }
    }
    for (auto &m : mushrooms) {
        if (!m.active || !m.previousHeight || std::abs(b.x - m.x) > m.halfWidth + m.height / 2 + 32 * unit) {
            continue;
        }
        // The old cap determines the contact distance. Rotate and lift
        // that point with the new cap, just as for a player on the same line.
        auto before = m;
        before.x = m.previousX;
        before.height = m.previousHeight;
        before.angle = m.previousAngle;
        before.turn = turnAt(before.angle);
        for (int side : {0, 1, -1}) {
            auto first = capLine(before, side);
            int d = snapSloped(first, b);
            if (d < 0) {
                continue;
            }
            carryOnCap(b, m, side, d);
            b.vy = 0;
            angle = first.angle;
            return true;
        }
    }
    return false;
}

void Stage::advanceMushrooms(int viewX, int viewY) {
    auto &p = player;
    // In the desert and treetops these start one tile later
    // than in the forest. The first visible swing depends on this step.
    int rightMargin = (roomRules.cloud || roomRules.treetops) ? 304 : 320;
    for (auto &m : mushrooms) {
        if (!m.inRange(viewX, viewY, spin.active, rightMargin)) {
            if (m.active) {
                m.reset();
            }
            continue;
        }
        if (!m.active) {
            m.active = true;
            continue;
        }
        int distance = -1, side = 0;
        if (!riding && p.vy >= 0 && std::abs(p.x - m.x) <= m.halfWidth + m.height / 2 + 32 * unit) {
            for (int test : {0, 1, -1}) {
                auto line = capLine(m, test);
                distance = snapSloped(line, p);
                if (distance >= 0) {
                    side = test;
                    boardAngle = line.angle;
                    break;
                }
            }
        }
        if (roomRules.treetops) {
            m.previousX = m.x;
            m.previousHeight = m.height;
            m.previousAngle = m.angle;
        }
        if (m.moving()) {
            int oldX = m.x;
            m.advanceTravel(capRandom);
            // The two side probes are one tile from the centre.
            // Their cells change only when the centre crosses a column.
            int sideOffset = (m.x < oldX ? -16 : 16) * unit;
            if ((oldX >> 16) != (m.x >> 16) && (flags(m.x + sideOffset, m.base - 8 * unit) & solid)) {
                m.reverse();
            }
        } else {
            m.advance(distance >= 0);
        }
        if (distance >= 0) {
            carryOnCap(p, m, side, distance);
            riding = true;
            floorShape = boardShape(boardAngle);
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = roomRules.treetops && p.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        }
    }
}

Course::Spawn SnakeBlock::position(const Path &path, unsigned part) const {
    constexpr int unit = Body::unit;
    auto at = path.cells[head - part];
    int x = at.x * unit, y = at.y * unit;
    if (!finish) {
        if (offset) {
            auto next = path.cells[head - part + 1];
            x += (next.x - at.x) * int(offset) * (unit / 16);
            y += (next.y - at.y) * int(offset) * (unit / 16);
        }
    } else if (finish <= 49) {
        // AdvanceReverseXThenPick reverses the shake every odd tick.
        constexpr int shake[] = {0, -1, -2, -1};
        x += shake[(finish - 1) & 3] * unit;
    } else {
        // Each following block advances another tile every eight
        // ticks. Integrate the capped 0x300 fall without a history.
        int elapsed = int(finish) - 50;
        int age = elapsed - int(part) * 8;
        unsigned index = head - part + std::min(part, unsigned(elapsed / 8));
        auto p = path.cells[index];
        x = p.x * unit;
        y = p.y * unit;
        if (age <= 0 && index < head) {
            auto next = path.cells[index + 1];
            x += (next.x - p.x) * (elapsed % 8) * (unit / 8);
            y += (next.y - p.y) * (elapsed % 8) * (unit / 8);
        } else if (age > 0) {
            int n = std::min(age, 21);
            y += 0x300 * n * (n + 1) / 2 + (age - n) * 4 * unit;
        }
    }
    return {x, y};
}

void Stage::advanceSnake(const Body &before, const Course::SnakePath &path, SnakeBlock &chain) {
    const auto last = path.length - 1;
    if (!chain.visible(last, path.length)) {
        return;
    }
    auto previous = chain;
    if (chain.running) {
        if (chain.head + 1 == path.cells.size()) {
            if (++chain.finish == 1) {
                for (unsigned i = 0; i < last; ++i) {
                    auto at = path.cells[chain.head - i];
                    replace(at.x * unit, at.y * unit, 0);
                }
            }
        } else if (++chain.offset == 16) {
            // WritePositionTiles changes just two cells per crossing.
            // Only these cells need to invalidate the Vulkan terrain.
            chain.offset = 0;
            auto tail = path.cells[chain.head - last + 1];
            auto front = path.cells[++chain.head];
            replace(tail.x * unit, tail.y * unit, 0);
            replace(front.x * unit, front.y * unit, path.tile);
        }
    }
    auto &p = player;
    auto box = playerRect(form);
    int half = box.halfWidth;
    int h = height();
    // The mover bounds suppress horizontal attachment. A player
    // standing on a straight section must walk to follow the head.
    for (unsigned part = 0; part <= last; part += chain.finish ? 1 : last) {
        if (!chain.visible(part, path.length)) {
            continue;
        }
        auto at = chain.position(path, part);
        auto was = previous.position(path, part);
        if (p.x + half <= at.x || p.x - half >= at.x + tileSize) {
            continue;
        }
        if (before.y <= was.y && p.y >= at.y && p.vy >= 0) {
            p.y = at.y;
            p.vy = 0;
            p.grounded = riding = true;
            floorShape = flat;
            if (at.y < was.y && (flags(p.x, p.y - h) & solid)) {
                die();
                return;
            }
        } else if (chain.finish <= 50 + part * 8 && p.y > at.y && p.y - h < at.y + tileSize) {
            if (before.y - h >= was.y + tileSize) {
                p.y = at.y + tileSize + h;
                p.vy = std::max(0, p.vy);
            } else if (before.x + half <= was.x || before.x - half >= was.x + tileSize) {
                bool left = before.x < was.x;
                p.x = left ? at.x - half : at.x + tileSize + half;
                p.vx = 0;
            }
        }
    }
    if (!chain.running && p.grounded) {
        auto head = path.cells[chain.head];
        chain.running = p.y == head.y * unit && p.x >= (head.x - 16 * int(last)) * unit && p.x < (head.x + 16) * unit;
    }
}

// PathFollower::AdvanceAlongPath for the horizontal, forward-only route.
// A waypoint changes speed within one step of the target, without snapping x.
void PathWiggler::advance(const std::vector<Course::WavePoint> &path) {
    shift = 0;
    bool moving = point + 1 < path.size();
    if (moving && age % 48 == 0) {
        wave = age / 48 % 3 == 2 && !path[point].low ? 0x480 : 0x400;
    }
    if (moving && delay) {
        --delay;
    } else if (moving) {
        shift = speed;
        x += shift;
        if (path[point + 1].x - x < speed) {
            ++point;
            delay = path[point].delay;
        }
        auto &at = path[point];
        speed += std::clamp(at.speed - speed, -at.acceleration, at.acceleration);
    }
    angle += wave;
    if (angle >= 0x8000) {
        angle = wave = 0;
    }
    int amplitude = wave == 0x480 ? 38 : 14;
    history[++age % history.size()] = angle ? (amplitude * turnAt(angle)[1] + 2048) >> 12 : 0;
}

int PathWiggler::height(int i, unsigned previous) const {
    // Seed the half-pixel oscillation deterministically for replays.
    int bob = (age - previous + (i * 7 % 15)) & 16 ? unit / 2 : -unit / 2;
    return history[(age % history.size() + history.size() - i * 8 - previous) % history.size()] * unit + bob;
}

// CircleLine with flags 0x11 snaps to the highest upper semicircle
// under the feet, keeping the rider upright. Only overlapping segments
// need a square root. Their centers all move by the same horizontal shift.
bool PathWiggler::carry(Body &p, int floor) const {
    if (!age || p.vy < 0 || p.y < floor - 78 * unit) {
        return false;
    }
    int best = p.y + 1, carried = 0;
    auto test = [&](int i, int dx, int radius, int center) {
        int dy = center - p.y;
        if (dy < 0 || dy > radius || std::abs(dx) > radius) {
            return;
        }
        auto square = std::int64_t(radius) * radius - std::int64_t(dx) * dx;
        if (std::int64_t(dy) * dy <= square) {
            int top = center - int(std::sqrt(double(square)));
            if (top < best) {
                best = top;
                carried = top + height(i, 1) - height(i);
            }
        }
    };
    int behind = x - shift - p.x;
    if (behind >= -64 * unit && behind <= -28 * unit) {
        test(0, behind + 46 * unit, 18 * unit, floor - height(0, 1) + 2 * unit);
    }
    for (int i = std::max(0, behind / (47 * unit) - 1); i < count; ++i) {
        int d = behind - offset(i) * unit;
        if (d < -40 * unit) {
            break;
        }
        constexpr int radius[]{40, 34, 38, 34, 38};
        test(i, d, radius[kind(i)] * unit, floor - height(i, 1));
    }
    if (best > p.y) {
        return false;
    }
    p.x += shift;
    p.y = carried;
    p.vy = 0;
    p.grounded = true;
    return true;
}

void Stage::advancePathWiggler() {
    pathWiggler.advance(course->wavePath);
    if (pathWiggler.carry(player, (course->top + course->height) * unit)) {
        player.vy = 2 * unit;
        riding = true;
        groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
    }
}

// ShiftingLift::AdvanceMoving, single rider. Positions increase down
// the screen. The deck turns at most 1/256 of a revolution per tick.
void ShiftingLift::advance(int offset, bool ceiling, bool blocked, bool dive, int limit) {
    int target = 0;
    if (!stopped) {
        steering = (offset > 0) - (offset < 0);
        int shift = blocked ? 0 : std::clamp(scaled(offset, 0x55), -4 * unit, 4 * unit);
        x = (x + shift) & (256 * unit - 1);
        if (ceiling && !downTicks) {
            downTicks = 120;
            diveCooldown = 30;
        } else if (dive && !diveCooldown) {
            downTicks = 0;
            diveCooldown = 30;
        }
        if (diveCooldown) {
            --diveCooldown;
        }
        if (downTicks) {
            --downTicks;
        }
        y += downTicks ? unit / 4 : -unit / 4;
        if (y <= limit) {
            stopped = true;
            y = limit;
        }
        if (blocked) {
            return;
        }
        target = -shift >> 2;
    }
    angle += std::clamp(target - angle, -0x100, 0x100);
    turn = turnAt(angle);
}

void Stage::advanceShiftingLift(const Body &before, bool diving) {
    auto &lift = shiftingLift;
    auto &p = player;
    auto [c, sn] = lift.turn;
    // Use the closest copy of the line, including on a seam crossing.
    auto delta = [&](int dx) { return ((dx + 128 * unit) & course->wrapMask) - 128 * unit; };
    int center = p.x - delta(p.x - lift.x);
    Line line{center - 60 * c, lift.y - 8 * unit + 60 * sn, 120 * c, 120 * sn, lift.angle};
    int d = p.vy < 0 ? -1 : snap(line, p, p.x + delta(before.x - p.x), before.y);
    int offset = d < 0 ? 0 : d - 60 * unit;
    if (!lift.started) {
        if (d < 0) {
            return;
        }
        lift.started = true;
    } else {
        int height = powerRecord(form).mHeight;
        int head = p.y - height - unit;
        bool ceiling = d >= 0 && ((flags(p.x - 5 * unit, head) | flags(p.x + 5 * unit, head)) & solid);
        int side = p.x + (offset < 0 ? -8 : 8) * unit;
        bool blocked = d >= 0 && offset && ((flags(side, p.y - 4 * unit) | flags(side, p.y - height + unit)) & solid);
        lift.advance(offset, ceiling, blocked, d >= 0 && diving, (course->top + 128) * unit);
    }
    if (d < 0) {
        return;
    }
    p.x = (lift.x + scaled(offset, lift.turn[0])) & course->wrapMask;
    p.y = lift.y - 8 * unit - scaled(offset, lift.turn[1]);
    boardAngle = lift.angle;
    floorShape = boardShape(boardAngle);
    riding = p.grounded = true;
    p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
    groundTimer = 0;
}

void Stage::advanceShaftLift(const Body &before) {
    auto &lift = shaftLift;
    const auto &frame = liftTrip[lift.tick];
    auto [c, sn] = lift.turn;
    Line line{lift.x - 64 * c, lift.y - 8 * unit + 64 * sn, 128 * c, 128 * sn, frame.angle()};
    auto &p = player;
    // DEEP_SNAP permits 16 pixels of penetration. COMPARE_Y_MOVEMENT
    // also allows a faster ascending floor to catch a jumping player.
    bool catchable = p.vy >= 0;
    if (!catchable && lift.tick && lift.tick + 1 < liftTrip.size()) {
        auto &prev = liftTrip[lift.tick - 1];
        int dy = frame.dy + 64 * (sn - turnAt(prev.angle())[1]);
        catchable = dy < p.vy;
    }
    int distance = catchable ? snap<true>(line, p, before.x, before.y) : -1;
    if ((lift.tick || distance >= 0) && lift.tick + 1 < liftTrip.size()) {
        lift.y += liftTrip[++lift.tick].dy;
    }
    auto &next = liftTrip[lift.tick];
    lift.turn = turnAt(next.angle());
    if (distance < 0) {
        return;
    }
    // SavageLift sets mCarryByMovement. Snap to the old line and
    // add the displacement of its left endpoint, preserving the old
    // rotation for this contact. The fast drop suppresses Y carry.
    p.x = lift.x - 64 * lift.turn[0] + scaled(distance, c);
    int top = next.falling ? line.top : lift.y - 8 * unit + 64 * lift.turn[1];
    p.y = top - scaled(distance, sn);
    riding = p.grounded = true;
    boardAngle = frame.angle();
    floorShape = boardShape(boardAngle);
    p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
    groundTimer = 0;
}

// WRift samples rider weight after advancing each spring. Only the
// player contributes torque. Course Y points down, offset points up.
void TiltPlatform::advance(bool occupied, int delta, bool wide) {
    auto decay = [](int &speed, int &value, int step) {
        speed -= speed >> 5;
        if (std::abs(speed) < step) {
            value -= std::clamp(value, -step, step);
        }
    };
    const int limit = gWRiftTiltAngleLimits[wide ? 0 : 2];
    speed = std::clamp(speed + acceleration, -127, 127);
    decay(speed, angle, 8);
    angle = std::clamp(angle + speed, -limit, limit);
    turn = turnAt(angle);
    acceleration = std::clamp(-angle >> 8, -64, 64);
    int step = std::clamp(velocity + force, -0x2000, 0x2000);
    velocity = step;
    decay(velocity, offset, 256);
    // UpdateOffsetAndPosY integrates the pre-decay velocity.
    offset = std::clamp(offset + step, -0x20000, 0x20000);
    force = -offset >> 5;
    if (occupied) {
        acceleration = std::clamp(acceleration + ((192 * delta) >> 8), -64, 64);
        force = std::max(force - 0x155, -0x2000);
    }
}

// WMaruta keeps its draw rotation when the player jumps. Only the
// angle accumulated during this ride lowers the one-way contact line.
bool RollingLog::advance(bool occupied) {
    if (occupied) {
        if (speed < 0x400) {
            speed += 2;
            if (speed >= 0x80) {
                speed += 2;
            }
        }
        sum += speed;
    } else {
        if (sum) {
            speed = std::max(speed, 0x80);
            sum = 0;
        }
        speed = std::max(0, speed - 2);
    }
    angle += speed;
    return sum < 0x4000;
}

// Dossy::AdvanceFollowPath and SpeedScaledPathFollower. This path has
// no delays or reversals. The last point stops translation but the
// model keeps bobbing. Compute a new heading only when the target changes.
void Stage::Dossy::advance(const Course::SwampPath &path, bool rider, bool dive) {
    occupied = rider;
    int offset = 2 * turnAt(bob)[1];
    bob += 0x200;
    if ((sway & 0x7fff) || (started && !stopped)) {
        yaw = 0x4000 + scaled(0x800, turnAt(sway)[1]);
        sway += 0x200;
    }
    bool refresh = !target;
    if (!target) {
        target = start + 1;
        x = path.points[start].x;
        baseY = path.points[start].y;
    } else if (started && !stopped) {
        x += scaled(speed, cosine);
        baseY -= scaled(speed, sine);
        auto &next = path.points[target];
        std::int64_t dx = next.x - x, dy = next.y - baseY;
        if (dx * dx + dy * dy < std::int64_t(speed) * speed) {
            if (next.headCue) {
                lowered = next.headCue == 1;
            }
            if (target + 1 == path.points.size()) {
                stopped = true;
            } else {
                ++target;
                refresh = true;
            }
        }
    }
    y = baseY - offset;
    if (refresh) {
        auto &next = path.points[target];
        auto [c, sn] = turnAt(ComputeAngleFromComponents(baseY - next.y, next.x - x));
        cosine = c;
        sine = sn;
    }
    if (refresh || (started && !stopped)) {
        auto &point = path.points[target - 1];
        int goal = point.speed * (boost ? 2 : 1);
        int accel = boost ? 0x100 : point.acceleration;
        speed = accel ? speed + std::clamp(goal - speed, -accel, accel) : goal;
    }
    if (started) {
        if (boost) {
            --boost;
        } else if (rider && dive) {
            boost = 300;
        }
        // AdvanceFollowPath keeps the head down while either the
        // waypoint or the five-second speed boost requests it. A cue
        // during a transition reverses the current animation in place.
        bool down = lowered || boost;
        bool moving = clip == 1 || clip == 2;
        bool headingDown = moving ? (clip == 2) != reverse : clip == 3;
        if (down != headingDown) {
            if (moving) {
                reverse = !reverse;
            } else {
                clip = down ? 2 : 1;
                frame = 0;
            }
        }
        if (reverse ? frame < 2 : frame + 1 == 2 * path.frames) {
            clip = down ? 3 : 0;
            frame = 0;
            reverse = false;
        } else if (reverse) {
            --frame;
        } else {
            ++frame;
        }
    }
    started |= rider;
}

void Stage::advanceSwimmer(const Body &before) {
    auto &p = player;
    auto &d = swimmer;
    const auto &path = *course->swamp;
    if (!d.target) {
        // The bonus-room return pipe can put the camera beyond the ride.
        int startX = path.points[d.start].x / unit;
        int camera = viewOrigin().x;
        if (camera + 320 < startX || camera > startX + 128) {
            return;
        }
    } else if (d.stopped && !d.occupied && viewOrigin().x > d.x / unit + 128) {
        return;
    }
    const int scale = path.scale;
    // The back and tail translate rigidly. The animated head also
    // changes the slope and length of the neck joining it to the back.
    auto surfaces = [&] {
        auto [c, sn] = turnAt(d.yaw);
        auto joint = path.head[d.clip][d.frame / 2];
        int head = d.x + scaled(joint.x, c) + scaled(joint.z, sn) - 6 * scale;
        int top = d.y - 8 * unit - joint.y - scaled(0x8f3b, scale);
        int back = d.y - scaled(0x24800, scale);
        int left = d.x - 16 * scale, right = d.x + 44 * scale;
        auto [tx, ty] = turnAt(0x1800);
        int dx = scaled(64 * scale, tx), dy = scaled(64 * scale, ty);
        return std::array<Line, 4>{{{left, back, 60 * scale, 0, 0},
                                    {head, top, 40 * scale, 0, 0},
                                    {right, back, head - right, back - top, 0},
                                    {left - dx, back + dy, dx, dy, 0}}};
    };
    int hit = -1, offset = 0;
    if (d.target && !riding && p.vy >= 0 && std::abs(p.x - d.x) < 144 * scale) {
        auto lines = surfaces();
        for (int i = 0; i < 4; ++i) {
            auto &line = lines[i];
            int rise;
            if (projectSloped(line, p, rise) && before.y <= line.top - rise + 3 * unit) {
                hit = i;
                offset = p.x - line.left;
                if (i == 2) {
                    offset = divideFixed(offset, line.dx);
                }
                break;
            }
        }
    }
    d.advance(path, hit >= 0, pound.phase == GroundPound::Phase::Dive);
    if (hit >= 0) {
        auto line = surfaces()[hit];
        if (hit == 2) {
            offset = scaled(offset, line.dx);
        }
        p.x = line.left + offset;
        p.y = line.top - (line.dy && line.dx ? divideFixed(scaled(offset, line.dy), line.dx) : 0);
        p.grounded = riding = true;
        p.vy = 2 * unit;
        groundTimer = 0;
        floorShape = flat;
    }
}

void Stage::advanceLogs(const Body &before) {
    if (course->swamp) {
        advanceSwimmer(before);
    }
    auto &p = player;
    for (size_t i = 0; i < rollingLogs.size(); ++i) {
        auto [x, y] = course->rollingLogs[i];
        auto &log = rollingLogs[i];
        bool over = !riding && p.vy >= 0 && std::abs(p.x - x * unit) <= RollingLog::half * unit;
        if (!over && !log.speed) {
            continue;
        }
        bool occupied = false;
        if (over && log.sum < 0x4000) {
            int line = y * unit - log.height();
            occupied = before.y <= line && p.y >= line;
        }
        if (log.advance(occupied) && occupied) {
            riding = true;
            p.grounded = true;
            groundTimer = 0;
            p.y = y * unit - log.height();
            p.vy = 2 * unit;
            floorShape = flat;
        }
    }
    // Surface::TryInitPoison sets the lethal level eight pixels below
    // the wave origin. This is fatal even for a powered-up player.
    if (course->poison && p.y >= (*course->poison + 8) * unit) {
        die();
    }
}

// BalanceA integrates the previous angular speed before sampling the
// player. At the stop the angle locks and the fall starts next tick.
void Islet::advance(bool wide, bool occupied, int delta) {
    auto &d = deck;
    previousAngle = d.angle;
    previousTurn = d.turn;
    previousOffset = d.offset;
    if (wide) {
        d.advance(occupied, delta >> 12, true);
    } else if (std::abs(d.angle) == limit) {
        d.velocity = std::max(-0x2000, d.velocity - 0x300);
        d.offset += d.velocity;
    } else {
        d.angle = std::clamp(d.angle + d.speed, -limit, limit);
        d.turn = turnAt(d.angle);
        if (occupied) {
            d.speed = std::clamp(d.speed + std::clamp(delta >> 13, -64, 64), -96, 96);
        }
    }
}

namespace {
int isletContact(Course::Islet pivot, int offset, int angle, std::array<std::int16_t, 2> turn, const Body &body,
                 int oldX, int oldY) {
    int half = pivot.wide ? TiltPlatform::half : Islet::half;
    int rise = pivot.wide ? 0 : Islet::rise;
    auto [c, s] = turn;
    Line line{pivot.x * unit - half * c - rise * s, pivot.y * unit - offset + half * s - rise * c, 2 * half * c,
              2 * half * s, angle};
    return snap(line, body, oldX, oldY);
}

void carryOnIslet(Course::Islet pivot, const TiltPlatform &d, Body &body, int along) {
    int distance = along - (pivot.wide ? TiltPlatform::half : Islet::half) * unit;
    int rise = pivot.wide ? 0 : Islet::rise;
    auto [c, s] = d.turn;
    body.x = pivot.x * unit + scaled(distance, c) - rise * s;
    body.y = pivot.y * unit - d.offset - scaled(distance, s) - rise * c;
    body.grounded = true;
    body.vy = 0;
}
} // namespace

// Enemies sample the same pre-step line and are carried by its new
// transform. Only group 1 riders contribute torque to either model.
bool Stage::landOnIslet(Body &body, int oldX, int oldY, std::int16_t &angle) const {
    for (size_t i = firstIslet; i < lastIslet; ++i) {
        auto pivot = course->islets[i];
        if (std::abs(body.x - pivot.x * unit) > TiltPlatform::half * unit) {
            continue;
        }
        const auto &m = islets[i];
        int along = isletContact(pivot, m.previousOffset, m.previousAngle, m.previousTurn, body, oldX, oldY);
        if (along >= 0) {
            carryOnIslet(pivot, m.deck, body, along);
            angle = m.deck.angle;
            return true;
        }
    }
    return false;
}

void Stage::advanceIslets(int viewX, const Body &before) {
    // Sorted pivots include a full deck half-width beyond the spawn margin.
    const auto &pivots = course->islets;
    int left = viewX - 192, right = viewX + 256 + 192;
    while (firstIslet && pivots[firstIslet - 1].x >= left) {
        --firstIslet;
    }
    while (firstIslet < pivots.size() && pivots[firstIslet].x < left) {
        islets[firstIslet++] = {};
    }
    while (lastIslet && pivots[lastIslet - 1].x > right) {
        islets[--lastIslet] = {};
    }
    while (lastIslet < pivots.size() && pivots[lastIslet].x <= right) {
        ++lastIslet;
    }
    auto &p = player;
    for (size_t i = firstIslet; i < lastIslet; ++i) {
        auto pivot = pivots[i];
        auto &m = islets[i];
        auto &d = m.deck;
        if (d.offset < -256 * unit) {
            continue;
        }
        int delta = pivot.x * unit - p.x;
        int along = riding || p.vy < 0 || std::abs(delta) > TiltPlatform::half * unit
                        ? -1
                        : isletContact(pivot, d.offset, d.angle, d.turn, p, before.x, before.y);
        if (along < 0 && !d.speed && !d.angle && !d.offset && !d.velocity && !d.force && !d.acceleration &&
            !m.previousAngle && !m.previousOffset) {
            continue;
        }
        m.advance(pivot.wide, along >= 0, delta);
        if (along >= 0) {
            carryOnIslet(pivot, d, p, along);
            riding = true;
            boardAngle = d.angle;
            floorShape = boardShape(boardAngle);
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = 0;
        }
    }
}

void Stage::advanceTilt(const Body &before) {
    auto [cx, cy] = *course->tiltPlatform;
    auto &p = player;
    int x = cx * unit, y = cy * unit;
    auto [c, s] = tilt.turn;
    constexpr int half = TiltPlatform::half;
    Line line{x - half * c, y - tilt.offset + half * s, 2 * half * c, 2 * half * s, tilt.angle};
    int along = p.vy < 0 ? -1 : snap(line, p, before.x, before.y);
    riding = along >= 0;
    tilt.advance(riding, (x - p.x) >> 12);
    if (riding) {
        boardAngle = tilt.angle;
        floorShape = boardShape(boardAngle);
        p.grounded = true;
        p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
        groundTimer = 0;
        p.x = x + scaled(along - half * unit, tilt.turn[0]);
        p.y = y - tilt.offset - scaled(along - half * unit, tilt.turn[1]);
    }
    // Keep the boss on the same line during its run. Airborne phases
    // still fall against the moving height at the boss's own X.
    bool attached = boss.body.y == boss.floor && !boss.body.vy;
    boss.floor = y - tilt.offset - divideFixed(scaled(boss.body.x - x, tilt.turn[1]), tilt.turn[0]);
    if (attached) {
        boss.body.y = boss.floor;
    }
}

// Bake TileFollower's half-pixel travel into the immutable course. Only the
// first tile of each multi-tile bend contributes an arc. Joins are exact
// pixel coordinates, independent of rounding in the intermediate turns.
void Course::prepareTileTracks() {
    struct Edge {
        Spawn a, b, centre{};
        int radius = 0, angle = 0, quarter = 0;
    };
    std::vector<Edge> edges;
    for (int y = top; y < top + height; y += 16) {
        for (int x = left; x < left + width; x += 16) {
            auto id = terrain.cells[y / 16][x / 16];
            if (id >= std::size(terrain.flags)) {
                continue;
            }
            auto f = terrain.flags[id];
            int r = f <= 20 ? 16 : 32;
            // For a two-cell diagonal only its leading tile emits an edge.
            if (railClouds()) {
                switch (f) {
                    case 1:
                        edges.push_back({{x, y + 16}, {x + 16, y}});
                        break;
                    case 8:
                        edges.push_back({{x, y + 16}, {x + 32, y}});
                        break;
                    case 10:
                        edges.push_back({{x, y}, {x + 32, y + 16}});
                        break;
                    case 12:
                        edges.push_back({{x, y + 32}, {x + 16, y}});
                        break;
                    case 15:
                        edges.push_back({{x, y}, {x + 16, y + 32}});
                        break;
                }
            }
            switch (f) {
                case 4:
                    // The lower-right square corner contributes both
                    // legs. A top-left turn already joins two straight ends.
                    if (wheelBonus()) {
                        edges.push_back({{x, y + 16}, {x + 16, y + 16}});
                        edges.push_back({{x + 16, y + 16}, {x + 16, y}});
                    }
                    break;
                case 5:
                    edges.push_back({{x, y + 16}, {x + 16, y + 16}});
                    break;
                case 6:
                    edges.push_back({{x + 16, y}, {x + 16, y + 16}});
                    break;
                case 17:
                case 21:
                    edges.push_back({{x, y + r}, {x + r, y}, {x + r, y + r}, r, 0x8000, 1});
                    break;
                case 18:
                case 23:
                    edges.push_back({{x, y}, {x + r, y + r}, {x, y + r}, r, -0x4000, 1});
                    break;
                case 19:
                case 27:
                    edges.push_back({{x, y}, {x + r, y + r}, {x + r, y}, r, 0x8000, -1});
                    break;
                case 20:
                case 28: {
                    int cx = x + 16 - r;
                    edges.push_back({{cx, y + r}, {cx + r, y}, {cx, y}, r, 0x4000, -1});
                    break;
                }
            }
        }
    }
    auto same = [](Spawn a, Spawn b) { return a.x == b.x && a.y == b.y; };
    auto distance = [](Spawn a, Spawn b) {
        std::int64_t dx = a.x - b.x, dy = a.y - b.y;
        return dx * dx + dy * dy;
    };
    auto bake = [&](TileTrack &at) {
        // Walk both ways from the closest junction to find an end or
        // close a loop. Never follow an edge twice, even on malformed rails.
        auto unused = edges;
        Spawn start{};
        auto best = std::int64_t(48 * 48);
        for (auto &edge : unused) {
            for (auto p : {edge.a, edge.b}) {
                if (auto d = distance(p, at.origin); d < best) {
                    best = d;
                    start = p;
                }
            }
        }
        if (best == 48 * 48) {
            return;
        }
        auto walk = [&](Spawn end) {
            std::vector<Spawn> points;
            for (;;) {
                auto it = std::find_if(unused.begin(), unused.end(),
                                       [&](const Edge &e) { return same(end, e.a) || same(end, e.b); });
                if (it == unused.end()) {
                    break;
                }
                auto e = *it;
                unused.erase(it);
                bool forward = same(end, e.a);
                // Round the arc or segment length to the nearest half pixel.
                int count = e.radius == 32 ? 101 : e.radius == 16 ? 51 : 32;
                if (!e.radius && e.a.x != e.b.x && e.a.y != e.b.y) {
                    count = distance(e.a, e.b) == 16 * 16 * 2 ? 45 : 72;
                }
                for (int i = 1; i <= count; ++i) {
                    int t = forward ? i : count - i;
                    if (e.radius) {
                        auto [c, s] = turnAt(e.angle + e.quarter * (0x4000 * t / count));
                        points.push_back({e.centre.x * unit + e.radius * c, e.centre.y * unit + e.radius * s});
                    } else {
                        points.push_back({e.a.x * unit + (e.b.x - e.a.x) * t * unit / count,
                                          e.a.y * unit + (e.b.y - e.a.y) * t * unit / count});
                    }
                }
                end = forward ? e.b : e.a;
                if (same(end, start)) {
                    at.loop = true;
                    break;
                }
            }
            return points;
        };
        auto &path = at.path;
        path = walk(start);
        if (!at.loop) {
            auto other = walk(start);
            std::reverse(path.begin(), path.end());
            path.push_back({start.x * unit, start.y * unit});
            path.insert(path.end(), other.begin(), other.end());
        }
        Spawn origin{at.origin.x * unit, at.origin.y * unit};
        at.start = int(std::min_element(path.begin(), path.end(),
                                        [&](Spawn a, Spawn b) { return distance(a, origin) < distance(b, origin); }) -
                       path.begin());
    };
    for (auto &at : swings) {
        if (!at.mushroom && (at.settings & 16)) {
            bake(at);
        }
    }
    auto reverse = [](TileTrack &at) {
        std::reverse(at.path.begin(), at.path.end());
        at.start = int(at.path.size()) - 1 - at.start;
    };
    for (auto &at : wheelTracks) {
        bake(at);
        if (!at.path.empty() && at.path.back().x < at.path.front().x) {
            reverse(at);
        }
    }
    // TileFollower::AdvanceFall keeps the launch velocity and accelerates
    // downward each update. Store intermediate samples at the rail stride.
    auto fallStep = [](TileTrack &at, int stride, int vx, int &vy) {
        const auto p = at.path.back();
        vy = std::min(vy + 0x100, 4 * unit);
        for (int i = 1; i <= stride; ++i) {
            at.path.push_back({p.x + i * vx / stride, p.y + i * vy / stride});
        }
    };
    // WNegi can leave a vertical rail and land on the horizontal
    // section it previously crossed. Find that section once at load.
    auto dropFrame = [&](LiftTrack &at, int speed) {
        auto &path = at.path;
        const auto end = path.back(), prev = path[path.size() - 2];
        const int stride = speed >> 11;
        if (end.x != prev.x || end.y <= prev.y || stride <= 0) {
            return;
        }
        int below = (top + height + 32) * unit;
        for (int i = stride; i + 1 < int(path.size()); i += stride) {
            const auto p = path[i];
            if (p.x == end.x && p.y > end.y && p.y < below && path[i - 1].y == p.y && path[i + 1].y == p.y) {
                at.returnIndex = i;
                below = p.y;
            }
        }
        if (at.returnIndex >= 0) {
            int vy = speed;
            while (path.back().y < below) {
                fallStep(at, stride, 0, vy);
            }
            path.back() = path[at.returnIndex];
        }
    };
    auto bridgeGap = [&](LiftTrack &at, int speed, bool returning) -> size_t {
        auto &path = at.path;
        auto end = path.back();
        Spawn launch{end.x / unit, end.y / unit};
        for (const auto &edge : edges) {
            if (edge.radius || (!same(edge.a, launch) && !same(edge.b, launch))) {
                continue;
            }
            Spawn from = same(edge.a, launch) ? edge.b : edge.a;
            int dx = launch.x - from.x, dy = launch.y - from.y;
            if (!dx || !dy) {
                return 0;
            }
            // DiagonalRise and SteepRise use these fixed12 factors.
            int major = speed * (std::abs(dx) == std::abs(dy) ? 0xb50 : 0xe42) >> 12;
            int vx = dx * major / std::max(std::abs(dx), std::abs(dy));
            int vy = dy * major / std::max(std::abs(dx), std::abs(dy));
            int stride = speed >> 11;
            size_t before = path.size();
            while (end.y < (top + height + 32) * unit) {
                auto prev = end;
                fallStep(at, stride, vx, vy);
                end = path.back();
                if (vy <= 0) {
                    continue;
                }
                // Check the swept segment against the receiving rail. A
                // steep step can pass through the slope between ticks.
                for (const auto &next : edges) {
                    if (next.radius) {
                        continue;
                    }
                    auto side = [&](Spawn q) -> std::int64_t {
                        return std::int64_t(next.b.x - next.a.x) * (q.y - next.a.y * unit) -
                               std::int64_t(next.b.y - next.a.y) * (q.x - next.a.x * unit);
                    };
                    auto a = side(prev), b = side(end);
                    if ((a < 0 && b < 0) || (a > 0 && b > 0) || a == b) {
                        continue;
                    }
                    for (Spawn p : {next.a, next.b}) {
                        // The two World 7 landings meet the first tile
                        // within one tick of its open end.
                        if (same(p, launch) || std::abs(p.x * unit - prev.x) > speed ||
                            std::abs(p.y * unit - prev.y) > 4 * unit) {
                            continue;
                        }
                        TileTrack landing{p, {}};
                        bake(landing);
                        if (landing.loop || landing.path.size() < 2) {
                            continue;
                        }
                        if (landing.start != 0) {
                            reverse(landing);
                        }
                        if (landing.start != 0) {
                            continue;
                        }
                        size_t joint = path.size() - 1;
                        path.back() = landing.path.front();
                        path.insert(path.end(), landing.path.begin() + 1, landing.path.end());
                        return joint;
                    }
                }
            }
            if (!returning) {
                path.resize(before);
            }
            return 0;
        }
        return 0;
    };
    auto rail = liftTracks.begin();
    for (const auto &lift : lifts) {
        if (lift.axis != Lift::Track && lift.axis != Lift::Frame) {
            continue;
        }
        auto &at = *rail++;
        bake(at);
        if (at.path.size() < 2) {
            continue;
        }
        // Positive speed starts right on a horizontal rail and up on a
        // vertical one. Keep polarity independent of edge traversal order.
        int last = int(at.path.size()) - 1;
        int i = std::min(at.start, last - 1);
        auto a = at.path[i], b = at.path[i + 1];
        if (b.x < a.x || (a.x == b.x && b.y > a.y)) {
            reverse(at);
        }
        if (lift.axis == Lift::Frame && lift.direction > 0 && !at.loop) {
            dropFrame(at, lift.speed);
        }
        if (!railClouds() || at.loop) {
            continue;
        }
        size_t landing = lift.direction > 0 ? bridgeGap(at, lift.speed, false) : 0;
        // The deck has block probes 24px either side of centre. Trim
        // horizontal stopper tiles here so advance needs no tile probes.
        auto trim = [&](Spawn p, Spawn inner) {
            if (p.y != inner.y) {
                return 0;
            }
            int x = ((p.x >> 12) - (p.x < inner.x)) / 16;
            int y = ((p.y >> 12) - 1) / 16;
            if (x < 0 || x >= int(std::size(terrain.cells[0])) || y < 0 || y >= int(std::size(terrain.cells))) {
                return 0;
            }
            auto id = terrain.cells[y][x];
            return id < std::size(terrain.flags) && terrain.flags[id] == 34 ? 48 : 0;
        };
        auto &path = at.path;
        int left = std::min(at.start, trim(path.front(), path[1]));
        int right = std::min(int(path.size()) - 1 - at.start, trim(path.back(), path[path.size() - 2]));
        path.resize(path.size() - right);
        if (landing) {
            // Never play a ballistic arc backwards. At the lower stopper
            // retrace only the landing rail, then launch off its open end.
            at.reverseAtEnd = false;
            if (right) {
                for (size_t i = path.size() - 1; i > landing; --i) {
                    path.push_back(path[i - 1]);
                }
                bridgeGap(at, lift.speed, true);
            }
        }
        path.erase(path.begin(), path.begin() + left);
        at.start -= left;
    }
}

void SwingPlatform::reset(const Course::Swing &at) {
    *this = {};
    x = at.origin.x * unit;
    y = (at.origin.y + (at.mushroom ? 50 : 0)) * unit;
    direction = 1;
    if (!at.path.empty()) {
        step = at.start;
        x = at.path[step].x;
        y = at.path[step].y;
        int next = (step + 1) % int(at.path.size());
        if (at.path[next].x < x) {
            direction = -1;
        }
        if (at.settings & 0x100) {
            direction = -direction;
        }
    }
}

void SwingPlatform::advance(const Course::Swing &at, const Body *rider, Controls input) {
    bool landed = rider && !occupied;
    occupied = rider != nullptr;
    if (at.mushroom) {
        // SeesawMushroom uses the player's horizontal offset, with a
        // four-pixel dead zone and damping towards the level position.
        int dx = rider ? rider->x - x : 0;
        int force = -((dx - std::clamp(dx, -4 * unit, 4 * unit)) >> 12);
        int restore = (-angle >> 2) - speed;
        if (!force || (force ^ restore) >= 0) {
            force += restore;
        }
        speed = std::clamp(speed + std::clamp(force, -192, 192), -384, 384);
        angle = std::clamp(angle + speed, -0x2c00, 0x2c00);
        return;
    }
    if (pause) {
        --pause;
    } else if (at.path.empty()) {
        wheel += 0x400;
    } else {
        int count = int(at.path.size());
        step += direction;
        if (step < 0 || step >= count) {
            if (at.loop) {
                step = step < 0 ? count - 1 : 0;
            } else {
                step -= direction;
                direction = -direction;
                pause = 7;
            }
        }
        x = at.path[step].x;
        y = at.path[step].y;
        if (!pause) {
            wheel -= direction * 0x400;
        }
    }
    if (landed) {
        int impulse = (rider->vx * turnAt(angle)[0]) >> 14;
        amplitude = std::abs(angle) + std::abs(impulse);
        // Invert the same fixed-point sine table only on first contact.
        int lo = 0, hi = 0x400;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (turnAt(mid * 16)[1] * amplitude < std::abs(angle) * unit) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        phase = angle < 0 ? -lo * 16 : lo * 16;
        if (impulse < 0) {
            phase = 0x8000 - phase;
        }
        amplitude = std::min(amplitude, 0x3fff);
    }
    int n = at.length() / 16;
    phase += 0x200 - 32 * (n - 4);
    int sine = turnAt(phase)[1];
    angle = (sine * amplitude) >> 12;
    int gain = -(512 + n - 1) / n;
    if (rider && (input.direction || input.vertical)) {
        bool opposed = !input.direction || ((std::int16_t(phase + 0x4000) ^ input.direction) < 0);
        gain = opposed ? -(2048 + n - 1) / n : 512 / n;
    }
    amplitude = std::clamp(amplitude + (((unit - std::abs(sine)) * gain) >> 12), 0, 0x3fff);
    if (!amplitude) {
        phase = rider && input.direction < 0 ? 0x8000 : 0;
    }
}

bool CloudPlatform::advance(const Course::CloudSpan &at, Body &p, const Body &before, bool diving) {
    // CloudPlatform::InitPoints shortens only the two collision ends.
    int offset = p.x - (at.x - 8) * unit;
    unsigned segment = 0;
    int fraction = 0;
    auto surface = [&] { return at.y * unit + floor[segment] + scaled(floor[segment + 1] - floor[segment], fraction); };
    bool contact = false;
    if (p.vy >= 0 && offset >= 4 * unit && offset < int(at.spans * 16 + 12) * unit) {
        segment = unsigned(offset) / tileSize;
        int dx = offset % tileSize;
        fraction = !segment ? (dx - 4 * unit) / 12 : segment == at.spans ? dx / 12 : dx / 16;
        int top = surface();
        contact = before.y <= top + unit && p.y >= top - unit && (!p.grounded || p.y > top);
    }
    // Only visit the footprint and points that are still recovering.
    // The regular player's four floor targets sink ten pixels. The two
    // visual control points sink five, with a slower response.
    std::uint64_t footprint = contact ? (15ull << segment) >> 1 : 0;
    footprint &= (1ull << (at.spans + 2)) - 1;
    auto pending = changed | footprint;
    changed = 0;
    for (; pending; pending &= pending - 1) {
        unsigned i = std::countr_zero(pending);
        auto approach = [diving](int &value, int target, int shift, int step, int limit) {
            if (value < target) {
                value = diving
                            ? target
                            : std::min(target,
                                       value + std::min(limit, ((target - value + (1 << shift) - 1) >> shift) + step));
            } else {
                value = std::max(target, value - std::min(limit, ((value - target) >> (shift + 1)) + step));
            }
        };
        approach(floor[i], (footprint >> i & 1) ? 10 * unit : 0, 2, 0x200, 4 * unit);
        approach(draw[i], contact && i - segment < 2 ? 5 * unit : 0, 3, 0x100, 2 * unit);
        if (floor[i] || draw[i]) {
            changed |= 1ull << i;
        }
    }
    if (contact) {
        p.y = surface();
        p.grounded = true;
        p.vy = 2 * unit;
    }
    return contact;
}

void Stage::advanceSwings(const Body &before, Controls input) {
    auto view = viewOrigin();
    auto &p = player;
    auto &line = pendulum;
    if (line.cooldown) {
        --line.cooldown;
    }
    for (std::size_t i = 0; i < swings.size(); ++i) {
        const auto &at = course->swings[i];
        auto &s = swings[i];
        if (!s.occupied && (at.origin.x < view.x - 256 || at.origin.x > view.x + 512 || at.origin.y < view.y - 320 ||
                            at.origin.y > view.y + 352)) {
            s.direction = 0;
            continue;
        }
        if (!s.direction) {
            s.reset(at);
        }
        if (!at.mushroom) {
            // LineRider::TryAttachToStraightLine probes both ends of
            // the player every eight pixels along the rotated rod.
            int reach = at.length() + 8, length = (reach + 13) * unit;
            int half = powerRecord(form).mHeight / 2;
            bool held = s.occupied && line.grip;
            if (!line.grip && !line.cooldown && !p.grounded && pound.phase == GroundPound::Phase::None &&
                std::abs(p.x - s.x) <= (reach + 4) * unit) {
                auto [c, sn] = turnAt(s.angle);
                int dx = p.x - s.x - reach * sn;
                int dy = s.y + reach * c - p.y;
                for (int u = 4; u * unit <= length - 4 * unit; u += 8) {
                    if (std::abs(dx + u * sn) > 4 * unit ||
                        std::min(std::abs(dy - u * c), std::abs(dy + 2 * half - u * c)) > 4 * unit) {
                        continue;
                    }
                    int distance = scaled(dy + half, c) - scaled(dx, sn) - half;
                    if (distance >= -half && distance <= length - 2 * half) {
                        // Bias by half a body plus one so zero always
                        // denotes a free player, including at the tip.
                        line.grip = distance + half + 1;
                        line.heldTicks = 0;
                        held = true;
                        jumping = false;
                        forcedRise = jumpChain = groundTimer = 0;
                    }
                    break;
                }
            }
            s.advance(at, held ? &p : nullptr, input);
            if (held) {
                ++line.heldTicks;
                if (line.heldTicks > 36 && !input.direction && input.vertical) {
                    line.grip = std::clamp(line.grip - input.vertical * unit, 1, length - half + 1);
                }
                int distance = line.grip - half - 1;
                line.riderAngle = s.angle;
                line.phase = s.phase;
                auto [c, sn] = turnAt(s.angle);
                p.x = s.x + reach * sn - scaled(distance, sn);
                p.y = s.y + reach * c - scaled(distance, c);
                p.vx = p.vy = 0;
                p.grounded = false;
                line.dx = p.x - before.x;
            }
            continue;
        }
        int half = 14 + 16 * at.widthIndex();
        int d = -1, side = 0;
        if (!riding && !line.grip && p.vy >= 0 && std::abs(p.x - s.x) <= 128 * unit) {
            d = snap(seesawLine(s, half, 0), p, before.x, before.y);
            if (d < 0 && course->seesawCourse()) {
                for (int edge : {1, -1}) {
                    d = snap(seesawLine(s, half, edge), p, before.x, before.y);
                    if (d >= 0) {
                        side = edge;
                        break;
                    }
                }
            }
        }
        if (d < 0 && !s.occupied && !s.angle && !s.speed) {
            continue;
        }
        s.advance(at, d < 0 ? nullptr : &p, input);
        if (d >= 0) {
            auto line = seesawLine(s, half, side);
            auto [c, sn] = turnAt(line.angle);
            p.x = line.left + scaled(d, c);
            p.y = line.top - scaled(d, sn);
            p.grounded = riding = true;
            boardAngle = line.angle;
            floorShape = boardShape(boardAngle);
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = 0;
        }
    }
}

int Course::SwingDeck::angle(unsigned tick) const {
    return scaled(amplitude, turnAt(phase + tick * rate)[1]);
}

// Swing::AdvanceNormalState rotates a one-way line. Test the old
// surface and carry the distance along it into the new pose. No
// integration or offscreen platform simulation is needed.
void Stage::advanceDecks(const Body &before) {
    auto &p = player;
    if (riding || p.vy < 0) {
        return;
    }
    for (auto &deck : course->decks) {
        if (std::abs(p.x - deck.x * unit) > (deck.halfWidth + deck.drop) * unit) {
            continue;
        }
        auto edge = [&](int angle) {
            auto [c, s] = turnAt(angle);
            return Line{deck.x * unit - deck.halfWidth * c + deck.drop * s,
                        deck.y * unit + deck.halfWidth * s + deck.drop * c, 2 * deck.halfWidth * c,
                        2 * deck.halfWidth * s, angle};
        };
        int d = snap(edge(deck.angle(ticks - 1)), p, before.x, before.y);
        if (d < 0) {
            continue;
        }
        boardAngle = deck.angle(ticks);
        auto line = edge(boardAngle);
        auto [c, s] = turnAt(boardAngle);
        p.x = line.left + scaled(d, c);
        p.y = line.top - scaled(d, s);
        riding = p.grounded = true;
        floorShape = boardShape(boardAngle);
        p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
        groundTimer = p.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        return;
    }
}

// Dossun uses a five-frame texture pattern at half speed, followed
// by eight draw-offset ticks. Collision coordinates never shake.
int Stage::Thwomp::shake() const {
    // The offset index flips only when bit 1 is set after decrement.
    return state == Shaking && timer < 8 && (timer & 3) != 3 ? 2 : 0;
}
unsigned Stage::Thwomp::face() const {
    if (state == Waiting || state == Rising) {
        return 0;
    }
    int frame = state == Warning  ? (10 - int(timer)) / 2
                : state == Landed ? std::clamp((int(timer) - 24) / 2, 0, 4)
                                  : 4;
    return unsigned(frame >= 1) + unsigned(frame >= 3);
}

void Stage::advanceThwomps(int viewX) {
    auto &p = player;
    for (size_t i = 0; i < thwomps.size(); ++i) {
        auto &t = thwomps[i];
        auto at = course->thwomps[i];
        if (at.x < viewX - 96 || at.x > viewX + 352) {
            if (t.state != Thwomp::Waiting || t.timer) {
                t = {at.y * unit};
            }
            continue;
        }
        int x = at.x * unit;
        switch (t.state) {
            case Thwomp::Waiting:
                if (t.timer) {
                    --t.timer;
                } else if (std::abs(p.x - x) < (at.big ? 80 : 48) * unit && std::abs(p.y - t.y) < 256 * unit) {
                    t.state = Thwomp::Warning;
                    t.timer = 10;
                }
                break;
            case Thwomp::Warning:
                if (!--t.timer) {
                    t.state = Thwomp::Shaking;
                    t.timer = 8;
                }
                break;
            case Thwomp::Shaking:
                if (t.timer) {
                    --t.timer;
                } else {
                    t.state = Thwomp::Falling;
                }
                break;
            case Thwomp::Falling: {
                t.velocity = std::min(0x8000, t.velocity + 0x400);
                t.y += t.velocity;
                int row = t.y >> 16;
                // The giant crushes the four breakable cells below its
                // footprint. Use replace so restart and dirty uploads agree.
                bool stop = false, broke = false;
                int half = at.big ? 2 : 1;
                for (int j = -half; j < half; ++j) {
                    int column = at.x / 16 + j;
                    int cx = column * tileSize;
                    auto f = flags(cx, t.y);
                    if (at.big && f == 0x80001) {
                        replace(cx, t.y, 0);
                        broke = true;
                    } else if (f & solid) {
                        stop = true;
                    }
                }
                if (stop || broke || (lavaHeight && t.y >= lavaHeight) ||
                    t.y >= (course->top + course->height) * unit) {
                    t.y = row * tileSize;
                    t.velocity = 0;
                    if (stop || !broke) {
                        t.state = Thwomp::Landed;
                        t.timer = 64;
                    }
                }
                break;
            }
            case Thwomp::Landed:
                if (t.timer) {
                    --t.timer;
                } else {
                    t.state = Thwomp::Rising;
                }
                break;
            case Thwomp::Rising:
                t.y -= 0xe00;
                if (t.y <= at.y * unit) {
                    t = {at.y * unit};
                    t.timer = 12;
                }
                break;
        }
        auto box = playerRect(form);
        if (!star && !protection && std::abs(p.x - x) < box.halfWidth + (at.big ? 24 : 13) * unit &&
            std::abs(p.y - box.y - t.y + (at.big ? 35 : 18) * unit) < box.halfHeight + (at.big ? 29 : 15) * unit) {
            if (!largeBody(form)) {
                die();
            } else {
                pound = {};
                changeForm(Form::Small);
                protection = 60;
            }
            return;
        }
    }
}

void Stage::advanceBoards(int viewX, int oldX, int oldY) {
    auto &p = player;
    for (auto &s : seesaws) {
        if (s.pivot.x + 192 < viewX || s.pivot.x - 192 >= viewX + 256) {
            if (s.active) {
                s = {s.pivot};
            }
            continue;
        }
        if (!s.active) {
            s.active = true;
            continue;
        }
        int distance = -1;
        if (!riding && p.vy >= 0 && std::abs(p.column() - s.pivot.x) <= boardHalf + 8) {
            distance = snap({boardLeft(s), boardTop(s), 2 * boardHalf * s.turn[0], 2 * boardHalf * s.turn[1], s.angle},
                            p, oldX, oldY);
        }
        if (distance < 0) {
            s.advance(0);
            continue;
        }
        riding = ridingSeesaw = true;
        boardAngle = s.angle;
        floorShape = boardShape(boardAngle);
        p.grounded = true;
        p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
        groundTimer = 0;
        // Seesaw::AdvanceNormalState follows the player. Pick the
        // rider's side on the old line, then carry the same distance
        // from the new left endpoint (PointLine::CarryRidersAlongLine).
        int x = boardLeft(s) + scaled(distance, s.turn[0]);
        s.advance(x < s.pivot.x * unit ? -1 : 1);
        p.x = boardLeft(s) + scaled(distance, s.turn[0]);
        p.y = boardTop(s) - scaled(distance, s.turn[1]);
    }
}

// SaggingRope and ThreePartLine have two identical inner points for
// one player. Store one bend and evaluate just the occupied segment.
Tightrope::Tightrope(Course::Rope r) : origin(r) {
    int slope = std::abs(r.rise) * 128 / r.length;
    angle = int(std::atan(slope / 128.) * (32768. / std::acos(-1.)) + .5);
    if (r.rise < 0) {
        angle = -angle;
    }
    along = r.length * (unit / 2);
    rise = r.rise * (unit / 2) + sag;
}

int Tightrope::lineHeight(int distance) const {
    if (distance < along) {
        return divideFixed(scaled(distance, rise), along);
    }
    return rise + divideFixed(scaled(distance - along, origin.rise * unit - rise), origin.length * unit - along);
}

unsigned Tightrope::advance(const Body *rider) {
    const int length = origin.length * unit;
    const int half = length / 2;
    unsigned jump = 0;
    if (rider) {
        along = rider->x - origin.x * unit;
        int baseline = divideFixed(along * origin.rise, length);
        if (!loaded) {
            sag = origin.y * unit - rider->y - baseline;
        }
        int edge = std::min(along, length - along);
        int target = scaled(std::min(unit, edge >> 4), -24 * unit);
        ApproachTargetValueByFraction(&sag, target, 0x400, unit, 16);
        int factor = std::min(unit, scaled(divideFixed(edge, half), 0x1200));
        int depth = scaled(divideFixed(-sag, 24 * unit), (factor + 1) / 2 + unit / 2);
        jump = std::clamp(depth * 22 >> 12, 0, 22);
        rise = baseline + sag;
    } else {
        constexpr int rest = -8 * unit;
        if (!loaded && sag == rest && along == half && !drag) {
            return 0;
        }
        ApproachTargetValueByFraction(&along, half, 0x200, unit, 16);
        // SmoothedValue::AdvanceSpringToTarget retargets only at
        // the turning points. A released rope returns to an 8px sag.
        if (loaded) {
            turns = 16;
            drag = 0;
        }
        if (!drag) {
            speed = scaled(rest - sag, 0x400);
            if (std::abs(speed) < 0x400 || !turns) {
                sag = rest;
            } else {
                drag = scaled(speed, 0x140);
                --turns;
            }
        }
        if (drag) {
            sag += speed;
            speed -= drag;
            if ((speed < 0) != (drag < 0)) {
                drag = 0;
            }
        }
        rise = divideFixed(along * origin.rise, length) + sag;
    }
    loaded = rider != nullptr;
    return jump;
}

void CarryMotion::advance(bool swimming) {
    ++tick;
    if (facing) {
        if (tick == (phase == SwimThrow ? swimThrowFrames : throwFrames)) {
            *this = {};
        }
    } else if (swimming != (phase == Paddle)) {
        begin(swimming, false);
    } else if (phase == Pickup && tick == pickupEnd - pickupStart) {
        begin(false, false);
    } else if (phase == Hold && tick == 2 * waitFrames) {
        tick = 0; // CARRY_WAIT advances at half speed.
    } else if (phase == Paddle && tick == paddleFrames) {
        tick = 0;
    }
}

// SlotPlayer::TryCarryObject accepts normal ground, fall and swim
// contacts. Shells and small JumpSteps share the player's one link.
bool Stage::canPickUp() const {
    return !carryingObject() && form != Form::Mini && form != Form::Mega && !slipping && !crouched &&
           !net.active && !ledge.attached() && pound.phase == GroundPound::Phase::None && cannon.phase == Cannon::Free &&
           !jumpBoard.timer && !blueShell.active && !spin.active && !pendulum.grip && riddenCloud < 0;
}

// AdvanceCarryThrow captures facing when Run is released. Keep the
// last held position on the launch tick, as in TryFollowCarrier.
bool Stage::advanceCarry(bool run) {
    if (!carry.facing && !run) {
        carry = {swimming ? CarryMotion::SwimThrow : CarryMotion::Throw, 0, std::int8_t(facing)};
        return false;
    }
    carry.advance(swimming);
    unsigned release = carry.phase == CarryMotion::SwimThrow ? swimThrowFrame : throwFrame;
    return carry.facing && carry.tick == release;
}

void Stage::extendThrow(Body &body, int direction) const {
    int next = (body.x + direction * throwReach) & course->wrapMask;
    if (!(flags(next, body.y - 8 * unit) & solid)) {
        body.x = next;
    }
}

static int thrownSpeed(int speed, int playerSpeed) {
    return speed + ((speed < 0) == (playerSpeed < 0) ? playerSpeed >> 1 : 0);
}

Body Stage::carriedBody(int direction, unsigned distance) const {
    if (!course->playerHands) {
        // Synthetic rooms can run without character animation data.
        return {(player.x + direction * 14 * unit) & course->wrapMask, player.y - (!largeBody(form) ? 4 : 12) * unit};
    }
    const auto &offset = carry.key(course->playerHands->clips, distance, player.vx != 0);
    const auto &power = powerRecord(form);
    int scale = scaled(power.mScale, playerModelScale);
    int dx = scaled(offset.x, scaled(scale, power.mDrawScaleXZFactor));
    int dy = scaled(offset.y, scaled(scale, power.mDrawScaleYFactor));
    // SlotPlayer::DrawObject places the root one pixel below the feet.
    return {(player.x + direction * dx) & course->wrapMask, player.y + unit - dy};
}

void Stage::advanceJumpBoard(Controls input) {
    auto &p = player;
    auto &board = boardMotion.body;
    if (!board.grounded && !boardMotion.carried) {
        if (board.row() > course->top + course->height + 24) {
            boardMotion.active = false;
            return;
        }
        board.vy = std::min(board.vy + 0x300, 4 * unit);
        int falling = board.vy;
        move<Probes::Flung>(board);
        if (board.grounded) {
            // JumpStep::AdvanceThrownReverseKeepSpeedState halves
            // both speeds on each landing and stops on the fourth.
            if (boardMotion.landingsLeft && --boardMotion.landingsLeft && falling >= 0x600) {
                board.vx = scaled(board.vx, 0x800);
                if (std::abs(board.vx) < 0x100) {
                    board.vx = 0;
                }
                board.vy = scaled(-falling, 0x800);
                board.grounded = false;
            } else {
                boardMotion.landingsLeft = 0;
                board.vx = board.vy = 0;
            }
        }
    }
    // JumpStep::AdvanceNormalState counts down before testing pickup.
    if (jumpBoard.catchTimer) {
        --jumpBoard.catchTimer;
    }
    int x = board.column(), y = board.row();
    if (jumpBoard.timer) {
        p.y = (y - 6) * unit - 12 * jumpBoard.scale();
        p.grounded = false;
        if (!--jumpBoard.timer) {
            // The feet still overlap a released board. Holding Run
            // through the launch must not lift it off the ground.
            jumpBoard.catchTimer = 4;
            p.vy = jumpBoard.boosted ? -0x4400 : -0x2d00;
            alwaysRise = true;
            jumping = true;
        }
    } else if (!boardMotion.carried && !boardMotion.landingsLeft && board.grounded && p.vy > 0 &&
               std::abs(p.x - x * unit) < 14 * unit && p.y >= (y - 24) * unit && p.y < (y - 14) * unit) {
        // TryCatchPlayerOnTop uses a ten-pixel strip on the descent.
        jumpBoard = {17, input.jump};
        p.y = (y - 24) * unit;
        p.vx = 0;
        p.grounded = false;
        pound = {};
    } else if (boardMotion.carried || (input.run && !jumpBoard.catchTimer && !boardMotion.landingsLeft)) {
        const auto &box = playerRect(form);
        if (!boardMotion.carried && std::abs(p.x - board.x) < box.halfWidth + 8 * unit &&
            std::abs(p.y - box.y - board.y + 12 * unit) < box.halfHeight + 12 * unit && canPickUp()) {
            boardMotion.carried = true;
            carry.begin(swimming, !p.vx);
        } else if (boardMotion.carried) {
            // TryStartCarryThrow permits a slow grounded drop.
            bool drop = !carry.facing && !input.run && p.grounded && std::abs(p.vx) < unit;
            if (drop || advanceCarry(input.run)) {
                boardMotion.carried = false;
                boardMotion.landingsLeft = 4;
                if (drop) {
                    carry = {};
                    board.vx = facing * gThrowSpeedByKind[1];
                } else {
                    extendThrow(board, carry.facing);
                    board.vx = thrownSpeed(gSlideVelocityXHighByFacing[carry.facing < 0], p.vx);
                }
                return;
            }
        }
        if (boardMotion.carried) {
            board = carriedBody(carry.facing ? carry.facing : facing, stride + std::abs(p.vx));
        }
    }
}

// ResolvePlayerStomp, ReactToPlayerAttack and ReactToMovingPlayer
// use separate counters and the same score tables. Only this hit's
// enemy determines whether the shorter reward table applies.
void Stage::advanceChain(std::uint8_t &count, ChainScore score) {
    if (count < chainLife) {
        ++count;
    }
    if (count >= (score == ChainScore::High ? highChainLife : chainLife)) {
        ++extraLives;
    }
}

// StartPlayerStompJump sets the launch velocity. Holding jump changes
// gravity on the following ticks.
void Stage::bounceFromEnemy() {
    afterStomp = true;
    startFall = false;
    groundTimer = 0;
    jumping = false;
    int speed = stats.mJumpSpeed + stompJumpAdd;
    player.vy = form == Form::Mini ? -scaled(speed, 0xd00) : -speed;
    player.grounded = false;
}

// TileMapView::AdvanceHorizontalLead looks ahead by up to 32px.
// At a scroll boundary the lead relaxes by half a pixel per moving
// tick. Use the position before any push from a moving spike.
void Stage::followHall(int x, int oldX, int vx) {
    if (x != oldX) {
        if (leadLimited) {
            cameraLead -= std::clamp(cameraLead, -unit / 2, unit / 2);
        } else {
            int step = (vx & -0x200) >> 1;
            if ((cameraLead < 0 && step > 0) || (cameraLead > 0 && step < 0)) {
                cameraLead += step >> 1;
            }
            cameraLead = std::clamp(cameraLead + step, -32 * unit, 32 * unit);
        }
    }
    int left = x + cameraLead - 128 * unit;
    if (course->leadRamp) {
        // Apply the room marker's look-ahead over whole columns.
        // Keep the player's fractional position intact.
        auto ramp = *course->leadRamp;
        int progress = std::clamp((x >> 12) - ramp.start, 0, ramp.width - 1);
        left += (progress * ramp.offset * unit) / ramp.width;
    }
    int right = course->left + course->width;
    // A vertical camera stop releases as the centre of the view
    // rises clear of its top, before the bottom of the screen does.
    if (roomRules.rightStop && cameraX + 256 <= course->cameraFence->x) {
        auto fence = *course->cameraFence;
        // The door and the hidden track share the same camera height.
        // Release the right edge once the rider fits below the marker.
        if (course->rails ? player.y - height() < fence.y * unit : cameraY + 96 > fence.y) {
            right = fence.x;
        }
    }
    int minimum = course->left;
    for (auto stop : course->leftStops) {
        if (cameraX >= stop.x && cameraY + 96 >= stop.top && cameraY + 96 < stop.bottom) {
            minimum = std::max(minimum, stop.x);
            left = std::max(left, minimum * unit);
        }
    }
    if (course->squareRoom()) {
        for (auto limit : course->scrollLimits) {
            if (limit.floor && cameraY + 192 >= limit.y) {
                minimum = limit.left;
                break;
            }
        }
    }
    leadLimited = left <= minimum * unit || left > (right - 256) * unit;
    if (course->squareRoom()) {
        left = std::max(left, minimum * unit);
    }
    left = std::min(left, (right - 256) * unit);
    cameraX = left >> 12;
}

void Stage::advanceRopes() {
    auto &p = player;
    ropeJump = 0;
    for (auto &rope : ropes) {
        const auto &r = rope.origin;
        int x = p.x - r.x * unit;
        int length = r.length * unit;
        bool attached = false;
        if (!riding && p.vy >= 0 && x >= -8 * unit && x < length + 8 * unit) {
            bool right = x > length / 2;
            int top = (r.y - (right ? r.rise : 0) - 3) * unit;
            int depth = p.y - top;
            if (std::abs(x - (right ? length : 0)) < 8 * unit && depth >= -unit && depth <= 8 * unit &&
                (!p.grounded || depth > 0)) {
                p.y = top;
                p.grounded = true;
                p.vy = 2 * unit;
                boardAngle = 0;
                groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
            } else if (x > 0 && x < length) {
                int y = r.y * unit - rope.lineHeight(x);
                depth = p.y - y;
                if (depth >= -unit && depth <= 8 * unit && (!p.grounded || depth > 0)) {
                    p.x = r.x * unit + std::clamp(x, 8 * unit, length - 8 * unit);
                    p.y = y;
                    boardAngle = rope.angle;
                    floorShape = boardShape(boardAngle);
                    p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
                    riding = p.grounded = attached = true;
                    groundTimer = 0;
                }
            }
        }
        unsigned hold = rope.advance(attached ? &p : nullptr);
        if (attached) {
            ropeJump = hold;
        }
    }
}

void LavaBubble::advance(int surface, unsigned &random) {
    auto roll = [&]() {
        random = random * 0x19660d + 0x3c6ef35f;
        return random >> 16;
    };
    for (auto &spark : trail) {
        if (spark.age < 12) {
            ++spark.age;
        }
    }
    if (wait && --wait) {
        frame = image = 0;
        nextSpark = 8;
        return;
    }
    vy = std::min(vy + 0x200, 4 * unit);
    y += vy;
    if (y > surface + 20 * unit) {
        unsigned index = ((y - origin.y * unit) >> 16) + 1;
        vy = -gSurfaceRebounderLaunchValues[std::min(index, 16u)];
        wait = 64 + (roll() & 63);
    }
    frame = (frame + 1) & 7;
    image = gSurfaceRebounderImageIndices[frame + (vy > 0 ? 8 : 0)];
    if (nextSpark) {
        --nextSpark;
    } else {
        nextSpark = 4;
        for (auto &spark : trail) {
            if (spark.age == 12) {
                spark = {origin.x - 4 + int(roll() & 7), (y >> 12) - 8, 0};
                break;
            }
        }
    }
}

// Facing 1 releases a Goomba downwards. Each pipe starts its own
// countdown when it enters the actor margin.
void Stage::emitFallingWalkers(int viewX) {
    constexpr unsigned intervals[]{113, 113, 226};
    for (size_t i = 0; i < course->ceilingPipes.size(); ++i) {
        auto [x, y] = course->ceilingPipes[i];
        auto &pipe = ceilingPipes[i];
        if (x < viewX - 64 || x > viewX + 320) {
            pipe = {};
        } else if (!--pipe.timer) {
            pipe.step = (pipe.step + 1) % 3;
            pipe.timer = intervals[pipe.step];
            if (enemies.size() < 8) {
                auto &e = enemies.emplace_back(x * unit, y * unit, gVelocityXByDirection[player.column() < x]);
                e.emerging = 32;
            }
        }
    }
}

// GoombaOrBombheiCreator::AdvanceCreateOnTimerOrEnd, facing 2.
// Start the countdown inside the spawn margin. A player standing in
// the mouth holds the timer. The lava eventually closes the pipe.
void Stage::emitWalker(int viewY) {
    auto [x, y] = *course->walkerPipe;
    if (y < viewY - 64 || y > viewY + 256 || lavaHeight < (y + 24) * unit || !course->terrain.cells[y / 16][x / 16]) {
        return;
    }
    int dx = player.column() - x, dy = y - player.row();
    if ((dy < 24 && dy > -15 && dx >= -25 && dx <= -24) || --pipeTimer) {
        return;
    }
    constexpr unsigned intervals[]{113, 113, 226};
    pipeStep = (pipeStep + 1) % 3;
    pipeTimer = intervals[pipeStep];
    if (enemies.size() < 8) {
        auto &e = enemies.emplace_back((x + 8) * unit, (y + 24) * unit, -0x800);
        // AdvanceToTarget moves half a pixel per update for one tile.
        e.emerging = 32;
    }
}

void Stage::advanceLava(Course::ViewOrigin view) {
    int viewX = view.x;
    if (course->lavaSpeed) {
        // AdvanceMoveClampedToView publishes the old offset before
        // clamping the next one to 80 pixels below the viewport.
        lavaHeight = nextLavaHeight;
        nextLavaHeight = std::min(lavaHeight, (view.y + 192 + 80) * unit) - course->lavaSpeed;
        if (view.y <= nextClimbY) {
            spawn(view);
        }
    }
    const int surface = lavaHeight + 3 * unit;
    auto &p = player;
    if (p.y > surface) {
        die();
        return;
    }
    for (auto &bubble : bubbles) {
        int x = bubble.origin.x - viewX;
        if (x < -96 || x >= 320) {
            bubble.active = false;
            continue;
        }
        if (!bubble.active) {
            bubble = LavaBubble{bubble.origin};
            bubble.y = bubble.origin.y * unit;
            bubble.active = true;
        }
        bubble.advance(surface, bubbleRandom);
        if (!bubble.wait && !star && !protection && std::abs(p.x - bubble.origin.x * unit) < 14 * unit &&
            p.y > bubble.y - 16 * unit && p.y - height() < bubble.y) {
            if (!largeBody(form)) {
                die();
            } else {
                pound = {};
                changeForm(Form::Small);
                protection = 60;
            }
            return;
        }
    }
}

Pulley::Pulley(Course::Pulley spawn)
    : origin(spawn), offset(spawn.left * unit), limit((spawn.left + spawn.right) * unit) {}

void Pulley::Platform::shake(bool left) {
    if (!amplitude) {
        wave = left ? 0 : 0x8000;
        amplitude = 0x500;
    }
}

void Pulley::Platform::advance() {
    if (shaking()) {
        angle = (turnAt(wave)[1] * amplitude) >> 12;
        turn = turnAt(angle);
        wave += 0x1200;
        amplitude = std::max(0, amplitude - (amplitude / 4 + 4));
    }
}

// SPulley drives two WavePlatforms. Only one side can be occupied in
// single player. Positive speed pays out the left side of the rope.
void Pulley::advance(int contact, bool leftOfCentre) {
    // The parent ticks before WavePlatform updates its rider flags.
    int rider = previousRider;
    bool left = previousLeft;
    previousRider = contact;
    previousLeft = leftOfCentre;
    switch (phase) {
        case Idle:
            if (rider >= 0) {
                platforms[rider].shake(left);
                phase = Delay;
                timer = 4;
            }
            break;
        case Delay:
            if (rider < 0) {
                phase = Idle;
            } else if (!--timer) {
                phase = Moving;
            }
            break;
        case Moving: {
            int step = rider < 0 ? -std::clamp(speed, -320, 320) : rider ? -85 : 85;
            int next = std::clamp(speed + step, -0x1800, 0x1800);
            speed = (next > 0 && speed < 0) || (next < 0 && speed > 0) ? 0 : next;
            offset += speed;
            if (offset < 0 || offset > limit) {
                if (rider == (offset < 0 ? 1 : 0)) {
                    phase = Warning;
                    timer = 16;
                    platforms[0].shake(rider == 0 && left);
                    platforms[1].shake(rider == 1 && left);
                }
                offset = std::clamp(offset, 0, limit);
                speed = 0;
            }
            if (!speed && rider < 0) {
                phase = Idle;
            }
            angle += 16 * int((std::int64_t(speed) * 0x0a2f98c7 + 0x80000000) >> 32);
            break;
        }
        case Warning:
            if (!--timer) {
                phase = Falling;
            }
            break;
        case Falling:
            fallSpeed = std::min(fallSpeed + 0x200, 0x2800);
            fall += fallSpeed;
            break;
    }
    for (auto &platform : platforms) {
        platform.advance();
    }
}

// ModelProjectile::AdvanceFirstKind. The first four steps are spent at
// the hand. The projectile bends back horizontally and levels out on
// its return. Course-space Y is the negative of the cartridge velocity.
void BoomerangBro::Shot::advance() {
    ++age;
    int returning = direction > 0;
    if (age >= 60 && body.vx != gFirstKindVelocityXs[returning]) {
        body.vx += gFirstKindVelocityXPerCall[returning];
    }
    if (!(age & 1) && (age < 78 || body.vy)) {
        body.vy -= gFirstKindVelocityYPerCall[age >= 78];
    }
    body.x += body.vx;
    body.y += body.vy;
}

void Kabomb::ignite() {
    if (phase == Walk || (phase == Turn && !fuse)) {
        phase = Jump;
        age = 0;
        fuse = 0x120;
        body.vx = 0;
        body.vy = -0x2000;
        body.grounded = false;
    }
}

// TileMapView::AdvanceBg3ImageSequence starts at 0x110. The change
// to image five starts a spray, followed by WYougan's delayed drops.
void Stage::advanceEruption(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving) {
    auto &e = *eruption;
    using E = Eruption;
    using K = Kabomb;
    auto touches = [&](const Body &body, int size) {
        return std::abs(player.x - body.x) < halfWidth + size &&
               std::abs(player.y - halfHeight - body.y) < halfHeight + size;
    };
    constexpr unsigned first = gBg3SequenceFrameTable1[0] + gBg3SequenceFrameTable2[0];
    constexpr unsigned period = gBg3SequenceLengths[0] / 2 * (gBg3SequenceFrameTable0[0] + gBg3SequenceFrameTable0[1]) +
                                gBg3SequenceLengths[1] / 2 * (gBg3SequenceFrameTable1[0] + gBg3SequenceFrameTable1[1]) +
                                gBg3SequenceFrameTable2[0] + gBg3SequenceFrameTable2[1];
    if (++e.sequence == first) {
        if (e.phase == E::Quiet) {
            e.launch = E::background(*course, view);
            int sourceX = 42 - ((view.x - e.launch.x) & 255);
            int sourceY = 336 - ((view.y - e.launch.y) & 511);
            if (sourceX < -8) {
                sourceX += 256;
            }
            if (sourceY >= -8 && sourceY <= 200) {
                e.phase = E::Spray;
                e.pattern = e.random.choose(3);
                e.count = e.timer = 0;
                for (auto &rock : e.rocks) {
                    rock = {{(view.x + sourceX) * unit, (view.y + sourceY) * unit}};
                }
            }
        }
    } else if (e.sequence == period) {
        e.sequence = 0;
    }
    if (e.phase == E::Spray) {
        if (e.timer) {
            --e.timer;
        } else {
            e.timer = e.random.choose(4) + 2;
            if (e.count < e.rocks.size()) {
                auto &r = e.rocks[e.count];
                r.active = true;
                r.scale = e.random.choose(3) ? 0x200 : 0x400;
                r.body.vx = gSlotVelocityX[gSlotVelocityIndices[e.pattern][e.count++]];
                r.body.vy = -(0x2000 + int(e.random.choose(4)) * 0x200);
                r.turn = int(e.random.choose(16)) << 12;
            }
        }
        bool visible = false;
        for (auto &r : e.rocks) {
            if (r.active) {
                r.body.x += r.body.vx;
                r.body.y += r.body.vy;
                r.turn += r.body.vx >> 2;
                r.scale = std::min(0x800, r.scale + 16);
                r.active = r.body.row() >= view.y - 32;
                visible |= r.active;
            }
        }
        if (!visible) {
            e.phase = E::Delay;
            e.timer = 0x20;
        }
    } else if (e.phase == E::Delay) {
        if (!--e.timer) {
            e.phase = E::Rain;
            e.remaining = 7 + e.random.choose(4);
            e.pattern = e.random.choose(6);
            e.kinds = e.random.choose(10);
            e.fast = true;
            e.count = 0;
        }
    } else if (e.phase == E::Rain) {
        if (e.remaining) {
            if (e.timer) {
                --e.timer;
            } else {
                e.timer = 16 + e.random.choose(8);
                // Select the first unoccupied slot. A blocked spawn near
                // the flag still consumes one of this wave's attempts.
                for (unsigned i = 0; i < e.rocks.size(); ++i) {
                    auto &r = e.rocks[i];
                    if (r.active || r.scale < 0) {
                        continue;
                    }
                    --e.remaining;
                    bool large = gSlotKinds[e.kinds * 10 + i];
                    int x = (view.x + gSlotOffsetX[e.pattern * 10 + i]) * unit + player.vx * 32;
                    if (course->goal && x > (course->goal->x - 32) * unit) {
                        r.scale = -1;
                        break;
                    }
                    unsigned speed = e.random.choose(3);
                    if (large && speed == 2) {
                        if (e.fast) {
                            e.fast = false;
                        } else {
                            speed = e.random.choose(4) != 0;
                        }
                    }
                    e.random.advance();
                    e.random.advance();
                    r = {{x, (view.y - (large ? 16 : 8)) * unit, 0, -gSlotVelocityY[speed]},
                         int(e.random.choose(16)) << 12,
                         large ? unit : unit / 2,
                         true};
                    ++e.count;
                    break;
                }
            }
        }
        bool any = false;
        for (auto &r : e.rocks) {
            if (r.active) {
                auto &p = r.body;
                p.y += p.vy;
                r.turn += 0x700;
                int half = 8 * r.scale;
                int bottom = p.y + 8 * unit;
                bool hit = false;
                int left = p.x - (r.scale == unit ? 12 * unit : 0), right = p.x + (r.scale == unit ? 11 * unit : 0);
                for (int x = left & -tileSize; x <= right; x += tileSize) {
                    auto tile = flags(x, bottom);
                    if (tile & 0x1c0000 && !(tile & 0x20000000)) {
                        replace(x, bottom, 0);
                        hit = true;
                    } else if (tile & (solid | 0x80000000u)) {
                        hit = true;
                    }
                }
                r.active = !hit && p.row() < view.y + 288;
                if (!r.active) {
                    continue;
                }
                if (touches(p, half)) {
                    if (star) {
                        r.active = false;
                    } else {
                        hitHazard();
                    }
                }
                for (auto &k : kabombs) {
                    if (k.phase == K::Waiting || k.phase >= K::Burst) {
                        continue;
                    }
                    if (std::abs(k.body.x - p.x) < half + 8 * unit &&
                        std::abs(k.body.y - 8 * unit - p.y) < half + 8 * unit) {
                        k.ignite();
                        r.active = false;
                        break;
                    }
                }
                any |= r.active;
            }
        }
        if (!any && (e.count || !e.remaining)) {
            e.phase = E::Quiet;
        }
    }

    for (size_t i = 0; i < kabombs.size(); ++i) {
        auto &k = kabombs[i];
        if (k.phase == K::Gone) {
            continue;
        }
        auto &b = k.body;
        if (k.phase == K::Waiting) {
            auto spawn = course->kabombs[i];
            if (spawn.x < view.x - 64 || spawn.x > view.x + 320) {
                continue;
            }
            b = {spawn.x * unit, spawn.y * unit};
            k.facing = b.x < player.x ? 1 : -1;
            k.phase = K::Walk;
        }
        if (b.column() < view.x - 96 || b.column() > view.x + 352 || b.row() > course->top + course->height + 32) {
            if (k.phase == K::Defeated || k.phase == K::Burst) {
                k.phase = K::Gone;
            } else {
                k = {};
            }
            continue;
        }
        ++k.age;
        if (k.fuse) {
            --k.fuse;
        }
        auto enter = [&](K::Phase phase) {
            k.phase = phase;
            k.age = 0;
        };
        auto turn = [&]() {
            k.facing = -k.facing;
            enter(K::Turn);
        };
        if (k.phase == K::Defeated) {
            b.vy = std::min(4 * unit, b.vy + 0x300);
            b.y += b.vy;
            if (b.row() > view.y + 208) {
                enter(K::Gone);
            }
            continue;
        }
        if (k.phase == K::Rise) {
            b.y -= 4 * unit;
            if (!k.fuse) {
                enter(K::Burst);
            }
        } else if (k.phase == K::Burst) {
            if (k.age >= 16) {
                enter(K::Gone);
                continue;
            }
        } else {
            Body prior = b;
            b.vx = k.phase == K::Walk  ? gHanabiMoveVelocityXByFacing[k.facing < 0]
                   : k.phase == K::Run ? gHanabiIgnitedVelocityXByFacing[k.facing < 0]
                                       : 0;
            bool walking = b.vx != 0;
            b.vy = std::min(4 * unit, b.vy + 0x300);
            move<Probes::CenterFoot>(b);
            if (b.grounded) {
                b.vy = 0;
            }
            if (k.phase == K::Walk && prior.grounded && !b.grounded) {
                b = prior;
                turn();
            } else if (k.phase == K::Jump && b.grounded) {
                if ((player.x < b.x) != (k.facing < 0)) {
                    turn();
                } else {
                    enter(K::Run);
                }
            } else if (k.phase == K::Stand) {
                if (!k.fuse) {
                    enter(K::Rise);
                    k.fuse = 16 + 4 * e.random.choose(3);
                }
            } else if (k.fuse && k.fuse < 0x30) {
                enter(K::Stand);
            } else if (walking && !b.vx) {
                turn();
                k.cooldown = 32;
            } else if (k.phase == K::Turn && k.age >= (k.fuse ? 4u : 16u)) {
                enter(k.fuse ? K::Run : K::Walk);
            } else if (k.phase == K::Run && std::abs(player.x - b.x) >= 48 * unit) {
                if (k.cooldown) {
                    --k.cooldown;
                } else if ((player.x < b.x) != (k.facing < 0)) {
                    turn();
                }
            }
        }
        bool burst = k.phase == K::Burst;
        if (!touches({b.x, b.y - 8 * unit}, (burst ? 18 : 8) * unit)) {
            continue;
        }
        // Hanabi accepts only result 1 from ResolveStompContact. A
        // normal Mini jump returns 2, leaving the enemy and its fuse
        // active. A diving Mini player gets the scored stomp instead.
        if (!burst && !star && form == Form::Mini) {
            int overlap = player.y - (b.y - 16 * unit);
            if (diving) {
                pound = {};
                scoreStomp();
                bounceFromEnemy();
                enter(K::Defeated);
                b.vy = -0xc00;
            } else if (!player.grounded && overlap / 2 > 0 &&
                       overlap < gStompReachLimits[player.vy >= 0 || afterStomp][0]) {
                bounceFromEnemy();
            } else {
                hitHazard();
            }
            continue;
        }
        if (!burst && (star || diving || (!player.grounded && player.vy > 0 && player.y < b.y - 10 * unit))) {
            if (star) {
                advanceChain(starChainCount);
            } else if (!diving) {
                scoreStomp();
                bounceFromEnemy();
            }
            enter(K::Defeated);
            b.vy = -0xc00;
        } else if (!star) {
            hitHazard();
        }
    }
}

// The free-running Boomerang Bro patrols the ledge in two 64-step
// passes separated by 16-step rests. Use the leftward opening cycle.
void Stage::advanceThrower(BoomerangBro &r, Course::BrotherSpawn spawn, int viewX, int halfWidth, int halfHeight,
                           bool diving) {
    using B = Course::BrotherSpawn;
    auto at = spawn.at;
    if (!r.age) {
        if (at.x < viewX - 64 || at.x > viewX + 312) {
            return;
        }
        r.body = {at.x * unit, at.y * unit, 0, 0, true};
    }
    auto &b = r.body;
    ++r.age;
    if (r.age <= 3) {
        return;
    }
    unsigned timer = r.age - 3;
    auto overlaps = [&](int x, int y, int w, int h) {
        return std::abs(player.x - x) <= halfWidth + w && std::abs(player.y - halfHeight - y) <= halfHeight + h;
    };
    for (auto &s : r.shots) {
        if (!s.direction) {
            continue;
        }
        if (spawn.kind != B::Boomerang) {
            auto &p = s.body;
            ++s.age;
            if (spawn.kind == B::Fire) {
                // Projectile::AdvanceKindThree advances before gravity.
                p.x += p.vx;
                p.y += p.vy;
                p.vy = std::min(p.vy + 0x700, 4 * unit);
                int nextY = p.y + 3 * unit;
                if (flags(p.x + s.direction * 3 * unit, p.y) & solid) {
                    s = {};
                    continue;
                }
                if (p.vy > 0 && (flags(p.x, nextY) & (solid | 0x80000000u))) {
                    p.y = (nextY & -tileSize) - 3 * unit;
                    p.vy = -gKindThreeSlopeVelocityYs[0][0];
                    p.vx = s.direction * gKindThreeSlopeVelocityXs[0][0];
                }
            } else {
                // ThirdKindModel::AdvanceThirdKind rotates by 1/32 turn.
                p.vy = std::min(p.vy + 0x200, 8 * unit);
                p.x += p.vx;
                p.y += p.vy;
            }
            if (p.column() < viewX - 64 || p.column() > viewX + 320 || p.row() > course->top + course->height + 32 ||
                s.age >= 256) {
                s = {};
                continue;
            }
            bool fire = spawn.kind == B::Fire;
            int a = std::abs(int(s.angle()));
            bool tall = a >= 0x2000 && a <= 0x6000;
            if (!star && overlaps(p.x, p.y - (fire ? 0 : 16 * unit),
                                  (fire   ? 3
                                   : tall ? 4
                                          : 8) *
                                      unit,
                                  (fire   ? 3
                                   : tall ? 8
                                          : 4) *
                                      unit)) {
                thrower.contact = true;
                if (fire) {
                    s = {};
                }
            }
            continue;
        }
        s.advance();
        const auto &p = s.body;
        if (p.column() < viewX - 64 || p.column() > viewX + 320 || (s.age > 120 && (p.x - b.x) * s.direction <= 0)) {
            s = {};
            continue;
        }
        // Four axis-aligned contact boxes follow the spinning blade.
        int angle = s.angle();
        bool side = angle > 0x4000 || (angle < 0 && angle >= -0x4000);
        int x = p.x + (side ? (angle < 0 ? -4 : 4) * unit : 0);
        int y = p.y - (side ? 7 : angle < 0 ? 1 : 13) * unit;
        if (!star && overlaps(x, y, (side ? 4 : 8) * unit, (side ? 13 : 3) * unit)) {
            thrower.contact = true;
        }
    }
    if (r.defeated) {
        return;
    }
    if (spawn.kind != B::Boomerang) {
        // Use a repeatable opening cycle until the scene RNG is shared
        // with the map. The Sledge Bro starts on the walk/throw cycle.
        const bool heavy = spawn.kind == B::Sledge;
        r.facing = player.x < b.x ? -1 : 1;
        unsigned cycle = heavy ? timer % SLEDGE_BROS_FIRST_TIMER_RELOAD : timer % 128;
        bool jump = heavy ? cycle == 112 : cycle == 48;
        bool release = heavy ? cycle == 2 || cycle == 74 : cycle == 57 || cycle == 105;
        if (b.grounded) {
            if (heavy) {
                constexpr unsigned pass = SLEDGE_BROS_CYCLE_WALK_FRAMES + SLEDGE_BROS_CYCLE_PAUSE_FRAMES;
                unsigned step = timer % (2 * pass);
                b.vx = step % pass < SLEDGE_BROS_CYCLE_WALK_FRAMES ? (step < pass ? -0x400 : 0x400) : 0;
            } else {
                b.vx = timer & 64 ? 0x300 : -0x300;
            }
            if (jump) {
                b.vx = 0;
                b.vy = heavy ? -0x5800 : -0x3800;
                b.grounded = false;
            }
        }
        bool landing = heavy && !b.grounded && b.vy > 0;
        if (!heavy || b.grounded) {
            b.vy = std::min(b.vy + 0x300, 4 * unit);
        }
        move<Probes::CenterFoot>(b);
        if (heavy && !b.grounded && b.vy < 0x7000) {
            int drop = (-std::abs(b.vy)) >> (b.vy < 0 ? 4 : 2);
            b.vy += 0x100 - drop;
        }
        if (landing && b.grounded && player.grounded && !star && !protection &&
            std::abs(player.column() - b.column()) < 256) {
            sledgeHold = SLEDGE_BROS_CAPTURE_FRAMES;
        }
        if (release) {
            auto slot = std::ranges::find(r.shots, 0, &BoomerangBro::Shot::direction);
            if (slot != r.shots.end()) {
                *slot = {{b.x + r.facing * (heavy ? 14 : 9) * unit, b.y - (heavy ? 31 : 23) * unit,
                          (heavy ? gThirdKindVelocityXs : gKindThreeVelocityXs)[r.facing < 0],
                          heavy ? -0x2800 : 0x1800},
                         r.facing};
            }
        }
    } else {
        unsigned step = (timer - 1) % 160;
        if (!(timer % 16)) {
            r.facing = player.x < b.x ? -1 : 1;
        }
        b.vx = step % 80 < 64 ? (step < 80 ? -0x800 : 0x800) : 0;
        if (!(timer % 256) && b.grounded) {
            b.vy = -0x3000;
            b.grounded = false;
        }
        if (b.grounded && brothers.empty()) {
            b.x += b.vx;
        } else {
            int oldY = b.y;
            b.vy = std::min(4 * unit, b.vy + 0x300);
            move<Probes::CenterFoot>(b);
            if (!course->wavePath.empty()) {
                pathWiggler.carry(b, (course->top + course->height) * unit);
            }
            if (!b.grounded && !lifts.empty()) {
                landOnLift(b, oldY, false);
            }
        }
        if (timer % 320 == 50 || timer % 320 == 130) {
            unsigned hand = timer % 320 == 130;
            // Approximate the two release points of the waving arm.
            int x = b.x + r.facing * (hand ? 14 * unit : 17 * unit / 2);
            int speed = gFirstKindVelocityXs[r.facing < 0];
            r.shots[hand] = {{x, b.y - 24 * unit, speed, -0x1400}, r.facing};
        }
    }
    bool heavy = spawn.kind == B::Sledge;
    int half = (heavy ? 20 : 14) * unit;
    if (overlaps(b.x, b.y - half, (heavy ? 14 : 8) * unit, half)) {
        if (star || diving || (!player.grounded && player.vy > 0 && player.y < b.y - (heavy ? 32 : 20) * unit)) {
            if (star) {
                advanceChain(starChainCount, ChainScore::High);
            } else if (!diving) {
                scoreStomp(ChainScore::High);
                bounceFromEnemy();
            }
            r.defeated = true;
        } else {
            hitHazard();
        }
    }
}

// Gorem's question block and stack share one body. Coordinates in the
// original actor increase upwards. Keep the same fixed-point steps here.
void Stage::advanceHoppers(int viewX, const Body &before) {
    // Desert music cues arrive at alternating 261/262-tick intervals.
    // Use the stage clock until the sequencer can supply gSeqVariables[2].
    unsigned music = ticks + musicDelay;
    unsigned phase = music % 1045;
    bool beat = music >= 516 && (phase == 516 || phase == 777 || phase == 1038 || phase == 254);
    for (auto &h : hoppers) {
        auto &b = h.body;
        if (h.removed) {
            continue;
        }
        if (!h.active) {
            if (h.origin.x < viewX - 64 || h.origin.x > viewX + 336) {
                continue;
            }
            b = {h.origin.x * unit, h.origin.y * unit, 0, 0, true};
            h.active = true;
        }
        if (b.column() < viewX - 128 || b.column() > viewX + 384 || b.row() > course->top + course->height + 64) {
            h = {h.origin};
            continue;
        }
        auto old = b;
        if (h.crouch) {
            h.crouch = false;
            b.vx = gLeapSpeedX[player.x < b.x];
            b.vy = -0x6000;
            b.grounded = false;
        } else {
            if (beat && b.grounded) {
                if (std::abs(b.x - player.x) < 80 * unit && std::abs(b.y - player.y) < 96 * unit) {
                    h.crouch = true;
                } else {
                    b.vy = -0x4000;
                    b.grounded = false;
                }
            }
            if (!b.grounded) {
                b.vy = std::min(b.vy + 0x400, 4 * unit);
                move<Probes::CenterFoot>(b);
                if (b.grounded) {
                    b.vx = b.vy = 0;
                }
            }
        }
        int reach = (8 + 7) * unit;
        if (std::abs(player.x - b.x) >= reach) {
            continue;
        }
        int heightAbove = (h.origin.heads + 1) * tileSize;
        int top = b.y - heightAbove;
        if (player.y < top || player.y - height() >= b.y) {
            continue;
        }
        if (star) {
            advanceChain(starChainCount);
            h.removed = true;
            continue;
        }
        if (before.y <= old.y - heightAbove + unit && player.vy >= 0) {
            player.y = top;
            player.x += b.x - old.x;
            player.vy = 2 * unit;
            player.grounded = riding = true;
            floorShape = flat;
            boardAngle = groundTimer = 0;
        } else if (before.y - height() >= old.y && player.vy < 0) {
            player.y = b.y + height();
            player.vy = 0;
            if (b.vy > 0 && hitHazard()) {
                return;
            }
        } else {
            player.x = b.x + (before.x < old.x ? -reach : reach);
            player.vx = 0;
        }
    }
}

// TileFollowerPlatform in 8-Castle. All tracks start on a bottom
// edge. At a join the low tile attribute selects the next segment.
void Stage::advanceRails(int viewX) {
    auto &p = player;
    const auto &hall = *course->rails;
    const auto &zone = hall.switchZone;
    // TimedFlagGate (repeat mode 2) complements flag one. The
    // player-condition gate latches once in the hidden return passage.
    if (p.column() >= zone.left && p.column() < zone.right && p.row() >= zone.top && p.row() < zone.bottom) {
        liftFlags |= 4;
        liftFlags &= ~1u;
    }
    liftFlags = (liftFlags & ~2u) | ((liftFlags & 1) ? 0 : 2);
    for (size_t i = 0; i < rails.size(); ++i) {
        const auto &start = hall.starts[i];
        auto &r = rails[i];
        int x = r.age ? r.x >> 12 : start.x;
        if (!(liftFlags & start.flag) || x < viewX - 176 || x > viewX + 432) {
            if (r.age) {
                r = {};
            }
            continue;
        }
        if (!r.age) {
            r.x = start.x * unit;
            r.y = start.y * unit;
            r.travelling = !start.wait;
            r.vertical = flags(r.x - 1, r.y - 1) == 6;
        }
        ++r.age;
        const int top = r.y - 8 * unit;
        bool support = !riding && p.vy >= 0 && std::abs(p.x - r.x) <= 36 * unit && p.y >= top - unit &&
                       p.y <= top + 8 * unit && (!p.grounded || p.y > top);
        if (r.travelling && r.y < (course->top + course->height + 64) * unit) {
            // In a straight run only the next tile boundary can change
            // the tangent. Diagonals use the DS fixed-point unit vector.
            int speed = r.reverse ? -start.speed : start.speed;
            if (r.vertical) {
                r.vx = 0;
                r.vy = -speed;
                // AdvanceRightEdge checks the outgoing tile at a joint.
                // Keep the signed speed when a vertical run ends in air.
                if (!(r.y & (tileSize - 1)) && flags(r.x - 1, r.y - (speed > 0)) != 6) {
                    r.vertical = false;
                    if (flags(r.x - (speed < 0), r.y - 1) != 5 && flags(r.x - (speed > 0), r.y - 1) == 5) {
                        r.reverse = !r.reverse;
                        speed = -speed;
                    }
                }
            }
            if (!r.vertical && !r.falling && !(r.x & (tileSize - 1))) {
                int tx = r.x - (speed < 0), ty = r.y;
                unsigned above = flags(tx, ty - 1), below = flags(tx, ty);
                if (above == 5) {
                    r.vx = speed;
                    r.vy = 0;
                } else if ((speed > 0 && above == 1) || (speed < 0 && above == 2)) {
                    r.vx = scaled(speed, 2896);
                    r.vy = -std::abs(r.vx);
                } else if ((speed > 0 && below == 2) || (speed < 0 && below == 1)) {
                    r.vx = scaled(speed, 2896);
                    r.vy = std::abs(r.vx);
                } else if (flags(r.x - 1, r.y) == 6) {
                    r.vertical = true;
                    if (speed > 0) {
                        r.reverse = !r.reverse;
                    }
                    r.vx = 0;
                    r.vy = std::abs(speed);
                } else {
                    // A diagonal step may have been shortened to reach
                    // this joint. Leave it with the full tangent velocity.
                    if (r.vx && r.vy) {
                        r.vx = scaled(speed, 2896);
                        r.vy = r.vy > 0 ? std::abs(r.vx) : -std::abs(r.vx);
                    }
                    r.falling = true;
                }
            }
            if (r.falling) {
                r.vy = std::min(4 * unit, r.vy + 0x100);
            } else if (r.vx) {
                int left = speed > 0 ? tileSize - (r.x & (tileSize - 1)) : ((r.x - 1) & (tileSize - 1)) + 1;
                // Keep the full step across straight seams, including
                // lifts faster than one pixel per tick. Stop at turns.
                if (left < std::abs(r.vx) && (r.vy || flags(r.x + r.vx, r.y - 1) != 5)) {
                    r.vx = speed > 0 ? left : -left;
                    if (r.vy) {
                        r.vy = r.vy > 0 ? left : -left;
                    }
                }
            }
            int nextX = r.x + r.vx, nextY = r.y + r.vy;
            if (r.falling) {
                // StartOnCrossedTile rounds the segment to pixels (DS Y
                // points up). A fall crosses at most one bottom edge per
                // step. The right tile owns a shared diagonal endpoint.
                int edge = (r.y + tileSize - 1) & -tileSize;
                if (r.vy > 0 && nextY >= edge) {
                    int x = r.x & -unit;
                    int dx = (nextX & -unit) - x;
                    if (dx) {
                        int y = (r.y + unit - 1) & -unit;
                        int dy = ((nextY + unit - 1) & -unit) - y;
                        x += dy ? dx * (edge - y) / dy : dx;
                    }
                    unsigned track = flags(x, edge - 1);
                    if (track == 5 || (track == 1 && !(x & (tileSize - 1)))) {
                        nextX = x;
                        nextY = edge;
                        r.vx = speed;
                        r.vy = 0;
                        r.falling = false;
                    }
                }
            } else if (flags(nextX, nextY - 1) == 0x22 || flags(nextX + 24 * unit, nextY - 1) == 0x22 ||
                       flags(nextX - 24 * unit, nextY - 1) == 0x22) {
                // TryReverseOnBlock reverses without moving the rider.
                r.reverse = !r.reverse;
                r.vx = -r.vx;
                r.vy = -r.vy;
                nextX = r.x;
                nextY = r.y;
            }
            if (support) {
                p.x += nextX - r.x;
            }
            r.x = nextX;
            r.y = nextY;
        }
        if (support) {
            p.y = r.y - 8 * unit;
            riding = p.grounded = true;
            p.vy = 2 * unit;
            groundTimer = 0;
            boardAngle = 0;
            floorShape = flat;
            r.travelling = true;
        }
    }
}

// RectLift and TriLift have alternating radii or unequal angular
// intervals. Use their stop lines both for the landing and the carry.
void Stage::advancePolygon(SquareLift &lift) {
    const auto &hub = lift.hub;
    const bool triangle = hub.shape == Course::Square::Triangle;
    constexpr int stops[] = {0, 0x5555, 0xaaaa, 0x10000};
    const int count = triangle ? 3 : 4;
    auto angleAt = [&](int i) { return triangle ? stops[i] : i * 0x4000; };
    auto edge = [&](int side) {
        int angle = std::int16_t(lift.angle + angleAt(side));
        auto [c, s] = fixedTurn(angle);
        int half = triangle ? 24 : side % 2 ? 16 : 32;
        int radius = triangle ? 13 : side % 2 ? 32 : 16;
        return Line{hub.x * unit - half * c - radius * s, hub.y * unit + half * s - radius * c, 2 * half * c,
                    2 * half * s, angle};
    };
    auto &p = player;
    int distance = -1, side = 0;
    if (!riding && p.vy >= 0 && std::abs(p.x - hub.x * unit) < 37 * unit && std::abs(p.y - hub.y * unit) < 45 * unit) {
        for (int i = 0; i < count; ++i) {
            distance = snapSloped(edge(i), p);
            if (distance >= 0) {
                side = i;
                break;
            }
        }
    }
    if (lift.pause > 0) {
        --lift.pause;
    } else {
        int target = hub.step > 0 ? 0x10000 : 0;
        int current = (!lift.angle && hub.step < 0) ? 0x10000 : lift.angle;
        for (int i = 1; i < count; ++i) {
            int a = angleAt(i);
            if (hub.step > 0 && a > current) {
                target = std::min(target, a);
            }
            if (hub.step < 0 && a < current) {
                target = std::max(target, a);
            }
        }
        if (std::abs(target - current) <= std::abs(hub.step)) {
            lift.angle = target;
            lift.pause = hub.wait;
        } else {
            lift.angle += hub.step;
        }
        lift.turn = fixedTurn(lift.angle);
    }
    if (distance >= 0) {
        auto line = edge(side);
        auto [c, s] = fixedTurn(line.angle);
        p.x = line.left + scaled(distance, c);
        p.y = line.top - scaled(distance, s);
        boardAngle = line.angle;
        floorShape = boardShape(boardAngle);
        riding = p.grounded = true;
        p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
        groundTimer = 0;
    }
}

void Stage::advanceSquares(int viewX, int viewY) {
    auto &p = player;
    if (!rails.empty()) {
        advanceRails(viewX);
    }
    for (auto &lift : squares) {
        auto [x, y, step, wait, flag, shape] = lift.hub;
        if (flag && !(liftFlags & flag)) {
            if (lift.pause >= 0) {
                lift.scale = std::max(0, lift.scale - 0x1c0);
                if (!lift.scale) {
                    lift = {lift.hub};
                }
            }
            continue;
        }
        if (lift.pause < 0) {
            if (x <= viewX - 96 || x > viewX + 352 || y <= viewY - 80 || y > viewY + 272) {
                continue;
            }
            // A newly switched group enters the pause now. Unmasked
            // squares have already advanced during the last pipe step.
            lift.pause = wait + (flag ? 1 : -1);
            if (flag) {
                lift.wave = 0x2000;
                lift.amplitude = unit;
            }
        }
        // Lift::AdvanceScale runs only during the short activation wave.
        if (lift.amplitude) {
            lift.wave += 0x1000;
            lift.amplitude = std::max(0, lift.amplitude - (lift.amplitude >> 4) - 0x80);
            lift.scale = unit - scaled(lift.amplitude, fixedTurn(lift.wave)[0]);
        }
        if (shape != Course::Square::Box) {
            advancePolygon(lift);
            continue;
        }
        // Four one-way edges share a single turn. During a pause
        // only the top edge can support the player. Skip even that
        // test for lifts outside the player's reach.
        auto edge = [&](unsigned side) {
            int angle = std::int16_t(lift.angle + side * 0x4000);
            auto [c, s] = fixedTurn(angle);
            return Line{x * unit - 24 * (c + s), y * unit - 24 * (c - s), 48 * c, 48 * s, angle};
        };
        int distance = -1;
        unsigned side = 0;
        if (!riding && p.vy >= 0 && std::abs(p.x - x * unit) <= 34 * unit && std::abs(p.y - y * unit) <= 42 * unit) {
            side = (4 - (lift.angle >> 14)) & 3;
            distance = snapSloped(edge(side), p);
            if (distance < 0 && (lift.angle & 0x3fff)) {
                side = (side + 3) & 3;
                distance = snapSloped(edge(side), p);
            }
        }
        // The rider follows the updated edge, but takes off along the
        // angle sampled at contact, before Lift::AdvanceStepForward.
        const int contactAngle = std::int16_t(lift.angle + side * 0x4000);
        if (lift.pause > 0) {
            --lift.pause;
        } else {
            int left = 0x4000 - ((step < 0 ? -lift.angle : lift.angle) & 0x3fff);
            if (left <= std::abs(step)) {
                step = step < 0 ? -left : left;
                lift.pause = wait;
            }
            lift.angle += step;
            lift.turn = fixedTurn(lift.angle);
        }
        if (distance >= 0) {
            auto line = edge(side);
            auto [c, s] = fixedTurn(line.angle);
            p.x = line.left + scaled(distance, c);
            p.y = line.top - scaled(distance, s);
            boardAngle = contactAngle;
            floorShape = boardShape(boardAngle);
            riding = p.grounded = true;
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = 0;
        }
    }
}

void Stage::advancePulleys(int viewX) {
    auto &p = player;
    for (auto &lift : pulleys) {
        const auto &a = lift.origin;
        if (a.x + a.spacing + 128 < viewX || a.x > viewX + 256 + 128) {
            if (lift.phase != Pulley::Idle || lift.offset != a.left * unit) {
                lift = Pulley(a);
            }
            continue;
        }
        if (lift.fall > (course->top + course->height + 32 - a.y) * unit) {
            continue;
        }
        constexpr int half = 28;
        auto line = [&](int side) {
            auto &platform = lift.platforms[side];
            auto [c, sn] = platform.turn;
            int x = (a.x + side * a.spacing) * unit;
            return Line{x - half * c - 8 * sn, lift.top(side) + 8 * unit + half * sn - 8 * c, 2 * half * c,
                        2 * half * sn, platform.angle};
        };
        int rider = -1, distance = 0;
        if (!riding && p.vy >= 0) {
            for (int side : {0, 1}) {
                if (std::abs(p.column() - a.x - side * a.spacing) > half + 4) {
                    continue;
                }
                distance = snapSloped(line(side), p);
                if (distance >= 0) {
                    rider = side;
                    break;
                }
            }
        }
        // Let a released platform finish shaking, even after the
        // parent returns to Idle. A stationary pair needs no update.
        if (rider < 0 && lift.previousRider < 0 && lift.phase == Pulley::Idle && !lift.platforms[0].shaking() &&
            !lift.platforms[1].shaking()) {
            continue;
        }
        // LineAttachment keeps the angle at contact for the next step,
        // but carries the rider to the freshly rotated position.
        int contactAngle = rider >= 0 ? lift.platforms[rider].angle : 0;
        lift.advance(rider, distance < half * unit);
        if (rider >= 0) {
            auto next = line(rider);
            auto [c, sn] = lift.platforms[rider].turn;
            p.x = next.left + scaled(distance, c);
            p.y = next.top - scaled(distance, sn);
            boardAngle = contactAngle;
            floorShape = boardShape(boardAngle);
            riding = p.grounded = true;
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = roomRules.treetops && p.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        }
    }
}

void Stage::addCoin() {
    if (++coins == 100) {
        coins = 0;
        ++extraLives;
    }
}

void Stage::collectCoins(int contactX, int contactY) {
    auto &p = player;
    const auto &contacts = form == Form::Mini ? (crouched ? miniSquatContacts : miniContacts)
                           : crouched         ? (form == Form::Small ? squatContacts : bigSquatContacts)
                           : largeBody(form)  ? largeContacts
                           : swimming         ? swimContacts
                                              : smallContacts;
    unsigned pixel = ((contactY >> 12) & 15) * 16 + ((contactX >> 12) & 15);
    // Sprite coins use the same sensor offsets as tile coins. The top
    // sensor also sees the last pixel of a coin just above the head.
    for (auto at : course->coinsInRows((contactY >> 16) - 4, contactY >> 16)) {
        if (placedCoinMask[at.index] || at.behind != net.behind ||
            std::abs(at.column * 16 + 8 + at.halfX * 8 - p.column()) > 17) {
            continue;
        }
        // Coin::TryInitOnCreate shifts either axis by half a tile.
        // Translate the probes back into that coin's local grid.
        int cx = contactX - at.halfX * 8 * unit, cy = contactY - at.halfY * 8 * unit;
        unsigned local = pixel ^ (at.halfX * 8u) ^ (at.halfY * 128u);
        auto hit = [&](int x, int y) { return at.column == x && at.row == y; };
        bool touch =
            hit((cx + unit) >> 16, (cy - height() - 1) >> 16) || hit((cx - 2 * unit) >> 16, (cy - height() - 1) >> 16);
        // A sprite's right boundary is inclusive. At a shared seam
        // the mirrored side probe can collect the coin on its left too.
        if (!touch && cx - 9 * unit == (at.column + 1) * tileSize) {
            touch = hit(at.column, (cy - 4 * unit) >> 16) || hit(at.column, (cy - (form == Form::Mini    ? 6
                                                                                   : form == Form::Small ? 11
                                                                                                         : 19) *
                                                                                      unit) >>
                                                                                16);
        }
        for (auto cells = contacts[local]; !touch && cells; cells >>= 4) {
            touch = hit((cx >> 16) + int(cells & 3) - 2, (cy >> 16) - int((cells >> 2) & 3));
        }
        if (touch) {
            placedCoinMask[at.index] = true;
            addCoin();
        }
    }
    for (auto cells = contacts[pixel]; cells; cells >>= 4) {
        int column = ((contactX >> 16) + int(cells & 3) - 2) & (course->wrapMask >> 16);
        int row = (contactY >> 16) - int((cells >> 2) & 3);
        if (unsigned(column) >= 512 || unsigned(row) >= 256) {
            continue;
        }
        auto id = course->terrain.cells[row][column];
        int x = column * tileSize, y = row * tileSize;
        if ((cellFlags(*course, column, row, id) & 0xffff0000) == Course::coinFlags) {
            replace(x, y, 0);
            addCoin();
        } else if (id == 0x20 || (id == 0x21 && course->upperWaterSwitch)) {
            // TileMapView::QueueTileWriteWithTimer uses 0x38 for the
            // second outline. A later, faster outline can finish first.
            if (std::none_of(outlines.begin(), outlines.end(), [=](auto &c) { return c.x == x && c.y == y; })) {
                unsigned ready = ticks + (id == 0x21 ? 0x38 : 30);
                auto where = std::ranges::upper_bound(outlines, ready, {}, &Outline::ready);
                outlines.insert(where, Outline{x, y, ready});
            }
        }
    }
}

// ResolveTileStrike uses separate content tables for question blocks and
// bricks. Preserve unsupported contents instead of silently consuming them.
void Stage::strike(int x, int y, unsigned info) {
    x &= course->wrapMask;
    int column = x & -tileSize, row = y & -tileSize;
    bool isBrick = info & brick;
    if (isBrick) {
        for (size_t i = 0; i < sandButtons.size(); ++i) {
            auto at = course->sandSwitches[i];
            if (at.hidden && at.x * unit == column && (at.y + 16) * unit == row) {
                replace(x, y, 0x18);
                sandButtons[i].revealed = true;
                return;
            }
        }
    }
    unsigned index = info & 63;
    auto table =
        isBrick ? std::span<const int>(gStrikeObjectCodesKind1) : std::span<const int>(gStrikeObjectCodesKind0);
    if (index >= table.size()) {
        return;
    }
    Reward reward;
    bool bonus = false;
    std::uint16_t result = 0x18; // gTileValueTable[1], spent block
    switch (table[index]) {
        case CONTENT_NONE:
            if (!isBrick) {
                return;
            }
            if (largeBody(form)) {
                replace(x, y, 0);
                // The break creates a one-tick bump before the loose
                // coin above it starts its ordinary rise animation.
                if ((flags(column, row - tileSize) & 0xffff0000u) == Course::coinFlags) {
                    replace(column, row - tileSize, 0);
                    items.push_back({{column + tileSize / 2, row, 0, -0x3000}, Reward::Coin, 0, 0, true});
                }
                return;
            }
            reward = Reward::None;
            result = course->terrain.cells[y >> 16][x >> 16];
            break;
        case CONTENT_GROW_TILE_TRAIL:
            // A hidden block can introduce the first climbable tile in
            // a room (4-1). Keep the ordinary movement path until the
            // strike. Net rooms use a different tile and input handler.
            if ((!net.vine && !course->vineBlock) || net.tip > net.stop) {
                return;
            }
            net.vine = true;
            roomRules.climbable = true;
            net.vineX = (column >> 12) + 8;
            net.tip = row >> 12;
            net.stop = 0;
            reward = Reward::None;
            break;
        case CONTENT_TRIPLE_EMITTERS:
            if (!course->graveyard() || !course->jumpBoard || course->jumpBoard->x != (column >> 12) + 8 ||
                course->jumpBoard->y != (row >> 12)) {
                return;
            }
            // Settling the bump activates the board, including on a room revisit.
            reward = Reward::None;
            break;
        case CONTENT_TRIPLE_EMITTERS_WITH_SOUND:
            if (!course->ghostSideRoom()) {
                return;
            }
            reward = Reward::Boo;
            break;
        case CONTENT_GIANT:
            // This bonus room has no enemies or moving platforms.
            if (!course->bombBattery() || course->address.area != 3) {
                return;
            }
            reward = Reward::Mega;
            break;
        case CONTENT_TINY:
            reward = Reward::Mini;
            break;
        case CONTENT_MUSHROOM:
            reward = !largeBody(form) ? Reward::Mushroom : Reward::Flower;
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
            auto it = std::find_if(coinBlocks.begin(), coinBlocks.end(),
                                   [&](auto c) { return c.room == course && c.x == column && c.y == row; });
            // AddStrikeAtTile starts one countdown on the first strike. Resolve
            // expiry lazily against the active stage clock. The closing strike
            // spends the brick and uses only the preceding hits for the bonus.
            if (it != coinBlocks.end() && ticks - it->started >= coinBlockTicks) {
                bonus = it->hits >= coinBlockBonusHits;
                coinBlocks.erase(it);
                if (bonus) {
                    reward = Reward::Mushroom;
                    break;
                }
            } else {
                if (it != coinBlocks.end()) {
                    ++it->hits;
                } else if (coinBlocks.size() < coinBlockSlots) {
                    coinBlocks.push_back({course, column, row, ticks, 1});
                }
                result = course->terrain.cells[y >> 16][x >> 16];
            }
            [[fallthrough]];
        }
        case CONTENT_COIN:
            reward = Reward::Coin;
            items.push_back({{column + tileSize / 2, row, 0, -0x3000}, reward, 0});
            break;
        default:
            return;
    }
    // Keep a solid, invisible cell while the animated block is drawn.
    replace(x, y, 8);
    auto &bump = bumps.emplace_back(
        Bump{{column + tileSize / 2, row + tileSize, 0, -0x2000}, row + tileSize, reward, result, isBrick});
    if (bonus) {
        bump.bonus = true;
        bump.entering = false;
    }
    // ReactiveObject selects the swinging block by its strike index.
    if (!isBrick && index == 16 && reward == Reward::Mushroom) {
        bump.orbit = player.x > bump.body.x ? -1 : 1;
    }
}

// AdvanceHorizontalSpeedCycle and AdvanceVerticalSpeedCycle start
// halfway through a hold or accelerate from rest in the chosen direction.
void Koopa::startFlight(int sign, bool accelerate) {
    bool horizontal = phase == Phase::Horizontal;
    int &velocity = horizontal ? body.vx : body.vy;
    velocity = accelerate ? 0 : sign * Body::unit;
    flightHold = accelerate ? 0 : 24;
    flightStep = (accelerate ? sign : -sign) * 0x40;
    if (horizontal && accelerate) {
        turnDirection = -sign;
        flightFrame = wingTurnStart;
    }
}

void Koopa::advanceFlight() {
    body.x += body.vx;
    body.y += body.vy;
    bool horizontal = phase == Phase::Horizontal;
    int &velocity = horizontal ? body.vx : body.vy;
    if (flightHold) {
        --flightHold;
    } else {
        velocity += flightStep;
        if (std::abs(velocity) == Body::unit) {
            flightHold = 48;
            flightStep = -flightStep;
        }
    }
    if (horizontal) {
        direction = velocity < 0 ? -1 : 1;
        body.vy = age & 32 ? -0x200 : 0x200;
        // The sprite begins turning eight ticks before the zero
        // crossing. Stomps still use the direction of travel.
        if (++flightFrame == (turnDirection ? wingTurnTicks : wingFlapTicks)) {
            turnDirection = 0;
            flightFrame = 0;
        }
        if (!turnDirection && velocity == -8 * flightStep) {
            turnDirection = -direction;
            flightFrame = 0;
        }
    }
}

static ContactBox koopaBox(const Koopa &k) {
    auto box = gKoopaTroopaColliderParams;
    if (k.buzzy) {
        box.y = box.halfHeight = 0x7800;
    } else if (k.phase == Koopa::Phase::Hop || k.phase == Koopa::Phase::Reverse) {
        box.y = wingOffset;
        box.halfWidth = wingWidth;
    }
    return box;
}

// ResolveSlideOrThrownContact disables the attacking collider until
// contacts are cleared. A shell can score at most once per update.
void Stage::resolveShellHits(bool afterPlayer) {
    using Phase = Koopa::Phase;
    auto hit = [&](Koopa &shell) {
        if (shell.chain < shellLife) {
            ++shell.chain;
        }
        if (shell.playerKick && shell.chain == shellLife) {
            ++extraLives;
        }
    };
    auto flip = [&](Koopa &k, int direction) {
        if (k.phase == Phase::Carried) {
            carryingShell = false;
            carry = {};
        }
        // ReactToEnemyContact enters defeated flight. Reuse the
        // existing upside-down pose and collision-free fall.
        k.phase = Phase::Flipped;
        k.direction = direction;
        k.age = 0;
        k.afterPlayer = false;
        k.flightStep = 0;
        k.body.vx = gSideVelocityX[direction < 0];
        k.body.vy = -0x3000;
        k.body.grounded = false;
    };
    for (auto &shell : koopas) {
        bool carried = shell.phase == Phase::Carried;
        if ((!carried && (shell.phase != Phase::Slide || !shell.age)) || shell.afterPlayer != afterPlayer) {
            continue;
        }
        const auto box = koopaBox(shell);
        const auto &b = shell.body;
        auto overlaps = [&](const Body &target, ContactBox other) {
            return course->horizontalDistance(b.x + box.x - target.x - other.x) < box.halfWidth + other.halfWidth &&
                   std::abs(b.y - box.y - target.y + other.y) < box.halfHeight + other.halfHeight;
        };
        auto walker = std::ranges::find_if(
            enemies, [&](const Walker &e) { return !e.emerging && overlaps(e, gGoombaColliderParams); });
        if (walker != enemies.end()) {
            enemies.erase(walker);
            if (carried) {
                // ResolveCarriedContact consumes the held shell and its target.
                flip(shell, -shell.direction);
            } else {
                hit(shell);
            }
            continue;
        }
        for (auto &other : koopas) {
            if (&other == &shell || other.phase == Phase::Flipped || !overlaps(other.body, koopaBox(other))) {
                continue;
            }
            // Active slides share the same update pass. An earlier
            // shell already tested this pair or spent its hit on a
            // walker. Newly kicked shells (age zero) skipped that test.
            if (!carried && other.phase == Phase::Slide && other.age && &other < &shell) {
                continue;
            }
            int dx = other.body.x - b.x;
            if (course->wrapMask != -1) {
                int half = (course->wrapMask + 1) / 2;
                dx = ((dx + half) & course->wrapMask) - half;
            }
            int direction = dx ? (dx < 0 ? -1 : 1) : shell.direction;
            if (carried || other.phase == Phase::Carried) {
                flip(shell, -direction);
            } else if (other.phase == Phase::Slide) {
                // The longer chain wins the score. Both shells fall.
                hit(other.chain > shell.chain ? other : shell);
                flip(shell, -direction);
            } else {
                hit(shell);
            }
            flip(other, direction);
            break;
        }
    }
}

// Normal-gravity paths through KoopaTroopa::AdvanceGroundMove,
// AdvanceFlipDirectionEntry and AdvanceUntilCounterEnds. A resting
// shell keeps its position until kicked or its wake-up timer expires.
bool Stage::updateKoopas(int viewX, bool afterPlayer, bool run) {
    using Phase = Koopa::Phase;
    bool pending = false, shellContacts = false;
    auto &p = player;
    const bool descending = !p.grounded && p.vy > 0;
    advanceAndErase(koopas, [&](Koopa &k) {
        auto &b = k.body;
        auto box = koopaBox(k);
        bool winged = k.winged();
        if (!afterPlayer) {
            // A falling foot can cross a walker's head by up to four
            // pixels this tick. Resolve that landing at the new position
            // so the rebound takes effect immediately. Side hits and
            // kicked shells keep their earlier contact order.
            int top = b.y - box.y - box.halfHeight;
            k.afterPlayer = roomRules.capWalkers || winged || k.phase == Phase::Carried ||
                            (descending && k.phase == Phase::Walk && b.grounded && unsigned(top - p.y) < 4 * unit &&
                             std::abs(p.x - b.x) < 24 * unit);
            pending |= k.afterPlayer;
        }
        if (k.afterPlayer != afterPlayer) {
            return false;
        }
        auto set = [&](Phase phase, int speed) {
            k.phase = phase;
            k.dance = 0;
            k.age = 0;
            b.vx = speed;
        };
        auto walk = [&] {
            set(Phase::Walk, k.buzzy ? k.direction * 0x800 : gGroundVelocityXByDirection[k.direction < 0]);
        };
        auto launch = [&] {
            set(Phase::Slide, thrownSpeed(gSlideVelocityXLowByFacing[k.direction < 0], p.vx));
            k.playerKick = true;
            k.grace = 16;
        };
        auto follow = [&] {
            k.direction = carry.facing ? carry.facing : facing;
            b = carriedBody(k.direction, stride);
            shellContacts = true;
        };
        if (k.phase == Phase::Carried) {
            if (k.grace) {
                follow();
                // The first pass picked it up before the player moved.
                k.grace = 0;
                return false;
            }
            bool awake = false;
            if (shellPause) {
                --shellPause;
            } else {
                awake = ++k.age == shellDuration;
            }
            if (awake) {
                carry = {};
            } else if (!advanceCarry(run)) {
                follow();
                return false;
            }
            shellContacts = true;
            carryingShell = false;
            // A shell trapped inside terrain falls away on wake or throw.
            if (flags(b.x, b.y - 8 * unit) & solid) {
                set(Phase::Flipped, 0);
                k.flightStep = 0;
                b.vy = -3 * unit;
            } else if (awake) {
                walk();
            } else {
                extendThrow(b, k.direction);
                launch();
            }
            return false;
        }
        if (k.grace) {
            --k.grace;
        }
        auto old = b;
        ++k.age;
        if (slipping && !star && k.phase == Phase::Walk && std::abs(b.x - p.x) < 15 * unit &&
            std::abs(b.y - p.y) < 16 * unit) {
            ++slideHits;
            advanceChain(slipChainCount);
            k.direction = facing;
            auto surface = flags(b.x, b.y);
            auto shape = surface & 255;
            auto angle = slopeSteps[(surface & 0x200000) && shape < std::size(slopeSteps) ? shape : flat];
            set(Phase::Flipped, facing * angle.cosine);
            k.flightStep = -facing * angle.sine;
            b.vy = -3 * unit;
        }
        if (k.phase == Phase::Flipped) {
            // Retain the inclination at impact while falling through
            // the terrain. A flipped shell cannot hurt the player.
            b.vy = std::min(4 * unit, b.vy + 0x300);
            b.x += b.vx;
            b.y += b.vy + k.flightStep;
            return b.row() > viewOrigin().y + 256 || b.column() < viewX - 64 || b.column() > viewX + 320;
        }
        bool onCap = false;
        if (k.phase == Phase::Ceiling) {
            // AdvanceMoveAlongCeiling probes the underside twelve pixels
            // above the origin. At an edge turn back onto the last cell.
            int next = b.x + b.vx;
            if (!(flags(next, b.y - 12 * unit - 1) & solid) ||
                (flags(next + k.direction * 6 * unit, b.y - 6 * unit) & solid)) {
                k.direction = -k.direction;
                b.vx = -b.vx;
            } else {
                b.x = next;
                if (std::abs(b.x - p.x) < 64 * unit) {
                    // StartSlideFromStriker drops the shell straight down.
                    // The horizontal slide starts only on floor contact.
                    k.direction = p.x < b.x ? -1 : 1;
                    b.y += unit;
                    b.vy = 0;
                    set(Phase::Drop, 0);
                }
            }
        } else if (k.flying()) {
            k.advanceFlight();
            if (course->shiftingShaft()) {
                b.x &= course->wrapMask;
            }
        } else {
            if (k.phase != Phase::Reverse) {
                b.vy = std::min(4 * unit, b.vy + (winged ? hopGravity : 0x300));
            }
            if (course->slideChute && k.phase == Phase::Walk && b.grounded) {
                // AdvancePosAlongAngle uses scalar speed for the next
                // tick even though the tile probe sees the projection.
                auto floor = flags(b.x, b.y);
                unsigned shape = floor & 255;
                if ((floor & 0x200000) && shape < std::size(slopeSteps)) {
                    b.vx = scaled(b.vx, slopeSteps[shape].cosine);
                }
            }
            if (roomRules.capWalkers && (!winged || !islets.empty())) {
                if (roomRules.treetops && k.phase == Phase::Walk && old.grounded && treetopsBeat()) {
                    b = old;
                    b.vx = 0;
                    k.dance = 14;
                } else {
                    onCap = walkOnPlatform(b, k.capAngle);
                    if (k.dance && !--k.dance) {
                        b.vx = gGroundVelocityXByDirection[k.direction < 0];
                    }
                }
            } else {
                move<Probes::CenterFoot>(b);
                if (!course->wavePath.empty()) {
                    pathWiggler.carry(b, (course->top + course->height) * unit);
                }
                if (boss.masked && course->stoneArena() && old.y <= boss.floor && b.y >= boss.floor) {
                    const auto &deck = stones.front();
                    int left = deck.x - deck.shift;
                    if (b.x >= left && b.x < left + course->stones.front().width * unit) {
                        b.x += deck.shift;
                        b.y = boss.floor;
                        b.vy = 0;
                        b.grounded = true;
                    }
                }
            }
            if (course->slideChute && k.phase == Phase::Walk && b.vx && (b.vx < 0) == (old.vx < 0)) {
                b.vx = old.vx;
            }
        }
        // An attempted step off the lip loses contact. A red Koopa
        // cancels that step below, so keep it through the turn.
        bool ledge = k.phase == Phase::Walk && k.red && old.grounded && !b.grounded;
        // A wide mushroom can carry a patrol out of view and back.
        // Release it with the platform once that surface goes inactive.
        if (b.row() > course->top + course->height + 24 || (course->shiftingShaft() && b.row() > cameraY + 256) ||
            ((b.column() < viewX - 64 || b.column() > viewX + 256 + 80) && !onCap && !k.dance &&
             !(roomRules.treetops && ledge))) {
            return true;
        }
        if (winged) {
            // AdvanceReverseThenPrevFunc moves before accelerating.
            bool wall = !k.flying() && b.vx != old.vx;
            if (k.phase == Phase::Reverse) {
                b.vy = std::min(4 * unit, b.vy + hopGravity);
                if (k.age == wingTurnTicks) {
                    set(Phase::Hop, gJumpVelocityXByDirection[k.direction < 0]);
                }
            }
            if (b.grounded) {
                b.vy = -hopVelocity;
            }
            if (wall) {
                k.direction = -k.direction;
                set(Phase::Reverse, -old.vx);
            }
        } else if (k.phase == Phase::Walk) {
            bool paused = roomRules.treetops && (k.dance || old.vx == 0);
            if (ledge || (b.vx != old.vx && !paused)) {
                if (ledge) {
                    b = old;
                    // Cancel the walk past the lip but still carry
                    // the turning Koopa through the platform's step.
                    if (roomRules.capWalkers) {
                        b.vx = 0;
                        b.vy = 0x300;
                        walkOnPlatform(b, k.capAngle);
                        b.vy = 0x300;
                    }
                }
                k.direction = -k.direction;
                set(Phase::Turn, 0);
            }
        } else if (k.phase == Phase::Turn) {
            if (k.age == 9) {
                walk();
            }
        } else if (k.phase == Phase::Rest) {
            if (k.age == shellDuration) {
                k.direction = p.x < b.x ? -1 : 1;
                walk();
            }
        } else if (k.phase == Phase::Drop) {
            if (b.grounded) {
                set(Phase::Slide, k.direction * 0x1800);
            }
        } else if (k.phase == Phase::Slide) {
            k.direction = b.vx < 0 ? -1 : 1;
            // StartSlideFromStriker assigns the player's slot.
            // StarCoin::ReactToEnemyContact requires that owner, so a walking or
            // resting Koopa must never trigger the pickup.
            if (!k.buzzy && (starCoinBands & pickupBand(b.column()))) {
                for (auto &coin : starCoins) {
                    auto &s = coin.spawn;
                    if (coin.phase != StarCoin::Phase::Spin || coin.shellContact || s.behind) {
                        continue;
                    }
                    auto target = s.raised ? gStarCoinRaisedColliderParams : gStarCoinColliderParams;
                    if (std::abs(b.x + box.x - (s.x * unit + target.x)) <= box.halfWidth + target.halfWidth &&
                        std::abs(b.y - box.y - (coin.y - target.y)) <= box.halfHeight + target.halfHeight) {
                        coin.shellContact = true;
                        ++movingCoins;
                    }
                }
            }
            shellContacts = true;
        }

        // Flying Koopas retain the original collider. A small player
        // can pass below it until the twelve-pixel body reaches the shell.
        const auto &body = playerRect(form);
        int width = k.flying() ? body.halfWidth : 6 * unit;
        int reach = k.flying() ? 2 * body.halfHeight : height() - unit;
        int top = b.y - box.y - box.halfHeight;
        int dx = b.x + box.x - p.x, dy = p.y - top;
        if (this->ledge.below()) {
            auto offset = hangOffset();
            dx -= offset.x;
            dy += offset.y + body.halfHeight;
        }
        if (k.grace || transform || deathTicks || course->horizontalDistance(dx) >= box.halfWidth + width || dy <= 0 ||
            dy >= reach + 2 * box.halfHeight) {
            return false;
        }
        if (star) {
            advanceChain(starChainCount);
            return true;
        }
        if (protection || exitProtection) {
            return false;
        }
        bool dive = pound.phase == GroundPound::Phase::Dive;
        if (k.phase == Phase::Rest) {
            if (run && canPickUp()) {
                // StartBeingCarried pauses recovery for the remaining
                // countdown only before the shell starts shaking.
                carryingShell = true;
                unsigned remaining = shellDuration - k.age;
                shellPause = remaining > shellWarning ? remaining : 0;
                k.phase = Phase::Carried;
                carry.begin(swimming, !p.vx);
                k.chain = 0;
                k.playerKick = false;
                follow();
                if (!afterPlayer) {
                    k.grace = 1;
                    k.afterPlayer = pending = true;
                }
                return false;
            }
            k.direction = p.x <= b.x ? 1 : -1;
            launch();
            advanceChain(stompChainCount);
        } else if (dive || (!p.grounded && (winged ? p.y - top < gStompReachLimits[p.vy >= 0][1]
                                                   : p.vy > 0 && p.y - p.vy <= top + unit))) {
            scoreStomp();
            if (winged) {
                b.vy = 0;
                walk();
            } else {
                set(Phase::Rest, 0);
                k.playerKick = false;
                k.chain = 0;
            }
            k.grace = 5;
            if (!dive) {
                jumping = false;
                startFall = false;
                groundTimer = 0;
                afterStomp = true;
                p.vy = -(stats.mJumpSpeed + stompJumpAdd);
            }
        } else if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
            // The walking contact fires before the player's movement.
            // The model change ends two ticks before motion resumes.
            recovery = 2;
        }
        return false;
    });
    // Only visit other Koopas after advanceAndErase has finished
    // compacting the vector. The two player passes update disjoint sets.
    if (shellContacts && (!enemies.empty() || koopas.size() > 1)) {
        resolveShellHits(afterPlayer);
    }
    return pending;
}

void Stage::updateRing() {
    auto &group = *course->ring;
    auto &p = player;
    if (!ring.age) {
        if (std::abs(p.x - group.center.x * unit) <= 16 * unit &&
            std::abs(p.y - height() / 2 - group.center.y * unit) <= 24 * unit) {
            ring.age = 1;
        }
        return;
    }
    if (ring.rewardDelay && !--ring.rewardDelay) {
        auto reward = !largeBody(form) ? Reward::Mushroom : form == Form::Super ? Reward::Flower : Reward::Life;
        items.push_back({{p.x, (viewOrigin().y + 2) * unit}, reward, 0, riseFrames + 1});
    }
    if (!ring.active() || ++ring.age > Ring::duration || ring.collected == 0xff) {
        return;
    }
    auto bounds = standingBounds(form);
    for (unsigned i = 0; i < group.coins.size(); ++i) {
        unsigned bit = 1u << i;
        auto coin = group.coins[i];
        int x = p.x - coin.x * unit;
        if ((ring.collected & bit) || std::abs(x) > 17 * unit) {
            continue;
        }
        // Test the same probes as a tile coin. A box enclosing the
        // whole player would also collect the empty corners above the arms.
        int y = p.y - coin.y * unit;
        auto inside = [&](int dx, int dy) {
            return unsigned(x + dx + 8 * unit) < tileSize && unsigned(y - dy + tileSize) < tileSize;
        };
        auto horizontal = [&](const auto &row) {
            return inside(row.mFirst, row.mThirdValues[0]) || inside(row.mSecond, row.mThirdValues[0]);
        };
        int side = bounds[2].mThirdValues[0];
        if (horizontal(bounds[0]) || horizontal(bounds[1]) || inside(side, bounds[2].mFirst) ||
            inside(side, bounds[2].mSecond) || inside(-unit - side, bounds[2].mFirst) ||
            inside(-unit - side, bounds[2].mSecond)) {
            ring.collected |= bit;
            addCoin();
            if (ring.collected == 0xff) {
                // RedCoin::AdvanceJumpAndPulse spawns the reward at
                // the second scale peak, twelve ticks per half-cycle.
                ring.rewardDelay = 36;
            }
        }
    }
}

// SlotPlayer::AdvanceGroundMoving enters the shell at running speed.
// Down can also retract a stationary player. Never stand up inside a
// low passage, even when the player releases both buttons.
void Stage::updateShell(Controls input, bool available) {
    auto &p = player;
    if (!blueShell.active) {
        if (!available || !p.grounded || (input.vertical <= 0 && (!input.run || std::abs(p.vx) < BlueShell::speed))) {
            return;
        }
        blueShell.active = crouched = true;
        slipping = skidding = wallRising = wallLaunch = false;
        slideSide = wallGrace = turnTicks = 0;
        landing = -1;
        jumpChain = jumpStage = 0;
        if (std::abs(p.vx) >= BlueShell::speed) {
            p.vx = p.vx < 0 ? -BlueShell::speed : BlueShell::speed;
        }
    } else if (!available || (input.vertical <= 0 && (!input.run || !p.vx))) {
        int head = p.y - standingBounds(form)[1].mThirdValues[0];
        if (!available || !((flags(p.x - 7 * unit, head) | flags(p.x + 7 * unit, head)) & solid)) {
            exitShell();
        }
    }
}

void Stage::moveShell(bool pressed, bool heldJump) {
    auto &p = player;
    if (p.grounded && pressed) {
        int speed = std::abs(p.vx);
        p.vy = -(stats.mJumpSpeed + gJumpSpeedAddBySpeedRow[(speed >> 11) & 15]);
        jumping = true;
        groundTimer = 0;
    }
    if (p.grounded && floorShape != flat && std::abs(p.vx) < BlueShell::speed / 2) {
        int target = slopeSteps[floorShape].sine < 0 ? BlueShell::speed : -BlueShell::speed;
        int step = gAccelerationTable.mInAirBrakeAcceleration;
        p.vx += std::clamp(target - p.vx, -step, step);
    }
    if (std::abs(p.vx) > 0x400) {
        blueShell.angle += p.vx >> 1;
        facing = p.vx < 0 ? -1 : 1;
    }
    p.vy = gravity(form, p.vy, heldJump);
}

void Stage::changeForm(Form target) {
    if (target == form) {
        return;
    }
    exitShell();
    previous = form;
    requested = form = target;
    miniSurfaceTicks = 0;
    jumping = false;
    jumpChain = 0;
    transform = SLOT_PLAYER_POWER_MODEL_CHANGE_FRAMES;
    if (form == Form::Mega) {
        transform = megaGrow;
        megaTimer = megaDuration;
        player.vx = player.vy = 0;
        crouched = false;
        star = protection = 0;
    } else if (previous == Form::Mega) {
        transform = megaShrink;
        protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
    }
    fireMotion = {};
}

float Stage::verticalScale() const {
    constexpr float giant = float(gPowerRecordRow3.mScale) / gPowerRecordRows1256.mScale;
    if (form == Form::Mega) {
        float start = float(powerRecord(previous).mScale) / gPowerRecordRows1256.mScale;
        return giant + (start - giant) * transform / megaGrow;
    }
    if (previous == Form::Mega && transform) {
        return 1.f + (giant - 1.f) * transform / megaShrink;
    }
    if (!transform) {
        return form == Form::Mini ? 10.f / 18 : 1.f;
    }
    // SlotPlayer selects one of seven transformation curves.
    unsigned kind = form == Form::Mini        ? (previous == Form::Small ? 3 : 5)
                    : form == Form::Small     ? (previous == Form::Mini ? 2 : 1)
                    : previous == Form::Mini  ? 4
                    : previous == Form::Small ? 0
                                              : 6;
    if (form == Form::Mini) {
        return float(gPowerChangeScaleRows[kind][6 - transform / 6]) / 0x1200;
    }
    int step = 6 - transform / 6;
    return float(gPowerChangeScaleRows[kind][step]) / (form == Form::Small ? 0x1000 : 0x2000);
}

bool Stage::firePalette() const {
    return (transform && (transform / 6 & 1) ? previous : form) == Form::Fire;
}

// ContentBlock::AdvanceOrbit sweeps 8 steps around a 32-pixel
// pivot and retraces the arc. Keep the home cell fixed for room exits.
std::array<std::int16_t, 2> Bump::turn() const {
    int step = std::abs(orbit) - 1;
    return turnAt((orbit < 0 ? -1 : 1) * std::min(step, 16 - step) * 0x300);
}

Body Bump::pose() const {
    auto [c, s] = turn();
    int offset = orbit < 0 ? -32 : 32;
    return {body.x + offset * (Body::unit - c), homeY - offset * s};
}

// SubScreenPanel counts each box state down through zero. Keep the reserve
// independent of the presentation so keyboard and touch can use one action.
void Stage::storePower(Reward power) {
    // StorePowerIfStoredAllows for the supported stock powers.
    if (reserveBox.power == Reward::None || (reserveBox.power == Reward::Mushroom && power == Reward::Flower) ||
        (power == Reward::Mini && reserveBox.power != Reward::Mini) ||
        (power == Reward::Shell && reserveBox.power != Reward::Shell)) {
        reserveBox = {power, reserveStore};
    }
}

bool Stage::useReserve() {
    if (form == Form::Mega || reserveBox.power == Reward::None || reserveBox.timer || dying() || transform || recovery || growthDelay ||
        requested != form || goal.phase != Finish::Playing || pipe() != Pipe::None || transit.wait || door.entering ||
        door.exitWait || cannon.phase != Cannon::Free) {
        return false;
    }
    // The DS samples a press after advancing the panel on that update.
    reserveBox.timer = reserveRelease + 1;
    reserveBox.releasing = true;
    return true;
}

void Stage::advanceReserve() {
    if (--reserveBox.timer || !reserveBox.releasing) {
        return;
    }
    auto &item = items.emplace_back(Item{{player.x, (viewOrigin().y + 32) * unit}, reserveBox.power, 0});
    item.motion = Item::Motion::Hover;
    reserveBox = {};
}

std::array<float, 2> Item::scale() const {
    if (motion == Motion::Hover) {
        unsigned phase = (age - 1) & 15;
        float scale = 1.f + std::min(phase, 16 - phase) / 16.f;
        return {scale, scale};
    }
    if (motion == Motion::Active && !rise && kind == Reward::Mushroom) {
        // AdvanceRun stretches vertically for two eight-step halves,
        // then horizontally for two four-step halves.
        unsigned phase = age % 24;
        if (phase < 16) {
            return {1, 1.f + std::min(phase, 16 - phase) / 32.f};
        }
        return {1.f + 3 * std::min(phase - 16, 24 - phase) / 64.f, 1};
    }
    return {1, 1};
}

// AdvanceDropInFromAbove tracks the player during the scale animation.
// A drop which starts inside a tile can pass through it until it finds air.
void Stage::advanceDrop(Item &item) {
    auto &b = item.body;
    using Motion = Item::Motion;
    if (item.motion == Motion::Hover) {
        b.x = player.x;
        b.y = (viewOrigin().y + 32) * unit;
        if (item.age == dropIntro + 2) {
            item.motion = Motion::FindAir;
        }
        return;
    }
    b.vy = std::min(8 * unit, b.vy + 0x280);
    if (item.motion != Motion::Fall) {
        b.y += b.vy;
        item.motion = (flags(b.x, b.y) & solid) ? Motion::FindAir : Motion::Fall;
    } else {
        move<Probes::CenterFoot>(b);
        if (b.grounded) {
            item.motion = Motion::Active;
            item.age = 0;
            b.vy = 0;
            if (item.kind == Reward::Mushroom || item.kind == Reward::Mini) {
                b.vx = gContentVelocityXBySide[0];
            }
        }
    }
}

// RouletteBlock::AdvanceCycleIcon holds each of four icons for
// ten updates. Freeze the selected prize throughout the bump. At
// settlement the terrain becomes the permanent collision surface.
void Stage::updateRoulette(Course::ViewOrigin view) {
    auto &block = toggles.back();
    const auto &at = *course->roulette;
    if (!block.velocity && !block.offset) {
        if (at.x >= int(view.x) - 32 && at.x < int(view.x) + 288 &&
            at.y >= int(view.y) - 32 && at.y < int(view.y) + 224) {
            if (++block.iconTick == 40) {
                block.iconTick = 0;
            }
        }
        return;
    }
    block.advance();
    if (block.velocity || block.offset) {
        return;
    }
    int x = at.x * unit, y = at.y * unit;
    auto prize = block.prize(at.mini);
    replace(x, y - tileSize, 0x18);
    items.push_back({{x, y}, prize, tileSize});
    toggles.pop_back();
}

void Stage::updateRewards() {
    auto &p = player;
    advanceAndErase(items, [&](Item &item) {
        auto &b = item.body;
        if (item.pending) {
            item.pending = false;
            return false;
        }
        ++item.age;
        if (item.kind == Reward::Mega) {
            // ContentObject adds the collider late in the growth clip,
            // holds the standing pose, then hops away from the player.
            if (item.age < megaContact) {
                return false;
            }
            constexpr unsigned holdEnd = 80 + CONTENT_ANIMATION_HOLD_FRAMES;
            if (item.age > holdEnd) {
                if (item.age == holdEnd + 1) {
                    b.vx = b.x < p.x ? -unit : unit;
                }
                b.vy = std::min(4 * unit, b.vy + 0x300);
                move<Probes::BothFeet>(b);
                if (b.grounded) {
                    b.vy = -2 * unit;
                    b.vx = b.x < p.x ? -unit : unit;
                }
            }
            auto bounds = playerRect(form);
            if (requested == form && std::abs(p.x - b.x) < bounds.halfWidth + 14 * unit &&
                std::abs(p.y - bounds.y - (b.y - tileSize)) < bounds.halfHeight + tileSize) {
                requested = Form::Mega;
                return true;
            }
            return false;
        }
        if (item.kind == Reward::Coin) {
            b.vy += 0x300;
            b.y += b.vy;
            // AdvanceRiseAndAddCoin awards on the update after zero.
            if (item.age <= coinRiseTimer) {
                return false;
            }
            addCoin();
            return true;
        }
        // For a stock item the collider was sampled on the previous
        // pass. The object can already have moved past the player now.
        bool stock = item.motion != Item::Motion::Standard;
        bool contact = false;
        if (stock && item.motion != Item::Motion::Hover && item.rise <= 8 * unit) {
            const auto &bounds = playerRect(form);
            contact = course->horizontalDistance(b.x - p.x) < bounds.halfWidth + 7 * unit &&
                      std::abs((p.y - bounds.halfHeight) - (b.y - 8 * unit)) < bounds.halfHeight + 8 * unit;
        }
        if (stock && item.motion != Item::Motion::Active) {
            advanceDrop(item);
        } else if (item.flung) {
            // The launched mushroom passes through its parent until the
            // hold expires, then rebounds and keeps scalar speed on slopes.
            b.vy = std::min(4 * unit, b.vy + 0x300);
            if (item.age < 6) {
                b.x += b.vx;
                b.y += b.vy;
            } else {
                int speed = std::abs(b.vx);
                if (b.grounded) {
                    auto floor = flags(b.x, b.y);
                    unsigned shape = floor & 255;
                    if ((floor & 0x200000) && shape < std::size(slopeSteps)) {
                        b.vx = scaled(b.vx, slopeSteps[shape].cosine);
                    }
                }
                move<Probes::Flung>(b);
                if (b.grounded) {
                    speed = gContentVelocityXBySide[0];
                }
                b.vx = b.vx < 0 ? -speed : speed;
            }
        } else if (item.rise) {
            int step = std::min(item.rise, riseSpeed);
            item.rise -= step;
            b.y += item.downward ? step : -step;
            if (item.rise && (item.downward || (item.kind == Reward::Star && !strips.empty()))) {
                // A hanging Star attaches its collider after emerging.
                return false;
            }
            if (!item.rise) {
                if (stock) {
                    item.age = 0;
                    b.vy = 0;
                }
                if (item.kind != Reward::Flower) {
                    b.vx = gContentVelocityXBySide[0];
                }
                if (item.kind == Reward::Star && !item.downward) {
                    b.vy = -0x4000;
                }
            }
        } else if (stock) {
            b.vy = std::min(4 * unit, b.vy + 0x300);
            move<Probes::CenterFoot>(b);
        } else if (item.age > riseFrames + 1) {
            // AdvanceRun enters its first step without moving the object.
            b.vy = std::min(4 * unit, b.vy + 0x300);
            move<Probes::BothFeet>(b);
            if (item.kind == Reward::Star && b.grounded) {
                b.vy = -0x4000;
            }
        }
        if (b.row() > course->top + course->height + 24 || b.column() < course->left - 32 ||
            b.column() > course->left + course->width + 32) {
            return true;
        }
        if (!stock) {
            contact = item.rise <= 8 * unit && course->horizontalDistance(b.x - p.x) < (item.flung ? 12 : 13) * unit &&
                      p.y - b.y < height() && b.y - p.y < 16 * unit;
        }
        if (!contact || transform || requested != form) {
            return false;
        }
        switch (item.kind) {
            case Reward::Shell:
                if (form == Form::Shell) {
                    storePower(item.kind);
                } else {
                    requested = Form::Shell;
                }
                break;
            case Reward::Mini:
                if (form == Form::Mini) {
                    storePower(item.kind);
                } else {
                    requested = Form::Mini;
                }
                break;
            case Reward::Mushroom:
                if (!largeBody(form)) {
                    requested = Form::Super;
                    if (item.flung) {
                        growthDelay = 3;
                    }
                } else {
                    storePower(item.kind);
                }
                break;
            case Reward::Flower:
                if (form == Form::Fire || form == Form::Shell) {
                    storePower(item.kind);
                } else {
                    requested = Form::Fire;
                }
                break;
            case Reward::Star:
                star = starDuration;
                break;
            case Reward::Life:
                ++extraLives;
                break;
            default:
                break;
        }
        return true;
    });
    advanceAndErase(bumps, [&](Bump &bump) {
        if (bump.entering && !bump.orbit && bump.reward != Reward::Boo) {
            bump.entering = false;
            return false;
        }
        if (bump.orbit) {
            bool left = bump.orbit < 0;
            if (std::abs(bump.orbit) == 6) {
                auto at = bump.pose();
                at.x += (left ? -6 : 6) * unit;
                at.y -= 12 * unit;
                at.vx = gFastRunSpeedByFacing[left];
                at.vy = -0x3a00;
                items.push_back({at, bump.reward, 0, 0, false, true});
            }
            if (std::abs(bump.orbit) == 17) {
                replace(bump.body.x, bump.homeY - tileSize, bump.result);
                return true;
            }
            bump.orbit += left ? -1 : 1;
            return false;
        }
        auto &b = bump.body;
        b.vy = std::min(0x2000, b.vy + 0x480);
        b.y += b.vy;
        if (b.y < bump.homeY) {
            return false;
        }
        replace(b.x, bump.homeY - tileSize, bump.result);
        if (course->graveyard() && course->jumpBoard && b.x == course->jumpBoard->x * unit &&
            bump.homeY - tileSize == course->jumpBoard->y * unit) {
            boardMotion.active = true;
        }
        if (bump.reward == Reward::Boo) {
            wakeBoo(boos.emplace_back(), b.x, bump.homeY - 24 * unit);
            boos.back().state = Boo::Emerging;
        } else if (bump.bonus) {
            // Mode 8 advances its first rise step on creation.
            auto &item = items.emplace_back(
                Item{{b.x, bump.homeY - riseSpeed, 0, -riseSpeed}, Reward::Mushroom, tileSize - riseSpeed, 1});
            item.motion = Item::Motion::Active;
        } else if (bump.reward == Reward::Mega) {
            items.push_back({{b.x, bump.homeY - tileSize}, bump.reward, 0});
        } else if (bump.reward != Reward::None && bump.reward != Reward::Coin) {
            items.push_back({{b.x, bump.homeY}, bump.reward, tileSize});
        }
        return true;
    });
}

void Stage::updateShots(bool available, bool pressed, int direction) {
    bool trigger = pressed && shots.size() < 2;
    if (!shots.empty()) {
        auto view = viewOrigin();
        advanceAndErase(shots, [&](Body &b) {
            b.x += b.vx;
            b.y += b.vy;
            b.vy = std::min(b.vy + 0x700, 4 * unit);
            int x = b.column() - view.x, y = b.row() - view.y;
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
            if (hit != enemies.end()) {
                enemies.erase(hit);
                return true;
            }
            for (auto &k : kabombs) {
                if (k.phase != Kabomb::Waiting && k.phase < Kabomb::Burst && std::abs(k.body.x - b.x) < 12 * unit &&
                    std::abs(k.body.y - b.y - 4 * unit) < 12 * unit) {
                    k.ignite();
                    return true;
                }
            }
            auto koopa = std::find_if(koopas.begin(), koopas.end(), [&](const Koopa &k) {
                return k.phase != Koopa::Phase::Flipped && k.phase != Koopa::Phase::Carried &&
                       std::abs(k.body.x - b.x) < 12 * unit &&
                       std::abs(k.body.y - b.y - 4 * unit) < 12 * unit;
            });
            if (koopa == koopas.end()) {
                return false;
            }
            koopas.erase(koopa);
            return true;
        });
    }

    // AdvanceAddProjectile starts before the facing update. It tests
    // the current animation frame before advancing to the next key.
    auto &fire = fireMotion;
    if (!available) {
        fire = {};
        return;
    }
    if (!fire.facing) {
        if (!trigger) {
            return;
        }
        fire.facing = std::int8_t(direction);
    } else if (fire.frame >= fireGround) {
        if (player.grounded ? player.vx != 0 : fire.frame >= fireAir) {
            fire = {};
            return;
        }
        if (trigger) {
            fire.frame = 0; // Restart the same attack without retargeting.
        }
    }
    if (fire.frame == fireLaunch) {
        // The previous draw used the hand at frame four. Share its
        // fixed-point position with the headless player.
        int dx = 8 * unit, dy = -12 * unit;
        if (course->playerHands) {
            auto hand = course->playerHands->fire;
            int scale = scaled(gPowerRecordRows1256.mScale, playerModelScale);
            dx = scaled(hand.x, scaled(scale, gPowerRecordRows1256.mDrawScaleXZFactor));
            dy = unit + fireDrop - scaled(hand.y, scaled(scale, gPowerRecordRows1256.mDrawScaleYFactor));
        }
        int x = (player.x + fire.facing * dx) & course->wrapMask;
        int y = player.y + dy;
        if (!(flags(x, y) & solid)) {
            shots.push_back({x, y, gSlotKindVelocityXs[fire.facing < 0], 0x3000});
        }
    }
    if (++fire.frame == FireAttack::frames) {
        fire = {};
    }
}

// StarCoin::AdvanceSpinUntilCollected and the normal-gravity path
// through AdvanceRiseHoldAndFall. The pickup bit outlives this room.
void Stage::updateStarCoins() {
    using Phase = StarCoin::Phase;
    // RefreshColliderFromPowerTable uses the object contact rectangle.
    // The taller head probe is for solid tiles. Hip attacks lower the box.
    auto body = form == Form::Mega ? gPowerBoundsRectRow3 : playerRect(form);
    if (pound.phase != GroundPound::Phase::None) {
        body.y = body.halfHeight = form == Form::Small ? 0x5800 : body.halfHeight / 2;
    }
    // SlotPlayer::RefreshCollidersByAnimation centers the contact
    // box on joint 5 during the six hanging animations. The track is
    // already sampled in screen coordinates (positive Y points down).
    if (ledge.below()) {
        auto offset = hangOffset();
        body.x = offset.x;
        body.y = -offset.y;
    }
    advanceAndErase(starCoins, [&](StarCoin &coin) {
        auto &s = coin.spawn;
        if (coin.phase == Phase::Spin) {
            if (coin.shellContact) {
                coin.shellContact = false;
            } else {
                if (s.behind != net.behind) {
                    return false;
                }
                // Both coin types have the same horizontal reach. Test
                // that first, before selecting either vertical collider.
                static_assert(gStarCoinRaisedColliderParams.x == gStarCoinColliderParams.x &&
                              gStarCoinRaisedColliderParams.halfWidth == gStarCoinColliderParams.halfWidth);
                int dx = player.x + body.x - (s.x * unit + gStarCoinColliderParams.x);
                if (course->horizontalDistance(dx) > gStarCoinColliderParams.halfWidth + body.halfWidth) {
                    return false;
                }
                auto box = s.raised ? gStarCoinRaisedColliderParams : gStarCoinColliderParams;
                int dy = player.y - body.y - (coin.y - box.y);
                if (std::abs(dy) > box.halfHeight + body.halfHeight) {
                    return false;
                }
                ++movingCoins;
            }
            starCoinMask |= gStarCoinBitByIndex[s.index];
            // StarCoin::Collect ends a previously earned coin immediately.
            // Both player and shell contacts have incremented movingCoins.
            if (coin.remembered) {
                --movingCoins;
                return true;
            }
            coin.turn = spinningTurn;
            coin.phase = Phase::Rise;
            coin.vy = -0x3800;
            return false;
        }
        coin.turn = (coin.turn + 6) & 63;
        if (coin.phase == Phase::Rise) {
            coin.vy = std::min(0x6000, coin.vy + 0x300);
            coin.y += coin.vy;
            if (coin.vy > 0 && coin.y >= s.y * unit) {
                coin.y = s.y * unit;
                coin.phase = Phase::Hold;
                coin.hold = STAR_COIN_HOLD_FRAMES;
            }
        } else if (coin.phase == Phase::Hold) {
            if (--coin.hold == 0) {
                coin.phase = Phase::Fall;
                coin.vy = 0;
            }
        } else {
            coin.vy = std::min(0x8000, coin.vy + 0x700);
            coin.y += coin.vy;
            if ((coin.y >> 12) > viewOrigin().y + 192 + 128) {
                --movingCoins;
                return true;
            }
        }
        return false;
    });
}

// TryStartMonkeyOrGroundPound and AdvanceGroundPound for the ordinary
// single-player forms. The action sees the preceding input count.
// The initial flip step precedes ten animation frames and a five-tick halt.
bool Stage::advancePound(Controls input) {
    using Phase = GroundPound::Phase;
    auto &p = player;
    switch (pound.phase) {
        case Phase::None:
            // mDownPressInFallLatch requires a new Down press while
            // falling. Holding the pipe input through a shot cannot dive.
            if (p.grounded || input.direction || input.vertical <= 0 || (downHeld && !pound.down)) {
                pound.down = 0;
                return false;
            }
            if (pound.down < SLOT_PLAYER_DOWN_KEY_FRAMES_LIMIT) {
                ++pound.down;
                return false;
            }
            pound = {Phase::Flip};
            startFall = false;
            groundTimer = 0;
            landing = -1;
            p.vx = 0;
            p.vy = -unit;
            break;
        case Phase::Flip:
            if (++pound.frame == 11) {
                pound = {Phase::Halt};
                p.vy = 0;
            }
            break;
        case Phase::Halt:
            if (++pound.frame == 5) {
                pound = {Phase::Dive, 0, 0, pound.entrance};
                p.vy = -gVerticalTargetTables[0][3];
            }
            break;
        case Phase::Dive:
            if (input.vertical < 0) {
                pound = {};
                return false;
            }
            ++pound.frame;
            break;
        case Phase::Break:
            // A forced entrance resumes the dive immediately after
            // breaking through, without the player-initiated hit pause.
            if (++pound.frame == 1 && pound.entrance) {
                p.vy = 4 * unit - gVerticalAccelerationTables[0][0];
            } else if (pound.frame == 1) {
                p.vy = 0;
            } else {
                p.vy = std::min(p.vy - gVerticalAccelerationTables[0][0], -gVerticalTargetTables[0][3]);
            }
            break;
        case Phase::Land:
            if (++pound.frame >= (pound.entrance ? 15u : 6u) || (input.jump && !held) || !p.grounded) {
                pound = {};
                return false;
            }
            break;
    }
    return true;
}

void Stage::landPound() {
    // Hit the supporting tiles once, including a seam between two bricks.
    // Only plain, empty bricks may be removed by a powered dive.
    auto &p = player;
    if (largeBody(form)) {
        bool broken = false;
        for (int x : {p.x - 5 * unit, p.x + 4 * unit}) {
            if (flags(x, p.y) == brick) {
                replace(x, p.y, 0);
                broken = true;
            }
        }
        if (broken && !((flags(p.x - 5 * unit, p.y) | flags(p.x + 4 * unit, p.y)) & (solid | 0x200000))) {
            // A broken support stops the dive. Gravity resumes after
            // the impact, with the faster ground-pound fall limit.
            p.grounded = false;
            groundTimer = 0;
            pound = {GroundPound::Phase::Break, 0, 0, pound.entrance};
            return;
        }
    }
    pound = {GroundPound::Phase::Land, 0, 0, pound.entrance};
}

// The tall blocker is offset from the scoring collider. Small and
// Super players can reach it on different ticks of the same grab.
void Stage::stopAtGoalBlocker() {
    constexpr auto box = gGoalFlagBlockerColliderParams;
    const auto &pole = *course->goal;
    int x = player.x - pole.x * unit;
    int y = (pole.y + 16) * unit - player.y;
    auto body = playerRect(form);
    if (std::abs(x - box.x) <= box.halfWidth + body.halfWidth && y + height() >= box.y - box.halfHeight &&
        y <= box.y + box.halfHeight) {
        player.x = (pole.x + 2) * unit;
        player.vx = 0;
    }
}

bool Stage::tryGoal() {
    auto &pole = *course->goal;
    int x = player.x - pole.x * unit;
    if (std::abs(x) > 12 * unit) {
        goal.topContact = false;
        return false;
    }
    // Convert the two DS colliders from positive Y up to course space.
    int y = (pole.y + 16) * unit - player.y;
    auto body = playerRect(form);
    auto touches = [&](ContactBox c) {
        return std::abs(x - c.x) <= c.halfWidth + body.halfWidth && y + height() >= c.y - c.halfHeight &&
               y <= c.y + c.halfHeight;
    };
    bool previousTop = goal.topContact;
    goal.topContact = touches(gGoalFlagTopColliderParams);
    stopAtGoalBlocker();
    if (!touches(gGoalFlagColliderParams)) {
        return false;
    }
    auto band = goalBand((128 - pole.y) * unit, -player.y);
    goal.oneUp = band == 0 && previousTop;
    if (goal.oneUp) {
        ++extraLives;
    } else {
        goal.points = gGoalFlagScores[band];
    }
    pound = {};
    // An angled shot can intersect the pole before landing.
    cannon = {};
    exitShell();
    goal.phase = Finish::Grab;
    player.grounded = false;
    facing = 1;
    star = protection = 0;
    return true;
}

// Single-player, non-giant path of AdvanceGoalPole and AdvanceLowerFlag.
// The player and flag descend independently. The dismount waits for both.
void Stage::advanceGoal(Controls input) {
    auto &pole = *course->goal;
    auto &p = player;
    auto start = [&](Finish phase) {
        goal.phase = phase;
        goal.frame = 0;
    };
    ++goal.frame;
    // CourseScene sees the flag set by AdvanceGoalPutonCapFirstPart on the next tick.
    if (remaining && ((goal.phase == Finish::Celebrate && goal.frame > 0x3b) || goal.phase == Finish::Run)) {
        goal.timeBonus += drainTime(remaining);
    }
    if (goal.phase == Finish::Slide || goal.phase == Finish::Wait) {
        goal.drop = std::min(106 * unit, goal.drop + 0x1800);
    }
    switch (goal.phase) {
        case Finish::Grab:
            if (goal.frame == 1) {
                // GoalFlag processes the preceding collision after one
                // last movement and clock update.
                remaining = std::max(0, remaining - timerStep);
                int oldX = p.x;
                p.vx = accelerate(p.vx, input, false, flat, 0);
                p.vy = gravity(form, p.vy, input.jump);
                p.x += p.vx;
                p.y += p.vy;
                // The upper sewer exit also advances the horizontal
                // camera lead on this last free step before the pole snap.
                if (Transit::upperExit(*course)) {
                    followHall(p.x, oldX, p.vx);
                }
                if (p.y >= (pole.y + 16) * unit) {
                    // A low grab can also land on the pedestal this tick.
                    p.y = (pole.y + 16) * unit;
                    p.vy = 2 * unit;
                }
                stopAtGoalBlocker();
            } else if (goal.frame == 2) {
                p.x = pole.x * unit; // StartTreeStartAtTargetPosX
                p.vy = 0;
            } else if (goal.frame == 3) {
                stopAtGoalBlocker();
            } else if (goal.frame == 21) {
                p.vy = 0x1800;
                start(Finish::Slide);
            }
            break;
        case Finish::Slide:
            p.y += p.vy;
            if (p.y >= (pole.y + 16) * unit) {
                p.y = (pole.y + 16) * unit;
                p.vy = 0;
                p.grounded = true;
                start(Finish::Wait);
            }
            break;
        case Finish::Wait:
            if (goal.frame >= 10 && goal.drop == 106 * unit) {
                facing = -1;
                start(Finish::Turn);
            }
            break;
        case Finish::Turn:
            // Finish turning, then wait out the ten-tick goal jump timer.
            if (goal.frame == 29) {
                facing = 1;
                p.vx = 0x1800;
                p.vy = -0x4800;
                p.grounded = false;
                start(Finish::Leap);
            }
            break;
        case Finish::Leap:
            p.vx = 0x1800;
            p.vy = std::min(0x4000, p.vy + 0x400);
            move<Probes::Player>(p);
            if (p.grounded) {
                p.vx = 0;
                p.vy = 0x4000;
                start(Finish::Land);
            }
            break;
        case Finish::Land:
            if (goal.frame == 30 + 22) {
                start(Finish::Celebrate);
            }
            break;
        case Finish::Celebrate:
            if (goal.frame == 131) {
                stride = 0;
                p.vx = 0x1800;
                p.vy = 0;
                start(Finish::Run);
            }
            break;
        case Finish::Run: {
            // AdvanceRunToRight retains the final step into the castle.
            // Keep the falling velocity while the top contact holds Y.
            if (p.vx) {
                int nextX = p.x + p.vx;
                int falling = std::min(0x4000, p.vy + 0x580);
                // Keep the side probes above the floor until the
                // ground test has snapped the feet back onto it.
                p.vy = p.grounded ? std::min(2 * unit, falling) : falling;
                move<Probes::Player>(p);
                stride += p.vx;
                if (p.grounded) {
                    p.vy = falling;
                }
                if (!p.vx) {
                    p.x = nextX;
                }
            }
            if (!p.vx && !remaining) {
                start(Finish::Clear);
            }
            break;
        }
        default:
            break;
    }
    // Some courses still lack moving platforms and other terrain.
    // Apply the usual fall boundary during an unsupported dismount too.
    if (p.row() > course->top + course->height + 24) {
        ++deaths;
        respawn();
        return;
    }
    auto view = viewOrigin();
    if (roomRules.lead) {
        // AdvanceHorizontalLead widens the lead to 40 pixels on the
        // dismount. Keep the full view during the victory close-up and
        // let the player run off into the castle in the same framing.
        if (goal.phase == Finish::Leap) {
            cameraLead = std::min(cameraLead + unit, 40 * unit);
        }
        if (goal.phase <= Finish::Land) {
            int x = p.x;
            if (goal.phase == Finish::Grab && goal.frame == 3 && (roomRules.opening || course->ghostExit())) {
                x = pole.x * unit;
            }
            cameraX = (x + cameraLead - 128 * unit) >> 12;
        }
    } else {
        cameraX = std::clamp(view.x, p.column() - 112, p.column() - 64);
    }
    if (!roomRules.opening) {
        cameraY = std::clamp(view.y, p.row() - 176, p.row() - 48);
    }
}

bool Stage::checkpointSide() const {
    auto mark = *course->checkpoint;
    // FindNearest compares the object centre, with Y increasing upwards
    // in the cartridge. Keep the equality on the non-negative side.
    auto body = playerRect(form);
    return mark.vertical ? player.y - body.y > mark.line * unit : player.x + body.x < mark.line * unit;
}

void Stage::advanceCheckpoint() {
    if (!retryRoom) {
        if (checkpointSide() == initialSide) {
            return;
        }
        // SetRememberedCourseAndLowBits snapshots just the Star Coins
        // already collected. A death after this point resets later ones.
        retryRoom = course;
        savedStars = starCoinMask;
    } else if (!flag.frame) {
        return;
    }
    if (++flag.frame > FlagFlight::follow + FlagFlight::arc) {
        flag = {};
    } else if (flag.frame <= FlagFlight::follow) {
        auto view = viewOrigin();
        flag.x = player.x - (view.x + 16) * unit;
        flag.y = player.y - (view.y + (!largeBody(form) ? 24 : 35)) * unit;
        if (flag.frame == FlagFlight::follow) {
            // Project the progress marker onto the lower edge of the
            // single gameplay view. The DS continues onto the other LCD.
            auto mark = *course->checkpoint;
            int distance = mark.vertical ? course->top + course->height - mark.line : mark.line - course->left;
            flag.target = (16 + 224 * distance / std::max(1, mark.vertical ? course->height : course->width)) * unit;
        }
    }
}

void Stage::die() {
    fireMotion = {};
    cannon = {};
    slideSide = wallGrace = wallCooldown = 0;
    wallLaunch = wallRising = false;
    flag = {};
    requested = form;
    transit = {};
    pound = {};
    growthDelay = recovery = transform = protection = star = megaTimer = 0;
    ++deaths;
    deathTicks = 1;
    player.y -= 2 * unit;
    // StartDeathRise tests the shifted pose against the surface. Keep
    // the result even when the rising player crosses the waterline.
    submergedDeath =
        course->underwater || (course->water && player.y >= (course->water->level + 32) * unit - waterRise);
    player.vx = player.vy = 0;
    player.grounded = false;
}

// Single-player tower fights. Keep the boss in course
// coordinates, including during the out-of-view escape jump.
void Stage::advanceBoss(int oldX, int oldY, bool diving) {
    using B = TowerBoss;
    auto &b = boss;
    auto &a = b.body;
    auto &p = player;
    auto fall = [&] {
        a.vy = std::min(a.vy + 0x300, 4 * unit);
        a.y += a.vy;
        if (a.y >= b.floor) {
            a.y = b.floor;
            a.vy = 0;
            return true;
        }
        return false;
    };
    auto run = [&] {
        b.start(B::Run);
        // Use a repeatable local draw in the original [192,319] range.
        b.runTimer = 0xc0 + (((ticks * 1664525u + 1013904223u) >> 16) & 127);
    };
    unsigned level = std::min(b.damage / 0x30, 2u);
    // GetNearestHorizontalSignBit compares integer-pixel positions.
    int toward = p.column() < a.column() ? -1 : 1;
    // KoopaJr::TryStartAttack checks for a nearby airborne player before
    // choosing an attack. The projectile remains live if a guard interrupts it.
    auto release = [&] {
        int vx = gVelocityXByKindAndDirection[level * 2 + (b.facing < 0)];
        koopas.push_back({{a.x + b.facing * 12 * unit, a.y - 22 * unit, vx, -gVelocityYByKind[level]},
                          false,
                          b.facing,
                          Koopa::Phase::Slide});
        b.wait = 16;
    };
    if (b.masked) {
        if (b.wait) {
            --b.wait;
        }
        if (b.phase != B::Hurt && b.phase != B::Defeat && b.phase != B::Stunned && !b.wait) {
            // A kicked shell knocks the masked boss up, then exposes
            // him to stomps for the 0x100-frame stun interval.
            auto hit = std::ranges::find_if(koopas, [&](const Koopa &k) {
                return k.phase == Koopa::Phase::Slide && std::abs(k.body.x - a.x) < 19 * unit &&
                       std::abs(k.body.y - a.y + 6 * unit) < 21 * unit;
            });
            if (hit != koopas.end()) {
                koopas.erase(hit);
                b.start(B::Stunned);
                a.vx = 0;
                a.vy = -0x3000;
            }
        }
        if (!p.grounded && std::abs(p.column() - a.column()) <= 32 &&
            (b.phase == B::Ready || b.phase == B::Charge || b.phase == B::Throw || b.phase == B::Run ||
             b.phase == B::Brake)) {
            if (b.holdingShell()) {
                release();
                b.wait = 28;
            }
            b.guardTicks = gKoopaJrGuardTimerStarts[level];
            b.start(B::Guard);
        }
    }
    ++b.frame;
    switch (b.phase) {
        case B::Ready:
            if (b.turnSteps || b.facing != toward) {
                // A stomp freezes a turn in progress through Hurt and
                // Guard. Resume the remaining 0x800 yaw steps first.
                if (b.facing != toward) {
                    b.facing = toward;
                    b.turnSteps = 8;
                }
                --b.turnSteps;
            } else if (b.masked) {
                if (b.runTimer) {
                    --b.runTimer;
                    break;
                }
                // KoopaJr::TryStartAttack shares guard behavior between
                // kinds 0 and 3. Only kind 3 adds a high jump at level 2.
                static constexpr const u16 *kind0[] = {gKoopaJrAttackKind0Level0, gKoopaJrAttackKind0Level1,
                                                       gKoopaJrAttackKind0Level2};
                static constexpr const u16 *kind3[] = {gKoopaJrAttackKind3Level0, gKoopaJrAttackKind3Level1,
                                                       gKoopaJrAttackKind3Level2};
                bool stone = course->stoneArena();
                unsigned attack = (stone ? kind0 : kind3)[level][b.attackIndex++];
                if (b.attackIndex >= (stone ? gKoopaJrAttackCountKind0 : gKoopaJrAttackCountKind3)[level]) {
                    b.attackIndex = 0;
                }
                if (attack == 2 && koopas.size() < 11) {
                    b.start(B::Charge);
                } else if (attack == 3) {
                    b.start(B::HighJump);
                    a.vx = gKoopaJrJumpVelocityXKind03[b.facing < 0];
                    a.vy = -gKoopaJrJumpVelocityY[3];
                } else {
                    b.start(B::Leap);
                    a.vy = -0x3000;
                }
            } else if (b.leap) {
                b.start(B::Leap);
                a.vy = -0x3000;
                b.leap = false;
            } else {
                run();
            }
            break;
        case B::Charge:
            // Eight frames of windup at half speed, then a 0x40 tick hold.
            if (b.frame == 16 + 0x40) {
                b.start(B::Throw);
            }
            break;
        case B::Throw: {
            unsigned step = gKoopaJrThrowFrameSpeeds[level];
            unsigned pos = b.frame * step;
            if (pos >= 0x3000 && pos - step < 0x3000) {
                release();
            }
            if (pos >= 14 * unit) {
                b.start(B::Ready);
                b.runTimer = 0x40;
            }
            break;
        }
        case B::HighJump:
            a.x = std::clamp(a.x + a.vx, (course->left + 72) * unit, (course->left + course->width - 72) * unit);
            if (fall()) {
                a.vx = 0;
                b.start(B::Ready);
                b.runTimer = 0x20;
            }
            break;
        case B::Stunned:
            fall();
            if (b.frame >= 0x100) {
                b.start(B::Ready);
                b.runTimer = 0x20;
            }
            break;
        case B::Leap:
            if (fall()) {
                run();
            }
            break;
        case B::Run:
        case B::Brake: {
            bool running = b.phase == B::Run;
            int target = 0;
            if (running) {
                if (toward != b.facing) {
                    b.turnSteps = 8;
                    b.facing = toward;
                }
                static constexpr const s32 *speeds[] = {gKoopaJrRunVelocityXOtherLow, gKoopaJrRunVelocityXOtherMid,
                                                        gKoopaJrRunVelocityXOtherHigh};
                unsigned mode = course->towerBoss ? course->towerBoss->runSpeed : 0;
                unsigned speed = mode == 0 ? level / 2 : std::min(mode, level);
                static constexpr const s32 *masked[] = {gKoopaJrRunVelocityXKind03Level0,
                                                        gKoopaJrRunVelocityXKind03Level1,
                                                        gKoopaJrRunVelocityXKind03Level2};
                target = (b.masked ? masked[level] : speeds[speed])[toward < 0];
            }
            if (!running && b.turnSteps) {
                --b.turnSteps;
            }
            int step = b.masked
                           ? (running ? gKoopaJrRunSpeedPerCallKind03[level] : gKoopaJrSlowSpeedPerCallKind03[level])
                           : (running ? gKoopaJrRunSpeedPerCallOther[level] : gKoopaJrSlowSpeedPerCallOther[level]);
            a.vx += std::clamp(target - a.vx, -step, step);
            a.x += a.vx;
            int left = (course->left + 22) * unit, right = (course->left + course->width - 22) * unit;
            if (course->finalArena()) {
                left = (course->bridge->arenaLeft + 22) * unit;
                right = (course->bridge->button.x - 48) * unit;
            } else if (auto deck = course->tiltPlatform) {
                int span = TiltPlatform::half * tilt.turn[0];
                left = deck->x * unit - span;
                right = deck->x * unit + span;
            }
            if (a.x < left || a.x > right) {
                a.x = std::clamp(a.x, left, right);
                a.vx = 0;
                b.turnSteps = 8;
            }
            if (running && b.masked && a.vx == target) {
                b.guardTicks = gKoopaJrGuardTimerStarts[level];
                b.start(B::Guard);
            } else if (running && (b.turnSteps || !--b.runTimer)) {
                b.start(B::Brake);
            } else if (!running && !a.vx) {
                b.start(B::Ready);
                b.runTimer = 0x20;
            }
            break;
        }
        case B::Hurt:
            fall();
            if (b.frame == 1) {
                p.x += p.vx;
                p.y += gravity(form, p.vy, held);
                p.vx = p.vy = 0;
            } else if (b.frame == KOOPA_JR_PLAYER_RELEASE_FRAMES - 1) {
                // AdvanceHurtAfterStomp releases the player over the shell.
                p.y = a.y - 0xea00;
                p.vy = -(stats.mJumpSpeed + 0x580);
                p.vx = std::abs(b.rebound) < unit ? (p.x < a.x ? -unit : unit) : b.rebound;
            } else if (b.frame == 65) {
                b.guardTicks = KOOPA_JR_GUARD_FRAMES;
                b.start(B::Guard);
            }
            return;
        case B::Guard:
            if (b.masked && a.vx) {
                int brake = gKoopaJrGuardSpeedPerCallKind03[level];
                a.vx -= std::clamp(a.vx, -brake, brake);
                a.x = std::clamp(a.x + a.vx, (course->left + 72) * unit, (course->left + course->width - 72) * unit);
            }
            if (b.frame >= b.guardTicks && (!b.masked || b.frame >= 16)) {
                b.start(B::Rise);
            }
            break;
        case B::Rise:
            if (std::abs(oldX - a.x) <= 24 * unit && !p.grounded) {
                // The attack table advances after recovery. A renewed
                // guard uses the longer delay of the preceding attack.
                b.guardTicks = gKoopaJrGuardTimerStarts[level ? level - 1 : 0];
                b.start(B::Guard);
            } else if (b.frame == 16) {
                b.start(B::Ready);
                b.runTimer = 0x20;
                b.leap = true;
            }
            break;
        case B::Defeat:
            // In the paired encounter the bridge switch owns the ending.
            if (course->finalArena()) {
                a.vy += 0x300;
                a.y += a.vy;
                if (a.y > b.floor + 64 * unit) {
                    b = {};
                }
                return;
            }
            if (fall()) {
                static constexpr int rebound[] = {-0x3000, -0x1000, -0x800};
                if (b.contacts < std::size(rebound)) {
                    a.vy = rebound[b.contacts++];
                } else if (p.grounded) {
                    b.start(B::Rest);
                }
            }
            return;
        default:
            return;
    }

    // The guard retracts the contact rectangle. Only an exposed head
    // accepts a descending stomp. Fireballs deal one third of a stomp.
    auto hit = [&](int x, int y, int w, int h) {
        int center = a.x + (b.shielded() ? 0 : b.facing * unit);
        int half = b.shielded() ? 0x7500 : 0xd000;
        return std::abs(x - center) < 0xb600 + w && std::abs(y - a.y + half) < half + h;
    };
    auto defeat = [&] {
        b.start(B::Defeat);
        b.wait = 0;
        a.vx = 0;
        a.vy = -0x6000;
    };
    std::erase_if(shots, [&](auto &shot) {
        if (!hit(shot.x, shot.y - 4 * unit, 4 * unit, 4 * unit)) {
            return false;
        }
        if (!b.shielded() && b.phase != B::Defeat) {
            b.damage += 0x10;
            if (b.damage >= 0x90) {
                defeat();
            }
        }
        return true;
    });
    auto rect = playerRect(form);
    if (b.phase == B::Defeat || !hit(p.x, p.y - rect.y, rect.halfWidth, rect.halfHeight)) {
        return;
    }
    // ResolveContactKindZeroOrThree accepts a stomp during a jump,
    // stun or the first five animation frames of a guard.
    bool exposed = b.masked ? b.phase == B::Leap || b.phase == B::HighJump || b.phase == B::Stunned ||
                                  (b.phase == B::Guard && b.frame <= (level == 2 ? 5u : 10u)) ||
                                  (b.phase == B::Rise && b.frame >= 12)
                            : !b.shielded();
    // A guarded shell is only 0xea00 fixed-point units high. The standing
    // threshold would reject even a clean descent across its top.
    int head = b.shielded() ? 0xea00 : 20 * unit;
    if (exposed && p.vy >= 0 && oldY <= a.y - head && !p.grounded) {
        ++stomps;
        jumping = false;
        groundTimer = jumpChain = 0;
        a.vx = 0;
        // Mixing a stomp and a ground pound is enough in either order.
        b.attackIndex = 0;
        b.pounded |= diving;
        b.stomped |= !diving;
        b.damage = b.pounded && b.stomped ? 0x90 : b.damage + (diving ? 0x48 : 0x30);
        // On the finishing dive the player continues down to the floor.
        // Ordinary stomps and nonlethal hits rebound off the shell.
        if (!diving || b.damage < 0x90) {
            pound = {};
            p.vy = -(stats.mJumpSpeed + 0x580);
        }
        if (b.damage >= 0x90) {
            defeat();
        } else {
            b.rebound = p.vx >> 2;
            b.start(B::Hurt);
        }
    } else if (b.phase != B::Stunned && !protection && !star) {
        if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
        }
    }
}

void Stage::finishTower() {
    using B = TowerBoss;
    auto &b = boss;
    auto &a = b.body;
    ++b.frame;
    // The victory pose holds the scene for three ticks before
    // CourseScene drains the remaining clock into the score.
    if (b.phase != B::Rest || b.frame < 8 || b.frame > 10) {
        ++ticks;
    }
    switch (b.phase) {
        case B::Rest:
            player.vx = player.vy = 0;
            if (b.frame > 110) {
                if (remaining) {
                    goal.timeBonus += drainTime(remaining);
                } else if (++b.wait == 31) {
                    b.start(B::Recover);
                }
            }
            break;
        case B::Recover:
            if (b.frame == KOOPA_JR_AFTER_SIGNAL_WAIT_FRAMES + 109) {
                b.facing = 1;
                b.start(B::Exit);
            }
            break;
        case B::Exit:
            if (b.frame == 40) {
                a.vx = 4 * unit;
                a.vy = -7 * unit;
                b.start(B::Flight);
            }
            break;
        case B::Flight:
            a.x += a.vx;
            a.vy = std::min(a.vy + 0x300, 4 * unit);
            a.y += a.vy;
            // IsBoundsOutsideView tests the visible edge of the arena.
            if (a.x > (viewOrigin().x + 256 + 16) * unit) {
                b.start(B::Gone);
            }
            break;
        case B::Gone:
            // The wider World 3 arena also advances the scene on
            // entry to the 16-step hold and on the end request.
            if (b.frame == (course->netArena() ? 18u : 16u)) {
                goal.phase = Finish::Clear;
            }
            break;
        default:
            break;
    }
}

// SlotPlayer::UpdateTargetSpeedWithLimits separates wading from free
// swimming. On entry it also bleeds off running speed for four steps.
void Stage::swim(Controls input, bool pressed) {
    auto &p = player;
    // AdvanceSwim switches to ground movement before testing Jump on
    // landing. A new press on a later grounded tick can start a stroke.
    bool standing = p.grounded && (swimming || !pressed);
    bool rebound = std::exchange(swimRebound, false);
    strokeTicks = !swimming || (input.jump != held) || standing ? 0 : strokeTicks + 1;
    // A grounded reversal from rest spends one tick changing facing
    // before the wading target speed takes effect.
    bool turning = standing && !p.vx && input.direction == -facing;
    swimming = !standing;
    stompChainCount = 0;
    alwaysRise = false;
    if (input.direction) {
        facing = input.direction;
    }
    if (course->underwater && startFall) {
        p.vy = 0;
    }
    skidding = jumping = startFall = false;
    turnTicks = turned = jumpChain = jumpStage = wallGrace = slideSide = 0;
    landing = -1;
    int limit = standing ? stats.mSpeedLimit : 0x1200;
    // Leaving an underwater pipe starts in the swim handler without
    // the braking impulse caused by plunging through a surface.
    bool entering = !course->underwater && !submergedTicks && !p.grounded;
    if (entering) {
        pound = {};
        // RefreshSurfaceFlags brakes a fast plunge on crossing the surface.
        if (p.vy > 0x3000) {
            p.vy = unit;
        }
    }
    if (submergedTicks < SLOT_PLAYER_SPEED_LIMIT_FRAMES) {
        ++submergedTicks;
        p.vx -= std::clamp(p.vx - std::clamp(p.vx, -limit, limit), -0x800, 0x800);
    }
    const auto &a = gAccelerationTable;
    // The DS compares sign bits. From zero, a leftward stroke
    // spends one update braking before normal acceleration starts.
    int target = turning ? 0 : input.direction * limit;
    int step = !target                                         ? a.mUnderSurfaceNoTargetAcceleration
               : (target ^ p.vx) < 0 || std::abs(p.vx) > limit ? a.mUnderSurfaceBrakeAcceleration
                                                               : a.mUnderSurfaceAcceleration;
    p.vx += std::clamp(target - p.vx, -step, step);
    if (standing) {
        enteringWater = false;
        // The floor restores the contact velocity after each step.
        // Its damping is visible only when walking off a submerged ledge.
        p.vy = 2 * unit + (course->underwater ? gVerticalAccelerationTables[0][6] : 0);
        return;
    }
    if (rebound) {
        // The strike overrides a paddle impulse before water drag.
        p.vy = 0x1e00;
    } else if (pressed) {
        p.vy = std::max(-0x2000, (p.grounded ? 0 : p.vy) - 0x1400);
    }
    // AdvanceSwim applies buoyancy after a plunge until downward speed
    // falls below 0x400. Gravity tests the previous target on entry.
    bool braking = enteringWater;
    enteringWater = entering || (braking && p.vy > 0x400);
    int fall = enteringWater ? -unit : input.jump ? 0x800 : 0x1800;
    int previousTarget = entering ? -gVerticalTargetTables[0][0] : braking ? -unit : held ? 0x800 : 0x1800;
    int acceleration = -gVerticalAccelerationTables[0][p.vy <= 0 ? 4 : p.vy > previousTarget ? 6 : 5];
    p.vy += std::clamp(fall - p.vy, -acceleration, acceleration);
}

// Return true when a scripted sequence consumes this entire update.
bool Stage::advanceEncounter(Controls input) {
    if (warp.phase != WorldCannon::Free) {
        advanceWarp();
        return true;
    }
    if (boss.phase >= TowerBoss::Rest && boss.phase <= TowerBoss::Gone) {
        finishTower();
        return true;
    }
    if (chomp.caught) {
        // Inert movement suspends the timer. The course clock stops
        // one update after the swallowed player loses a life.
        auto oldX = player.x;
        bool lost = chomp.phase == CheepChomp::Lost;
        ticks += !lost || chomp.timer == CheepChomp::lostTicks;
        advanceChomp(viewOrigin().x);
        if (!lost) {
            followHall(player.x, oldX, 0);
        }
        return true;
    }
    if (!deathTicks && tank.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        tankSequence();
        if (tank.phase == Tank::Victory && tank.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && thunder.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        thunderSequence();
        if (thunder.phase == Thunder::Victory && thunder.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && kuribo.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        kuriboSequence();
        if (kuribo.phase == Kuribo::Victory && kuribo.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && petey.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        peteySequence();
        if (petey.phase == Petey::Victory && petey.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && skipper.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        skipperSequence();
        if (skipper.phase == Skipper::Victory && skipper.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && worm.locksPlayer()) {
        held = input.jump;
        runHeld = input.run;
        wormSequence();
        if (worm.phase == SandWorm::Victory && worm.frame >= 20 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    if (!deathTicks && (castle.phase == CastleBoss::Intro || castle.pressed())) {
        held = input.jump;
        runHeld = input.run;
        bridgeSequence();
        if (castle.phase == CastleBoss::Victory && castle.frame >= 14 && remaining) {
            goal.timeBonus += drainTime(remaining);
        }
        return true;
    }
    return false;
}

// The giant has a separate acceleration record and a 105-pixel body.
// Sweep only the leading edges after the first update. The room has no
// moving obstacles, so the interior remains empty until the next step.
void Stage::advanceMega(Controls input) {
    constexpr auto bounds = gPowerBoundsRectRow3;
    constexpr int half = bounds.halfWidth, tall = 2 * bounds.halfHeight;
    auto &p = player;
    const Body before = p;
    int oldX = before.x;
    auto obstacle = [&](int x, int y) {
        // Also enforce the side walls above the highest visible tiles.
        if (x < course->left * unit || x >= (course->left + course->width) * unit) {
            return true;
        }
        unsigned info = flags(x, y);
        if ((info & 0xffff0000) == Course::coinFlags) {
            addCoin();
            replace(x, y, 0);
            return false;
        }
        // The chamber walls and transport pipes use the upper pipe
        // variants. Keep those solid, including their outside end caps.
        bool pipe = (info & 0xffff0000) == 0x1010000 &&
                    (!(info & 32) || ((info & 63) == 63 && x >= (course->left + 32) * unit &&
                                      x < (course->left + course->width - 48) * unit));
        if (pipe || (info & (brick | block)) || ((info & solid) && course->terrain.cells[y >> 16][x >> 16] == 0x18)) {
            replace(x, y, 0);
            return false;
        }
        return bool(info & solid);
    };
    if (megaTimer == megaDuration) {
        for (int x = (p.x - half) & -tileSize; x < p.x + half; x += tileSize) {
            for (int y = (p.y - tall) & -tileSize; y < p.y; y += tileSize) {
                obstacle(x, y);
            }
        }
    }
    int target = input.direction * (input.run ? gPowerRecordRow3.mRunSpeed : gPowerRecordRow3.mNoRunSpeed);
    int acceleration = flatAcceleration(p.vx, input, p.grounded);
    p.vx += std::clamp(target - p.vx, -acceleration, acceleration);
    if (input.direction) {
        facing = input.direction;
    }
    if (p.vx) {
        int edge = p.x + p.vx + (p.vx > 0 ? half - 1 : -half);
        bool hit = false;
        for (int y = (p.y - tall) & -tileSize; y < p.y; y += tileSize) {
            hit |= obstacle(edge, y);
        }
        if (hit) {
            p.x = (edge & -tileSize) + (p.vx > 0 ? -half : tileSize + half);
            p.vx = 0;
        } else {
            p.x += p.vx;
        }
    }
    if (p.x != oldX) {
        followHall(p.x, oldX, p.vx);
    }
    if (p.grounded && input.jump && !held) {
        p.vy = -gPowerRecordRow3.mJumpSpeed;
    }
    // A stationary, grounded player can reuse the last floor contact.
    if (!p.grounded || p.vx || p.vy || megaTimer == megaDuration) {
        p.vy = gravity(form, p.vy, input.jump);
        int edge = p.y + p.vy - (p.vy < 0 ? tall : 1);
        bool hit = false;
        for (int x = (p.x - half) & -tileSize; x < p.x + half; x += tileSize) {
            hit |= obstacle(x, edge);
        }
        p.grounded = hit && p.vy >= 0;
        if (hit) {
            p.y = (edge & -tileSize) + (p.grounded ? 0 : tileSize + tall);
            p.vy = 0;
        } else {
            p.y += p.vy;
        }
    }
    // Mega bypasses ordinary player motion. Keep the room timer and
    // strips advancing while its larger bounds can break the blocks.
    if (!course->stripBlocks.empty()) {
        advanceSand(before, false);
        if (!strips.empty()) {
            advanceBlocks(before, viewOrigin().x, false);
            if (strips.empty()) {
                roomRules.movingPlatforms &= ~hasMovingBlocks;
            }
        }
    }
    stride += std::abs(p.vx);
    held = input.jump;
    runHeld = input.run;
    if (!--megaTimer) {
        changeForm(Form::Super);
    }
}

void Stage::step(Controls input) {
    // Music continues through model changes and pipe reveals.
    if (roomRules.opening) {
        musicCue = (goal.phase == Finish::Playing || goal.phase == Finish::Grab) && cueClock.advance(course->music);
    }
    if (goal.phase != Finish::Playing) {
        if (!cleared()) {
            ++ticks;
            advanceGoal(input);
        }
        return;
    }
    if (transit.sideExit) {
        // Freeze the clock during the iris. The scene takes one more
        // step before the old view stops, then settles on the exit floor.
        if (transit.destination && transit.wait == transit.sideDelay()) {
            ++ticks;
        } else {
            ++musicDelay;
        }
        if (!--transit.wait) {
            if (transit.destination) {
                transfer();
                if (transit.mouth != Pipe::None) {
                    transit.wait = Transit::surfaceOpen;
                } else {
                    transit.sideExit = true;
                    transit.wait = Transit::sideOpen;
                }
            } else {
                transit.sideExit = false;
                player.vy = player.grounded ? 2 * unit : 0;
                if (transit.rising) {
                    // StartRiseWithMoveSpeed, with positive Y down.
                    player.vx = 0x800;
                    player.vy = -0x5000;
                    exitProtection = 0x23;
                }
                // Nearby plants start turning on the last reveal step.
                // The giant's wider activation range spans the entrance.
                for (auto &plant : groundPlants) {
                    if (plant.giant && std::abs(plant.base.column() - player.column()) <= 384) {
                        plant.age = 0;
                        plant.advance(player.column(), -((height() / 2 - player.y) >> 12));
                    }
                }
            }
        }
        held = input.jump;
        runHeld = input.run;
        return;
    }
    // Chutes and open shafts have a reveal without exit pipe motion.
    if (transit.wait && transit.mouth == Pipe::None) {
        --transit.wait;
        held = input.jump;
        runHeld = input.run;
        return;
    }
    // A standing exit accepts input on the last reveal step,
    // one tick before the course timer resumes.
    bool firstStep = entranceStep || (door.exitWait == 1 && (door.bridge || door.passage || course->ghostStairwell() ||
                                                             (roomRules.nets && !door.paired)));
    entranceStep = false;
    if (door.entering || door.exitWait || door.mirror) {
        held = input.jump;
        runHeld = input.run;
        if (door.mirror) {
            advanceMirror();
            return;
        }
        advanceDoor();
        if (!firstStep) {
            return;
        }
        // The standing exit samples the buttons on the last reveal
        // step but accepts movement on the next one. A reversal then
        // takes the usual three steps, even after an idle wait.
        if (roomRules.nets) {
            input.direction = input.vertical = 0;
        }
    }
    // Pipe travel blocks the level clock and world animations. The
    // transfer itself advances using simulation ticks, without sleeping.
    if (transit.mouth != Pipe::None) {
        held = input.jump;
        runHeld = input.run;
        advancePipe();
        return;
    }
    if (roomRules.encounter && advanceEncounter(input)) {
        return;
    }
    // The projectile records contact after the player step. Resolve
    // it before the next course-clock tick and player movement.
    if (thrower.contact) {
        thrower.contact = false;
        hitHazard();
    }
    // CourseScene runs its clock during a model change, even while the
    // player and world animations are held. Zero at entry means untimed.
    bool clockHeld = roomRules.encounter && (tank.holdsClock() || thunder.holdsClock() || kuribo.holdsClock() ||
                                             petey.holdsClock() || skipper.holdsClock() || worm.holdsClock() ||
                                             boss.holdsClock() || (boss.phase == TowerBoss::Intro && player.grounded));
    if (!firstStep && !deathTicks && remaining && !clockHeld) {
        remaining = std::max(0, remaining - timerStep);
        if (!remaining) {
            die();
            return;
        }
    }
    // AdvanceEShockThenDamage pauses other actors one step after
    // contact. The course timer continues throughout the shock.
    if (net.shock) {
        ticks += net.shock == (!largeBody(form) ? 30u : 60u);
        if (!--net.shock) {
            // Ground movement runs once as control returns, just before
            // the death pose or power-down takes over.
            int vx = accelerate(0, input, false, flat, 0), vy = gravity(form, 0, input.jump);
            player.x += vx;
            player.y += vy;
            hitHazard();
            player.vx = vx;
            player.vy = vy;
        }
        return;
    }
    // The flung pickup starts two actor updates before the model
    // pause. On release the player moves one step before actors resume.
    if (growthDelay > 1) {
        if (requested != form) {
            // The hit is queued. Enemies move once more before the shrink pause.
            if (requested == Form::Small) {
                if (roomRules.housePatrols) {
                    advanceHousePatrols(viewOrigin(), false);
                }
                if (!boos.empty()) {
                    advanceBoos(viewOrigin(), false);
                }
            }
            changeForm(requested);
        }
        ++ticks;
        if (--growthDelay == 1) {
            recovery = 1;
        }
        return;
    }
    if (requested != form) {
        // A dropped item changes the player on contact. Walkers finish
        // that update before the actor pause begins on the next one.
        if (roomRules.opening) {
            for (auto &e : enemies) {
                advanceWalker(e);
            }
            recovery = 2;
        } else if (roomRules.cloud && requested == Form::Fire) {
            // The Flower leaves two input updates between the model
            // change and the first movement step on the block.
            recovery = 2;
        }
        changeForm(requested);
        return;
    }
    if (transform) {
        --transform;
        return;
    }
    if (recovery) {
        // Input still advances during the power-down pause. A jump
        // pressed during the pause is no longer a fresh press on exit.
        held = input.jump;
        runHeld = input.run;
        --recovery;
        return;
    }
    ticks += !firstStep && !growthDelay && deathTicks <= 1;
    growthDelay = 0;
    auto &p = player;
    if (deathTicks) {
        // StartDeadPose pauses the player, then StartDeathRise launches
        // vertically before relinquishing the current attempt.
        ++deathTicks;
        if (deathTicks == deathPause + 1) {
            p.vy = submergedDeath ? -0x3000 : -0x3400;
        } else if (submergedDeath && deathTicks > deathPause + 1 + deathFlight) {
            // The DS removes a life at the end of this timer. The port
            // resumes at the checkpoint without going through the map.
            respawn();
        } else if (deathTicks > deathPause + 1) {
            // SlotPlayer::AdvanceDeathRiseAndFall applies the previous
            // speed before selecting the next band, including the slow apex.
            int acceleration = p.vy < -0x2800 ? 0x100 : p.vy < -0x800 ? 0x400 : p.vy < 0x800 ? 0xc0 : 0x580;
            p.y += p.vy;
            p.vy = std::min(submergedDeath ? unit : 4 * unit, p.vy + acceleration);
            if (!submergedDeath && p.row() > viewOrigin().y + 216) {
                respawn();
            }
        }
        return;
    }
    if (roomRules.encounter) {
        if (boss.phase == TowerBoss::Intro) {
            // Input is locked for the 61-frame ready animation at half speed.
            // Only the grounded part stops the level clock.
            auto before = p;
            if (!p.grounded || course->tiltPlatform || course->stoneArena()) {
                p.vy = gravity(form, p.vy, false);
                move<Probes::Player>(p);
                if (course->tiltPlatform) {
                    advanceTilt(before);
                } else if (course->stoneArena()) {
                    advanceStones(viewOrigin(), before);
                }
            } else {
                p.vy = 2 * unit - gVerticalAccelerationTables[0][0];
            }
            if (++boss.frame >= 122 && p.grounded) {
                boss.start(TowerBoss::Ready);
            }
            return;
        }
        if (boss.phase == TowerBoss::Hurt && boss.frame < KOOPA_JR_PLAYER_RELEASE_FRAMES - 1) {
            held = input.jump;
            runHeld = input.run;
            advanceBoss(p.x, p.y, false);
            return;
        }
        if (boss.phase == TowerBoss::Defeat && !course->finalArena()) {
            input = {};
        }
    }
    if (sledgeHold) {
        --sledgeHold;
        input = {};
        p.vx = 0;
    }
    if (net.vine && advanceVine(input)) {
        return;
    }
    if (transit.rising) {
        // AdvanceRiseUntilFalling ignores steering and jump release.
        p.vy = gravity(form, p.vy, true);
        p.x += p.vx;
        p.y += p.vy;
        transit.rising = p.vy <= 0;
        if (exitProtection) {
            --exitProtection;
        }
        held = input.jump;
        runHeld = input.run;
        spinningTurn = ticks & 63;
        return;
    }
    if (!turntables.empty() && rideTurntable(input)) {
        return;
    }
    // AdvanceSpinUntilCollected consumes the preceding contact pass.
    // Use the position before this tick's movement, even on pipe entry.
    // Uncollected coins share one turn value. Latch it here so pauses
    // freeze their poses even when ticks advances for another handler.
    spinningTurn = ticks & 63;
    // Hanging can move joint 5 into a neighboring pickup band while
    // the player's origin stays outside. Check the few coins directly.
    if (movingCoins || (starCoinBands & pickupBand(player.column())) || form == Form::Mega ||
        (starCoinBands && ledge.below())) {
        updateStarCoins();
    }
    if (form == Form::Mega) {
        advanceMega(input);
        return;
    }
    if (roomRules.passages && cannon.phase == Cannon::Free && pound.phase == GroundPound::Phase::None &&
        enterPassage(input)) {
        return;
    }
    bool turning = turnTicks != 0;
    wasGrounded = p.grounded;
    if (protection) {
        --protection;
    }
    if (exitProtection) {
        --exitProtection;
    }
    // SlotPlayer clears the attack chain during the last ten ticks.
    // Picking up another Star before then only refreshes the timer.
    if (star && --star <= starChainEnd) {
        starChainCount = 0;
    }
    auto old = viewOrigin();
    if (!plantShots.empty()) {
        // Diagonal projectiles test the player before this tick's movement.
        const auto &box = playerRect(form);
        if (advancePlantShots(old, box.halfWidth, box.halfHeight)) {
            return;
        }
    }
    if (!springs.empty()) {
        selectSprings(old.x);
    }
    // A launched object can despawn while the player's throw continues.
    if (carry.facing && !carryingObject()) {
        carry.advance(swimming);
    }
    bool pendingKoopas = false;
    if (!koopas.empty()) {
        pendingKoopas = updateKoopas(old.x, false, input.run);
        if (deathTicks || transform) {
            return;
        }
    }
    if (reserveBox.timer) {
        advanceReserve();
    }
    if (!items.empty() || !bumps.empty()) {
        updateRewards();
    }
    if (!toggles.empty() && toggles.back().roulette()) {
        updateRoulette(old);
    }
    if (snow.buried) {
        snow.control(input, p.grounded);
    }
    if (pursuit.lock && --pursuit.lock >= 16) {
        input = {};
    }
    int startFacing = facing;
    bool pressed = input.jump && !held;
    bool guided = cannon.phase != Cannon::Free;
    if (guided) {
        advanceCannon();
    }
    if (slipping) {
        // AdvanceSlip ignores a new jump on the forced slope. Once on
        // flat ground, jumping is available before steering resumes.
        if (slipDelay == SLOT_PLAYER_END_CHECK_DELAY_FRAMES) {
            pressed = false;
        }
        if (slipDelay) {
            --slipDelay;
        }
        if (pressed || (!slipDelay && input.vertical <= 0 && (input.direction || input.vertical))) {
            setSlipping(false);
            slideBoost = false;
            slipDelay = 0;
        }
    }
    bool spinning = spin.active || (spin.driven && p.grounded && pressed);
    bool dropping = slideDrop != 0;
    // The swim and paddle poses halve the usual centre offset. Use
    // the preceding pose to test the surface before changing handlers.
    int centre = powerRecord(form).mHeight >> (swimming ? 2 : 1);
    // The sewer surface moves after RefreshSurfaceFlags. AdvanceSwim
    // consumes that contact on the next update, even on a falling edge.
    bool submerged = course->underwater || (course->water && p.y - centre >= waterContactLevel());
    bool surfacing = swimming && !submerged && p.vy <= 0;
    if (!submerged) {
        swimming = swimRebound = false;
        submergedTicks = 0;
    }
    if (hanging && (input.vertical > 0 || (flags(p.x, p.y - height()) & 0xf000) != 0x6000)) {
        hanging = false;
        // Down releases the bar. The same press cannot start a dive.
        downHeld = input.vertical > 0;
        p.vy = 0;
    }
    if (pendulum.grip && pressed) {
        int speed = scaled(pendulum.dx, 0x1800) + input.direction * 0x1800;
        if (!speed) {
            speed = stats.mNoRunSpeed * facing;
        }
        facing = speed < 0 ? -1 : 1;
        p.vx = facing * std::clamp(std::abs(speed), 0x800, 0x4000);
        p.vy = -0x2000;
        forcedRise = SLOT_PLAYER_NO_GRAVITY_FRAMES;
        jumping = true;
        pendulum.grip = 0;
        pendulum.cooldown = 10;
    }
    bool climbing =
        roomRules.climbable && !guided && pound.phase == GroundPound::Phase::None && advanceNet(input, pressed);
    bool ridingCloud = riddenCloud >= 0 && steerCloud(input, pressed);
    bool controlled = climbing || guided || ridingCloud || ledge.phase != Ledge::Free;
    if (form == Form::Shell) {
        updateShell(input, !controlled && !submerged && !spinning && !hanging && !pendulum.grip &&
                               !jumpBoard.timer && !carryingObject() && pound.phase == GroundPound::Phase::None);
    }
    if (roomRules.icy && !blueShell.active) {
        // TryStartSlipOnSlideSlope enters the attack from Down. Ice
        // alone does not force it. Keep the downhill direction until
        // the player jumps or releases into a turn.
        if (input.vertical > 0 && p.grounded && floorShape != flat && !controlled &&
            pound.phase == GroundPound::Phase::None && !pressed && !slipping) {
            crouched = false;
            setSlipping(true);
            facing = slopeSteps[floorShape].sine < 0 ? 1 : -1;
            skidding = false;
        }
    }
    if (roomRules.canCrouch && form != Form::Shell) {
        // Probe pipe entrances first. Once inside a low passage the
        // standing side and head probes must clear before rising.
        if (crouched && input.vertical <= 0) {
            int top = p.y - standingBounds(form)[1].mThirdValues[0];
            if (!((flags(p.x - 7 * unit, top) | flags(p.x + 7 * unit, top)) & solid)) {
                crouched = false;
            }
        }
        if (input.vertical > 0 && p.grounded && floorShape == flat && !controlled && !slipping && !jumpBoard.timer &&
            pound.phase == GroundPound::Phase::None) {
            crouched = true;
        }
    }
    bool pounding = !crouched && !controlled && !pendulum.grip && !jumpBoard.timer && !hanging && !submerged &&
                    !spinning && !dropping && !carryingObject() && advancePound(input);
    if (pounding) {
        jumpChain = 0;
        jumping = false;
    }
    if (wallCooldown) {
        --wallCooldown;
    }
    // The jump timer survives a gap in contact. Only an active
    // slide can change gravity during that interval.
    if (frameGrace && (--frameGrace == 0 || p.grounded || spinning || guided || pounding)) {
        frameSide = frameGrace = 0;
    }
    const bool frameJump = pressed && frameSide && !wallCooldown;
    // AdvanceWallJump turns the player around for one step. The
    // takeoff speed then stays fixed until the last part of the rise.
    if (wallRising && p.vy > -0xc00) {
        wallRising = false;
    }
    if (spinning || guided || ridingCloud || pounding) {
        wallLaunch = wallRising = false;
    }
    if (pendulum.grip) {
        p.vx = p.vy = 0;
    } else if (ledge.phase != Ledge::Free) {
        moveOnLedge(input, pressed);
    } else if (jumpBoard.timer) {
        // AdvancePlayerLaunch clears movement input during compression.
        // A fresh press, or releasing a jump held at contact, boosts it.
        if (pressed || (jumpBoard.held && !input.jump)) {
            jumpBoard.boosted = true;
        }
        p.vx = 0;
        if (jumpBoard.timer == 17) {
            p.vy = 2 * unit;
        } else if (jumpBoard.timer >= 14) {
            p.vy = 0;
        } else {
            p.vy = gravity(form, jumpBoard.timer == 3 ? 0 : p.vy, false);
        }
    } else if (hanging) {
        // SlotPlayer::AdvanceMonkey starts with a stationary grip. A
        // full stride uses two 20-frame clips, played at 1x or 1.5x.
        p.vx = p.vy = 0;
        if (input.direction) {
            facing = input.direction;
            if (handFrame) {
                p.vx = facing * (input.run ? 0x1200 : 0xe00);
                handFrame = 1 + (handFrame - 1 + (input.run ? 3u : 2u)) % 80;
            } else {
                handFrame = 1;
            }
        } else {
            handFrame = 0;
        }
    } else if (submerged && !guided) {
        swim(input, pressed);
        if (pursuit.lock > 60) {
            p.vx = pursuit.pushX;
            p.vy = pursuit.pushY;
        }
    } else if (surfacing) {
        alwaysRise = true;
        p.vy = gravity(form, -stats.mJumpSpeedFlagClear, true);
        p.vx = accelerate(p.vx, input, false, flat);
        jumping = true;
    } else if (dropping) {
        if (slideDrop > 1) {
            --slideDrop;
        } else {
            p.vy = gravity(form, p.vy, false);
        }
    } else if (blueShell.active) {
        moveShell(pressed, input.jump);
    } else if (crouched && p.grounded && !pressed) {
        // AdvanceSquat coasts toward rest, including ice friction.
        bool ice = (flags(p.x, p.y) & 0xf000) == 0x1000;
        p.vx = accelerate(p.vx, {}, true, flat, 0, false, false, ice);
        p.vy = gravity(form, p.vy, false);
        skidding = false;
    } else if (slipping && p.grounded) {
        int target = floorShape == flat ? 0 : (slopeSteps[floorShape].sine < 0 ? 4 : -4) * unit;
        int delta = floorShape == flat ? gAccelerationTable.mInAirBrakeAcceleration
                                       : gNotUphillInputSpeedPerCallTable[gSlopeClassByShape[floorShape]];
        p.vx = slideBoost ? target : p.vx + std::clamp(target - p.vx, -delta, delta);
        slideBoost = false;
        p.vy = gravity(form, p.vy, false);
    } else if (spinning) {
        advanceSpin(input);
    } else if (sinking && !pounding && !guided) {
        // SlotPlayer::UpdateTargetSpeedByDirectionTable caps movement
        // in the sand. Submerging the player's centre shortens the jump.
        if (input.direction) {
            facing = input.direction;
        }
        p.vx = std::clamp(accelerate(p.vx, input, true, flat, 0), -0x400, 0x400);
        jumpStage = jumpChain = 0;
        jumping = pressed;
        if (pressed) {
            sandJump = true;
            bool deep = (flags(p.x, p.y - height() / 2) & 0xf000) == 0x3000;
            p.vy = -(deep ? stats.mJumpSpeedFlagSet : stats.mJumpSpeedFlagClear);
        }
    } else if (slideSide && pressed && !pounding && !guided) {
        facing = -slideSide;
        wallLaunch = true;
        stompChainCount = 0;
        p.vx = accelerate(0, input, false, flat, 0);
        p.vy = 0;
        jumpChain = groundTimer = 0;
    } else if (wallLaunch || wallRising || frameJump) {
        if (frameJump && !wallLaunch) {
            // TryStartWallSlideOrJump can launch directly from a
            // buffered contact without the slide's turnaround step.
            facing = -frameSide;
            stompChainCount = jumpChain = groundTimer = 0;
            wallLaunch = true;
        }
        if (wallLaunch) {
            frameSide = frameGrace = 0;
            wallLaunch = false;
            wallRising = true;
            wallCooldown = SLOT_PLAYER_WALL_JUMP_REPEAT_FRAMES;
            p.vx = facing * stats.mWallJumpMoveSpeed;
            p.vy = -0x3800;
        }
        p.vy = gravity(form, p.vy, input.jump);
    } else if (!controlled && !pounding) {
        if (skidding && (!p.grounded || !input.direction || input.direction * p.vx >= 0)) {
            // Releasing the pad while turning on the ground preserves
            // the new facing for SlotPlayer::UpdateAccelerationBySpeed.
            if (p.vx && (!roomRules.cloud || input.direction || !p.grounded)) {
                facing = p.vx > 0 ? 1 : -1;
            }
            skidding = false;
        }
        if (input.direction) {
            // AdvanceFacingReversal uses the turn animation at running
            // speed. Its target stays zero until the player stops.
            if (landing < 0 && input.direction != facing && p.grounded && input.direction * p.vx <= 0) {
                if (std::abs(p.vx) >= 0x2800) {
                    // A pivoting seesaw retains the turn animation's
                    // braking even while the board carries the player.
                    skidding = !riding || ridingSeesaw || roomRules.treetops || course->wheelRoom();
                } else {
                    // AdvanceSquat starts turning on the release step.
                    turned = 0;
                    // Releasing a wall on a landing allows immediate acceleration.
                    bool atWall = !p.vx && roomRules.sewer && !course->upperWaterSwitch &&
                                  (flags(p.x, p.y) & 0x80000000u) &&
                                  (flags(p.x + (facing < 0 ? -9 : 8) * unit, p.y - 4 * unit) & solid);
                    if (!p.vx && course->ghostSideRoom() && course->viewId == 2) {
                        atWall = flags(p.x + (facing < 0 ? -9 : 8) * unit, p.y - 4 * unit) & solid;
                    }
                    // On the flooded room's upper one-way ledge the player
                    // turns in place before accelerating away from the wall.
                    turnTicks = atWall ? 0 : downHeld && !p.vx ? 2 : 3;
                }
            }
            facing = input.direction;
        }
        // TryLandFromFall holds the horizontal speed after an upward correction
        // onto a ledge. AdvanceFallLandedStep releases at animation frame ten
        // with input, or at the end of the 34-frame clip at double speed.
        // Jumping straight off the brick cancels the landing before
        // it can zero the horizontal speed for another update.
        if (landing >= 0 && !(pressed && p.grounded && course->stairs.event)) {
            p.vx = 0;
            if (landing >= (input.direction ? 10 : 34)) {
                landing = -1;
            } else {
                landing += 2;
            }
        }
        // TryStartJumpOrSwimStroke requires current floor contact.
        // The contact timer only delays the fall after a step off.
        if (p.grounded && pressed) {
            landing = -1;
            // RefreshJumpChain and RefreshJumpVelocityY. Only a full-speed
            // takeoff inside the landing window advances the chain.
            int speed = std::abs(p.vx);
            jumpStage =
                jumpChain && speed >= stats.mRunSpeed && jumpStage < SLOT_PLAYER_JUMP_STAGE_THIRD ? jumpStage + 1 : 0;
            // StartJumpAnimation picks a sound for the second jump.
            // The traveling mushrooms draw from that same stream.
            if (roomRules.treetops && jumpStage == SLOT_PLAYER_JUMP_STAGE_SECOND) {
                capRandom.advance();
            }
            jumpChain = 0;
            jumping = true;
            int launch =
                stats.mJumpSpeed + (speed >= stats.mRunSpeed ? 0x480 : gJumpSpeedAddBySpeedRow[(speed >> 11) & 15]);
            // SlotPlayer::ComputeContactJumpSpeed scales the entire
            // launch, including the running bonus, before takeoff.
            if (form == Form::Mini) {
                launch = scaled(launch, 0xd00);
            }
            p.vy = jumpStage == SLOT_PLAYER_JUMP_STAGE_THIRD ? -scaled(launch, tripleJumpScale) : -launch;
            p.vx += liftSpeed;
            if (ropeJump) {
                jumpStage = 0;
                p.vy = -stats.mJumpSpeed;
                forcedRise = ropeJump;
            }
        }
        bool ice = roomRules.icy && p.grounded && !riding && p.vy >= 0 && (flags(p.x, p.y) & 0xf000) == 0x1000;
        if (skidding && p.grounded && p.vy >= 0) {
            // The first grounded step after a fast slide brakes toward
            // run speed before the slower turn animation takes over.
            int brake = std::abs(p.vx) > stats.mRunSpeed && course->stairs.event
                            ? gAccelerationTable.mBrakeAcceleration << 2
                            : gAccelerationTable.mTurnAcceleration;
            if (ice) {
                brake = scaled(brake, 0x600);
            }
            p.vx -= std::clamp(p.vx, -brake, brake);
            if (!p.vx) {
                skidding = false;
                turnTicks = 8;
                turned = 7;
            }
        } else if ((turnTicks || ((roomRules.dune || roomRules.cloud) && !input.direction && facing * p.vx < 0)) &&
                   p.grounded && p.vy >= 0) {
            int brake = turnTicks == 3 ? gAccelerationTable.mDefaultAcceleration
                                       : gAccelerationTable.mAgainstFacingAcceleration;
            if (ice) {
                brake = scaled(brake, 0x300);
            }
            if (riding && roomRules.battery && floorShape != flat) {
                brake = scaled(brake, gSlopeBrakeScales[floorShape][p.vx < 0]);
            }
            p.vx -= std::clamp(p.vx, -brake, brake);
            // Releasing the pad mid-turn still brakes against facing.
            if (turnTicks) {
                --turnTicks;
            }
        } else if (turned && p.grounded && p.vy >= 0 && input.direction == facing) {
            // UpdateAccelerationDuringFacingReversal uses 0x400 while
            // PLAYER_ANIMATION_TRNED plays after the eight-tick pause.
            p.vx += facing * 0x400;
            --turned;
        } else if (slideFall && !p.grounded && !pressed && std::abs(p.vx) >= stats.mRunSpeed && course->stairs.event) {
            // The first air step clamps a fast slide to run speed,
            // then adds one step of acceleration in the travel direction.
            if (groundTimer == SLOT_PLAYER_GROUND_CONTACT_FRAMES - 1) {
                int limit = stats.mRunSpeed + flatAcceleration(p.vx, input, false);
                p.vx = std::clamp(p.vx, -limit, limit);
            }
        } else if (ropeJump && p.vy >= 0) {
            // SlotPlayer::UpdateTargetSpeed always selects the normal
            // walking table while balanced on a rope, even with Run.
            int target =
                input.direction * scaled(stats.mNoRunSpeed, gSlopeRunScales[floorShape][2 + (input.direction < 0)]);
            if (target && (target > 0 ? p.vx > target : p.vx < target)) {
                p.vx = target;
            }
            int step = gAccelerationTable.mFlaggedGroundSpeedPerCall;
            p.vx += std::clamp(target - p.vx, -step, step);
        } else {
            turnTicks = turned = 0;
            p.vx = accelerate(p.vx, input, p.grounded && p.vy >= 0, p.grounded ? floorShape : flat,
                              riding ? boardAngle : 0, false, riding && roomRules.battery, ice);
        }
        if (startFall) {
            p.vy = 0;
            startFall = false;
        }
        if (bellows.dropping) {
            p.vy = std::min(p.vy - gVerticalAccelerationTables[0][0], -gVerticalTargetTables[0][3]);
        } else if (slideSide && wallGrace && !p.grounded) {
            int target = -gVerticalTargetTables[0][2];
            int delta = -gVerticalAccelerationTables[0][0];
            p.vy += std::clamp(target - p.vy, -delta, delta);
        } else if (forcedRise) {
            --forcedRise;
        } else {
            // TryJumpWithSpeedIgnoreJumpKey keeps a spring launch
            // independent of held input through the fast rise bands.
            springRise &= p.vy < -0x1800;
            // A breach or jump board selects rise bands even after release.
            alwaysRise &= p.vy < 0;
            p.vy = gravity(form, p.vy, alwaysRise || (input.jump && !springRise));
        }
    }
    // The surface drift stops on takeoff, but the speed cap
    // persists until the feet leave the sand or land again.
    if (sandJump && !sinking) {
        sandJump = !p.grounded && (flags(p.x, p.y) & 0x8000f000u) == 0x80003000u;
        if (sandJump) {
            p.vx = std::clamp(p.vx, -0x400, 0x400);
        }
    }
    held = input.jump;
    downHeld = !input.direction && input.vertical > 0;
    // A fireball can still be in flight after losing the power-up.
    if (!shots.empty() || fireMotion.facing || (form == Form::Fire && input.run && !runHeld)) {
        bool available = form == Form::Fire && (!controlled || ridingCloud) && !pounding && !carryingObject() &&
                         !carry.facing && !pendulum.grip && !jumpBoard.timer && !hanging && !spinning && !crouched &&
                         !slipping && !sliding() && (p.grounded || jumpStage != SLOT_PLAYER_JUMP_STAGE_THIRD);
        updateShots(available, input.run && !runHeld, startFacing);
    }
    runHeld = input.run;
    // Release the stair collision before probing the leading foot.
    // The initial fade image still lasts a full update.
    bool lowering =
        stairs.raised && std::ranges::none_of(sandButtons, [](const Button &button) { return button.remaining > 1; });
    if (lowering) {
        setStairs(false, stairs.step);
    }
    bool falling = !p.grounded && !groundTimer;
    const Body before = p;
    bool diving = pound.phase == GroundPound::Phase::Dive;
    int pipeSide = 0;
    if (!guided || (cannon.phase == Cannon::Launch && cannon.frame)) {
        // Movement speed is relative to the belt. Carry it into the
        // jump once and keep the same wall probes as normal walking.
        int belt = roomRules.conveyors ? beltSpeed(p) : 0;
        p.vx += belt;
        if (move<Probes::Player>(p)) {
            if (deathTicks || transform) {
                return;
            }
            // Resolving a fractional side overlap doesn't start a hard landing.
            falling = false;
        }
        if (roomRules.conveyors) {
            if (belt && before.vy >= 0 && p.vx == before.vx + belt) {
                p.vx = before.vx;
            } else if (!belt && p.grounded) {
                landOnBelt(p.vx, beltSpeed(p));
            }
        }
        if (climbing) {
            resolveNet();
        }
        if (doorStartup && !p.grounded) {
            // A free door exit takes four startup steps. Vertical speed
            // becomes visible to the motion handler on the third step.
            p.y = before.y - gVerticalAccelerationTables[0][0];
            p.vy = doorStartup > 2 ? 0 : -gVerticalAccelerationTables[0][0];
            --doorStartup;
        } else if (!before.grounded) {
            doorStartup = 0;
        }
        // Landing on a moving slope while steering against the airborne
        // velocity starts the same short turn as a grounded reversal.
        if (roomRules.battery && riding && !before.grounded && p.grounded && p.vx * input.direction < 0) {
            turnTicks = 3;
        }
        if (!course->cannons.empty() && !guided && !ridingCloud) {
            pipeSide = touchCannon(before.x, before.y, input);
        } else if (!batteries.empty()) {
            pipeSide = touchBatteries(before);
        }
    }
    if (roomRules.ledges) {
        landOnLedge(before);
    }
    if ((roomRules.nets && advanceNetKoopas(old, diving)) || (net.lowest && touchSparks())) {
        return;
    }
    // Upward-facing tower spikes are solid tile 0x124. Damage
    // follows floor resolution, including the two side foot sensors.
    if (p.grounded && roomRules.spikeFloor && !star && !protection && !exitProtection &&
        (flags(p.x - 5 * unit, p.y) == 0x10010002 || flags(p.x + 4 * unit, p.y) == 0x10010002)) {
        if (!largeBody(form)) {
            die();
        } else {
            pound = {};
            changeForm(Form::Small);
            protection = 60;
        }
        return;
    }
    bool gateContact = false;
    if (roomRules.chute) {
        gateContact = advanceChute(before, diving);
        diving = pound.phase == GroundPound::Phase::Dive;
    }
    if (course->water) {
        if (form == Form::Mini) {
            // FlagTinyOutsideWater is armed on a run, jump or fall above
            // the surface. AdvanceGroundStopped lets it expire at rest.
            const int surface = course->water->level * unit - waterRise;
            if (submerged || pounding || crouched || controlled || (before.vy < 0 && !p.vy && p.y >= surface)) {
                miniSurfaceTicks = 0;
            } else if (before.vy < 0 || (before.grounded ? before.vx != 0 : before.y <= surface)) {
                miniSurfaceTicks = SLOT_PLAYER_FLAG_CLEAR_FRAMES;
            } else if (before.grounded && miniSurfaceTicks) {
                --miniSurfaceTicks;
            }
            // A submerged slope can snap the feet down and zero vy in
            // move(). Use the approach speed for RefreshSurfaceFlags and
            // the same fixed12 height as swimming, before the tide moves.
            if (miniSurfaceTicks && before.vy > 0 && p.y >= surface) {
                p.y = surface;
                p.vy = 2 * unit;
                p.grounded = true;
                floorShape = flat;
                groundTimer = 0;
                startFall = false;
            }
        }
        advanceWater(before);
    } else if (course->waterSwitch && course->underwater) {
        advanceCurrentSwitch(before);
    }
    if (!turntables.empty()) {
        landOnTurntable(before);
    }
    if (!growingBlocks.empty() || course->fingerTarget) {
        advanceBlocks(before, old.x, diving);
    }
    if (lowering && before.grounded && !p.grounded && p.vy > 0 && !groundTimer) {
        // Losing the step against a wall starts a fall without the usual grace period.
        startFall = true;
    }
    if (roomRules.timedTerrain) {
        if (!dipFloor.empty()) {
            advanceDippingSurface(before, diving);
        }
        if ((diving || spin.diving) && p.grounded && !course->blueTiles.empty()) {
            for (size_t i = 0; i < sandButtons.size(); ++i) {
                auto at = course->sandSwitches[i];
                auto &button = sandButtons[i];
                if (at.blue && at.hidden && !button.revealed && p.y == (at.y + 16) * unit && p.x >= (at.x - 4) * unit &&
                    p.x < (at.x + 21) * unit && flags(at.x * unit, p.y) == brick) {
                    replace(at.x * unit, p.y, 0x18);
                    button.revealed = true;
                    button.drop = 32 * unit;
                    button.speed = 1;
                }
            }
        }
        if (input.vertical < 0 && course->stairs.doorSwitch && !controlled && !pounding && !turning &&
            enterTimedDoor(before)) {
            return;
        }
        advanceSand(before, lowering);
    }
    // The entry probe runs after motion. The plunge brake is already
    // visible on this tick, before AdvanceSwim starts on the next one.
    if (course->water && !submerged && !p.grounded && p.vy > 0x3000 &&
        (course->upperWaterSwitch || roomRules.dune || course->netArena()) &&
        p.y - centre >= waterContactLevel()) {
        p.vy = unit;
    }
    if (dropping && p.grounded) {
        slideDrop = 0;
        setSlipping(floorShape != flat);
    } else if (slipping && (!p.grounded || pressed || (!p.vx && !slipDelay))) {
        slideFall = !p.grounded && !pressed;
        if (p.grounded && !p.vx && !pressed) {
            p.vy = 0;
        }
        setSlipping(false);
        slipDelay = 0;
    }
    if ((slipping || slideFall) && p.grounded && floorShape == flat) {
        if (slideFall && input.direction * p.vx < 0 && course->stairs.event) {
            skidding = true;
        }
        p.vy = 0;
        slideFall = false;
    }
    if (p.grounded || p.vy <= 0 || spinning || pounding || controlled || submerged) {
        slideSide = wallGrace = 0;
    } else {
        // An established slide under a low overhang lasts until the
        // foot sensor is within one tile of the floor.
        // In the wheel room the player can reach the opposite wall
        // before the repeat timer expires. Persistent contact feeds
        // the next step, which decrements the timer before gravity.
        bool heldWall = wallCooldown == 1 && p.x == before.x && !p.vx && before.vx * input.direction > 0 &&
                        course->wheelRoom();
        bool towardWall = !blueShell.active && (!wallCooldown || heldWall) && input.direction;
        // The one-way landings in the vertical sewer shafts break a
        // wall slide within one tile, just as the solid floor does.
        bool landingBelow = roomRules.lowLanding && (flags(p.x, p.y + tileSize) & 0x80000000u);
        bool holdSlide = roomRules.holdSlide;
        auto below = towardWall || (wallGrace && holdSlide) ? flags(p.x, p.y + tileSize) : 0u;
        bool atFloor = landingBelow || (below & solid) || (below & 0x8000f000u) == 0x80003000u;
        if (wallGrace && (!--wallGrace || landingBelow || (holdSlide && atFloor))) {
            slideSide = 0;
        }
        // A pipe side is a live collider. It slows the fall only
        // while in contact, until the last tile above the floor.
        if (towardWall && pipeSide == input.direction && !atFloor) {
            slideSide = pipeSide;
            wallGrace = 1;
        }
        // The wall contact sensor reaches a pixel beyond the correction
        // probe. Slide speed stays active briefly when steering away.
        // In the last two tiles of a fall the sensor alone is not
        // enough. Brake only if the wall stopped the horizontal step.
        // A launch off the returning switch can hit the ceiling
        // while leaning into the wall. The slide starts only after
        // the top of the player has cleared the underside.
        if (towardWall && !atFloor &&
            (p.vy >= -gVerticalTargetTables[0][2] ||
             (roomRules.insetProbes && before.vx * input.direction > 0 && !p.vx)) &&
            !(course->stairs.event && (flags(p.x, p.y - height()) & solid))) {
            int probe = p.x + (input.direction < 0 ? -9 : 8) * unit;
            bool shortDrop = flags(p.x, p.y + 2 * tileSize) & solid;
            bool contact =
                before.vx * input.direction > 0 && (before.x + before.vx != p.x || (roomRules.battery && !p.vx));
            int upperProbe = crouched                ? squatBounds(form)[2].mSecond
                             : roomRules.insetProbes ? (form == Form::Mini    ? 6
                                                        : form == Form::Small ? 11
                                                                              : 19) *
                                                           unit
                                                     : height();
            if ((!shortDrop || contact) && (flags(probe, p.y - 4 * unit) & flags(probe, p.y - upperProbe) & solid)) {
                p.vx = 0;
                wallGrace =
                    shortDrop && !(holdSlide && slideSide == input.direction) ? 1 : SLOT_PLAYER_WALL_JUMP_FRAMES - 1;
                slideSide = input.direction;
            }
        }
    }
    // Tile pickups precede the platform pass. A horizontal lift can
    // move the rider out of the coin column on the same tick.
    if (!course->scrollPath.empty()) {
        // View bounds apply to tile motion before the lift's carry.
        p.x = std::clamp(p.x, scroll.x.pos, scroll.x.pos + 256 * unit);
    }
    if (roomRules.movingPlatforms & hasPathWiggler) {
        p.x = std::min(p.x, std::max((course->left + 256) * unit, pathWiggler.x + 80 * unit));
    }
    int tileX = p.x, tileY = p.y;
    bool lifted = false;
    if (!stones.empty()) {
        bool canSlide = !p.grounded && p.vy > 0 && !wallCooldown && !spinning && !pounding && !guided;
        lifted = advanceStones(old, before, canSlide ? input.direction : 0);
        if (deathTicks || transform) {
            return;
        }
    }
    if (hasMechanisms(ChainPosts)) {
        advanceChainChomps(old, before, diving);
        if (deathTicks || growthDelay || transform) {
            return;
        }
    }
    if (!launchers.empty()) {
        advanceLaunchers(before.x, before.y);
    }
    if (auto platforms = roomRules.movingPlatforms) {
        bool steppedOff = riding && !p.grounded && p.vy >= 0;
        riding = ridingSeesaw = false;
        if (platforms & hasWaveFloor) {
            waveFloor.advance();
            if (waveFloor.land(*course->waveFloor, before, p)) {
                riding = true;
                floorShape = flat;
                groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
            }
        }
        if (platforms & hasSnake) {
            auto &path = course->snake;
            advanceSnake(before, path, snake);
            if (path.second && !deathTicks) {
                advanceSnake(before, *path.second, secondSnake);
            }
            if (deathTicks) {
                return;
            }
        }
        if (platforms & hasPathWiggler) {
            advancePathWiggler();
        }
        if (platforms & hasShiftingLift) {
            advanceShiftingLift(before, diving);
        }
        if (platforms & hasShaftLift) {
            advanceShaftLift(before);
        }
        if (platforms & hasLogs) {
            advanceLogs(before);
            if (deathTicks) {
                return;
            }
        }
        if (platforms & hasIslets) {
            advanceIslets(old.x, before);
        }
        if (platforms & hasTilt) {
            advanceTilt(before);
        }
        if (platforms & hasCloudPlatform) {
            for (std::size_t i = 0; i < cloudPlatforms.size(); ++i) {
                if (cloudPlatforms[i].advance(course->cloudSpans[i], p, before, diving)) {
                    riding = true;
                    boardAngle = 0;
                    floorShape = flat;
                    groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
                }
            }
        }
        if (platforms & hasDrawbridge) {
            for (unsigned i = 0; i < drawbridges.size(); ++i) {
                if (drawbridges[i].advance(course->drawbridges[i], old.x, p, before, boardAngle)) {
                    riding = true;
                    floorShape = boardShape(boardAngle);
                    groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
                }
            }
        }
        if (platforms & hasSwingDeck) {
            advanceDecks(before);
        }
        if (platforms & hasSeesaw) {
            advanceBoards(old.x, before.x, before.y);
            if (!swings.empty()) {
                advanceSwings(before, input);
            }
        }
        if ((platforms & hasPulse) && !riding && p.vy >= 0 && landOnPulse(*course, ticks, p, boardAngle)) {
            riding = true;
            floorShape = boardShape(boardAngle);
            p.vy = GetSlopeClassForAngle(boardAngle) ? 0 : 2 * unit;
            groundTimer = p.vy ? SLOT_PLAYER_GROUND_CONTACT_FRAMES : 0;
        }
        if (platforms & hasHeightMushroom) {
            advanceHeightMushrooms(old.x);
        }
        if (platforms & hasRockingMushroom) {
            advanceMushrooms(old.x, old.y);
        }
        if (platforms & hasPulley) {
            advancePulleys(old.x);
        }
        if (platforms & hasRope) {
            advanceRopes();
        }
        if (platforms & hasLift) {
            advanceLifts(old.x, before.y);
            if (course->wheelBonus()) {
                const int reach = standingBounds(form)[2].mThirdValues[0];
                const int direction = pounding || guided ? 0 : input.direction;
                if (int side = contactFrames(before, direction, reach)) {
                    frameSide = side;
                    frameGrace = SLOT_PLAYER_WALL_JUMP_FRAMES;
                    if (wallCooldown <= 1) {
                        slideSide = side;
                        wallGrace = SLOT_PLAYER_WALL_JUMP_FRAMES - 1;
                    }
                }
                if (deathTicks) {
                    return;
                }
            }
            // Apply the same ceiling trap as a rising stone. Test the
            // carried position, after the old floor has been sampled.
            if (riding && course->liftTower() && p.y < before.y && (flags(p.x, p.y - height()) & solid)) {
                die();
                return;
            }
            if (riding && slideFall && course->stairs.event) {
                // Lift contacts arrive after the tile landing checks.
                // Coasting preserves the slide. Opposing input starts
                // a grounded reversal on the moving surface.
                slideFall = false;
                setSlipping(!input.direction);
                skidding = input.direction * p.vx < 0;
                p.vy = 0;
            }
            if (riding && (!course->scrollPath.empty() || course->stairs.event)) {
                groundTimer = SLOT_PLAYER_GROUND_CONTACT_FRAMES;
            }
            if (riding) {
                floorShape = flat;
            }
        }
        if (platforms & hasWheel) {
            advanceWheels(old.x, old.y, before.y);
            if (riding) {
                floorShape = flat;
            }
        }
        if (platforms & hasSquareLift) {
            advanceSquares(old.x, old.y);
        }
        if (platforms & hasBlockhopper) {
            advanceHoppers(old.x, before);
            if (deathTicks || transform) {
                return;
            }
        }
        if (platforms & hasSnow) {
            advanceSnow(before, old.x, diving);
            if (deathTicks || transform) {
                return;
            }
            if (riding) {
                floorShape = flat;
            }
        }
        // Moving blocks support a rider across ticks. Resolve them after
        // clearing the previous platform contact, just like advanceSnow.
        if (platforms & hasMovingBlocks) {
            advanceBlocks(before, old.x, diving);
            if (strips.empty() && !course->stripBlocks.empty()) {
                roomRules.movingPlatforms &= ~hasMovingBlocks;
            }
            if (riding) {
                floorShape = flat;
            }
        }
        if (steppedOff && !riding && !groundTimer) {
            startFall = true;
        }
    }
    if (!springs.empty()) {
        advanceSprings(before.y, pressed);
    }
    if (boardMotion.active) {
        advanceJumpBoard(input);
    }
    if (course->bellows && touchBellows(before.y, diving)) {
        return;
    }
    if (!thwomps.empty()) {
        advanceThwomps(old.x);
        if (deathTicks || transform) {
            return;
        }
    }
    if (course->lava) {
        advanceLava(old);
        if (deathTicks || transform) {
            return;
        }
    }
    if (p.grounded) {
        stompChainCount = 0;
        if (p.vx && (jumping || (course->water && !wasGrounded && !submerged))) {
            facing = p.vx < 0 ? -1 : 1;
        }
        spin.active = spin.diving = false;
        spin.tornado = nullptr;
        forcedRise = boostWindow = 0;
        springRise = alwaysRise = false;
    }
    if (jumpChain) {
        --jumpChain;
    }
    if (jumping && p.grounded) {
        jumpChain = SLOT_PLAYER_JUMP_CHAIN_FRAMES;
        jumping = false;
    } else if (roomRules.treetops && falling && p.grounded) {
        // TryStartJumpOnGroundContact can chain a jump on landing
        // after walking off a ledge. The opportunity lasts one input.
        jumpChain = 1;
        jumpStage = 0;
    }
    if (diving && p.grounded) {
        landPound();
    } else if (pound.phase == GroundPound::Phase::Break) {
        if (p.grounded && pound.cover && floorShape != flat) {
            facing = slopeSteps[floorShape].sine > 0 ? -1 : 1;
            setSlipping(true);
            slideBoost = true;
            pound = {};
        } else if (p.grounded) {
            // Holding Down can break the next layer of a stack. The
            // impact pause plus gravity reaches a 16-pixel row in 12
            // ticks. A platform across an air gap is a fresh landing.
            constexpr unsigned adjacentRowTicks = 12;
            if (!pound.cover && !pound.entrance && input.vertical > 0 && pound.frame <= adjacentRowTicks) {
                landPound();
            } else {
                pound = {GroundPound::Phase::Land, 0, 0, pound.entrance};
            }
        } else if (!pound.entrance && !pound.cover && pound.frame <= 3) {
            // The impact state clears velocity after movement, before
            // the next falling step accumulates acceleration.
            p.vy = 0;
        }
    }
    if (course->goal && tryGoal()) {
        if (roomRules.lead) {
            // The camera samples the tile step before the flagpole snap.
            followHall(roomRules.opening ? tileX : p.x, before.x, p.vx);
        }
        return;
    }
    if (course->bridge) {
        advanceBridge(before);
        if (deathTicks || transform || castle.pressed() || castle.phase == CastleBoss::Intro) {
            return;
        }
    }
    if (boss.phase != TowerBoss::Absent) {
        advanceBoss(before.x, before.y, diving);
        if (deathTicks || transform) {
            return;
        }
    }
    if (falling && p.grounded && !lifted && !onBoard() && !spin.driven && p.y < before.y &&
        !(flags(p.x, p.y) & 0x200000)) {
        landing = 0;
    }
    stride += std::abs(p.vx);
    // The foot, head and side probes have different spans. The left
    // side is mirrored around the pixel boundary as in RefreshPlayerSideContacts.
    // A dotted coin arms on contact. Its delay lets a fast player
    // pass through the outline before it becomes a normal coin.
    if (!outlines.empty() && outlines.front().ready <= ticks) {
        auto first = outlines.begin();
        while (first != outlines.end() && first->ready <= ticks) {
            replace(first->x, first->y, 0x22);
            ++first;
        }
        outlines.erase(outlines.begin(), first);
    }
    // Tile contacts precede a platform's carry. A rising cap or
    // wheel can lift the head into a coin one tick before its pickup.
    bool carried = riding && (roomRules.treetops || !wheels.empty());
    int contactX = !carried && stones.empty() && wheels.empty() && !liftSpeed ? p.x : tileX;
    int contactY = carried ? std::min(tileY, before.y) : p.y;
    if (roomRules.aquatic) {
        if (!currents.empty()) {
            advanceCurrents(old, before, centre);
        }
        if (roomRules.funnels) {
            advanceWhirlpools(old, before);
        }
        if (!angledCoins.empty() || !pendingCoins.empty() ||
            (nextAngledCoin < course->angledCoins.size() &&
             course->angledCoins[nextAngledCoin].x <= old.x + swimSpawnAhead)) {
            advanceAngledCoins(old);
        }
        if (!course->chomps.empty()) {
            advanceChomp(old.x);
            if (deathTicks || transform) {
                return;
            }
        }
    }
    // Jugem::AdvanceCarryRider moves the player after the player's
    // coin probes. The rest of the scene uses the new position.
    if (ridingCloud) {
        contactX = before.x;
        contactY = before.y;
    }
    // Sprite coins have extra seam probes and are independent of tile edits.
    if (course->pickups.possible(contactX >> 16, contactY >> 16)) {
        collectCoins(contactX, contactY);
    }
    if (roomRules.chains) {
        advancePendulum(old.x, before, input);
    }
    // Preserve fractional camera motion for actors on moving platforms.
    // Rendering and activation use the integer viewport origin.
    int cloudView = old.x * unit;
    if ((roomRules.contacts & RiderContact) && !leadLimited) {
        cloudView = before.x + cameraLead - 128 * unit;
    }
    if (roomRules.sewer) {
        followChute(old.y, before, gateContact);
    } else if (!course->scrollPath.empty()) {
        scroll.advance(*course);
        cameraX = scroll.x.pos >> 12;
        cameraY = scroll.y.pos >> 12;
    } else if (roomRules.lead) {
        if (roomRules.launchCamera && cannon.phase != Cannon::Free && cannon.phase != Cannon::Launch) {
            int target = cannon.pipe->x - 128 + (cameraLead >> 12);
            cameraX = old.x + std::clamp(target - old.x, -1, 1);
        } else if (!firstStep) {
            // Camera lead uses the horizontal step before the side
            // contact resets speed, including the switch collider.
            // At the outdoor flagpole the camera sees tile motion
            // before the pole pushes the player off the finial.
            int x = pendulum.following ? pendulum.viewX : p.x;
            if (x != tileX && course->ghostExit()) {
                x = tileX;
            }
            followHall(x, before.x, roomRules.walkingBounds || roomRules.opening ? before.vx : p.vx);
        }
        if (roomRules.followHeight) {
            int row = pendulum.following ? pendulum.viewY >> 12 : p.row();
            cameraY = std::clamp(old.y, row - course->walking.lower, row - course->walking.upper);
            for (auto limit : course->scrollLimits) {
                if (p.x >= limit.left * unit && p.x < limit.right * unit) {
                    if (limit.floor && old.y <= limit.y) {
                        cameraY = std::min(cameraY, limit.y);
                    } else if (!limit.floor && old.y >= limit.y) {
                        cameraY = std::max(cameraY, limit.y);
                    }
                }
            }
        }
        // A ground-level jump leaves the horizon fixed. Track the launch
        // to the high pipe and follow the descent until the view bottoms out.
        if (roomRules.nets || ridingCloud ||
            (roomRules.cloud && (guided || old.y < course->top + course->height - 192 || p.row() < old.y))) {
            followTower(old.y, guided || ridingCloud);
        }
    } else if (ropes.empty() && !course->bridge) {
        cameraX = std::clamp(old.x, p.column() - 112, p.column() - 64);
        if (course->towerShaft()) {
            followTower(old.y, guided);
        } else {
            cameraY = std::clamp(old.y, p.row() - 176, p.row() - 48);
        }
    } else if (!ropes.empty()) {
        // The hall normally tracks falls only. Looking up on the
        // jump to the overhead pipe also engages the upper line.
        int y = input.vertical < 0 ? std::min(old.y, p.row() - course->walking.upper) : old.y;
        cameraY = std::max(y, p.row() - course->walking.lower);
    }
    if (!course->sideExits.empty()) {
        crossSideExit(before);
    }
    if (course->ring) {
        updateRing();
    }
    if (spin.active) {
        cameraX = std::clamp(old.x, p.column() - 120, p.column() - 80);
        cameraY = std::clamp(old.y, p.row() - 105, p.row() - 75);
    }
    // Castle fights run after the camera step. Use the
    // room flag first so ordinary rooms skip their phase checks.
    if (roomRules.encounter) {
        if (course->warp) {
            touchWarp(before, input);
        }
        if (tank.phase != Tank::Absent) {
            advanceTank(before, diving);
            if (deathTicks || transform || tank.locksPlayer()) {
                return;
            }
        }
        if (thunder.phase != Thunder::Absent) {
            advanceThunder(before, diving);
            if (deathTicks || transform || thunder.locksPlayer()) {
                return;
            }
        }
        if (kuribo.phase != Kuribo::Absent) {
            advanceKuribo(before, diving);
            if (deathTicks || transform || kuribo.locksPlayer()) {
                return;
            }
        }
        if (petey.phase != Petey::Absent) {
            advancePetey(before, diving);
            if (deathTicks || transform || petey.locksPlayer()) {
                return;
            }
        }
        if (skipper.phase != Skipper::Absent) {
            advanceSkipper(before, diving);
            if (deathTicks || transform || skipper.locksPlayer()) {
                return;
            }
        }
        if (worm.phase != SandWorm::Absent) {
            advanceWorm(before, diving);
            if (deathTicks || transform || worm.locksPlayer()) {
                return;
            }
        }
    }
    // Skip the second pass unless a flier or possible landing needs it.
    if (pendingKoopas) {
        updateKoopas(old.x, true, input.run);
        if (deathTicks || transform) {
            return;
        }
    }
    int bottom = (course->top + course->height + 24) * unit;
    if (roomRules.movingPlatforms & hasPathWiggler) {
        int right = std::max(course->left + 256, (pathWiggler.x >> 12) + 80);
        if (right < course->left + course->width) {
            cameraX = std::min(cameraX, right - 256);
        }
    }
    if (roomRules.movingPlatforms & hasShiftingLift) {
        // TileMapView scroll edge kind 4 retains 32 pixels of downward
        // travel behind the highest view, even if the rider falls off.
        auto &bound = shiftingLift.bottom;
        cameraY = std::clamp(cameraY, course->top, bound - 192);
        int edge = cameraY + 192 + 32;
        if (edge < course->cameraFence->y) {
            bound = std::min(bound, edge);
        }
        bottom = std::min(bottom, (cameraY + 264) * unit);
        if (cameraY <= nextClimbY) {
            spawn(viewOrigin());
        }
    } else if (cameraX >= nextActorX && !roomRules.deferredSpawn) {
        spawn(viewOrigin());
    }
    if (!course->scrollPath.empty()) {
        bottom = std::min(bottom, scroll.y.pos + 264 * unit);
    }
    if (roomRules.zones) {
        if ((p.y < (course->top + 32) * unit || p.y > bottom || sinking) && enterZone()) {
            return;
        }
        if (course->address.area == 2) {
            // Allow the player's feet to reach the colliders below the floor.
            bottom += 16 * unit;
        }
    }
    if (p.y > bottom - 8 * unit && course->drain && level && p.y > course->drain->top * unit) {
        auto &drain = *course->drain;
        if (p.x > (drain.left - 6) * unit && p.x < (drain.right + 6) * unit) {
            if (auto target = level->destination(course->address.area, drain.entry)) {
                transit.destination = target;
                transit.exit = target->find(drain.entry);
                transit.sideExit = true;
                // EntranceCollider counts 10 down to 1 before the iris.
                transit.wait = transit.sideDelay() + 9;
                p.vx = p.vy = 0;
                return;
            }
        }
    }
    if (p.y > bottom && !sinking) {
        ++deaths;
        respawn();
        return;
    }
    if (roomRules.skewers) {
        advanceSkewers(old, true);
        if (!deathTicks && !transform) {
            advanceWhomps(old.x, before, diving);
        }
        if (deathTicks || transform) {
            return;
        }
    }
    if (!dryBones.empty()) {
        advanceBones(old.y, diving);
        if (deathTicks || transform) {
            return;
        }
    }
    if (roomRules.bulletSources) {
        advanceBatteries(old.x, old.y, diving);
        if (deathTicks || transform) {
            return;
        }
    }
    if (roomRules.housePatrols) {
        advanceHousePatrols(old, true, diving);
        if (deathTicks || transform) {
            return;
        }
    }
    if (!balloons.empty()) {
        advanceBalloons();
        if (deathTicks || transform) {
            return;
        }
    }
    if (!boos.empty()) {
        advanceBoos(old, true);
        if (deathTicks || transform) {
            return;
        }
    }
    if (roomRules.aquatic && !chomp.caught) {
        if (!striders.empty()) {
            advanceStriders(old.x, before);
            if (deathTicks || transform) {
                return;
            }
        }
        if (!surfaceFish.empty()) {
            advanceSurfaceFish(old.x, before, diving);
            if (deathTicks || transform) {
                return;
            }
        }
        if (!bumpers.empty()) {
            advanceBumpers(old.x);
        }
        if (!sharkCreators.empty() || !sharks.empty() || nextAmbush < course->sharkAmbushes.size()) {
            advanceSharks(old.x, old.y);
            if (deathTicks || transform) {
                return;
            }
        }
        if (course->morays) {
            advanceMorays(old.x, old.y);
            if (deathTicks || transform) {
                return;
            }
        }
        if (!course->kelp.empty()) {
            selectKelp(old.x);
        }
        if (!bloopers.empty() || (firstBlooper && course->bloopers[firstBlooper - 1].x > old.x - 72) ||
            (firstBlooper < course->bloopers.size() && course->bloopers[firstBlooper].x <= old.x + 328)) {
            advanceBloopers(old);
            if (deathTicks || transform) {
                return;
            }
        }
        if (!fish.empty() || !fishSchools.empty() || !chaseSchools.empty() ||
            (nextFish < course->fish.size() && course->fish[nextFish].x <= old.x + swimSpawnAhead)) {
            advanceFish(old.x, old.y);
            if (deathTicks || transform) {
                return;
            }
        }
    }
    if (!course->ironBalls.empty()) {
        advanceIronBalls(old.x);
        if (deathTicks || transform) {
            return;
        }
    }
    if (const unsigned contacts = roomRules.contacts) {
        const auto &box = crouched && largeBody(form) ? gPowerBoundsRectRow0 : playerRect(form);
        if (contacts & EruptionContact) {
            advanceEruption(old, box.halfWidth, box.halfHeight, diving);
            if (deathTicks || transform) {
                return;
            }
        }
        if (contacts & FireContact) {
            advanceFireHazards(old, box.halfWidth, box.halfHeight);
            if (deathTicks || transform) {
                return;
            }
        }
        if (contacts & SewerContact) {
            advanceSewerEnemies(old, box.halfWidth, box.halfHeight, diving);
        }
        if (contacts & CeilingContact) {
            advanceCeilingSpinies(old.x, box.halfWidth, box.halfHeight);
        }
        if (contacts & BombContact) {
            advanceBobOmbs(old, box.halfWidth, box.halfHeight, diving);
        }
        if (contacts & WigglerContact) {
            advanceWigglers(old, box.halfWidth, box.halfHeight, diving);
        }
        if (contacts & WebContact) {
            advanceScuttlebugs(old, box.halfWidth, box.halfHeight, diving);
        }
        if ((contacts & TornadoContact) && !spin.tornado) {
            touchTornado(box.halfWidth);
        }
        if (contacts & RiderContact) {
            if (!scatterCoins.empty() && !hasMechanisms(ChainPosts) && !roomRules.skewers) {
                advanceScatterCoins();
            }
            for (unsigned i = 0; i < clouds.size(); ++i) {
                advanceCloud(clouds[i], course->cloudZones[i], cloudView, box.halfWidth, box.halfHeight, diving);
                if (deathTicks || transform) {
                    return;
                }
            }
        }
        if (contacts & PlantContact) {
            advancePlants(old, box.halfWidth, box.halfHeight);
        }
        if (contacts & BoomerangContact) {
            advanceThrower(thrower, {*course->boomerangBro, Course::BrotherSpawn::Boomerang}, old.x, box.halfWidth,
                           box.halfHeight, diving);
        }
        if (contacts & BrotherContact) {
            for (size_t i = 0; i < brothers.size(); ++i) {
                int x = course->brothers[i].at.x;
                if (x < old.x - 384 || x > old.x + 672) {
                    continue;
                }
                advanceThrower(brothers[i], course->brothers[i], old.x, box.halfWidth, box.halfHeight, diving);
            }
        }
        if (contacts & SnailContact) {
            advanceSnails(old, box.halfWidth, box.halfHeight, diving);
        }
        if (contacts & BeetleContact) {
            advanceBeetles(old.x, box.halfWidth, box.halfHeight);
        }
        if (contacts & SpikeContact) {
            advanceSpiked(old, box.halfWidth, box.halfHeight);
        }
        if (deathTicks || transform) {
            return;
        }
    }
    bool died = false;
    auto updateWalker = [&](Walker &e) {
        bool dunes = roomRules.dune;
        // Backtracking past the active margin can release the newest
        // spawn. Re-arm its cursor so a second approach starts afresh.
        if (dunes && e.origin < course->walkers.size() && next == e.origin + 1 && e.column() > old.x + 346 &&
            course->walkers[e.origin].x >= old.x + 312) {
            --next;
            nextActorX = std::numeric_limits<int>::min();
            return true;
        }
        if (e.emerging) {
            if (course->ceilingPipes.empty()) {
                e.x += e.vx;
            } else {
                e.y += unit / 2;
            }
            --e.emerging;
            return false;
        }
        int previousX = e.x, previousY = e.y;
        advanceWalker(e);
        if (course->lavaSpeed && e.y > lavaHeight) {
            return true;
        }
        // RequestEndIfOutOfBounds uses an 8-pixel half-width in
        // addition to the padded view. Deletion follows on the next tick.
        constexpr int margin = viewPaddingX + 8 * unit;
        if (roomRules.opening) {
            if (e.retiring) {
                return true;
            }
            e.retiring = e.x < old.x * unit - margin || e.x > (old.x + 256) * unit + margin;
        } else if (e.column() < old.x - 64 && e.column() < p.column() - 208) {
            return true;
        }
        if (e.y > bottom) {
            return true;
        }
        constexpr auto box = gGoombaColliderParams;
        // On the opening routes the moving player meets the advanced
        // walker, while an idle player receives contact on the next step.
        bool idle = roomRules.opening && p.x == before.x;
        int contactX = idle ? previousX : e.x;
        int contactY = idle ? previousY : e.y;
        int top = contactY - box.y - box.halfHeight;
        int width =
            (roomRules.opening || form == Form::Mini) ? playerRect(form).halfWidth : gPowerBoundsRectRows1256.halfWidth;
        if (course->horizontalDistance(contactX + box.x - p.x) >= width + box.halfWidth || p.y <= top ||
            p.y - contactY >= height() - unit) {
            return false;
        }
        if (star || slipping) {
            advanceChain(star ? starChainCount : slipChainCount);
            if (!star) {
                ++slideHits;
            }
            return true;
        }
        if (exitProtection || transform) {
            return false;
        }
        if (diving) {
            scoreStomp();
            return true;
        }
        // IsWithinStompReach uses the falling row after a rebound,
        // even while rising. The collider stores half the overlap.
        int overlap = p.y - top;
        if (!p.grounded && overlap / 2 > 0 && overlap < gStompReachLimits[p.vy >= 0 || afterStomp][e.hopping ? 3 : 0]) {
            bounceFromEnemy();
            if (form == Form::Mini) {
                return false;
            }
            scoreStomp();
            if (e.winged) {
                e.winged = false;
                e.turn = 0;
                e.vy = 0;
                return false;
            }
            return true;
        }
        if (protection) {
            return false;
        }
        pound = {};
        if (largeBody(form)) {
            changeForm(Form::Small);
            if (roomRules.opening) {
                protection = SLOT_PLAYER_POWER_LOSS_INVULNERABLE;
                recovery = 2;
            } else {
                protection = 60;
            }
            return false;
        }
        died = true;
        return false;
    };
    if (!enemies.empty()) {
        advanceAndErase(enemies, updateWalker);
    }
    if (!course->ceilingPipes.empty()) {
        emitFallingWalkers(old.x);
    }
    if (course->walkerPipe) {
        emitWalker(old.y);
    }
    // Newly visible actors stay at their spawn point for one update.
    if (roomRules.deferredSpawn &&
        (old.x >= nextActorX || (firstWalker && old.x - 56 <= course->walkers[firstWalker - 1].x))) {
        spawn(old);
    }
    if (died) {
        die();
    } else if (!dying() && (flag.frame || (!retryRoom && course->checkpoint))) {
        advanceCheckpoint();
    }
}
} // namespace native
