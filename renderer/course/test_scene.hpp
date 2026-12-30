#pragma once
#include "models.hpp"
#include <algorithm>
#include <memory>
#include <utility>

namespace native {
// Chase the World 1-1 multi-coin bonus, store it, release it and
// catch it. After taking damage, release the reserve again to grow.
struct ReserveRoute {
    static constexpr unsigned ticks = 1600;
    static bool release(unsigned tick) {
        return tick == 1021 || tick == 1331;
    }
    static Controls input(unsigned tick) {
        if (tick < 469) {
            return Controls::pipeRoute(tick);
        }
        bool run = tick >= 858 && tick < 882;
        bool jump = (tick >= 487 && tick < 509) || (tick >= 600 && tick < 840 && tick % 20 < 10);
        return {int(run), run, jump};
    }
};

// The same generated scene drives the portable draw-list tests and
// the Vulkan comparison. It contains no cartridge graphics.
struct ProjectionFixture {
    static std::unique_ptr<Course> makeRoom() {
        auto room = std::make_unique<Course>();
        room->width = 2048;
        room->height = 1024;
        room->spawnX = 1048;
        room->spawnY = 536;
        room->stones.emplace_back(1152, 608, 0x11);
        room->starCoins.push_back({1104, 584, 0, false});
        auto &t = room->terrain;
        // Characters 0, 1 and 2 are blank, mixed and opaque respectively.
        t.characters[32768 + 64] = 1;
        std::fill_n(t.characters + 32768 + 128, 64, 2);
        t.palette[12288 + 1] = 31;
        t.palette[12288 + 2] = 31 << 5;
        for (unsigned y = 0; y < 64; ++y) {
            for (unsigned x = 0; x < 64; ++x) {
                t.near[64 * y + x] = ((x ^ (3 * y)) + x / 4) % 3;
            }
        }
        // A distant gradient changes on every one-pixel pan. Half-speed
        // near scenery holds its position from even to odd camera X.
        std::fill_n(t.distant, 4096, 3);
        for (unsigned i = 0; i < 64; ++i) {
            t.characters[32768 + 192 + i] = 3 + i;
            t.palette[12288 + 3 + i] = (31 << 10) | ((i / 8) << 5) | (i % 8);
        }
        t.layers[1].verticalRate = 4096;
        for (unsigned j = 0; j < 512; ++j) {
            t.layers[0].rows[j].horizontalRate = 4096;
            t.layers[1].rows[j].horizontalRate = 2048;
        }
        return room;
    }

    static std::unique_ptr<Course> makeDriftRoom() {
        auto room = makeRoom();
        auto &t = room->terrain;
        // A static wall covers the left half of the map. Behind it
        // the gradient advances one texel every frame, even at rest.
        for (unsigned i = 0; i < 4096; ++i) {
            t.near[i] = i % 64 < 32 ? 2 : 0;
        }
        for (unsigned j = 0; j < 512; ++j) {
            t.layers[0].rows[j] = {0, 4096};
            t.layers[1].rows[j] = {4096, 0};
        }
        return room;
    }

    std::unique_ptr<Course> room;
    Stage stage{*room};
    Models models;

    explicit ProjectionFixture(std::unique_ptr<Course> layout = makeRoom()) : room(std::move(layout)) {
        // Use one triangle with two palette entries for all poses.
        g3::Actor pose{0, 3, {}};
        stage.player.grounded = true;
        stage.bumps.push_back({{1216 * Body::unit, 648 * Body::unit}, 0, Reward::None, 0, true});
        models.small.idle = models.starCoin = models.brick = pose;
        models.brick.paletteShift = 1;
        if (!room->lifts.empty()) {
            models.desert = std::make_unique<Models::Desert>();
            models.desert->lifts.fill(pose);
        }
        if (!room->pipePlants.empty()) {
            models.sky = std::make_unique<Models::CloudModels>();
            models.sky->plant.fill(pose);
            models.sky->emerge.fill(pose);
        }
        if (!room->groundPlants.empty()) {
            models.sewer = std::make_unique<Models::Sewer>();
            models.sewer->plant.fill(pose);
        }
        models.stoneSets.emplace_back(room.get()).poses.push_back(pose);
    }
};
} // namespace native
