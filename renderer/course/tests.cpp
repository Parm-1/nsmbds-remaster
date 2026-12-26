#include "course.hpp"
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
