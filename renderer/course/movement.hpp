#pragma once
#include "course.hpp"

namespace native {
struct Controls {
    int direction = 0;
    bool run = false, jump = false;
    int vertical = 0;
    static Controls mushroom(unsigned tick) {
        return {tick < 140 ? 1 : 0, tick < 140, tick >= 114 && tick < 135};
    }
    // World 1-1. Pick up the mushroom, enter the underground room
    // from above, then hold Right to take its side exit back outside.
    static constexpr unsigned hillTicks = 1017, contactTicks = 1293, pipeTicks = 1620;
    static Controls pipeRoute(unsigned tick) {
        if (tick < 305) {
            return mushroom(tick);
        }
        static constexpr struct {
            unsigned start, end;
        } jumps[] = {{341, 369},   {412, 439},   {516, 541},   {573, 593},   {651, 664},
                     {725, 739},   {791, 808},   {891, 913},   {942, 966},   {1012, 1028},
                     {1032, 1061}, {1076, 1099}, {1197, 1229}, {1395, 1417}, {1467, 1489}};
        bool jump = false;
        for (auto interval : jumps) {
            if (tick < interval.end) {
                jump = tick >= interval.start;
                break;
            }
        }
        return {1, true, jump, tick >= 1235 && tick < 1250 ? 1 : 0};
    }
    // Skip the third jump to take the hit and reach the pipe as Small.
    static Controls damageRoute(unsigned tick) {
        auto input = pipeRoute(tick);
        if (tick >= 1012 && tick < 1028) {
            input.jump = false;
        }
        return input;
    }
    // Continue the underground route across the last gap, up the
    // staircase and onto the top of the pole using only controller inputs.
    static constexpr unsigned finishTicks = 2403;
    static Controls finishRoute(unsigned tick) {
        if (tick < pipeTicks) {
            return pipeRoute(tick);
        }
        bool jump = (tick >= 1668 && tick < 1722) || (tick >= 1742 && tick < 1762) || (tick >= 1805 && tick < 1836) ||
                    (tick >= 1844 && tick < 1874) || (tick >= 1887 && tick < 1928);
        return {1, true, jump};
    }
    // Take the high jump in the cave, turn back toward the buried coin
    // after exiting the pipe and break the bricks from above. Resume the
    // finish route on the far side of the pipe.
    static constexpr unsigned detourTicks = 369, starTicks = finishTicks + detourTicks;
    static Controls starRoute(unsigned tick) {
        if (tick < 1450) {
            return pipeRoute(tick);
        }
        if (tick >= pipeTicks + detourTicks) {
            // The detour approaches the green Koopa at full speed.
            auto t = tick - detourTicks;
            if (t < 1742) {
                return {1, true, (t >= 1646 && t < 1674) || (t >= 1676 && t < 1722)};
            }
            return finishRoute(t);
        }
        if (tick >= 1793 && tick < 1833) {
            return {0, true, false, 1};
        }
        bool left = (tick >= 1510 && tick < 1524) || (tick >= 1639 && tick < 1793);
        bool jump = (tick >= 1458 && tick < 1481) || (tick >= 1505 && tick < 1540) || (tick >= 1706 && tick < 1736) ||
                    (tick >= 1782 && tick < 1789) || (tick >= 1833 && tick < 1874) || (tick >= 1968 && tick < 1978);
        return {left ? -1 : 1, true, jump};
    }
    static Controls benchmark(unsigned tick) {
        // Same inputs as play/benchmark.py starting at frame 4200.
        return {1, true, tick >= 35 && (tick - 35) % 66 < 30};
    }
};

struct Body {
    // Fixed12, centre of feet, positive Y down in course space.
    static constexpr int unit = 4096;
    int x = 0, y = 0, vx = 0, vy = 0;
    bool grounded = false;
    int column() const {
        return x >> 12;
    }
    int row() const {
        return y >> 12;
    }
};

enum class Form { Small, Super, Fire };
enum class Reward { None, Mushroom, Flower, Star, Life, Coin };

struct Item {
    Body body;
    Reward kind;
    int rise; // remaining distance below the top of its source block
    unsigned age = 0;
};

struct Koopa {
    enum class Phase { Walk, Turn, Rest, Slide };
    Body body;
    bool red;
    int direction;
    Phase phase = Phase::Walk;
    unsigned age = 0, grace = 0;
};

struct StarCoin {
    enum class Phase { Spin, Rise, Hold, Fall };
    Course::StarCoin spawn;
    int y, vy = 0; // fixed12, positive down
    Phase phase = Phase::Spin;
    unsigned turn = 0, hold = 0;
};

struct Bump {
    Body body;
    int homeY;
    Reward reward;
    std::uint16_t result;
    bool brick;
    bool entering = true;
};

struct GroundPound {
    enum class Phase { None, Flip, Halt, Dive, Land };
    Phase phase = Phase::None;
    unsigned frame = 0, down = 0;
};

enum class Finish { Playing, Grab, Slide, Wait, Turn, Leap, Land, Celebrate, Run, Clear };

struct GoalState {
    Finish phase = Finish::Playing;
    unsigned frame = 0, points = 0, timeBonus = 0;
    bool topContact = false, oneUp = false;
    int drop = 0; // fixed12 distance traveled by the flag
};

class Stage {
    Course &home;
    Course *course;
    const Level *level = nullptr;
    struct Transit {
        Pipe mouth = Pipe::None;
        int edge = 0, targetX = 0, targetY = 0;
        Course *destination = nullptr;
        const Course::Entrance *exit = nullptr;
        bool aligning = false;
    } transit;
    int horizontalFrames = 0;
    bool enterPipe(Controls);
    void advancePipe();
    bool advancePound(Controls);
    void landPound();
    bool tryGoal();
    void advanceGoal();
    void addCoin();
    void die();
    void respawn();
    std::int32_t remaining = 0; // fixed12 seconds, shared across pipe transfers
    void place(const Course::Entrance *entry);
    struct Change {
        Course *room;
        int x, y;
        std::uint16_t original;
    };
    std::vector<Change> changes;
    size_t next = 0, nextKoopa = 0;
    bool held = false, startFall = false;
    int landing = -1;
    bool runHeld = false, jumping = false;
    unsigned jumpStage = 0, jumpChain = 0;
    int fireDelay = 0, fireDirection = 1;
    Form previous = Form::Small, requested = Form::Small;
    struct CoinBlock {
        Course *room;
        int x, y;
        unsigned hits;
    };
    std::vector<CoinBlock> coinBlocks;
    void strike(int x, int y, unsigned info);
    void updateRewards();
    void updateShots(bool fire);
    void updateKoopas(int viewX);
    void updateStarCoins();
    void changeForm(Form target);
    int height() const {
        return (form == Form::Small ? 16 : 27) * Body::unit;
    }
    unsigned deathTicks = 0, groundTimer = 0, exitProtection = 0, recovery = 0;
    int cameraX, cameraY;
    unsigned floorShape; // last grounded player contact
    unsigned flags(int x, int y) const;
    void move(Body &b, bool player, bool centerFoot = false);
    void replace(int x, int y, std::uint16_t tile);
    void spawn();

public:
    Body player;
    GoalState goal;
    GroundPound pound;
    unsigned seconds() const {
        return (remaining + Body::unit - 1) >> 12;
    }
    bool cleared() const {
        return goal.phase == Finish::Clear;
    }
    std::vector<Body> enemies, shots;
    std::vector<Koopa> koopas;
    std::vector<Item> items;
    std::vector<Bump> bumps;
    std::vector<StarCoin> starCoins;
    unsigned starCoinMask = 0;
    Form form = Form::Small;
    unsigned transform = 0, protection = 0, star = 0, extraLives = 0;
    float verticalScale() const;
    bool firePalette() const;
    int facing = 1;
    unsigned coins = 0, stomps = 0, deaths = 0, stride = 0, ticks = 0;
    std::vector<Course::Spawn> dirty;
    unsigned transfers = 0;
    explicit Stage(Course &room);
    explicit Stage(const Level &rooms);
    Course &room() const {
        return *course;
    }
    Pipe pipe() const {
        return transit.mouth;
    }
    int pipeEdge() const {
        return transit.edge;
    }
    bool dying() const {
        return deathTicks != 0;
    }
    void restart();
    void step(Controls input);
    g3::Camera camera(bool collision = false) const;
};
} // namespace native
