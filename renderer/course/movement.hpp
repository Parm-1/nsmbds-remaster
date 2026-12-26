#pragma once
#include "course.hpp"

namespace native {
struct Controls {
    int direction = 0;
    bool run = false, jump = false;
    static Controls mushroom(unsigned tick) {
        return {tick < 140 ? 1 : 0, tick < 140, tick >= 114 && tick < 135};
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

struct Bump {
    Body body;
    int homeY;
    Reward reward;
    std::uint16_t result;
    bool brick;
    bool entering = true;
};

class Stage {
    Course &course;
    struct Change {
        int x, y;
        std::uint16_t original;
    };
    std::vector<Change> changes;
    size_t next = 0;
    bool held = false, startFall = false;
    int landing = -1;
    bool runHeld = false;
    int fireDelay = 0, fireDirection = 1;
    Form previous = Form::Small, requested = Form::Small;
    struct CoinBlock {
        int x, y;
        unsigned hits;
    };
    std::vector<CoinBlock> coinBlocks;
    void strike(int x, int y, unsigned info);
    void updateRewards();
    void updateShots(bool fire);
    void changeForm(Form target);
    int height() const {
        return (form == Form::Small ? 16 : 27) * Body::unit;
    }
    unsigned deathTicks = 0, groundTimer = 0;
    int cameraX, cameraY;
    unsigned flags(int x, int y) const;
    void move(Body &b, bool player);
    void replace(int x, int y, std::uint16_t tile);
    void spawn();

public:
    Body player;
    std::vector<Body> enemies, shots;
    std::vector<Item> items;
    std::vector<Bump> bumps;
    Form form = Form::Small;
    unsigned transform = 0, protection = 0, star = 0, extraLives = 0;
    float verticalScale() const;
    bool firePalette() const;
    int facing = 1;
    unsigned coins = 0, stomps = 0, deaths = 0, stride = 0, ticks = 0;
    std::vector<Course::Spawn> dirty;
    explicit Stage(Course &level);
    bool dying() const {
        return deathTicks != 0;
    }
    void restart();
    void step(Controls input);
    g3::Camera camera(bool collision = false) const;
};
} // namespace native
