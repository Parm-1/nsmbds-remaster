#include "../src/sdl_window.hpp"
#include "g3/vulkan.hpp"
#include "check.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <SDL_syswm.h>
#include <X11/Xutil.h>

namespace {
// Repeat a 16x16 panel. The second frame changes two adjacent
// columns on different inner rows of each horizontal pair of tiles.
unsigned indexAt(unsigned x, unsigned y, unsigned frame) {
    x %= 16;
    y %= 16;
    unsigned index = 1 + (x + y * 16) % 255;
    if (frame == 1 && ((x == 7 && y % 8 == 1) || (x == 8 && y % 8 == 6))) {
        index ^= 128;
    }
    // Frame two changes alternating tile columns on alternating
    // rows. Frame three holds the same columns down the whole view.
    bool change = frame == 2 ? (x < 8) == (y < 8) : frame == 3 && x < 8;
    if (change && x % 8 == 3 && y % 8 == 4) {
        index ^= 128;
    }
    // The second animation starts with an unchanged frame. Exercise
    // both cuts, then make matching halves join across all eight tiles.
    unsigned u = x % 8, v = y % 8;
    if ((frame == 5 && ((u == 0 && v == 0) || (u == 7 && v == 7))) ||
        (frame == 6 && ((u == 0 && (v == 0 || v == 7)) || (u == 7 && (v == 1 || v == 6)))) ||
        (frame == 7 && (v == 2 || v == 5))) {
        // Index zero is transparent and cannot represent the test color.
        index = index == 128 ? 1 : index ^ 128;
    }
    // At 720p test both sides of the cut between columns 3 and 4.
    // Only frame nine has both changes in the facing halves.
    if ((frame == 9 && ((x == 4 && v == 1) || (x == 11 && v == 3))) ||
        (frame == 10 && ((x == 3 && v == 1) || (x == 11 && v == 3))) ||
        (frame == 11 && ((x == 4 && v == 1) || (x == 12 && v == 3)))) {
        index ^= 128;
    }
    // The short rectangle spans rows 2 through 6. Its interior
    // can cover row 4 of the neighbor. Frame 14 stops at row 1.
    if ((frame == 13 && ((x == 0 && (v == 0 || v == 7)) || (x == 7 && v == 4) || (x == 8 && (v == 2 || v == 6)))) ||
        (frame == 14 && ((x == 15 && (v == 0 || v == 7)) || (x == 8 && v == 4) || (x == 10 && v == 1) ||
                         (x == 7 && (v == 2 || v == 6)))) ||
        (frame == 15 && (((u == 0 || u == 7) && v == 3) || (x == 3 && (v == 0 || v == 7))))) {
        index = index == 128 ? 1 : index ^ 128;
    }
    return index;
}

unsigned rgb(unsigned index) {
    unsigned red = index % 32, green = index / 8, blue = 31 - red;
    return red | (green << 5) | (blue << 10);
}

std::unique_ptr<g3::Terrain> pattern(unsigned start = 0) {
    auto terrain = std::make_unique<g3::Terrain>();
    for (unsigned tile = 0; tile < 4; ++tile) {
        terrain->panels[0][tile] = 14 + tile;
    }
    for (unsigned i = 0; i < 256; ++i) {
        terrain->palette[8192 + i] = rgb(i);
    }
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 0; x < 16; ++x) {
            for (unsigned frame = 0; frame < 4; ++frame) {
                unsigned id = 1408 + y / 8 * 8 + frame * 2 + x / 8;
                terrain->characters[id * 64 + (y % 8) * 8 + x % 8] = indexAt(x, y, start + frame);
            }
        }
    }
    return terrain;
}

struct Square {
    unsigned x, y, rgb;
    bool translucent = false;
};

// Read only this test window, on an isolated 24-bit Xvfb display.
// The window server may still be processing a queued presentation.
void verify(SDL_Window *window, unsigned width, unsigned height, unsigned frame, std::span<const Square> squares = {}) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    CHECK(SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_X11);
    auto &x11 = info.info.x11;
    unsigned view = height * 4 / 3, left = (width - view) / 2;
    auto channel = [](unsigned n) { return (n << 3) | (n >> 3); };
    auto destroy = [](XImage *image) { XDestroyImage(image); };
    for (unsigned attempt = 0; ; ++attempt) {
        SDL_PumpEvents();
        std::unique_ptr<XImage, decltype(destroy)> image(
            XGetImage(x11.display, x11.window, 0, 0, width, height, AllPlanes, ZPixmap), destroy);
        CHECK(image && image->red_mask == 0xff0000 && image->green_mask == 0xff00 && image->blue_mask == 0xff);
        bool match = true;
        for (unsigned y = 0; y < height && match; ++y) {
            unsigned v = (2 * y + 1) * 192 / (2 * height);
            for (unsigned x = 0; x < width; ++x) {
                unsigned expected = 0;
                if (x >= left && x < left + view) {
                    unsigned u = (2 * (x - left) + 1) * 256 / (2 * view);
                    unsigned c = rgb(indexAt(u, v, frame));
                    expected = (channel(c & 31) << 16) | (channel((c >> 5) & 31) << 8) | channel(c >> 10);
                    for (auto square : squares) {
                        if (u >= square.x && u < square.x + 8 && v >= square.y && v < square.y + 8) {
                            // 128/255 opacity over 8-bit channels leaves
                            // exactly floor(channel / 2) after rounding.
                            expected = square.translucent ? ((expected & 0xfefefe) >> 1) + square.rgb : square.rgb;
                        }
                    }
                }
                unsigned actual = XGetPixel(image.get(), x, y) & 0xffffff;
                if (actual != expected) {
                    if (attempt == 30) {
                        throw std::runtime_error("Window " + std::to_string(height) + " at " + std::to_string(x) +
                                                 "," + std::to_string(y) + " got " + std::to_string(actual) +
                                                 " expected " + std::to_string(expected));
                    }
                    match = false;
                    break;
                }
            }
        }
        if (match) {
            return;
        }
        SDL_Delay(10);
    }
}

void checkWindow(unsigned height, g3::WindowTileMode mode, unsigned scale = 1) {
    unsigned width = height * 16 / 9;
    g3::SDLWindow window("G3 window pixels", width, height, false, false, scale, false, g3::Presenter::Vulkan);
    CHECK(window.drawable().width == width && window.drawable().height == height);
    g3::Vulkan gpu(scale, true, &window, g3::DevicePreference::LowPower, mode);
    auto terrain = pattern();
    gpu.loadTerrain(*terrain);
    auto show = [&](unsigned frame, const g3::TerrainDamage &damage = g3::TerrainDamage::full()) {
        // Give each swapchain image time to acquire the new pattern.
        for (unsigned i = 0; i < 12; ++i) {
            gpu.presentTerrain({0, 0, i, (frame % 4) * 2}, {}, damage);
        }
        gpu.wait();
        verify(window.handle(), width, height, frame);
        return gpu.terrainStats();
    };
    auto before = show(0);
    auto after = show(1);
    auto comparisons = after.comparedWindows - before.comparedWindows;
    CHECK(after.windowSnapshotBytes == 256 * 192 * (scale == 1 ? 4 : 2));
    auto read = after.windowSnapshotReadBytes - before.windowSnapshotReadBytes;
    // A newly acquired image can seed a snapshot without reading it.
    CHECK(read && read % after.windowSnapshotBytes == 0 && read <= comparisons * after.windowSnapshotBytes);
    bool joined = mode == g3::WindowTileMode::Joined;
    bool halves = !joined && height < 1080;
    CHECK(comparisons && after.fineWindows - before.fineWindows == (!joined && !halves ? comparisons : 0));
    CHECK(after.halfWindows - before.halfWindows == (halves ? comparisons : 0));
    auto uploads = after.windowWorkBytes - before.windowWorkBytes;
    CHECK(after.reusedWindowPlans > before.reusedWindowPlans);
    CHECK(uploads % 16 == 0 && uploads < 16 * comparisons);
    auto tiles = after.backgroundTiles - before.backgroundTiles;
    auto runs = after.backgroundRuns - before.backgroundRuns;
    CHECK(tiles >= 768 && tiles % 768 == 0);
    CHECK(after.backgroundSplits == before.backgroundSplits);
    auto pitch = uint64_t(height / 24);
    auto edge = [pitch](unsigned i) { return (i * pitch + 3) / 8; };
    uint64_t area = 96 * (edge(57) - edge(7)) * (edge(7) - edge(1));
    // A late first acquisition seeds the entire view in 96 rectangles.
    auto checkBounds = [&](const auto &initial, const auto &final, unsigned rectangles, uint64_t pixels) {
        auto compared = final.comparedWindows - initial.comparedWindows;
        auto changed = final.backgroundTiles - initial.backgroundTiles;
        auto draws = final.backgroundRuns - initial.backgroundRuns;
        auto frames = changed / 768;
        CHECK(changed % 768 == 0 && draws <= frames * rectangles);
        auto seeds = (frames * rectangles - draws) / (rectangles - 96);
        CHECK(frames > seeds && draws == seeds * 96 + (frames - seeds) * rectangles);
        CHECK(final.backgroundSplits == initial.backgroundSplits);
        auto saved = final.skippedWindowPixels - initial.skippedWindowPixels;
        CHECK(saved == (compared - seeds) * 768 * pitch * pitch - (frames - seeds) * pixels);
    };
    if (!joined) {
        // The changes touch the seam, but lie in opposite vertical halves.
        area = 384 * ((edge(8) - edge(7)) * (edge(2) - edge(1)) + (edge(9) - edge(8)) * (edge(7) - edge(6)));
        checkBounds(before, after, 768, area);
    } else {
        // Forced wide runs form 96 groups of eight tiles.
        CHECK(runs == tiles / 8);
        auto saved = after.skippedWindowPixels - before.skippedWindowPixels;
        auto extra = comparisons * 768 * pitch * pitch - saved - (tiles / 768) * area;
        CHECK(extra % (768 * pitch * pitch - area) == 0 && extra / (768 * pitch * pitch - area) < tiles / 768);
    }
    auto start = show(0);
    // Exercise all three dispatch encodings on the same swapchain.
    g3::TerrainDamage alternating, sparse, repeated;
    for (unsigned row = 0; row < 24; ++row) {
        alternating.tiles[row] = row & 1 ? 0xaaaaaaaau : 0x55555555u;
        sparse.tiles[row] = row & 1 ? ~0u : 0;
        repeated.tiles[row] = 0x55555555u;
    }
    auto mixed = show(2, alternating);
    auto bands = show(3, sparse);
    auto end = show(0, repeated);
    // Pending damage can make the first update on a reacquired image
    // denser. Once the mask settles, each slot only needs one upload.
    auto count = mixed.comparedWindows - start.comparedWindows;
    auto bytes = mixed.windowWorkBytes - start.windowWorkBytes;
    CHECK(bytes >= 112 && bytes <= 112 * count);
    count = bands.comparedWindows - mixed.comparedWindows;
    bytes = bands.windowWorkBytes - mixed.windowWorkBytes;
    CHECK(bytes >= 112 && bytes <= 112 * count);
    count = end.comparedWindows - bands.comparedWindows;
    bytes = end.windowWorkBytes - bands.windowWorkBytes;
    CHECK(bytes > 0 && bytes < 112 * count);
    if (halves) {
        terrain = pattern(8);
        gpu.loadTerrain(*terrain);
        auto pair = [&](unsigned frame, unsigned left, unsigned right) {
            auto initial = show(8);
            auto final = show(frame);
            bool merge = frame == 9;
            auto pixels = merge ? (edge(right + 1) - edge(left)) * (edge(4) - edge(1))
                                : (edge(left + 1) - edge(left)) * (edge(2) - edge(1)) +
                                      (edge(right + 1) - edge(right)) * (edge(4) - edge(3));
            checkBounds(initial, final, merge ? 384 : 768, 384 * pixels);
        };
        pair(9, 4, 11);
        pair(10, 3, 11);
        pair(11, 4, 12);
    }
    bool splitting = height >= 1080 && mode == g3::WindowTileMode::Split;
    if (splitting) {
        terrain = pattern(4);
        gpu.loadTerrain(*terrain);
        auto split = [&](unsigned frame, uint64_t tileArea, unsigned rectangles) {
            auto initial = show(4);
            auto final = show(frame);
            auto compared = final.comparedWindows - initial.comparedWindows;
            auto changed = final.backgroundTiles - initial.backgroundTiles;
            auto divided = final.backgroundSplits - initial.backgroundSplits;
            CHECK(divided && divided % 768 == 0 && changed >= divided && changed % 768 == 0);
            auto updates = divided / 768;
            auto seeds = (changed - divided) / 768;
            CHECK(final.backgroundRuns - initial.backgroundRuns == seeds * 96 + updates * rectangles);
            CHECK(final.skippedWindowPixels - initial.skippedWindowPixels ==
                  768 * ((compared - seeds) * pitch * pitch - updates * tileArea));
        };
        // Two isolated corners per tile fill all 1,536 slots. Widths
        // include the half-pixel tie at fractional display scales.
        split(5, edge(1) * edge(1) + (pitch - edge(7)) * (pitch - edge(7)), 1536);
        split(6, edge(1) * pitch + (pitch - edge(7)) * (edge(7) - edge(1)), 1536);
        split(7, pitch * (edge(3) - edge(2) + edge(6) - edge(5)), 192);
    }
    bool shift = height >= 1080 && !joined && !splitting;
    if (shift) {
        terrain = pattern(12);
        gpu.loadTerrain(*terrain);
        auto boundary = [&](unsigned frame, uint64_t pixels) {
            auto initial = show(12);
            auto final = show(frame);
            checkBounds(initial, final, 768, pixels);
        };
        auto band = edge(7) - edge(2);
        // Three columns move left, then two move right.
        boundary(13, 384 * (edge(5) * pitch + (edge(9) - edge(5)) * band));
        boundary(14, 384 * ((edge(16) - edge(10)) * pitch + (edge(10) - edge(7)) * band));
        // A tall tile can give up both ends. Each eight-tile group
        // has four right edges and three left edges next to short tiles.
        auto tall = 4 * edge(5) - 3 * edge(3);
        boundary(15, 96 * (tall * pitch + (8 * pitch - tall) * (edge(4) - edge(3))));
    }
    std::printf("window_verified=%ux%u pixels=%u changed_area=%llu\n", width, height,
                width * height * (splitting || halves || shift ? 12 : 6), static_cast<unsigned long long>(area));
}

// The three colors have the same high five bits in each channel.
// Only the last is representable by the DS palette. A comparison that
// simply truncates a collision tint would miss these transitions.
void checkTints() {
    constexpr unsigned width = 1280, height = 720, scale = 2;
    g3::SDLWindow window("G3 snapshot colors", width, height, false, false, scale, false, g3::Presenter::Vulkan);
    g3::Vulkan gpu(scale, true, &window, g3::DevicePreference::LowPower);
    auto terrain = pattern();
    for (unsigned i = 1; i <= 3; ++i) {
        std::fill_n(terrain->panels[i], 4, (1u << 12) | (40u + i));
        std::fill_n(terrain->characters + (40 + i) * 64, 64, i);
        terrain->flags[i] = i < 3 ? 0x10000 : 0;
    }
    terrain->palette[8192 + 256 + 1] = 0;
    terrain->palette[8192 + 256 + 2] = 1;
    terrain->palette[8192 + 256 + 3] = 16 | (8 << 5) | (4 << 10);
    gpu.loadTerrain(*terrain);
    auto show = [&](unsigned panel, unsigned color) {
        gpu.updateCell(0, 0, panel);
        for (unsigned i = 0; i < 12; ++i) {
            gpu.presentTerrain({0, 0, i, 1}, {}, g3::TerrainDamage::full());
        }
        gpu.wait();
        Square cell[] = {{0, 0, color}, {8, 0, color}, {0, 8, color}, {8, 8, color}};
        verify(window.handle(), width, height, 0, cell);
    };
    show(1, 0x804020);
    show(2, 0x844020);
    show(3, 0x824120);
    show(1, 0x804020);
}

// Exercise the separate actor attachment through the swapchain.
// The last square passes over the third one, leaves and returns.
void checkActors(unsigned height, unsigned scale, g3::WindowTileMode mode,
                 g3::ActorClears clears = g3::ActorClears::Retained) {
    unsigned width = height * 16 / 9;
    g3::SDLWindow window("G3 actor layers", width, height, false, false, scale, false, g3::Presenter::Vulkan);
    CHECK(window.drawable().width == width && window.drawable().height == height);
    g3::Vulkan gpu(scale, true, &window, g3::DevicePreference::LowPower, mode, g3::ColorBuffering::Shared,
                   g3::ActorBatching::Instanced, g3::TerrainThreads::Paired, clears);
    auto terrain = pattern();
    // Panel one changes just its upper-left tile to solid blue.
    std::copy_n(terrain->panels[0], 4, terrain->panels[1]);
    terrain->panels[1][0] = (1u << 12) | 40u;
    std::fill_n(terrain->characters + 40 * 64, 64, 1);
    terrain->palette[8192 + 256 + 1] = 31u << 10;
    gpu.loadTerrain(*terrain);
    auto corner = [](float x, float y) { return g3::Vertex{{x, -y, 0, 1}, 0, 0, 0xff00ff00, 0, 0}; };
    g3::Vertex vertices[12] = {corner(0, 0), corner(8, 0), corner(0, 8), corner(8, 8)};
    for (unsigned i = 0; i < 4; ++i) {
        vertices[i + 4] = vertices[i];
        vertices[i + 4].rgba = 0xff0000ff;
        vertices[i + 8] = vertices[i];
        vertices[i + 8].rgba = 0x800000ff;
    }
    g3::Index indices[] = {0, 1, 2, 1, 2, 3, 4, 5, 6, 5, 6, 7, 8, 9, 10, 9, 10, 11};
    gpu.loadActors(vertices, indices);
    if (mode == g3::WindowTileMode::Off || mode == g3::WindowTileMode::Joined) {
        // Alternate colors across all three group boundaries. Both the
        // indirect CPU list and the GPU-generated list use one full row.
        std::array<g3::Actor, 32> stripe;
        std::array<Square, 32> expected;
        for (unsigned i = 0; i < stripe.size(); ++i) {
            stripe[i] = {6 * (i & 1), 6, {float(8 * i), 64, 1, .5f}};
            expected[i] = {8 * i, 64, i & 1 ? 0xff0000u : 0x00ff00u};
        }
        auto check = [&](const g3::TerrainDamage &damage, unsigned tiles, unsigned runs) {
            // Age the damage on every swapchain image before counting.
            for (int i = 0; i < 8; ++i) {
                gpu.presentTerrain({}, stripe, damage);
            }
            gpu.wait();
            auto start = gpu.terrainStats();
            for (int i = 0; i < 8; ++i) {
                gpu.presentTerrain({}, stripe, damage);
            }
            gpu.wait();
            auto end = gpu.terrainStats();
            if (mode == g3::WindowTileMode::Off) {
                CHECK(end.overlayUploadRuns - start.overlayUploadRuns == 8);
                CHECK(end.overlayUploadBytes - start.overlayUploadBytes == 8 * 20);
            } else {
                CHECK(end.comparedWindows - start.comparedWindows == 8);
                CHECK(end.drawnOverlayTiles - start.drawnOverlayTiles == 8 * tiles);
                CHECK(end.overlayRuns - start.overlayRuns == 8 * runs);
            }
            verify(window.handle(), width, height, 0, expected);
        };
        check(g3::TerrainDamage::full(), 32, 1);
        if (mode == g3::WindowTileMode::Joined) {
            g3::TerrainDamage damage;
            // Adjacent partners merge. A final unpaired group must
            // ignore the stale fourth entry in the upload slot.
            damage.tiles[8] = 0x00ffffff;
            check(damage, 24, 2);
            damage.tiles[8] = 0xff0000ff;
            check(damage, 16, 2);
            // The pair crosses a row boundary. Only row eight has actors.
            damage.tiles[7] = 0xff000000;
            damage.tiles[8] = 0x000000ff;
            check(damage, 8, 1);
        }
        std::printf("wide_overlay_verified=%ux%u direct=%u\n", width, height,
                    unsigned(mode == g3::WindowTileMode::Off));
        return;
    }
    Square squares[] = {{8, 8, 0x00ff00}, {248, 184, 0x00ff00}, {40, 64, 0x00ff00}, {24, 64, 0xff0000}};
    g3::Actor actors[] = {{0, 6, {8, 8, 1, .5f}}, {0, 6, {248, 184, 1, .5f}},
                          {0, 6, {40, 64, 1, .5f}}, {6, 6, {24, 64, 1, .25f}}};
    auto show = [&](unsigned count, unsigned x, bool refresh = false) {
        squares[3].x = x;
        actors[3].anchor[0] = float(x);
        gpu.presentTerrain({}, std::span(actors).first(count),
                           refresh ? g3::TerrainDamage::full() : g3::TerrainDamage{});
        gpu.wait();
        verify(window.handle(), width, height, 0, std::span(squares).first(count));
    };
    show(4, 24, true);
    show(4, 32);
    show(4, 40);
    show(4, 48);
    show(3, 48);
    show(4, 24, true);
    show(0, 24);
    auto stats = gpu.terrainStats();
    CHECK(stats.windowSnapshotBytes == (mode == g3::WindowTileMode::Off ? 0 : 256 * 192 * 2));
    CHECK(stats.overlayFrames == 6 && stats.overlayTiles == 22);
    if (clears == g3::ActorClears::Rectangles) {
        // Two isolated corner tiles in every pass. The two actors in
        // row eight move apart, join, overlap, separate and reappear.
        CHECK(stats.actorPasses == 6 && stats.rowClears == 6 && stats.actorInstances == 23);
        CHECK(stats.clearInstances == 20 && stats.actorPixels == 22u * 64 * scale * scale);
    } else {
        CHECK(stats.actorPasses == 5 && stats.partialActorPasses == 4 && stats.retainedActors == 13);
        CHECK(stats.actorInstances == 10 && stats.reusedActors == 1);
        if (clears == g3::ActorClears::RetainedRectangles) {
            // Only nine tiles need clearing. All 22 must be available
            // to the window, including the fully retained frame.
            CHECK(stats.rowClears == 5 && stats.clearInstances == 8);
            CHECK(stats.actorPixels == 9u * 64 * scale * scale);
        }
    }
    // Move a translucent overlay from scenery onto a retained green
    // actor and back. Check both layer combinations at fractional zoom.
    actors[3].first = 12;
    actors[3].effect = g3::Actor::Effect::Water;
    squares[3] = {24, 64, 0x800000, true};
    show(4, 24, true);
    show(4, 40);
    show(4, 48);
    show(3, 48);
    // Change the scenery behind the first square. Keep touching only
    // the four covered tiles until each acquired image has caught up.
    // The first two join, while the third and last each start a run.
    g3::TerrainDamage covered;
    for (unsigned i = 0; i < 4; ++i) {
        constexpr unsigned columns[] = {0, 1, 3, 7};
        unsigned x = columns[i] * 8;
        actors[i] = {0, 6, {float(x), 64, 1, .5f}};
        squares[i] = {x, 64, 0x00ff00};
        covered.add(x, 64, x + 8, 72);
    }
    gpu.presentTerrain({}, actors, g3::TerrainDamage::full());
    gpu.updateCell(0, 4, 1);
    gpu.presentTerrain({}, actors, covered);
    gpu.wait();
    auto before = gpu.terrainStats();
    for (unsigned i = 0; i < 12; ++i) {
        gpu.presentTerrain({}, actors, covered);
    }
    gpu.wait();
    auto after = gpu.terrainStats();
    auto fast = after.actorOnlyGroups - before.actorOnlyGroups;
    CHECK(fast > 0 && fast <= 12);
    CHECK(after.overlayRuns - before.overlayRuns == 12 * 3);
    CHECK(after.drawnOverlayTiles - before.drawnOverlayTiles == 12 * 4);
    verify(window.handle(), width, height, 0, squares);
    // Removing the overlay must restore even the previously hidden edit.
    gpu.presentTerrain({}, {}, g3::TerrainDamage{});
    gpu.wait();
    CHECK(gpu.terrainStats().windowSnapshotReadBytes == after.windowSnapshotReadBytes);
    Square revealed[] = {{0, 64, 0x0000fb}};
    verify(window.handle(), width, height, 0, revealed);
    // Leave the edit visible on each image before undoing it. A full
    // restore without reseeding history would miss the change back.
    for (unsigned i = 0; i < 12; ++i) {
        gpu.presentTerrain({}, {}, g3::TerrainDamage{});
    }
    gpu.wait();
    gpu.updateCell(0, 4, 0);
    gpu.presentTerrain({}, {}, covered);
    gpu.wait();
    verify(window.handle(), width, height, 0);
    bool restore = height >= 1080 && mode == g3::WindowTileMode::Auto;
    if (restore) {
        // Frame 13 would normally shift the first boundary left. The
        // green square covered all eight rows of tile zero, including
        // pixels outside the short neighbor's changed row interval.
        terrain = pattern(12);
        gpu.loadTerrain(*terrain);
        for (unsigned i = 0; i < 12; ++i) {
            gpu.presentTerrain({0, 0, i}, std::span(actors).first(1), g3::TerrainDamage::full());
        }
        gpu.wait();
        verify(window.handle(), width, height, 12, std::span(squares).first(1));
        gpu.presentTerrain({0, 0, 12, 2}, {}, g3::TerrainDamage::full());
        gpu.wait();
        verify(window.handle(), width, height, 13);
    }
    std::printf("actors_verified=%ux%u scale=%u pixels=%u partial=%llu retained=%llu actor_only=%llu\n", width, height,
                scale, width * height * (restore ? 16 : 14), static_cast<unsigned long long>(stats.partialActorPasses),
                static_cast<unsigned long long>(stats.retainedActors), static_cast<unsigned long long>(fast));
}
} // namespace

int main() {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    for (unsigned height : {720, 1080, 1440, 2160}) {
        checkWindow(height, g3::WindowTileMode::Auto);
        checkWindow(height, g3::WindowTileMode::Split);
        checkActors(height, 4, g3::WindowTileMode::Auto);
    }
    checkWindow(720, g3::WindowTileMode::Joined);
    // The same single-pixel edits must select identical rows and columns
    // with two vertical neighbors in each snapshot word.
    checkWindow(720, g3::WindowTileMode::Auto, 2);
    checkWindow(1080, g3::WindowTileMode::Split, 4);
    checkTints();
    // Non-power-of-two internal scale at a fractional presentation ratio.
    checkActors(1080, 3, g3::WindowTileMode::Auto);
    checkActors(1080, 3, g3::WindowTileMode::Off);
    checkActors(1080, 3, g3::WindowTileMode::Joined);
    // The longer background list changes the offset of the actor list.
    checkActors(1080, 4, g3::WindowTileMode::Split);
    // The indirect clear list follows both direct overlay IDs and GPU
    // counters in the upload slot. Check it with fractional scaling.
    checkActors(1080, 3, g3::WindowTileMode::Split, g3::ActorClears::Rectangles);
    checkActors(1080, 3, g3::WindowTileMode::Split, g3::ActorClears::RetainedRectangles);
    SDL_Quit();
}
