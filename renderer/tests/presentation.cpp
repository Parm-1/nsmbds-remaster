#include "../src/sdl_window.hpp"
#include "../src/window_damage.hpp"
#include "g3/vulkan.hpp"
#include "g3/terrain.hpp"
#include "check.hpp"
#include <vector>
#include <bitset>
#include <cstdlib>

namespace {
using Color = std::array<unsigned char, 4>;
constexpr Color top{255, 0, 0, 255}, bottom{0, 255, 0, 255}, bars{0, 0, 0, 255};

void checkLayout(bool native, int width, int height, SDL_Rect lcd, unsigned scale = 1) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> target(
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    CHECK(target);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(target.get()),
                                                                           SDL_DestroyRenderer);
    CHECK(renderer);
    g3::Presentation view(renderer.get(), native, scale);
    std::vector<Color> first(256 * 192 * scale * scale, top), second(first.size(), bottom);
    // A nonuniform source catches stretched columns, interpolation and
    // one-pixel sampling errors that a pair of solid planes would hide.
    if (scale == 1) {
        for (unsigned i = 0; i < first.size(); ++i) {
            first[i] = {255, static_cast<unsigned char>(i % 256), static_cast<unsigned char>(i / 256), 255};
        }
    }
    view.present(std::as_bytes(std::span(first)), std::as_bytes(std::span(second)));
    std::vector<Color> output(width * height);
    CHECK(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, output.data(), width * 4) == 0);
    std::bitset<256 * 192> seen;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Color expected = bars;
            if (x >= lcd.x && x < lcd.x + lcd.w && y >= lcd.y) {
                if (y < lcd.y + lcd.h) {
                    if (scale == 1) {
                        // SDL's fixed-point stretch can select either neighbour
                        // near a tie. Check that each texel covers the output pixel
                        // at least in part, and that no source texel is lost.
                        auto pixel = output[y * width + x];
                        int u = pixel[1], v = pixel[2];
                        CHECK(v < 192);
                        CHECK(std::abs((2 * (x - lcd.x) + 1) * 256 - (2 * u + 1) * lcd.w) <= lcd.w + 256);
                        CHECK(std::abs((2 * (y - lcd.y) + 1) * 192 - (2 * v + 1) * lcd.h) <= lcd.h + 192);
                        expected = first[v * 256 + u];
                        seen.set(v * 256 + u);
                    } else {
                        expected = top;
                    }
                } else if (native && y < lcd.y + 2 * lcd.h) {
                    expected = bottom;
                }
            }
            CHECK(output[y * width + x] == expected);
        }
    }
    CHECK(scale > 1 || seen.all());
}

void checkWindowPlan() {
    g3::WindowPlan plan;
    std::array<std::array<std::byte, sizeof(g3::WindowWork)>, 3> slots;
    std::array<std::uint64_t, 3> versions{};
    auto cycle = [&](const g3::TerrainDamage &damage) {
        g3::WindowWork expected(damage);
        CHECK(plan.prepare(damage));
        for (unsigned i = 0; i < slots.size(); ++i) {
            CHECK(!plan.prepare(damage));
            CHECK(plan.upload(slots[i].data(), versions[i]) == expected.bytes());
            CHECK(plan.upload(slots[i].data(), versions[i]) == 0);
            CHECK(std::memcmp(slots[i].data(), &expected, expected.bytes()) == 0);
        }
        // A geometry pass can overwrite just one producer's upload.
        slots[1].fill(std::byte{0xff});
        versions[1] = 0;
        CHECK(!plan.prepare(damage));
        CHECK(plan.upload(slots[1].data(), versions[1]) == expected.bytes());
        CHECK(std::memcmp(slots[1].data(), &expected, expected.bytes()) == 0);
        CHECK(plan.upload(slots[2].data(), versions[2]) == 0);
    };
    cycle({});
    auto damage = g3::TerrainDamage::full();
    cycle(damage);
    damage.tiles[3] = 0x08040201u;
    cycle(damage);
    damage.tiles[4] = 0;
    cycle(damage);
    plan.invalidate(); // Resize with identical tile damage.
    cycle(damage);
    cycle({});
}

void checkWindowWork() {
    auto check = [](const g3::TerrainDamage &damage) {
        g3::WindowWork work(damage);
        CHECK(work.y == 1 && work.z == 1 && work.count <= 96);
        CHECK(work.bytes() <= sizeof(work));
        g3::TerrainDamage decoded;
        unsigned active = 0;
        for (auto bits : damage.tiles) {
            for (unsigned i = 0; i < 4; ++i) {
                active += ((bits >> (8 * i)) & 255) != 0;
            }
        }
        CHECK(work.count == active);
        if (active == 96) {
            CHECK(work.bytes() == (work.repeated ? 16u : 112u));
            for (unsigned i = 0; i < active; ++i) {
                std::uint32_t word = work.repeated;
                if (!word) {
                    std::memcpy(&word, work.groups.data() + 2 * (i / 4), sizeof(word));
                }
                unsigned shift = (i % 4) * 8;
                decoded.tiles[i / 4] |= word & (255u << shift);
            }
        } else {
            CHECK(!work.repeated && work.bytes() == 16 + 2 * work.count);
            for (unsigned i = 0; i < work.count; ++i) {
                unsigned id = work.groups[i] >> 8, mask = work.groups[i] & 255;
                CHECK(id < 96 && mask && (!i || id > unsigned(work.groups[i - 1] >> 8)));
                decoded.tiles[id / 4] |= mask << (8 * (id % 4));
            }
        }
        CHECK(decoded.tiles == damage.tiles);
        return work.bytes();
    };
    check({});
    CHECK(check(g3::TerrainDamage::full()) == 16);
    g3::TerrainDamage dense;
    dense.tiles.fill(0x80ff0101u);
    CHECK(check(dense) == 16);
    for (unsigned row = 0; row < 24; ++row) {
        dense.tiles[row] = 0x8001ff80u ^ ((row + 1) << 24);
    }
    CHECK(check(dense) == 112);
    // A missing group can shift any following full row by one entry.
    for (const auto &source : {dense, g3::TerrainDamage::full()}) {
        for (unsigned group = 0; group < 96; ++group) {
            auto hole = source;
            hole.tiles[group / 4] &= ~(255u << (8 * (group % 4)));
            CHECK(check(hole) == 206);
        }
    }
    for (unsigned mask = 1; mask <= 255; ++mask) {
        g3::TerrainDamage combined;
        for (unsigned group = 0; group < 96; ++group) {
            g3::TerrainDamage single;
            single.tiles[group / 4] = mask << (8 * (group % 4));
            check(single);
            if ((mask + group) % 3) {
                combined.include(single);
            }
        }
        check(combined);
    }
}

void checkWindowRegions() {
    using g3::TerrainDamage;
    using g3::WindowRegions;
    for (int h : {192, 720, 1080, 1440, 2160}) {
        // Both axes can have a nonzero origin on a high-DPI surface.
        auto lcd = g3::firstLCD(h * 16 / 9, h + 2, 1);
        int pitch = h / 24;
        auto check = [&](const TerrainDamage &damage, unsigned expected) {
            unsigned count = 0;
            TerrainDamage covered;
            WindowRegions::visit(damage, lcd, [&](g3::LCDRect b) {
                int x = b.x - lcd.x, y = b.y - lcd.y;
                CHECK(x >= 0 && y >= 0 && b.w > 0 && b.h > 0);
                CHECK(x + b.w <= lcd.w && y + b.h <= lcd.h);
                CHECK(!(x % pitch || y % pitch || b.w % pitch || b.h % pitch));
                auto bits = (~0u >> (32 - b.w / pitch)) << (x / pitch);
                for (int row = y / pitch; row < (y + b.h) / pitch; ++row) {
                    CHECK(!(covered.tiles[row] & bits));
                    covered.tiles[row] |= bits;
                }
                ++count;
            });
            CHECK(count <= WindowRegions::capacity && count == expected);
            for (unsigned row = 0; row < damage.tiles.size(); ++row) {
                auto bits = damage.tiles[row];
                CHECK((bits & covered.tiles[row]) == bits);
                // An independent column scan gives the minimum width
                // possible with at most two intervals on this row.
                int left = 32, right = -1, widest = 0;
                for (int x = 0; x < 32; ++x) {
                    if (bits & (1u << x)) {
                        if (right >= 0) {
                            widest = std::max(widest, x - right - 1);
                        }
                        left = std::min(left, x);
                        right = x;
                    }
                }
                CHECK(std::popcount(covered.tiles[row]) == (bits ? right + 1 - left - widest : 0));
            }
        };
        check({}, 0);
        check(TerrainDamage::full(), 1);
        TerrainDamage damage;
        damage.tiles[0] = damage.tiles[1] = damage.tiles.back() = 0x80000001u;
        check(damage, 4);
        // Skip the wider second gap, even at the rightmost column.
        // The same span can change sides or continue on its own.
        damage = {};
        damage.tiles[0] = 0x80000005u;
        damage.tiles[1] = 0x80000001u;
        damage.tiles[2] = 0x00000001u;
        damage.tiles[3] = 0x00000011u;
        check(damage, 4);
        damage = {};
        damage.tiles[0] = 0x00000011u;
        damage.tiles[1] = 0x00000110u;
        check(damage, 3);
        for (unsigned i = 0; i < damage.tiles.size(); ++i) {
            damage.tiles[i] = i % 2 ? 0x55555555u : 0xaaaaaaaau;
        }
        check(damage, WindowRegions::capacity);
        for (int i = 0; i < 32; ++i) {
            damage.tiles.fill(~0u << i);
            check(damage, 1);
            damage.tiles.fill((1u << i) | 1u);
            check(damage, i < 2 ? 1 : 2);
        }
    }
}

// Scissors must cover the entire footprint of every damaged tile. The
// two panels need not touch, even at odd or fractional window sizes.
void checkDamage() {
    using Mode = g3::WindowTileMode;
    // The last aligned size below 720p still requires explicit opt-in.
    auto small = g3::firstLCD(1280, 696, 1);
    CHECK(!g3::compareWindowTiles(small, Mode::Auto));
    CHECK(g3::compareWindowTiles(small, Mode::On));
    CHECK(!g3::compareWindowTiles(g3::firstLCD(960, 720, 2), Mode::Auto));
    CHECK(!g3::compareWindowTiles(g3::firstLCD(800, 720, 1), Mode::Auto));
    using Grouping = g3::WindowGrouping;
    CHECK(g3::windowGrouping(small, Mode::On) == Grouping::Joined);
    for (int h : {720, 960, 1056, 1080, 1440, 2160}) {
        auto lcd = g3::firstLCD(h * 16 / 9, h, 1);
        CHECK(g3::compareWindowTiles(lcd, Mode::Auto));
        CHECK(g3::compareWindowTiles(lcd, Mode::On));
        CHECK(g3::compareWindowTiles(lcd, Mode::Joined));
        CHECK(g3::compareWindowTiles(lcd, Mode::Split));
        CHECK(!g3::compareWindowTiles(lcd, Mode::Off));
        auto grouping = h >= 1080 ? Grouping::Exact : Grouping::Halves;
        CHECK(g3::windowGrouping(lcd, Mode::Auto) == grouping);
        CHECK(g3::windowGrouping(lcd, Mode::On) == grouping);
        CHECK(g3::windowGrouping(lcd, Mode::Split) == grouping);
        CHECK(g3::windowGrouping(lcd, Mode::Off) == Grouping::Joined);
        CHECK(g3::windowGrouping(lcd, Mode::Joined) == Grouping::Joined);
    }
    CHECK(!g3::compareWindowTiles(g3::firstLCD(1920, 1093, 1), Mode::On));
    CHECK(g3::windowGrouping(g3::firstLCD(1920, 1093, 1), Mode::On) == Grouping::Joined);
    CHECK(!g3::compareWindowTiles({}, Mode::On));
    CHECK(!g3::compareWindowTiles(g3::firstLCD(1920, 1093, 1), Mode::Split));

    g3::TerrainDamage damage;
    damage.add(-10, -10, 8, 8);
    damage.add(248, 184, 280, 240);
    damage.add(1, 2, 0, 4);
    damage.add(256, 0, 300, 192);
    CHECK(damage.tiles.front() == 1 && damage.tiles.back() == 0x80000000u);
    for (auto r : {g3::firstLCD(871, 799, 1), g3::firstLCD(1280, 720, 1), g3::firstLCD(3840, 2160, 1)}) {
        auto contains = [](g3::LCDRect a, g3::LCDRect b) {
            return a.x <= b.x && a.y <= b.y && a.x + a.w >= b.x + b.w && a.y + a.h >= b.y + b.h;
        };
        auto test = [&](const g3::TerrainDamage &mask, unsigned count) {
            g3::WindowDamage plan(mask, r);
            CHECK(count == plan.count && contains(r, plan.area));
            for (unsigned i = 0; i < count; ++i) {
                CHECK(contains(plan.area, plan.clips[i]));
            }
            for (int y = 0; y < 24; ++y) {
                for (int x = 0; x < 32; ++x) {
                    if (!(mask.tiles[y] & (1u << x))) {
                        continue;
                    }
                    int left = x * r.w / 32, top = y * r.h / 24;
                    g3::LCDRect tile{r.x + left, r.y + top, ((x + 1) * r.w + 31) / 32 - left,
                                     ((y + 1) * r.h + 23) / 24 - top};
                    CHECK(contains(plan.clips[0], tile) || (count == 2 && contains(plan.clips[1], tile)));
                }
            }
        };
        test(damage, 2);
        test(g3::TerrainDamage::full(), 1);
        g3::TerrainDamage bands;
        bands.add(0, 0, 256, 8);
        test(bands, 1);
        bands.add(0, 184, 256, 192);
        test(bands, 2);
        bands.add(9, 151, 99, 166);
        test(bands, 2);
    }
}

// Simulate a minimized window without depending on a window manager.
struct TestSurface : g3::Surface {
    g3::SDLWindow window{"G3 presentation test", 800, 600, true, false, 3, false, g3::Presenter::Vulkan};
    bool hidden = false;
    std::vector<const char *> extensions() const override {
        return window.extensions();
    }
    VkSurfaceKHR create(VkInstance instance) const override {
        return window.create(instance);
    }
    VkExtent2D drawable() const override {
        return hidden ? VkExtent2D{} : window.drawable();
    }
    bool uncapped() const override {
        return window.uncapped();
    }
};

// Exercise descriptor and command reuse across source changes. Run with
// G3_TEST_WSI=x11 or wayland and synchronization validation enabled.
void checkSwapchain() {
    TestSurface window;
    bool measure = std::getenv("G3_TEST_TIMESTAMPS");
    g3::Vulkan gpu(3, measure, &window, g3::DevicePreference::LowPower, g3::WindowTileMode::On);
    auto screen = std::make_unique<g3::Display>();
    screen->mainOnTop = 1;
    std::vector<g3::Word> software(256 * 192, 0xff123456);
    gpu.present(true, false, software.data(), software.data());
    const g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                                   {{12, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                                   {{0, -8, 0, 1}, 0, 0, 0xff123456, 0, 0}};
    const g3::Index indices[] = {0, 1, 2};
    const g3::Actor actor[] = {{0, 3, {0, 0, 1, 0.5f}}};
    auto terrain = std::make_unique<g3::Terrain>();
    terrain->counters.columns[0] = 0x8000;
    terrain->counters.characters[0] = 1;
    terrain->counters.palette[1] = 31;
    g3::Camera hud{};
    hud.setCounters(0, 400);
    gpu.loadActors(vertices, indices);
    // Startup must present a normal scene even after offscreen wipes.
    // Subsequent terrain loads still invalidate the per-image history.
    gpu.loadTerrain(*terrain);
    gpu.startTerrain(hud, actor, true);
    gpu.wait();
    CHECK(gpu.terrainStats().batchedPresents > 0 && gpu.terrainStats().overlayFrames > 0);
    for (int cycle = 0; cycle < 2; ++cycle) {
        gpu.loadTerrain(*terrain);
        expectError<std::invalid_argument>([&] { gpu.presentTerrain({}, actor, 0); });
        expectError<std::invalid_argument>([&] { gpu.presentTerrain({}, actor, 193); });
        expectError<std::invalid_argument>([&] { gpu.presentTerrain({}, actor, 192, 193); });
        // Submit an upload without an available image, then repaint it.
        auto before = gpu.terrainStats();
        window.hidden = true;
        gpu.presentTerrain({}, actor);
        CHECK(gpu.terrainStats().batchedPresents == before.batchedPresents);
        window.hidden = false;
        gpu.present(false, false);
        for (unsigned i = 0; i < 9; ++i) {
            gpu.presentTerrain({}, actor, i < 4 ? 9 : 89);
        }
        auto after = gpu.terrainStats();
        CHECK(after.batchedPresents == before.batchedPresents + 9);
        // One full LCD, four 9-row updates and five 89-row updates.
        CHECK(after.terrainGroups - before.terrainGroups == 32 * (24 + 4 * 2 + 5 * 12));
        CHECK(after.windowPixels > before.windowPixels && after.partialPresents <= after.batchedPresents);
        CHECK(after.overlayFrames == before.overlayFrames + 10);
        // The half-open 12x8 bounds touch two tiles per frame.
        // No sample falls in the row starting at y=8.
        CHECK(after.overlayTiles == before.overlayTiles + 10 * 2);
        gpu.presentTerrain({});
        gpu.present(false, false);
        CHECK(gpu.terrainStats().overlayTiles == after.overlayTiles);
        // Exercise frame reuse, including the stationary scenery behind
        // the moving triangle. A previously occupied tile needs a redraw
        // when the overlay leaves, even though its scenery hasn't changed.
        auto lcd = window.drawable();
        auto rect = g3::firstLCD(lcd.width, lcd.height, 1);
        if (g3::compareWindowTiles(rect, g3::WindowTileMode::On)) {
            gpu.wait();
            auto start = gpu.terrainStats();
            for (int i = 0; i < 24; ++i) {
                auto moved = actor[0];
                moved.anchor[0] = float(16 * (i % 12));
                gpu.presentTerrain(hud, std::span(&moved, 1));
            }
            for (int i = 0; i < 12; ++i) {
                gpu.presentTerrain(hud);
            }
            gpu.wait();
            auto end = gpu.terrainStats();
            auto compared = end.comparedWindows - start.comparedWindows;
            CHECK(compared > 0 && compared <= 36);
            CHECK(end.windowGroups - start.windowGroups == 96 * compared);
            CHECK(measure ? end.windowTailUs > start.windowTailUs : end.windowTailUs == 0);
            if (measure) {
                auto saved = end.skippedWindowPixels - start.skippedWindowPixels;
                auto tileArea = uint64_t(rect.w / 32) * (rect.h / 24);
                CHECK(saved > 0 && saved <= compared * 768 * tileArea);
                CHECK(saved >= (compared * 768 - (end.backgroundTiles - start.backgroundTiles)) * tileArea);

                // A software frame invalidates every snapshot. With no
                // actors and a constant HUD, each acquired image must
                // seed all 768 tiles once and then draw zero tiles.
                gpu.present(true, false, software.data(), software.data());
                for (int i = 0; i < 24; ++i) {
                    gpu.presentTerrain(hud, {}, g3::TerrainDamage{});
                }
                gpu.wait();
                auto flat = gpu.terrainStats();
                compared = flat.comparedWindows - end.comparedWindows;
                saved = flat.skippedWindowPixels - end.skippedWindowPixels;
                CHECK(saved > 0 && saved < compared * 768 * tileArea);
                CHECK(saved % (768 * tileArea) == 0);
                auto tiles = flat.backgroundTiles - end.backgroundTiles;
                CHECK(tiles + saved / tileArea == compared * 768);
                CHECK(tiles == 8 * (flat.backgroundRuns - end.backgroundRuns));
                // Empty comparisons dispatch zero groups after the initial snapshot.
                CHECK(tiles == 8 * (flat.windowGroups - end.windowGroups));

                // Change one digit, hold it, then restore it. Partial
                // frames must keep each acquired image's history valid.
                // A full comparison after the holds must also see the
                // restored digit. A late first acquisition can add a
                // whole snapshot, never a partial set of extra tiles.
                g3::TerrainDamage digit;
                digit.add(0, 0, 8, 8);
                auto one = hud;
                one.setCounters(1, 400);
                for (int i = 0; i < 24; ++i) {
                    gpu.presentTerrain(i < 12 ? one : hud, {}, digit);
                }
                gpu.presentTerrain(hud);
                gpu.wait();
                auto restored = gpu.terrainStats();
                tiles = restored.backgroundTiles - flat.backgroundTiles;
                compared = restored.comparedWindows - flat.comparedWindows;
                saved = restored.skippedWindowPixels - flat.skippedWindowPixels;
                CHECK(compared >= 24 && tiles <= compared * 768);
                auto groups = restored.windowGroups - flat.windowGroups;
                CHECK(groups >= compared && groups < 96 * compared);
                auto regions = restored.presentRegions - flat.presentRegions;
                auto hinted = restored.presentRegionPixels - flat.presentRegionPixels;
                if (regions) {
                    // One rectangle per hint, either the digit or the
                    // whole view for a newly acquired image or reset.
                    CHECK(regions == compared);
                    CHECK(hinted >= regions * tileArea && hinted < regions * 768 * tileArea);
                    CHECK((hinted - regions * tileArea) % (767 * tileArea) == 0);
                } else {
                    CHECK(hinted == 0);
                }
                CHECK(tiles % 768 > 0 && tiles % 768 <= 25);
                // Only texel (0,0) differs. Every partial draw covers
                // exactly the window samples nearest that one texel.
                auto side = (uint64_t(rect.w / 32) + 3) / 8;
                CHECK(saved == (compared - tiles / 768) * 768 * tileArea - (tiles % 768) * side * side);
                CHECK(restored.backgroundRuns - flat.backgroundRuns == (tiles / 768) * 96 + tiles % 768);

                // Alternating columns use every slot in the overlay
                // list and can restore 384 separate background tiles.
                auto runPattern = [&](unsigned step) {
                    auto before = gpu.terrainStats();
                    for (unsigned i = 0; i < 12; ++i) {
                        std::vector<g3::Actor> stripes;
                        for (unsigned x = (i % step) * 8; x < 256; x += step * 8) {
                            auto a = actor[0];
                            a.anchor[0] = float(x);
                            a.scaleY = 24;
                            a.clip.left = x;
                            a.clip.right = x + 8;
                            stripes.push_back(a);
                        }
                        gpu.presentTerrain(hud, stripes);
                    }
                    gpu.wait();
                    auto after = gpu.terrainStats();
                    auto frames = after.comparedWindows - before.comparedWindows;
                    CHECK(frames > 0);
                    CHECK(after.drawnOverlayTiles - before.drawnOverlayTiles == frames * (768 / step));
                    // A full row can span all four comparison groups.
                    CHECK(after.overlayRuns - before.overlayRuns == frames * (step == 1 ? 24 : 384));
                };
                runPattern(2);
                runPattern(1);

                // A motionless actor over an unchanged background
                // should stay on each image after the first redraw.
                auto held = gpu.terrainStats();
                for (int i = 0; i < 24; ++i) {
                    gpu.presentTerrain(hud, actor, g3::TerrainDamage{});
                }
                gpu.wait();
                auto still = gpu.terrainStats();
                auto active = still.drawnOverlayTiles - held.drawnOverlayTiles;
                CHECK(active > 0 && active < 2 * (still.comparedWindows - held.comparedWindows));
                CHECK(active == 2 * (still.overlayRuns - held.overlayRuns));
            }
        }
        // Three slots, first at native scenery size and then with an
        // explicit combined capture at the requested 3D scale.
        for (int i = 0; i < 12; ++i) {
            bool capture = i >= 9;
            gpu.submitTerrain(cycle ? hud : g3::Camera{}, capture, actor);
            gpu.present(false, false);
            if (capture) {
                auto pixels = gpu.pixels();
                CHECK(pixels.size() == 768 * 576 * 4 && pixels[0] == (cycle ? std::byte{251} : std::byte{0x56}));
                CHECK(pixels[3] == std::byte{255} && pixels[3 * 4] == std::byte{0x56});
            }
        }
        // Switching back from capture refreshes the native plane once.
        // All slots see a 17-row edit on the first submit. Subsequent
        // actor-only changes need no scenery work.
        auto layered = [&](unsigned rows, unsigned groups) {
            auto start = gpu.terrainStats();
            gpu.presentTerrain({}, actor, 192, rows);
            CHECK(gpu.terrainStats().terrainGroups - start.terrainGroups == groups);
        };
        layered(0, 32 * 24);
        layered(0, 0);
        layered(0, 0);
        layered(0, 0);
        layered(17, 32 * 3);
        layered(0, 0);
        layered(0, 0);
        layered(0, 0);
        // The aligned cell touches just four 8x8 groups in total.
        gpu.updateCell(0, 10, 1);
        layered(0, 4);
        layered(0, 0);
        layered(0, 0);
        layered(0, 0);
        // Leave a gap between two bands. Exercise LOAD and re-recording
        // with a moving scissor while the actor overlay stays resident.
        for (int i = 0; i < 12; ++i) {
            g3::TerrainDamage bands;
            bands.add(0, 0, 256, 8);
            bands.add(210 - 3 * i, 179, 232 - 3 * i, 190);
            gpu.presentTerrain({}, actor, bands);
        }
        gpu.wait();
        for (int i = 0; i < 6; ++i) {
            gpu.submitScreens({}, *screen, true);
            gpu.present(true, false);
            gpu.present(false, i % 2);
            CHECK(gpu.secondaryPixels().size() == 768 * 576 * 4);
            gpu.present(false, true, software.data(), software.data());
        }
    }
    gpu.wait();
    if (!measure) {
        return;
    }

    // Shift a single lit texel from column 3 to column 2 in every
    // tile. At 1080p this needs all 768 background instances. Check
    // both the list capacity and the fractional nearest-sample edges.
    SDL_SetWindowSize(window.window.handle(), 1440, 1080);
    SDL_PumpEvents();
    auto lcd = window.drawable();
    auto rect = g3::firstLCD(lcd.width, lcd.height, 1);
    if (g3::windowGrouping(rect, g3::WindowTileMode::On) == g3::WindowGrouping::Exact) {
        terrain->characters[3] = 1;
        terrain->palette[8193] = 31;
        gpu.loadTerrain(*terrain);
        for (int i = 0; i < 24; ++i) {
            gpu.presentTerrain({});
        }
        gpu.wait();
        auto before = gpu.terrainStats();
        g3::Camera shifted{};
        shifted.x = 1;
        for (int i = 0; i < 12; ++i) {
            gpu.presentTerrain(shifted);
        }
        gpu.wait();
        auto after = gpu.terrainStats();
        auto compared = after.comparedWindows - before.comparedWindows;
        auto tiles = after.backgroundTiles - before.backgroundTiles;
        auto runs = after.backgroundRuns - before.backgroundRuns;
        CHECK(after.fineWindows - before.fineWindows == compared);
        // A late first acquisition may still seed the whole view
        // using 96 runs. All remaining changed images use 768 runs.
        CHECK(tiles % 768 == 0 && tiles / 768 <= compared && runs <= tiles);
        CHECK((tiles - runs) % (768 - 96) == 0);
        auto seeds = (tiles - runs) / (768 - 96);
        CHECK(tiles / 768 > seeds);
        auto changed = tiles / 768 - seeds;
        auto pitch = uint64_t(rect.w / 32);
        auto edge = [pitch](unsigned pixel) { return (pixel * pitch + 3) / 8; };
        auto area = (edge(4) - edge(2)) * edge(1);
        auto skipped = after.skippedWindowPixels - before.skippedWindowPixels;
        CHECK(skipped == 768 * ((compared - seeds) * pitch * pitch - changed * area));
    }
}
} // namespace

int main() {
    checkWindowWork();
    checkWindowPlan();
    checkWindowRegions();
    checkDamage();
    auto driver = std::getenv("G3_TEST_WSI");
    if (driver) {
        CHECK(SDL_setenv("SDL_VIDEODRIVER", driver, 1) == 0);
    }
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    checkLayout(true, 512, 768, {0, 0, 512, 384});
    checkLayout(true, 401, 815, {0, 107, 400, 300});
    checkLayout(false, 768, 1024, {0, 224, 768, 576}, 2);
    checkLayout(false, 1025, 769, {0, 0, 1024, 768});
    checkLayout(true, 1024, 900, {212, 0, 600, 450});
    checkLayout(false, 256, 192, {0, 0, 256, 192});
    checkLayout(false, 767, 575, {1, 1, 764, 573});
    for (int height : {720, 1080, 1440, 2160}) {
        int width = height * 16 / 9;
        auto preset = g3::WindowSize::preset(std::to_string(height));
        CHECK(preset.height == height && preset.width == width);
        checkLayout(false, width, height, {(width - height * 4 / 3) / 2, 0, height * 4 / 3, height});
        checkLayout(true, width, height, {(width - height * 2 / 3) / 2, 0, height * 2 / 3, height / 2});
    }
    CHECK(g3::lcdCoordinate(0, 480, 256) == 0);
    CHECK(g3::lcdCoordinate(479, 480, 256) == 255);
    CHECK(g3::lcdCoordinate(7, 480, 256) == 4);
    CHECK(g3::lcdCoordinate(359, 360, 192) == 191);
    if (driver) {
        checkSwapchain();
    }
    SDL_Quit();
}
