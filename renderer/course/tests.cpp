#include "models.hpp"
#include "../tests/check.hpp"
#include "g3/vulkan.hpp"
#include <algorithm>
#include <iostream>
#include <memory>

using namespace native;

static void parser() {
    CHECK(Address::parse("1-1").index() == 0);
    CHECK(Address::parse("1-1-3").index() == 2);
    CHECK(Address::parse("8-12-3").index() == 175);
    for (auto invalid : {"1-1-4", "1", "1-0", "-1-1", "9-1", "2-1-1x", "1-1-1-2"}) {
        expectError<std::runtime_error>([&] { Address::parse(invalid); });
    }
    std::array<uint8_t, 8> dest{};
    // Two literals followed by a length-six match, distance two.
    constexpr uint8_t encoded[] = {16, 8, 0, 0, 0x20, 7, 8, 0x30, 1};
    decompress(encoded, dest);
    for (unsigned i = 0; i < dest.size(); ++i) {
        CHECK(dest[i] == 7 + (i & 1));
    }
    for (unsigned i = 0; i < sizeof(encoded); ++i) {
        expectError<std::runtime_error>([&] { decompress(Bytes(encoded, i), dest); });
    }
    constexpr uint8_t bad[] = {16, 8, 0, 0, 0x80, 0x50, 0};
    expectError<std::runtime_error>([&] { decompress(bad, dest); });
    expectError<std::runtime_error>([&] { decompress(encoded, std::span(dest).first(7)); });
}

static void movement() {
    auto area = std::make_unique<Course>();
    area->width = 512;
    area->height = 192;
    area->spawnX = 32;
    area->spawnY = 144;
    auto &t = area->terrain;
    t.flags[1] = 0x10000;
    t.flags[2] = 0x20000;
    t.flags[3] = 0x50007;
    for (int i = 0; i < 32; ++i) {
        t.cells[10][i] = 1;
    }
    Stage s(*area);
    CHECK(s.player.grounded);
    s.step({1, true, false});
    CHECK(s.player.vx == 0x120);
    s.restart();
    int apex[2] = {160, 160};
    for (int held = 0; held < 2; ++held) {
        for (int i = 0; i < 80; ++i) {
            s.step({0, false, i == 0 || bool(held)});
            apex[held] = std::min(apex[held], s.player.row());
        }
        CHECK(s.player.row() == 160 && s.player.grounded);
        s.restart();
    }
    CHECK(apex[1] < apex[0]);
    t.cells[9][2] = 2;
    t.cells[6][2] = 3;
    s.step({});
    CHECK(s.coins == 1 && t.cells[9][2] == 0);
    for (int i = 0; i < 30; ++i) {
        s.step({0, false, true});
    }
    CHECK(s.coins == 2 && t.cells[6][2] == 0x28);
    s.restart();
    CHECK(t.cells[9][2] == 2 && t.cells[6][2] == 3);
    t.cells[9][2] = t.cells[6][2] = 0;
    t.cells[9][4] = 1;
    for (int i = 0; i < 60; ++i) {
        s.step({1, true, false});
    }
    CHECK(s.player.x == 57 * Body::unit - 1 && !s.player.vx);
    s.step({-1, true, false});
    CHECK(s.player.vx < 0);
    s.restart();
    s.enemies.push_back({s.player.x, s.player.y});
    s.step({});
    CHECK(s.deaths == 1 && s.dying());
    for (int i = 0; i < 130; ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.player.row() == 160);
    s.restart();
    s.enemies.push_back({s.player.x, s.player.y});
    s.player.grounded = false;
    s.player.y -= 16 * Body::unit;
    s.player.vy = 3 * Body::unit;
    s.step({});
    CHECK(s.stomps == 1 && s.enemies.empty() && s.player.vy < 0);
    s.player.y = 220 * Body::unit;
    s.step({});
    CHECK(s.deaths == 2 && s.player.row() == 160);
}

static void pixels() {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    t.cells[1][1] = 2;
    t.panels[2][0] = 1 | 1024 | 2048;
    t.characters[64 + 63] = 1;
    t.palette[8192 + 1] = 31;
    t.flags[2] = 0x10000;
    t.near[0] = 1;
    t.distant[0] = 2;
    t.characters[32768 + 64 + 2] = 2;
    t.characters[32768 + 128 + 3] = 3;
    t.palette[12288 + 2] = 31 << 5;
    t.palette[12288 + 3] = 31 << 10;
    t.layers[0].rows[0].velocity = 4096;
    g3::Vulkan gpu(2);
    expectError<std::logic_error>([&] { gpu.submitTerrain({}); });
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16, 0, 0}, true);
    auto rgb = [&](int x) {
        auto p = gpu.pixels().subspan(x * 4, 3);
        return unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16);
    };
    CHECK(rgb(0) == 251 && rgb(1) == 251 && rgb(2) == 0);
    CHECK(rgb(4) == (251 << 8) && rgb(6) == (251 << 16));
    expectError<std::logic_error>([&] { gpu.secondaryPixels(); });
    gpu.submitTerrain({16, 16, 0, 1}, true);
    CHECK(rgb(0) != 251);
    gpu.submitTerrain({16, 16, 2, 0}, true);
    CHECK(rgb(2) == (251 << 16) && rgb(4) == (251 << 8));
    gpu.updateCell(1, 1, 0);
    gpu.submitTerrain({16, 16, 0, 0}, true);
    CHECK(rgb(0) == 0);
    expectError<std::out_of_range>([&] { gpu.updateCell(512, 0, 0); });
    // One resident triangle at 2x, reused with a translated anchor.
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                             {{4, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                             {{0, -4, 0, 1}, 0, 0, 0xff123456, 0, 0}};
    g3::Index indices[] = {0, 1, 2};
    g3::Actor draws[] = {{0, 3, {0, 0, 1, 0.5f}}};
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, draws); });
    gpu.loadActors(vertices, indices);
    gpu.submitTerrain({}, true, draws);
    CHECK(rgb(0) == 0x123456 && rgb(1) == 0x123456);
    draws[0].anchor[0] = 2;
    gpu.submitTerrain({}, true, draws);
    CHECK(rgb(0) != 0x123456 && rgb(4) == 0x123456);
    // A 16-pixel camera step crosses a cell. Animate the coin atlas entry
    // using only the push constants, without uploading another map.
    t.cells[1][2] = 3;
    t.panels[3][0] = 14;
    t.characters[0x16000 + 128] = 1;
    gpu.loadTerrain(t);
    gpu.submitTerrain({32, 16, 0, 0}, true);
    CHECK(rgb(0) == 0);
    gpu.submitTerrain({32, 16, 8, 2}, true);
    CHECK(rgb(0) == 251);
    for (int i = 0; i < 7; i++) {
        gpu.submitTerrain({unsigned(i), 0, 0, 0});
    }
    expectError<std::logic_error>([&] { gpu.pixels(); });
    auto display = std::make_unique<g3::Display>();
    gpu.submitScreens({}, *display, true);
    CHECK(rgb(0) == 0xffffff);
    expectError<std::logic_error>([&] { gpu.submitTerrain({}); });
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16, 0, 0}, true);
    CHECK(rgb(0) == 251);
}

int main(int argc, char **argv) {
    parser();
    movement();
    pixels();
    if (argc == 2) {
        Cartridge rom(argv[1]);
        auto area = std::make_unique<Course>();
        for (unsigned w = 1, index = 0; w <= 8; w++) {
            for (unsigned c = 1; c <= 12; c++) {
                for (unsigned a = 1; a <= 3; a++) {
                    Address at{w, c, a};
                    try {
                        at.index();
                    } catch (const std::runtime_error &) {
                        continue;
                    }
                    CHECK(at.index() == index);
                    rom.load(at, *area);
                    if (index == 0) {
                        CHECK(area->objects == 29 && area->width == 4224 && area->height == 320);
                        CHECK(area->walkers.size() == 10);
                        Stage stage(*area);
                        g3::Vulkan gpu;
                        gpu.loadTerrain(area->terrain);
                        Models models(rom, gpu, *area);
                        // Rolling checksum over fixed12 player X and Y from frames
                        // 4200..4649 of the USA player benchmark.
                        std::uint32_t hash = 2166136261u;
                        for (unsigned tick = 0; tick < 450; ++tick) {
                            stage.step(Controls::benchmark(tick));
                            for (int v : {stage.player.x, stage.player.y}) {
                                hash = (hash ^ std::uint32_t(v)) * 16777619u;
                            }
                            auto view = stage.camera();
                            auto actors = models.draw(stage, view);
                            CHECK(!actors.empty());
                            if (tick == 110) {
                                CHECK(actors.size() == 2);
                                gpu.submitTerrain(view, true, actors);
                                CHECK(!gpu.pixels().empty());
                            }
                        }
                        CHECK(hash == 0x3a2aee75u);
                        CHECK(stage.coins == 9 && stage.deaths == 1);
                        stage.restart();
                        // Short hop, release run in air, brake and walk
                        // back off two ledges. Stop before actor reactivation.
                        hash = 2166136261u;
                        for (unsigned tick = 0; tick < 407; ++tick) {
                            auto input = Controls::benchmark(tick);
                            if (tick >= 150) {
                                auto i = tick - 150;
                                input = {i < 70 || (i >= 95 && i < 140) ? 1
                                         : i >= 140                     ? -1
                                                                        : 0,
                                         false, (i >= 30 && i < 34) || (i >= 110 && i < 150)};
                            }
                            stage.step(input);
                            for (int v : {stage.player.x, stage.player.y}) {
                                hash = (hash ^ std::uint32_t(v)) * 16777619u;
                            }
                        }
                        CHECK(hash == 0xd3a40f6au);
                        stage.restart();
                        CHECK(area->terrain.flags[area->terrain.cells[30][5]] & 0x10000);
                    }
                    ++index;
                }
            }
            if (w == 8) {
                CHECK(index == 176);
            }
        }
        std::cout << "Loaded 176 main-world areas\n";
    }
}
