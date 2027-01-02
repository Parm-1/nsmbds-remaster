#include "crusher_stars.hpp"
#include "door_detours.hpp"
#include "dry_stars.hpp"
#include "moray_stars.hpp"
#include "test_scene.hpp"
#include "course_session.hpp"
#include "mini_castle.hpp"
#include "mini_pipe.hpp"
#include "oasis_stars.hpp"
#include "coin_passages.hpp"
#include "sky_stars.hpp"
#include "mini_haunt.hpp"
#include "pipe_stars.hpp"
#include "steer_stars.hpp"
#include "mini_maze.hpp"
#include "mini_striders.hpp"
#include "cliff_routes.hpp"
#include "mini_detours.hpp"
#include "finger_dip.hpp"
#include "mini_sky.hpp"
#include "sky_bonus.hpp"
#include "shell_passage.hpp"
#include "progress.hpp"
#include "cloud_stars.hpp"
#include "desert_stars.hpp"
#include "drain_secret.hpp"
#include "frost_secret.hpp"
#include "swamp_secret.hpp"
#include "tide_clouds.hpp"
#include "world_one_stars.hpp"
#include "tower_passage.hpp"
#include "board_throw.hpp"
#include "wheel_bonus.hpp"
#include "skyway_secret.hpp"
#include "world_three_stars.hpp"
#include "manor_secret.hpp"
#include "sand_stars.hpp"
#include "swing_stars.hpp"
#include "stone_textures.hpp"
#include "wave_texture.hpp"
#include "../tests/check.hpp"
#include "g3/vulkan.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstring>
#include <iostream>
#include <memory>
#include <limits>
#include <string_view>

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
    t.flags[8] = 0x10000;
    t.flags[0x18] = 0x80000;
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
    CHECK(s.coins == 1 && !s.items.empty() && s.items[0].kind == Reward::Coin);
    for (int i = 0; i < 20; ++i) {
        s.step({});
    }
    CHECK(s.coins == 2 && t.cells[6][2] == 0x18);
    s.restart();
    CHECK(t.cells[9][2] == 2 && t.cells[6][2] == 3);
    t.cells[9][2] = t.cells[6][2] = 0;
    t.cells[9][4] = 1;
    for (int i = 0; i < 60; ++i) {
        s.step({1, true, false});
    }
    CHECK(s.player.x == 57 * Body::unit - 1 && !s.player.vx);
    for (int i = 0; i < 3; ++i) {
        s.step({-1, true, false});
        CHECK(!s.player.vx && s.facing == -1);
    }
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
    CHECK(s.stomps == 1 && s.enemies.empty() && s.player.vy == -0x3f00);
    s.player.y = 220 * Body::unit;
    s.step({});
    CHECK(s.deaths == 2 && s.player.row() == 160);
    // A flat slope cap with no continuation above must support the player.
    t.flags[4] = 0x20000a;
    t.cells[10][2] = 4;
    s.step({});
    CHECK(s.player.grounded && s.player.row() == 160);
}

static void rewards() {
    auto area = std::make_unique<Course>();
    area->width = 512;
    area->height = 192;
    area->spawnX = 32;
    area->spawnY = 144;
    auto &t = area->terrain;
    t.flags[1] = t.flags[8] = 0x10000;
    t.flags[0x18] = 0x80000;
    t.flags[2] = 0x50000;
    t.flags[3] = 0x110000;
    t.flags[4] = 0x110005;
    for (int i = 0; i < 32; ++i) {
        t.cells[10][i] = 1;
    }
    Stage s(*area);
    auto wait = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            s.step({});
        }
    };
    auto &cell = t.cells[6][2];
    auto jump = [&] {
        CHECK(s.player.grounded);
        for (int i = 0; i < 12; ++i) {
            s.step({0, false, true});
        }
        wait(32);
    };
    cell = 3;
    jump();
    CHECK(cell == 3 && s.bumps.empty());
    s.restart();
    cell = 4;
    // These jumps are 44 updates apart. Hit five is at age 176,
    // hit six at 220 closes the window with one last coin.
    for (unsigned hits = 1; hits <= 5; ++hits) {
        jump();
        CHECK(s.coins == hits && cell == 4);
    }
    jump();
    CHECK(s.coins == 6 && cell == 0x18 && s.items.empty());
    jump();
    CHECK(s.coins == 6 && cell == 0x18 && s.items.empty());
    s.restart();
    CHECK(cell == 4 && !s.coins && s.items.empty());
    cell = 2;
    jump();
    CHECK(cell == 0x18 && s.items.size() == 1 && s.items[0].kind == Reward::Mushroom && s.items[0].rise);
    wait(52);
    CHECK(s.items.size() == 1 && !s.items[0].rise && s.items[0].body.vx > 0);
    // Bring the item to the player. The ROM test covers a moving pickup.
    auto collect = [&](Reward kind) {
        s.items.clear();
        s.items.push_back({s.player, kind, 0});
        s.step({});
        CHECK(s.items.empty());
    };
    collect(Reward::Mushroom);
    s.step({});
    CHECK(s.form == Form::Super && s.transform == 40);
    wait(40);
    CHECK(!s.transform && s.verticalScale() == 1);
    cell = 3;
    jump();
    CHECK(cell == 0);
    wait(35);
    cell = 2;
    jump();
    CHECK(s.items.size() == 1 && s.items[0].kind == Reward::Flower);
    collect(Reward::Flower);
    wait(41);
    CHECK(s.form == Form::Fire && s.firePalette());
    auto shoot = [&] {
        s.step({0, true, false});
        wait(4);
    };
    shoot();
    CHECK(s.shots.size() == 1);
    shoot();
    CHECK(s.shots.size() == 2 && s.shots.front().vy < 0);
    shoot();
    CHECK(s.shots.size() == 2);
    s.enemies.push_back(s.shots.front());
    s.step({});
    CHECK(s.enemies.empty() && s.shots.size() == 1);
    s.enemies.push_back(s.player);
    s.step({});
    CHECK(!s.dying() && s.form == Form::Small && s.protection);
    wait(42);
    CHECK(!s.dying() && !s.transform && s.protection);
    collect(Reward::Star);
    CHECK(s.star && s.enemies.empty());
    collect(Reward::Life);
    CHECK(s.extraLives == 1);
    s.restart();
    CHECK(!s.extraLives && !s.star && !s.protection && cell == 2 && s.shots.empty());
}

static void changes() {
    auto t = std::make_unique<g3::Terrain>();
    // Constant alpha changes only at the leading and trailing edges.
    std::memset(t->wipe, 128, sizeof(t->wipe));
    // Repeated map entry zero contains a horizontal pattern.
    t->characters[32768] = 1;
    t->layers[0].rows[0].velocity = 1024;
    t->counters.columns[240] = 0x8020; // clock units
    FrameChanges check(*t);
    CHECK(check.update({0, 0, 0, 0}, {}, false));
    CHECK(!check.update({0, 0, 1, 0}, {}, false));
    CHECK(!check.update({0, 0, 2, 0}, {}, false));
    CHECK(check.update({0, 0, 3, 0}, {}, false)); // line one updates a tick earlier
    CHECK(check.changedRows() == 2);
    CHECK(check.sceneryDamage().tiles[0] == ~0u && !check.sceneryDamage().tiles[1]);
    CHECK(check.update({0, 0, 4, 0}, {}, false)); // line zero also moves
    CHECK(check.changedRows() == 1);
    // The same scrolling rows disappear under a held top wipe. Moving
    // the edge back exposes them even if the next scroll step is zero.
    FrameChanges masked(*t);
    g3::Camera covered{};
    covered.setWipe(false, 7);
    CHECK(masked.updateScene(covered, {}, false));
    covered.frame = 4;
    CHECK(!masked.updateScene(covered, {}, false));
    CHECK(!masked.changedRows() && !masked.sceneryRows());
    covered.setWipe(false, 6);
    CHECK(masked.updateScene(covered, {}, false));
    covered.setWipe(false, 4);
    CHECK(masked.updateScene(covered, {}, false));
    covered.frame = 8;
    CHECK(masked.updateScene(covered, {}, false));
    g3::Camera hud{0, 0, 4, 0};
    hud.setCounters(9, 100);
    CHECK(check.update(hud, {}, false) && check.changedRows() == 16);
    CHECK(!check.update(hud, {}, false));
    hud.setCounters(9, 99);
    CHECK(check.update(hud, {}, false) && check.changedRows() == 16);
    CHECK(check.update({0, 0, 4, 0}, {}, false) && check.changedRows() == 16);
    hud.setWipe(false, 12);
    CHECK(check.update(hud, {}, false) && check.changedRows() == 192);
    hud.setWipe(false, 13);
    CHECK(check.update(hud, {}, false) && check.sceneryRows() == 104);
    CHECK(!check.sceneryDamage().tiles[6] && check.sceneryDamage().tiles[7] == ~0u);
    CHECK(check.sceneryDamage().tiles[12] == ~0u && !check.sceneryDamage().tiles[13]);
    CHECK(!check.sceneryDamage().tiles[9] && !check.sceneryDamage().tiles[10]);
    hud.setWipe(false, 12);
    CHECK(check.update(hud, {}, false) && check.sceneryRows() == 104);
    CHECK(!check.update(hud, {}, false));
    hud.setWipe(true, 12);
    CHECK(check.update(hud, {}, false) && check.changedRows() == 192);
    hud.setWipe(true, 13);
    CHECK(check.update(hud, {}, false) && check.sceneryRows() == 192);
    CHECK(!check.sceneryDamage().tiles[10] && check.sceneryDamage().tiles[11] == ~0u);
    CHECK(check.sceneryDamage().tiles[16] == ~0u && !check.sceneryDamage().tiles[17]);
    std::memset(t->iris, 128, sizeof(t->iris));
    hud.setIris(28);
    CHECK(check.update(hud, {}, false) && check.changedRows() == 192);
    hud.setIris(29);
    CHECK(check.update(hud, {}, false) && check.sceneryRows() == 108);
    CHECK(!check.sceneryDamage().tiles[9] && check.sceneryDamage().tiles[10] == 0x3c000);
    CHECK(check.sceneryDamage().tiles[13] == 0x3c000 && !check.sceneryDamage().tiles[14]);
    CHECK(!check.update(hud, {}, false));
    hud.setCounters(9, 99);
    CHECK(!hud.wipePhase() && check.update(hud, {}, false) && check.changedRows() == 192);
    CHECK(check.update({0, 0, 4, 0}, {}, false));
    CHECK(!check.update({0, 0, 5, 0}, {}, false));
    CHECK(check.update({0, 0, 5, 0}, {}, true));
    CHECK(check.update({1, 0, 5, 0}, {}, false));
    CHECK(check.update({1, 1, 5, 0}, {}, false));
    CHECK(check.update({1, 1, 5, 1}, {}, false));
    g3::Actor a[] = {{0, 3, {1, 1, 1, 0.5f}}};
    CHECK(check.update({1, 1, 5, 1}, a, false));
    CHECK(check.changedRows() == 192 && !check.sceneryRows());
    CHECK(!check.update({1, 1, 5, 1}, a, false));
    a[0].pose = 1;
    CHECK(check.update({1, 1, 5, 1}, a, false));
    CHECK(!check.update({1, 1, 5, 1}, a, false));
    a[0].clip.bottom = 1;
    CHECK(check.update({1, 1, 5, 1}, a, false));
    CHECK(!check.update({1, 1, 5, 1}, a, false));
    a[0].paletteShift = 1;
    CHECK(check.update({1, 1, 5, 1}, a, false));
    CHECK(check.update({1, 1, 5, 1}, {}, false));
    CHECK(check.changedRows() == 192 && !check.sceneryRows());
    CHECK(check.update({1, 1, 7, 1}, a, false));
    CHECK(check.changedRows() == 192 && check.sceneryRows() == 2);
    CHECK(check.update({1, 1, 8, 1}, {}, true));
    CHECK(check.changedRows() == 192 && check.sceneryRows() == 192);

    // Negative vertical offsets wrap on the 512-row map. A moving
    // band below the viewport should not wake the renderer.
    t->layers[0] = {};
    auto &layer = t->layers[1];
    layer.offset = -3;
    layer.verticalRate = 4096;
    layer.rows[190].velocity = -4096;
    FrameChanges wrap(*t);
    CHECK(wrap.update({}, {}, false));
    CHECK(!wrap.update({0, 0, 1}, {}, false) && !wrap.changedRows());
    CHECK(wrap.update({0, 3, 1}, {}, false));
    CHECK(wrap.update({0, 3, 2}, {}, false) && wrap.changedRows() == 192);
    CHECK(wrap.update({0, 12, 3}, {}, false));
    CHECK(wrap.update({0, 12, 4}, {}, false) && wrap.changedRows() == 183);
    CHECK(wrap.update({0, 12, 5}, {}, true) && wrap.changedRows() == 192);

    auto fixed = std::make_unique<g3::Terrain>();
    fixed->panels[1][0] = 2;
    fixed->panels[2][1] = 15;
    fixed->panels[3][2] = 34;
    fixed->cells[2][0] = 1;
    fixed->cells[14][0] = 2;
    fixed->cells[6][15] = 3;
    FrameChanges stable(*fixed);
    CHECK(stable.update({0, 0, 10, 0}, {}, false));
    CHECK(stable.update({0, 0, 11, 0}, {}, false));
    CHECK(stable.changedRows() == 40);
    CHECK(stable.sceneryDamage().tiles[4] == 1 && !stable.sceneryDamage().tiles[3]);
    CHECK(!stable.update({0, 0, 50, 0}, {}, false));
    CHECK(!stable.update({0, 0, 51, 2}, {}, false)); // only offscreen coins
    CHECK(stable.update({0, 0, 52, 8}, {}, false) && stable.changedRows() == 112);
    fixed->cells[1][1] = 2;
    CHECK(stable.update({0, 0, 53, 8}, {}, true));
    CHECK(stable.update({0, 0, 54, 10}, {}, false) && stable.changedRows() == 24);
    CHECK(stable.update({8187, 4092, 55, 10}, {}, false));
    CHECK(stable.update({8187, 4092, 56, 8}, {}, false) && stable.changedRows() == 28);
    // After wrapping, the upper-right coin spans x=29..36 and y=20..27.
    CHECK(stable.sceneryDamage().tiles[2] == 0x18 && stable.sceneryDamage().tiles[3] == 0x18);
}

static void actorClearMotion() {
    g3::Vulkan gpu(1, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                   g3::ColorBuffering::Shared, g3::ActorBatching::Auto);
    auto terrain = std::make_unique<g3::Terrain>();
    gpu.loadTerrain(*terrain);
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xffffffff, 0, 0},
                             {{8, 0, 0, 1}, 0, 0, 0xffffffff, 0, 0},
                             {{0, -8, 0, 1}, 0, 0, 0xffffffff, 0, 0}};
    g3::Index indices[] = {0, 1, 2};
    auto move = [&](int y) {
        g3::Actor actor{0, 3, {100, float(y), 1, .5f}};
        auto before = gpu.terrainStats().actorPixels;
        gpu.submitTerrain({}, true, std::span(&actor, 1), g3::TerrainDamage::full());
        auto image = gpu.pixels();
        auto red = [&](int row) { return unsigned(image[4 * (row * 256 + 100)]); };
        CHECK(red(y) != 0 && red(y - 1) == 0 && red(y + 8) == 0);
        return gpu.terrainStats().actorPixels - before;
    };
    // The actor spans two tile columns. Moving down one pixel reserves
    // 16 below it and retains the tile above for a possible reversal.
    gpu.loadActors(vertices, indices);
    move(95);
    CHECK(move(96) == 16 * 32);
    CHECK(move(95) == 16 * 40);
    move(94);
    auto hits = gpu.terrainStats().reusedCommands;
    CHECK(move(93) == 16 * 32);
    CHECK(gpu.terrainStats().reusedCommands == hits + 1);

    // Four pixels of retreat keep the upper tile. Five release it.
    for (int delta : {4, 5}) {
        gpu.loadActors(vertices, indices);
        move(96 - delta);
        CHECK(move(96) == 16u * (delta == 4 ? 48u : 40u));
    }
}

static void compactActorPixels() {
    g3::Vulkan gpu(2, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                   g3::ColorBuffering::Shared, g3::ActorBatching::Auto, g3::TerrainThreads::Auto,
                   g3::ActorClears::Bounds, g3::NearMask::Auto, g3::ActorVertices::Compact);
    auto terrain = std::make_unique<g3::Terrain>();
    gpu.loadTerrain(*terrain);
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xffbdbdbd, 0, 0},
                             {{8, 0, 0, 1}, 0, 0, 0xffbdbdbd, 0, 0},
                             {{0, -8, 0, 1}, 0, 0, 0xffbdbdbd, 0, 0}};
    g3::Index indices[] = {0, 1, 2};
    g3::Actor actor{0, 3, {32, 32, 1, .5f}};
    auto check = [&](unsigned color, float depth, bool packed) {
        for (auto &v : vertices) {
            v.rgba = color;
            v.position[2] = depth;
        }
        gpu.loadActors(vertices, indices);
        CHECK(gpu.terrainStats().actorTableBytes == (packed ? 20u : 0u));
        CHECK(gpu.terrainStats().actorMeshBytes == (packed ? 3 * 16 + 20 : sizeof(vertices)) + sizeof(indices));
        gpu.submitTerrain({}, true, std::span(&actor, 1), g3::TerrainDamage::full());
        auto p = gpu.pixels().subspan(4 * (2 * 32 * 512 + 2 * 32), 3);
        CHECK((unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16)) == (color & 0xffffffu));
    };
    // Switch pipelines twice. The old descriptor and cached commands
    // must never outlive the mesh layout they were recorded against.
    check(0xffbdbdbdu, -2.75f, true);
    check(0xff674523u, 1.f, false);
    check(0xff674523u, 0.f, true);
    check(0xffeaeaeau, -0.f, true);
}

// The previous image can be sampled by a different slot, even before the
// producer's fence signals. Exercise changes and cache hits without a drain.
static void sharedActorPixels(g3::ActorBatching batching, g3::ActorClears clears = g3::ActorClears::Bounds) {
    g3::Vulkan gpu(2, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                   g3::ColorBuffering::Shared, batching, g3::TerrainThreads::Auto, clears, g3::NearMask::Auto,
                   g3::ActorVertices::Shared);
    auto terrain = std::make_unique<g3::Terrain>();
    gpu.loadTerrain(*terrain);
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{6, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{0, -6, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0}};
    g3::Index indices[] = {0, 1, 2, 0, 1, 2};
    g3::Actor actor{0, 3, {32, 32, 1, .5f}};
    std::uint8_t pixel = 1;
    std::uint16_t palette[11] = {0, 31, 31 << 5};
    palette[10] = 31 << 5;
    gpu.writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
    gpu.writePalette(0, std::as_bytes(std::span(palette)));
    gpu.loadActors(vertices, indices);
    CHECK(gpu.terrainStats().actorTableBytes == 16 && gpu.terrainStats().actorVertexCount == 3);
    CHECK(gpu.terrainStats().actorMeshBytes == 3 * 20 + 16 + sizeof(indices));
    auto draw = [&](int x, bool capture, bool full) {
        actor.anchor[0] = float(x);
        gpu.submitTerrain({}, capture, std::span(&actor, 1), full ? g3::TerrainDamage::full() : g3::TerrainDamage{});
    };
    auto rgb = [&](int x, int y = 32) {
        auto p = gpu.pixels().subspan(4 * (2 * y * 512 + 2 * x), 3);
        return unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16);
    };

    for (int i = 0; i < 3; ++i) {
        int x = 32 + 32 * i;
        draw(x, false, false);
        if (!i && clears == g3::ActorClears::Bounds) {
            // This one-shot upload includes the initial terrain and
            // palette. The triangle occupies just one tile at 2x.
            CHECK(gpu.terrainStats().actorPixels == 16 * 16);
        }
        draw(x, false, true);
        draw(x, true, true);
        CHECK(rgb(x) == 0xff);
        if (i) {
            CHECK(rgb(x - 32) == 0);
        }
    }
    CHECK(gpu.terrainStats().actorPasses == 3 && gpu.terrainStats().reusedActors == 6);
    // Each pose reaches all three slots even when only one draw is
    // needed. After initialization only the pair containing row 4 changes.
    CHECK(gpu.terrainStats().terrainViewBytes == 3 * 112 + 6 * 8);
    CHECK(gpu.terrainStats().reusedViewBytes == 6 * 104);
    bool rows = clears != g3::ActorClears::Bounds;
    bool rectangles = clears == g3::ActorClears::Rectangles;
    bool split = clears == g3::ActorClears::Spans;
    CHECK(gpu.terrainStats().clearSpansPerRow == (split ? 4u : unsigned(rows && !rectangles)));
    CHECK(gpu.terrainStats().rowClears == (rows ? 3u : 0u));

    // An A, B, C, A sequence must redraw A even though the upload slot
    // still has A's transforms. Only the preceding image is resident.
    for (int x : {32, 64, 96, 32}) {
        draw(x, x == 32, false);
    }
    CHECK(rgb(32) == 0xff && rgb(96) == 0 && gpu.terrainStats().actorPasses == 7);
    // C and the returning A find their own slot's mask intact.
    CHECK(gpu.terrainStats().terrainViewBytes == 3 * 112 + 8 * 8);
    CHECK(gpu.terrainStats().reusedViewBytes + gpu.terrainStats().terrainViewBytes == 13 * 112);

    // Keep the mesh and pose constant when changing the sampled colors.
    draw(32, false, true);
    pixel = 2;
    gpu.writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
    draw(32, true, false);
    CHECK(rgb(32) == 0xff00 && gpu.terrainStats().actorPasses == 8);
    palette[2] = 31 << 10;
    gpu.writePalette(0, std::as_bytes(std::span(palette)));
    draw(32, true, false);
    CHECK(rgb(32) == 0xff0000 && gpu.terrainStats().actorPasses == 9);

    // A raw capture reads the shared target in TRANSFER_SRC_OPTIMAL.
    // A DS submission replaces both the color image and terrain bindings.
    gpu.submit({}, true);
    draw(32, true, false);
    CHECK(rgb(32) == 0xff0000 && gpu.terrainStats().actorPasses == 10);
    auto screen = std::make_unique<g3::Display>();
    gpu.submitScreens({}, *screen);
    gpu.loadTerrain(*terrain);
    draw(32, true, false);
    CHECK(rgb(32) == 0xff0000 && gpu.terrainStats().actorPasses == 11);
    gpu.submitTerrain({}, true, {}, {});
    CHECK(rgb(32) == 0);
    draw(32, true, false);
    CHECK(rgb(32) == 0xff0000 && gpu.terrainStats().actorPasses == 12);

    // Alternate index ranges to force separate draws. Every slot
    // alternates between two and three draws with the same outer bounds.
    // A stale count leaves a hole or a ghost in the middle.
    std::array<g3::Actor, 17> draws;
    draws.fill(actor);
    draws[1].anchor[0] = 160;
    for (unsigned i = 1; i < draws.size(); ++i) {
        draws[i].first = (i & 1) * 3;
        if (i > 1) {
            draws[i].anchor[0] = float(i < 9 ? 16 * (i + 1) : 176 + 8 * (i - 9));
        }
    }
    auto group = [&](unsigned n) {
        gpu.submitTerrain({}, true, std::span(draws).first(n), g3::TerrainDamage::full());
        CHECK(rgb(32) == 0xff0000 && rgb(160) == 0xff0000);
    };
    for (unsigned i = 0; i < 3; ++i) {
        group(2 + i % 2);
    }
    auto ready = gpu.terrainStats();
    for (unsigned i = 0; i < 12; ++i) {
        group(3 - i % 2);
        CHECK(rgb(48) == (i % 2 ? 0u : 0xff0000u));
    }
    auto hot = gpu.terrainStats();
    CHECK(hot.actorPasses == ready.actorPasses + 12);
    CHECK(hot.actorDraws == ready.actorDraws + 30 && hot.actorInstances == ready.actorInstances + 30);
    if (hot.actorBatchLimit) {
        CHECK(hot.actorBatchLimit == 4 || hot.actorBatchLimit == 8 || hot.actorBatchLimit == 16);
        CHECK(hot.reusedCommands == ready.reusedCommands + 12);
        CHECK(hot.countedActorPasses == ready.countedActorPasses + 12);
    } else {
        CHECK(hot.countedActorPasses == 0);
    }

    // Neither an oversized batch nor a custom scissor can reuse
    // an unrestricted counted command. Restore counted mode afterwards.
    group(17);
    CHECK(rgb(144) == 0xff0000 && rgb(232) == 0xff0000);
    draws[2].clip.left = 50;
    group(3);
    CHECK(rgb(48) == 0 && rgb(50) == 0xff0000 && rgb(144) == 0 && rgb(232) == 0);
    CHECK(gpu.terrainStats().countedActorPasses == hot.countedActorPasses);
    draws[2].clip = {};
    unsigned limit = hot.actorBatchLimit ? hot.actorBatchLimit : 16;
    group(limit);
    CHECK(rgb(48) == 0xff0000 && rgb(int(draws[limit - 1].anchor[0])) == 0xff0000 && rgb(232) == 0);
    CHECK(gpu.terrainStats().countedActorPasses == hot.countedActorPasses + (hot.actorBatchLimit ? 1 : 0));
    group(3);
    CHECK(rgb(48) == 0xff0000 && rgb(int(draws[limit - 1].anchor[0])) == 0);

    // Give every slot a large recording, then move the second triangle
    // next to the first one. The count and scissors are unchanged and the
    // old area covers both, but clearing it would exceed the 2x budget.
    // Row clears instead consume the new masks in the same recordings.
    gpu.loadActors(vertices, indices);
    auto pair = [&](int x, int y) {
        draws[1].anchor[0] = float(x);
        draws[1].anchor[1] = float(y);
        gpu.submitTerrain({}, true, std::span(draws).first(2), g3::TerrainDamage::full());
        CHECK(rgb(32) == 0xff0000 && rgb(x, y) == 0xff0000);
    };
    for (int i = 0; i < 3; ++i) {
        pair(240 + i, 168);
    }
    for (int i = 0; i < 3; ++i) {
        auto wide = gpu.terrainStats();
        pair(48 - i, 32);
        auto small = gpu.terrainStats();
        CHECK(rgb(242, 168) == 0);
        CHECK(small.reusedCommands == wide.reusedCommands + unsigned(rows));
        CHECK(small.actorPixels - wide.actorPixels <= (32 * 16 + 8192) * 4);
    }
    if (!rows) {
        // With no actor pass, the retained actor image must still be
        // composed. Only the wipe variant hides this triangle. Capture
        // the result without shading any more tiles.
        auto retained = std::span(draws).first(2);
        auto round = [&](bool wipe) {
            g3::Camera view{};
            if (wipe) {
                view.setWipe(false, 24);
            }
            for (int i = 0; i < 3; ++i) {
                gpu.submitTerrain(view, false, retained, g3::TerrainDamage::full());
            }
            auto before = gpu.terrainStats();
            gpu.submitTerrain(view, true, retained, g3::TerrainDamage{});
            CHECK(rgb(32) == (wipe ? 0u : 0xff0000u));
            CHECK(gpu.terrainStats().terrainGroups == before.terrainGroups);
        };
        round(true);
        round(false);
        auto warmed = gpu.terrainStats();
        round(true);
        round(false);
        CHECK(gpu.terrainStats().actorPasses == warmed.actorPasses);
        CHECK(gpu.terrainStats().reusedCommands >= warmed.reusedCommands + 6);
        // A mesh replacement invalidates even a retained dispatch.
        gpu.loadActors(vertices, indices);
        gpu.submitTerrain({}, false, retained);
        auto fresh = gpu.terrainStats();
        round(false);
        CHECK(gpu.terrainStats().reusedCommands == fresh.reusedCommands);

        // A discontinuous jump along both axes should not reserve
        // extra space. A one-cell movement still predicts the next step.
        gpu.loadActors(vertices, indices);
        auto moved = actor;
        auto jump = [&](float x, float y) {
            moved.anchor = {x, y, 1, .5f};
            gpu.submitTerrain({}, true, std::span(&moved, 1), g3::TerrainDamage{});
        };
        jump(32, 32);
        auto start = gpu.terrainStats();
        jump(160, 96);
        auto jumped = gpu.terrainStats();
        CHECK(rgb(160, 96) && !rgb(32));
        CHECK(jumped.actorPixels - start.actorPixels == 16 * 16);
        jump(176, 96);
        CHECK(rgb(176, 96) && !rgb(160, 96));
        // The right edge gains 32 native pixels. The two stationary
        // edges round out to two tile rows at this alignment.
        CHECK(gpu.terrainStats().actorPixels - jumped.actorPixels == 40 * 16 * 4);

        // Start a wide pair in fresh slots. The first outward step
        // adds four pixels on the right and bottom before tiling.
        gpu.loadActors(vertices, indices);
        pair(128, 96);
        auto first = gpu.terrainStats();
        pair(136, 104);
        auto second = gpu.terrainStats();
        CHECK(second.actorPixels - first.actorPixels == 128 * 96 * 4);
        CHECK(!rgb(128, 96));

        // Sustained motion would add 32 pixels on both axes. That
        // exceeds the 2x budget, but a half-sized prediction fits.
        pair(144, 112);
        auto third = gpu.terrainStats();
        CHECK(third.actorPixels - second.actorPixels == 144 * 112 * 4);
        CHECK(!rgb(136, 104));

        // The next two-pixel horizontal and one-pixel vertical steps
        // have different margins. Revisiting the previous position can
        // reuse the first outward step's recording in the next slot.
        pair(146, 113);
        auto slow = gpu.terrainStats();
        CHECK(slow.actorPixels - third.actorPixels == 160 * 104 * 4);
        pair(144, 112);
        CHECK(gpu.terrainStats().reusedCommands == slow.reusedCommands + 1);
        CHECK(!rgb(150, 113));
    } else {
        // Opposite corners need just two tiles on a shared row with split spans.
        draws[0].anchor = {0, 0, 1, .5f};
        for (int y : {186, 0, 186, 0}) {
            auto before = gpu.terrainStats();
            draws[1].anchor = {250, float(y), 1, .5f};
            gpu.submitTerrain({}, true, std::span(draws).first(2), g3::TerrainDamage::full());
            CHECK(rgb(0, 0) == 0xff0000 && rgb(250, y) == 0xff0000);
            CHECK(rgb(250, 186 - y) == 0 && rgb(128, 0) == 0 && rgb(32, 32) == 0);
            auto after = gpu.terrainStats();
            CHECK(after.actorPixels - before.actorPixels == (y || split || rectangles ? 2u : 32u) * 16 * 16);
            CHECK(after.clearInstances - before.clearInstances == (rectangles ? 2u : split ? 96u : 24u));
            CHECK(after.rowClears == after.actorPasses && after.rowClears == before.rowClears + 1);
            CHECK(after.reusedCommands == before.reusedCommands + 1);
        }
        if (rectangles) {
            // Two runs in the same eight-tile span. Cycle all three slots
            // with changing geometry but an identical occupancy mask.
            for (int i = 0; i < 9; ++i) {
                unsigned x = 48 + (i & 1);
                auto before = gpu.terrainStats();
                draws[1].anchor = {float(x), 0, 1, .5f};
                gpu.submitTerrain({}, true, std::span(draws).first(2), g3::TerrainDamage::full());
                CHECK(rgb(0, 0) == 0xff0000 && rgb(x, 0) == 0xff0000 && rgb(24, 0) == 0);
                auto after = gpu.terrainStats();
                CHECK(after.actorPixels - before.actorPixels == 2 * 16 * 16);
                CHECK(after.clearInstances - before.clearInstances == 2);
                // Each slot already holds two rectangles. Change the
                // bounds once without rewriting the indirect draw.
                CHECK(after.clearCountWrites == before.clearCountWrites);
                CHECK(after.clearUploadBytes - before.clearUploadBytes == (i < 3 ? 8u : 0u));
                CHECK(after.reusedClearLists - before.reusedClearLists == unsigned(i >= 3));
            }
            // Adjacent tiles merge into a single strip. Update the count
            // and one packed rectangle in each slot, then split them.
            for (int i = 0; i < 6; ++i) {
                auto before = gpu.terrainStats();
                unsigned x = i < 3 ? 8 : 48;
                draws[1].anchor = {float(x + (i % 3)), 0, 1, .5f};
                gpu.submitTerrain({}, true, std::span(draws).first(2), g3::TerrainDamage::full());
                CHECK(rgb(0, 0) == 0xff0000 && rgb(x + (i % 3), 0) == 0xff0000);
                auto after = gpu.terrainStats();
                CHECK(after.clearCountWrites == before.clearCountWrites + 1);
                CHECK(after.clearUploadBytes - before.clearUploadBytes == (i < 3 ? 8u : 12u));
            }
        }
        draws[0].anchor = {32, 32, 1, .5f};
    }
    draws[1].anchor = {160, 32, 1, .5f};

    // Nine instances fit in one draw. Retain each palette and skip a
    // fully clipped or offscreen copy without shifting the next pose.
    for (auto &a : draws) {
        a.first = 0;
    }
    draws[4].paletteShift = 1;
    auto before = gpu.terrainStats();
    group(9);
    CHECK(rgb(80) == 0xff00 && rgb(144) == 0xff0000);
    bool compact = batching == g3::ActorBatching::Auto;
    CHECK(gpu.terrainStats().actorDraws == before.actorDraws + (compact ? 9 : 1));
    CHECK(gpu.terrainStats().actorInstances == before.actorInstances + 9);
    draws[2].anchor[0] = -20;
    draws[3].clip.right = 10;
    group(9);
    CHECK(rgb(48) == 0 && rgb(64) == 0 && rgb(80) == 0xff00 && rgb(144) == 0xff0000);
    CHECK(gpu.terrainStats().actorDraws == before.actorDraws + (compact ? 16 : 2));
    CHECK(gpu.terrainStats().culledActors == before.culledActors + 2);
    CHECK(gpu.terrainStats().actorInstances == before.actorInstances + 16);

    // Change a single palette within the compacted run. Its bounds are
    // still valid, but the compositor must refresh this tile on every tick.
    for (unsigned i = 0; i < 6; ++i) {
        auto start = gpu.terrainStats();
        draws[4].paletteShift = i % 2;
        gpu.submitTerrain({}, true, std::span(draws).first(9), {});
        auto end = gpu.terrainStats();
        CHECK(rgb(80) == (i % 2 ? 0xff00u : 0xff0000u));
        CHECK(end.terrainGroups - start.terrainGroups == 1);
        CHECK(end.reusedActorBounds - start.reusedActorBounds == 9);
        CHECK(end.reusedActorMasks - start.reusedActorMasks == 1);
        CHECK(end.actorHistoryWrites - start.actorHistoryWrites == 1);
        if (i >= 3) {
            CHECK(end.actorUploadBytes - start.actorUploadBytes == 8);
        }
    }

    if (compact) {
        // Restore both culled draws. The history kept all nine slots.
        draws[2].anchor[0] = 48;
        draws[3].clip.right = 256;
        group(9);
        CHECK(rgb(48) && rgb(64) && rgb(80) == 0xff00 && rgb(144) == 0xff0000);
        return;
    }

    // A partial scissor splits both sides of the middle instance.
    // Repeatedly change the lengths while the clip list stays constant.
    draws[4].clip.left = 82;
    for (unsigned i = 0; i < 8; ++i) {
        draws[3].clip.right = i & 1 ? 10 : 256;
        auto start = gpu.terrainStats();
        group(9);
        CHECK(gpu.terrainStats().actorDraws == start.actorDraws + 3);
        CHECK(rgb(64) == (i & 1 ? 0u : 0xff0000u));
        CHECK(rgb(80) == 0 && rgb(82) == 0xff00 && rgb(96) == 0xff0000);
    }

    // Two poses can share an index range but address different vertices.
    // A return to the first pose must preserve the original draw order.
    std::array<g3::Vertex, 6> bank;
    for (unsigned i = 0; i < 3; ++i) {
        bank[i] = bank[i + 3] = vertices[i];
        bank[i + 3].position[0] += 8;
    }
    g3::ActorPose poses[] = {{0, 3, 0}, {0, 3, 3}};
    gpu.loadActors(bank, indices, poses);
    draws.fill(actor);
    draws[1].anchor[0] = 64;
    draws[1].pose = 1;
    draws[2].anchor[0] = 96;
    before = gpu.terrainStats();
    gpu.submitTerrain({}, true, std::span(draws).first(3), g3::TerrainDamage::full());
    CHECK(gpu.terrainStats().actorDraws == before.actorDraws + 3);
    CHECK(rgb(32) == 0xff0000 && rgb(64) == 0 && rgb(72) == 0xff0000 && rgb(96) == 0xff0000);

    // The red net climber and the green one use one 4-bit texture
    // with separate 32-byte palettes. Exercise both in the same pass.
    for (auto &vertex : bank) {
        vertex.texture = 3u << 26;
    }
    std::array<std::uint16_t, 32> banks{};
    banks[2] = 31 << 5;
    banks[18] = 31;
    gpu.writePalette(0, std::as_bytes(std::span(banks)));
    gpu.loadActors(bank, indices, poses);
    draws[2].paletteShift = 2;
    gpu.submitTerrain({}, true, std::span(draws).first(3), g3::TerrainDamage::full());
    CHECK(rgb(32) == 0xff00 && rgb(72) == 0xff00 && rgb(96) == 0xff);
    gpu.writePalette(0, std::as_bytes(std::span(palette)));

    // Replace the table with an incompressible bank while a draw is
    // queued. Unique UVs and weights would save no space over direct
    // fetches. The next quad below must switch back to shared attributes.
    gpu.submitTerrain({}, false, std::span(draws).first(3), g3::TerrainDamage::full());
    auto unique = std::to_array(vertices);
    for (unsigned i = 0; i < unique.size(); ++i) {
        unique[i].s = unique[i].position[3] = float(i);
        unique[i].texture = 0;
        unique[i].rgba = 0xffabcdef;
    }
    gpu.loadActors(unique, indices);
    CHECK(gpu.terrainStats().actorTableBytes == 0);
    CHECK(gpu.terrainStats().actorMeshBytes == sizeof(vertices) + sizeof(indices));
    draw(32, true, true);
    CHECK(rgb(32) == 0xabcdef);
    draw(32, false, true);

    // Cross a tile boundary by one sample at 2x, then return to the
    // aligned tile. Check both entering and vacated pixels on every side.
    g3::Vertex quad[] = {vertices[0], vertices[0], vertices[0], vertices[0]};
    quad[1].position[0] = quad[3].position[0] = 8;
    quad[2].position[1] = quad[3].position[1] = -8;
    g3::Index face[] = {0, 1, 2, 1, 2, 3};
    gpu.loadActors(quad, face);
    CHECK(gpu.terrainStats().actorTableBytes == 16);
    gpu.submitTerrain({}, true);
    for (int offset : {0, 1, 0, -1, 0}) {
        float left = 8 + .5f * offset;
        g3::Actor tile{0, 6, {left, left, 1, .5f}};
        auto start = gpu.terrainStats();
        gpu.submitTerrain({}, true, std::span(&tile, 1), {});
        auto image = gpu.pixels();
        for (int y = 0; y < 48; ++y) {
            for (int x = 0; x < 48; ++x) {
                bool inside = x >= 16 + offset && x < 32 + offset && y >= 16 + offset && y < 32 + offset;
                auto p = image.subspan(4 * (y * 512 + x), 3);
                CHECK((p[0] != std::byte{} || p[1] != std::byte{} || p[2] != std::byte{}) == inside);
            }
        }
        if (rows) {
            CHECK(gpu.terrainStats().actorPixels - start.actorPixels == (offset ? 4u : 1u) * 16 * 16);
        }
    }

    if (split) {
        // Exercise every eight-tile mask. Replace each opaque quad with
        // its first triangle to expose stale color inside occupied tiles.
        for (int base = 0; base < 256; base += 96) {
            std::vector<g3::Actor> tiles;
            unsigned width = 0;
            for (int i = 0; i < 96; ++i) {
                int first = 8, last = -1;
                for (int bit = 0; bit < 8; ++bit) {
                    if ((base + i) & (1 << bit)) {
                        first = std::min(first, bit);
                        last = bit;
                        int x = (i % 4) * 8 + bit;
                        tiles.push_back({0, 6, {float(x * 8), float(i / 4 * 8), 1, .5f}});
                    }
                }
                if (last >= first) {
                    width += last - first + 1;
                }
            }
            gpu.submitTerrain({}, true, tiles, {});
            for (auto &tile : tiles) {
                CHECK(rgb(int(tile.anchor[0]) + 7, int(tile.anchor[1]) + 7) == 0xff0000);
                tile.count = 3;
            }
            auto start = gpu.terrainStats();
            gpu.submitTerrain({}, true, tiles, {});
            CHECK(gpu.terrainStats().actorPixels - start.actorPixels == width * 16 * 16);
            for (int y = 0; y < 24; ++y) {
                for (int x = 0; x < 32; ++x) {
                    bool covered = (base + y * 4 + x / 8) & (1 << (x % 8));
                    CHECK(rgb(x * 8, y * 8) == (covered ? 0xff0000u : 0u));
                    CHECK(rgb(x * 8 + 7, y * 8 + 7) == 0);
                }
            }
        }
    }
}

static void retainedPixels(unsigned scale, g3::ColorBuffering color, g3::ActorBatching batches,
                           g3::ActorClears clears = g3::ActorClears::Retained) {
    auto terrain = std::make_unique<g3::Terrain>();
    g3::Vulkan gpu(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto, color, batches,
                   g3::TerrainThreads::Paired, clears);
    g3::Vulkan full(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto, color, batches);
    auto quad = [](float x, float y) { return g3::Vertex{{x, -y, 0, 1}, 0, 0, 0xff00cc77, 0, 0}; };
    g3::Vertex vertices[8] = {quad(0, 0), quad(8, 0), quad(0, 8), quad(8, 8)};
    for (unsigned i = 0; i < 4; ++i) {
        vertices[i + 4] = vertices[i];
        vertices[i + 4].rgba = 0xffdd3377;
    }
    g3::Index indices[] = {0, 1, 2, 1, 2, 3, 4, 5, 6, 5, 6, 7};
    for (auto renderer : {&gpu, &full}) {
        renderer->loadTerrain(*terrain);
        renderer->loadActors(vertices, indices);
    }
    std::vector<g3::Actor> actors(17, {0, 6, {0, 64, 1, .5f}});
    for (unsigned i = 1; i < 15; ++i) {
        actors[i].anchor[0] = float(8 * i);
    }
    actors.front().anchor[1] = 0;
    actors[15].anchor = {248, 184, 1, .5f};
    std::uint16_t revision = 0;
    auto check = [&](bool refresh = false) {
        // Drop the reference history with an unused palette update so
        // a stale actor list cannot make both renderers agree.
        ++revision;
        full.writePalette(256, std::as_bytes(std::span(&revision, 1)));
        // A full scenery pass also samples all the preserved actor pixels.
        gpu.submitTerrain({}, true, actors, refresh ? g3::TerrainDamage::full() : g3::TerrainDamage{});
        full.submitTerrain({}, true, actors);
        CHECK(std::ranges::equal(gpu.pixels(), full.pixels()));
    };
    auto move = [&](unsigned i) {
        actors.back() = {6, 6, {float(16 + 8 * (i % 2)), 16, 1, .25f}};
        check(i % 5 == 0);
    };
    for (unsigned i = 0; i < 3; ++i) {
        move(i);
    }
    auto base = gpu.terrainStats(), reference = full.terrainStats();
    for (unsigned i = 3; i < 27; ++i) {
        move(i);
    }
    auto end = gpu.terrainStats();
    CHECK(end.actorRetention && !reference.actorRetention);
    CHECK(end.retainedActors - base.retainedActors == 24 * 16);
    CHECK(end.actorHistoryWrites - base.actorHistoryWrites == 24);
    CHECK(full.terrainStats().actorHistoryWrites - reference.actorHistoryWrites == 24 * 17);
    CHECK(end.partialActorPasses - base.partialActorPasses == 24);
    CHECK(end.actorInstances - base.actorInstances == 24);
    CHECK(full.terrainStats().actorInstances - reference.actorInstances == 24 * 17);
    CHECK(end.actorPixels - base.actorPixels == 24 * 64 * scale * scale);
    if (clears == g3::ActorClears::RetainedRectangles) {
        CHECK(end.rowClears - base.rowClears == 24 && end.clearInstances - base.clearInstances == 24);
        // The moving tile changes every visit to a slot. Once the
        // commands are warm its coordinates live only in the upload.
        CHECK(end.reusedCommands - base.reusedCommands >= 21);
    }
    CHECK(full.terrainStats().actorPixels - reference.actorPixels == 24 * 256 * 192 * scale * scale);

    // Start each edit with identical history across all three slots.
    // Stable draws between two changes keep their bounds and records.
    auto original = actors;
    auto edit = [&](unsigned first, unsigned last, bool pan) {
        actors = original;
        for (unsigned i = 0; i < 3; ++i) {
            check();
        }
        auto start = gpu.terrainStats();
        for (unsigned i = first; i <= last; ++i) {
            if (pan || i == first || i == last) {
                actors[i].anchor[0] += 1;
            }
        }
        check(pan);
        auto after = gpu.terrainStats();
        unsigned moved = pan ? unsigned(actors.size()) : first == last ? 1 : 2;
        CHECK(after.actorProjections - start.actorProjections == moved);
        CHECK(after.reusedActorBounds - start.reusedActorBounds == actors.size() - moved);
        CHECK(after.actorHistoryWrites - start.actorHistoryWrites == moved);
        if (pan) {
            CHECK(after.partialActorPasses == start.partialActorPasses);
            CHECK(after.actorInstances - start.actorInstances == actors.size());
        }
    };
    edit(0, 0, false);
    edit(8, 8, false);
    edit(16, 16, false);
    edit(2, 10, false);
    edit(0, 16, true);
    actors = original;
    for (unsigned i = 0; i < 3; ++i) {
        check();
    }
    if (clears == g3::ActorClears::RetainedRectangles) {
        // Alternate the color of two separated tiles. Force a full
        // composite to sample the stationary actors in the gap too.
        auto recolor = [&](unsigned i) {
            actors[2].first = actors[10].first = i % 2 ? 6 : 0;
            check(true);
        };
        // Prime each rotating image with its own previous color.
        for (unsigned i = 0; i < 3; ++i) {
            recolor(i);
        }
        auto prior = gpu.terrainStats();
        for (unsigned i = 3; i < 9; ++i) {
            recolor(i);
        }
        auto current = gpu.terrainStats();
        CHECK(current.actorInstances - prior.actorInstances == 12);
        CHECK(current.retainedActors - prior.retainedActors == 6 * 15);
        CHECK(current.actorPixels - prior.actorPixels == 12 * 64 * scale * scale);
        CHECK(current.clearInstances - prior.clearInstances == 12);
        for (int i = 0; i < 3; ++i) {
            check();
        }
    }
    // One palette changes on a stationary quad with a disjoint tile.
    auto start = gpu.terrainStats();
    for (unsigned i = 0; i < 6; ++i) {
        actors[8].paletteShift = 1 + i;
        check();
    }
    end = gpu.terrainStats();
    CHECK(end.reusedActorMasks - start.reusedActorMasks == 6);
    CHECK(end.actorHistoryWrites - start.actorHistoryWrites == 6);
    CHECK(end.partialActorPasses - start.partialActorPasses == 6);
    CHECK(end.actorInstances - start.actorInstances == 6);
    actors[8].clip.right = 70;
    actors[8].paletteShift = 0;
    check();
    CHECK(gpu.terrainStats().reusedActorMasks == end.reusedActorMasks);
    // The current screen has a clipped quad. A rotating target already
    // holds the complete quad, so only that target can reuse its mask.
    actors[8].clip = {};
    actors[8].paletteShift = 7;
    check();
    CHECK(gpu.terrainStats().reusedActorMasks - end.reusedActorMasks == unsigned(color == g3::ColorBuffering::PerSlot));

    // A wide background quad straddles the update rectangle. A moving
    // foreground quad exposes it again, including a clipped edge.
    actors[3].anchor[2] = 4;
    for (unsigned i = 0; i < 12; ++i) {
        actors.back().anchor = {float(24 + 4 * (i % 4)), 64, 1, .25f};
        actors.back().clip.right = i % 2 ? 37 : 256;
        check(i % 3 == 1);
    }
    for (unsigned i = 0; i < 3; ++i) {
        actors.back().anchor[0] = float(280 + i);
        check();
    }
    auto hidden = gpu.terrainStats();
    for (unsigned i = 0; i < 6; ++i) {
        actors.back().anchor[0] = float(300 + i);
        check(i % 2 == 0);
    }
    end = gpu.terrainStats();
    CHECK(end.actorPasses == hidden.actorPasses && end.reusedActors == hidden.reusedActors + 6);
    CHECK(end.actorUploadBytes == hidden.actorUploadBytes);
    actors.pop_back();
    check();
    actors.insert(actors.begin() + 2, {6, 6, {18, 64, 1, .25f}});
    check(true);
    std::swap(actors[2], actors[4]);
    check();
    actors.erase(actors.begin() + 4);
    check(true);
    // An unrelated render can leave the color image in transfer layout.
    // The return to the native scene must start with a fresh actor pass.
    for (int i = 0; i < 3; ++i) {
        gpu.submit({}, true);
    }
    auto before = gpu.terrainStats();
    check(true);
    CHECK(gpu.terrainStats().actorInstances - before.actorInstances == actors.size());
    actors.clear();
    check();

    // Alternate two visibly different surfaces with the same translucent
    // last row. No stationary draw is available to trigger retention.
    auto corner = [](float x, float y) {
        return g3::Vertex{{x, y, 0, 0}, 0, 0, 0xffffffff, WaveTexture::waterBase / 8, WaveTexture::material};
    };
    g3::Vertex bank[] = {vertices[0],  vertices[1],    vertices[2],     vertices[3],
                         corner(0, 4), corner(256, 4), corner(0, -192), corner(256, -192)};
    g3::ActorPose poses[] = {{0, 6, 0}, {6, 6, 4}};
    g3::Index elements[] = {0, 1, 2, 1, 2, 3, 0, 1, 2, 1, 2, 3};
    std::array<g3::Word, 2 * WaveTexture::texels> texture;
    for (unsigned i = 0; i < texture.size(); ++i) {
        texture[i] = i % WaveTexture::texels >= 240 ? 0x80603010 : i < WaveTexture::texels ? 0x800000ff : 0x80ff0000;
    }
    for (auto renderer : {&gpu, &full}) {
        renderer->writeTexture(WaveTexture::waterBase, std::as_bytes(std::span(texture)));
        renderer->loadActors(bank, elements, poses);
    }
    g3::Actor layer{6, 6, {0, 47, 1, .08f}};
    layer.pose = 1;
    layer.effect = g3::Actor::Effect::Water;
    layer.flatWaterRows = 16;
    actors = {layer};
    // Prime rotating images in phase. Every measured step must then
    // change both the last presented surface and its target image.
    for (unsigned i = 0; i < 3; ++i) {
        actors.back().paletteShift ^= WaveTexture::stride;
        check(true);
    }
    start = gpu.terrainStats();
    for (unsigned i = 0; i < 6; ++i) {
        actors.back().paletteShift ^= WaveTexture::stride;
        check();
    }
    end = gpu.terrainStats();
    CHECK(end.partialActorPasses - start.partialActorPasses == 6);
    CHECK(end.terrainGroups - start.terrainGroups == 6 * 3 * 32);
    CHECK(end.actorPixels - start.actorPixels == 6 * 3 * 32 * 64 * scale * scale);

    // Move the surface in both directions while a submerged sprite
    // enters, moves under the preserved rows and leaves the scene.
    for (int i = 0; i < 12; ++i) {
        if (i == 2) {
            actors.insert(actors.begin(), g3::Actor{0, 6, {32, 136, 1, .5f}});
        } else if (i == 8) {
            actors.erase(actors.begin());
        }
        if (actors.size() == 2) {
            actors.front().anchor[0] += 8;
        }
        int rise = std::min(i, 11 - i);
        actors.back().anchor[1] = float(47 - 8 * rise);
        actors.back().flatWaterRows = 16 + rise;
        check(i == 6);
    }
    // The same tint behind a stationary sprite changes its appearance.
    actors.insert(actors.begin(), g3::Actor{0, 6, {32, 136, 1, .5f}});
    for (unsigned i = 0; i < 3; ++i) {
        check();
    }
    actors.back().anchor[3] = .9f;
    check();
}

static void interleavedPixels(unsigned scale, g3::ColorBuffering color, g3::ActorBatching batches) {
    auto terrain = std::make_unique<g3::Terrain>();
    g3::Vulkan sparse(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto, color,
                      batches, g3::TerrainThreads::Paired, g3::ActorClears::Spans);
    g3::Vulkan full(scale);
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},  {{6, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                             {{0, -6, 0, 1}, 0, 0, 0xff123456, 0, 0}, {{0, 0, 0, 1}, 0, 0, 0xff67abcd, 0, 0},
                             {{6, 0, 0, 1}, 0, 0, 0xff67abcd, 0, 0},  {{0, -6, 0, 1}, 0, 0, 0xff67abcd, 0, 0}};
    g3::Index indices[] = {0, 1, 2, 3, 4, 5};
    for (auto gpu : {&sparse, &full}) {
        gpu->loadTerrain(*terrain);
        gpu->loadActors(vertices, indices);
    }
    std::vector<g3::Actor> draws(18, {0, 3, {0, 64, 1, .5f}});
    for (unsigned i = 1; i <= 16; ++i) {
        draws[i].anchor[0] = float(i * 8);
    }
    draws.front().anchor[1] = 0;
    draws.back().anchor = {248, 184, 1, .5f};
    std::uint16_t revision = 0;
    auto check = [&] {
        // Invalidate the reference's actor history without affecting
        // these untextured triangles. Always redraw its complete image.
        ++revision;
        full.writePalette(256, std::as_bytes(std::span(&revision, 1)));
        full.submitTerrain({}, true, draws);
        sparse.submitTerrain({}, true, draws, {});
        auto got = sparse.pixels(), wanted = full.pixels();
        CHECK(got.size() == 256 * 192 * 4 * scale * scale);
        CHECK(std::ranges::equal(got, wanted));
    };
    check();
    auto start = sparse.terrainStats();
    auto warm = start;
    auto lit = [&](unsigned x, unsigned y) {
        auto rgb = sparse.pixels().subspan(4 * scale * (y * 256 * scale + x), 3);
        return rgb[0] != std::byte{} || rgb[1] != std::byte{} || rgb[2] != std::byte{};
    };
    for (unsigned tick = 1; tick <= 24; ++tick) {
        float dx = (tick % 2) * 8;
        draws.front().anchor[0] = dx;
        draws.back().anchor[0] = 248 - dx;
        check();
        CHECK(lit(unsigned(dx), 0) && !lit(8 - unsigned(dx), 0));
        CHECK(lit(248 - unsigned(dx), 184) && !lit(240 + unsigned(dx), 184));
        if (tick == 6) {
            warm = sparse.terrainStats();
        }
    }
    auto end = sparse.terrainStats();
    // After two trips through the three slots, each pass updates only
    // two XY pairs. Commands and the optional count stay in place.
    CHECK(end.actorUploadBytes - warm.actorUploadBytes == 18 * 2 * 8);
    CHECK(end.actorInstances - start.actorInstances == 24 * 18);
    CHECK(end.terrainGroups - start.terrainGroups == 24 * 4);
    CHECK(end.actorProjections - start.actorProjections == 24 * 2);
    CHECK(end.reusedActorBounds - start.reusedActorBounds == 24 * 16);
    CHECK(full.terrainStats().reusedActorBounds == 0);

    // Overlap, change just a pose, clip to nothing and restore. Each
    // edit must restore the stationary draw behind the moving one.
    draws.front().anchor = {40, 64, 1, .25f};
    draws.front().first = 3;
    check();
    draws.front().first = 0;
    check();
    draws.front().clip.right = 40;
    check();
    draws.back().clip.left = 255;
    check();
    draws.front().clip = {};
    check();
    std::swap(draws.front(), draws.back());
    check();
    // Keep a common suffix while inserting and removing an actor.
    auto extra = draws[1];
    extra.anchor[0] = 224;
    auto insertion = sparse.terrainStats();
    draws.insert(draws.begin() + 2, extra);
    check();
    draws.erase(draws.begin() + 2);
    check();
    auto removal = sparse.terrainStats();
    CHECK(removal.terrainGroups - insertion.terrainGroups == 2);
    CHECK(removal.actorProjections - insertion.actorProjections == 1);
    CHECK(removal.reusedActorBounds - insertion.reusedActorBounds == 2 * 18);
    // Hit the same attachment every third tick. The visible predecessor
    // differs from that attachment in per-slot mode.
    for (unsigned i = 0; i < 12; ++i) {
        draws[5].anchor[0] = float(144 + i % 3 * 16);
        check();
    }
    auto invalidated = sparse.terrainStats();
    sparse.writePalette(256, std::as_bytes(std::span(&revision, 1)));
    check();
    CHECK(sparse.terrainStats().actorProjections - invalidated.actorProjections == draws.size());

    // Keep drawing beyond the slot's 32 cached records. Exercise the
    // untracked tail in a single instanced run and in the fixed layout.
    draws.assign(40, {0, 3, {0, 80, 1, .5f}});
    for (unsigned i = 0; i < draws.size(); ++i) {
        draws[i].anchor[0] = float(i % 20 * 8);
        draws[i].anchor[1] += float(i / 20 * 8);
    }
    for (unsigned i = 0; i < 7; ++i) {
        draws.front().anchor[0] = i % 2 ? 160 : 0;
        auto before = sparse.terrainStats();
        check();
        CHECK(lit(152, 88) && lit(i % 2 ? 160 : 0, 80));
        if (i >= 3) {
            auto bytes = sparse.terrainStats().actorUploadBytes - before.actorUploadBytes;
            // Direct draws on limited Vulkan devices omit indirect commands.
            CHECK(bytes == 8 + 8 * 28 || (batches == g3::ActorBatching::Fixed && bytes == 8 + 8 * 48));
        }
    }
    // Replace every slot's draw data with raw vertex bytes. The next
    // pass must publish all instances even though the actors are identical.
    std::array<g3::Vertex, 128> unrelated{};
    for (int i = 0; i < 3; ++i) {
        sparse.submit({unrelated, {}, {}, 0, 0});
    }
    auto bytes = sparse.terrainStats().actorUploadBytes;
    check();
    CHECK(sparse.terrainStats().actorUploadBytes - bytes >= 40 * 28);
    CHECK(lit(0, 80) && lit(152, 88));

    // Change just the orientation bit on a resident pose. Both the
    // vertex projection and the CPU damage bounds must follow it.
    draws.assign(1, {0, 3, {24, 24, 1, .5f}});
    for (bool horizontal : {false, true, false, true}) {
        draws[0].swapAxes = horizontal;
        check();
        CHECK(lit(22, 22) == horizontal && lit(25, 25) != horizontal);
    }
    draws.clear();
    check();
}

// A flat wave maps two horizontal repeats and the clamped bottom edge.
// Only the frame offset changes between draws, including the wrap to zero.
static void surfacePixels(g3::ColorBuffering buffering) {
    g3::Vulkan gpu(1, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto, buffering);
    gpu.loadTerrain(*std::make_unique<g3::Terrain>());
    std::array<g3::Word, WaveTexture::frames * WaveTexture::texels> frames;
    for (unsigned i = 0; i < frames.size(); ++i) {
        unsigned alpha = i % 13 == 0 ? 0 : 255 - (i % 8) * 24;
        frames[i] = (alpha << 24) | (i + 1);
    }
    gpu.writeTexture(WaveTexture::base, std::as_bytes(std::span(frames)));
    auto corner = [](float x, float y) {
        return g3::Vertex{{x, y, 0, 0}, 0, 0, 0xffffffff, WaveTexture::base / 8, WaveTexture::material};
    };
    g3::Vertex strip[] = {corner(0, 4), corner(0, -32), corner(32, 4), corner(32, -32)};
    g3::Index indices[] = {0, 1, 2, 2, 1, 3};
    gpu.loadActors(strip, indices);
    g3::Actor surface{0, 6, {16, 32, 1, 0.08f}};
    surface.effect = g3::Actor::Effect::Lava;
    for (unsigned i = 0; i <= WaveTexture::frames; ++i) {
        unsigned frame = i % WaveTexture::frames;
        surface.paletteShift = frame * WaveTexture::stride;
        auto before = gpu.terrainStats();
        gpu.submitTerrain({}, true, std::span(&surface, 1), {});
        auto after = gpu.terrainStats();
        CHECK(after.actorProjections == 1 && after.reusedActorBounds == i);
        CHECK(after.reusedActorMasks == (buffering == g3::ColorBuffering::Shared ? i : 0u));
        CHECK(after.actorUploadBytes - before.actorUploadBytes == (i < 3 ? 48 : 8));
        // The texture changes without moving the surface or the camera.
        CHECK(after.terrainViewBytes - before.terrainViewBytes == (i < 3 ? 112 : 0));
        CHECK(after.reusedViewBytes - before.reusedViewBytes == (i < 3 ? 0 : 112));
        auto pixels = gpu.pixels();
        for (unsigned y = 0; y < 32; ++y) {
            unsigned row = std::min(15u, (2 * y + 1) * 3 / 8);
            for (unsigned x = 0; x < 32; ++x) {
                auto color = frames[frame * 256 + row * 16 + x % 16];
                g3::Word actual;
                std::memcpy(&actual, pixels.data() + 4 * ((32 + y) * 256 + 16 + x), 4);
                CHECK(actual == (color >> 24 ? color : 0xff000000u));
            }
        }
    }

    // Switch between crests four pixels above and below the waterline
    // without changing the texture or the conservative mesh envelope.
    for (auto &v : strip) {
        v.s = 4;
    }
    gpu.loadActors(strip, indices);
    for (unsigned i = 0; i < 8; ++i) {
        surface.turn[0] = i % 2 ? -16384 : 16384;
        auto before = gpu.terrainStats();
        gpu.submitTerrain({}, true, std::span(&surface, 1), {});
        auto after = gpu.terrainStats();
        g3::Word actual;
        std::memcpy(&actual, gpu.pixels().data() + 4 * (31 * 256 + 17), 4);
        CHECK(actual == (i % 2 ? 0xff000000u : frames[2 * 16 + 1]));
        CHECK(after.actorProjections - before.actorProjections == unsigned(i == 0));
        CHECK(after.reusedActorMasks - before.reusedActorMasks ==
              unsigned(i != 0 && buffering == g3::ColorBuffering::Shared));
        if (i >= 3) {
            CHECK(after.actorUploadBytes - before.actorUploadBytes == 8);
        }
    }

    // An opaque green actor over a blue panel. Switch the same draw
    // list between ordinary cutout and a half-transparent red surface.
    // This exercises the pipeline cache as well as both blend stages.
    auto terrain = std::make_unique<g3::Terrain>();
    terrain->cells[1][1] = 2;
    terrain->panels[2][0] = 1;
    std::fill_n(terrain->characters + 64, 64, 1);
    terrain->palette[8192 + 1] = 31 << 10;
    gpu.loadTerrain(*terrain);
    frames.fill(0x800000ffu);
    frames[16] = 0;
    gpu.writeTexture(WaveTexture::base, std::as_bytes(std::span(frames)));
    auto green = [](float x, float y) { return g3::Vertex{{x, y, 0, 0}, 0, 0, 0xff00ff00, 0, 0}; };
    g3::Vertex mesh[] = {corner(0, 4), corner(0, -32), corner(32, 4), corner(32, -32),
                         green(0, 0),  green(0, -8),   green(4, 0),   green(4, -8)};
    g3::Index triangles[] = {0, 1, 2, 2, 1, 3, 4, 5, 6, 6, 5, 7};
    gpu.loadActors(mesh, triangles);
    g3::Actor actors[] = {{6, 6, {20, 16, 1, 0.6f}}, {0, 6, {16, 16, 1, 0.08f}}};
    for (unsigned i = 0; i < 8; ++i) {
        bool blend = i % 2;
        actors[1].effect = blend ? g3::Actor::Effect::Water : g3::Actor::Effect::Lava;
        gpu.submitTerrain({}, true, actors, {});
        auto pixels = gpu.pixels();
        auto at = [&](unsigned x, unsigned y) {
            g3::Word value;
            std::memcpy(&value, pixels.data() + 4 * (y * 256 + x), 4);
            return value;
        };
        CHECK(at(17, 16) == (blend ? 0xff7d0080u : 0x800000ffu));
        CHECK(at(21, 16) == (blend ? 0xff007f80u : 0x800000ffu));
        if (blend) {
            CHECK(at(16, 17) == 0xfffb0000u);
        }
    }
}

static void stonePixels() {
    g3::Vulkan gpu;
    gpu.loadTerrain(*std::make_unique<g3::Terrain>());
    StoneTextures::Tile tile;
    for (unsigned i = 0; i < tile.size(); ++i) {
        tile[i] = i % 13 ? 0xff800000u | i : 0;
    }
    constexpr unsigned address = StoneTextures::address(StoneTextures::count - 1);
    gpu.writeTexture(address * 8, std::as_bytes(std::span(tile)));
    auto corner = [](float x, float y) {
        return g3::Vertex{{x, -y, 0, 0}, x - 7, y - 9, 0xffffffff, address, StoneTextures::material};
    };
    g3::Vertex vertices[] = {corner(0, 0), corner(0, 48), corner(48, 0), corner(48, 48)};
    g3::Index indices[] = {0, 1, 2, 2, 1, 3};
    gpu.loadActors(vertices, indices);
    g3::Actor wall{0, 6, {16, 32, 1, 0.08f}};
    // The first real frame must overwrite the offscreen warmup,
    // including an actor already resident with the same transform.
    gpu.startTerrain({}, std::span(&wall, 1), true);
    gpu.submitTerrain({}, true, std::span(&wall, 1));
    auto pixels = gpu.pixels();
    for (unsigned y = 0; y < 48; ++y) {
        for (unsigned x = 0; x < 48; ++x) {
            g3::Word actual;
            std::memcpy(&actual, pixels.data() + 4 * ((32 + y) * 256 + 16 + x), 4);
            auto expected = tile[((y + 7) % 16) * 16 + (x + 9) % 16];
            CHECK(actual == (expected ? expected : 0xff000000u));
        }
    }
}

// Tint only the dispatched tiles. Missing or extra workgroups leave
// the wrong color on the retained image, even in a fully blank room.
static void terrainRows(g3::Vulkan &gpu) {
    auto terrain = std::make_unique<g3::Terrain>();
    terrain->flags[0] = 0x10000;
    gpu.loadTerrain(*terrain);
    for (unsigned step = 0; step < 12; ++step) {
        g3::TerrainDamage damage;
        unsigned expected = 0;
        for (unsigned y = 0; y < 24; ++y) {
            // Exercise disjoint full rows, the last sparse byte, and
            // a one-row hole that moves between all three bands.
            unsigned hole = (step / 4) * 8 + 2;
            auto partial = ~(1u << ((step + y) & 31));
            auto &row = damage.tiles[y];
            switch (step % 4) {
                case 0:
                    row = y & 1 ? ~0u : 0u;
                    break;
                case 1:
                    row = partial;
                    break;
                case 2:
                    row = y == hole ? 0u : ~0u;
                    break;
                default:
                    row = y < 2 ? partial : y & 1 ? ~0u : 1u;
                    break;
            }
            expected += std::popcount(row);
        }
        gpu.submitTerrain({}, true);
        auto groups = gpu.terrainStats().terrainGroups;
        gpu.submitTerrain({0, 0, 0, 1}, true, {}, damage);
        CHECK(gpu.terrainStats().terrainGroups - groups == expected);
        auto pixels = gpu.pixels();
        for (unsigned y = 0; y < 192; ++y) {
            for (unsigned x = 0; x < 256; ++x) {
                bool tinted = damage.tiles[y / 8] & (1u << (x / 8));
                g3::Word actual;
                std::memcpy(&actual, pixels.data() + 4 * (y * 256 + x), 4);
                CHECK(actual == (tinted ? 0xff204080u : 0xff000000u));
            }
        }
    }
}

// Each channel identifies a column, row or cell. Move the viewport by
// one pixel at a time across the last panel and both map wrap points.
static void panelEdges(g3::Vulkan &gpu) {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    for (unsigned i = 0; i < 64; ++i) {
        t.characters[40 * 64 + i] = i + 1;
    }
    for (unsigned cell = 0; cell < 4; ++cell) {
        // A malformed cell at the corner must clamp to the last panel.
        unsigned id = cell ? cell : 1535;
        t.cells[cell < 2 ? 255 : 0][cell & 1 ? 0 : 511] = cell ? cell : 65535;
        t.flags[id] = cell & 1 ? 0x10000 : 0;
        for (unsigned q = 0; q < 4; ++q) {
            unsigned bank = 4 * cell + q;
            t.panels[id][q] = 40 | (bank << 12);
            for (unsigned i = 0; i < 64; ++i) {
                unsigned u = (q & 1) * 8 + i % 8, v = (q >> 1) * 8 + i / 8;
                t.palette[8192 + bank * 256 + i + 1] = u | (v << 5) | ((cell + 1) << 10);
            }
        }
    }
    // HUD ink skips the first lookup. Column four must still fetch
    // the correct panel, including when both columns share one.
    t.counters.columns[0] = 0x8000;
    t.counters.characters[0] = 1;
    t.counters.palette[1] = 31 << 10;
    gpu.loadTerrain(t);
    auto expand = [](unsigned c) { return c * 8 + c / 8; };
    for (unsigned shift = 0; shift < 16; ++shift) {
        g3::Camera camera{8192 - 16 + shift, 4096 - 8, 0, 1};
        camera.setCounters(0, 400);
        gpu.submitTerrain(camera, true);
        auto pixels = gpu.pixels();
        for (unsigned y = 0; y < 16; ++y) {
            for (unsigned x = 0; x + shift < 32; ++x) {
                unsigned cell = 2 * (y >= 8) + (x + shift >= 16);
                unsigned rgb = expand((x + shift) % 16) | (expand((y + 8) % 16) << 8) | (expand(cell + 1) << 16);
                if (cell & 1) {
                    rgb = ((rgb & 0xfefefe) >> 1) + 0x204080;
                }
                if (!x && !y) {
                    rgb = expand(31) << 16;
                }
                g3::Word actual;
                std::memcpy(&actual, pixels.data() + 4 * (y * 256 + x), 4);
                CHECK(actual == (0xff000000u | rgb));
            }
        }
    }
}

static void backdropPairs(g3::Vulkan &gpu) {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    // The distant row starts at (508,8), the near row at (510,0).
    // Each wraps at a different column within the same workgroup.
    for (auto &layer : t.layers) {
        for (auto &rate : layer.rows) {
            rate.horizontalRate = 4096;
        }
    }
    t.layers[0].offset = 8;
    t.layers[1].left = -2;
    t.distant[64 + 63] = 2;
    t.distant[64] = 3;
    for (unsigned x = 0; x < 8; ++x) {
        unsigned tile = x < 4 ? 2 : 3;
        t.characters[32768 + tile * 64 + ((508 + x) & 7)] = x + 1;
        t.palette[12288 + x + 1] = (x + 1) << 10;
    }
    t.near[0] = 1;
    t.characters[32768 + 64] = t.characters[32768 + 64 + 3] = 9;
    t.palette[12288 + 9] = 31 << 5;

    // At x=0..3 the HUD, foreground, near and distant layers win in turn.
    // Their partners at x+4 need far, near, far and far respectively.
    t.counters.columns[0] = 0x8000;
    t.counters.characters[0] = 1;
    t.counters.palette[1] = 31 | (31 << 5);
    t.cells[0][31] = 1;
    t.panels[1][1] = 40;
    t.characters[40 * 64 + 5] = 1;
    t.palette[8192 + 1] = 31;
    gpu.loadTerrain(t);
    g3::Camera camera{508, 0};
    camera.setCounters(0, 400);
    constexpr unsigned rgb[] = {0xfbfb, 0xfb, 0xfb00, 32 << 16, 40 << 16, 0xfb00, 56 << 16, 65 << 16};
    for (unsigned projected = 0; projected < 4; ++projected) {
        g3::TerrainScroll scroll;
        scroll.top[0] = 8;
        scroll.rows[0][0] = projected & 1 ? 509 : 0;
        scroll.rows[1][0] = projected & 2 ? 511 : 0;
        gpu.submitTerrain(camera, true, {}, g3::TerrainDamage::full(), {}, scroll);
        auto pixels = gpu.pixels();
        for (unsigned x = 0; x < std::size(rgb); ++x) {
            g3::Word actual;
            std::memcpy(&actual, pixels.data() + x * 4, 4);
            CHECK(actual == (0xff000000u | rgb[x]));
        }
    }
}

static void atlasPixels(g3::TerrainThreads threads) {
    // Put the last character in each layer through all four flip modes.
    // Include a transparent word, isolated transparent bytes and index 255.
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    t.cells[0][0] = 1535;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned tile = 1023 | (i << 10);
        unsigned at = (i >> 1) * 64 + (i & 1);
        t.panels[1535][i] = tile | (15 << 12);
        t.near[at + 2] = tile | (14 << 12);
        t.distant[at + 4] = tile | (15 << 12);
    }
    auto index = [](unsigned p) { return p < 4 || p % 11 == 0 ? 0u : 192 + p; };
    for (unsigned i = 0; i < 64; ++i) {
        unsigned key = index(i);
        t.characters[1023 * 64 + i] = key;
        t.characters[32768 + 1023 * 64 + i] = key;
        // Palette entry zero deliberately has color, but must stay transparent.
        unsigned color = 1 + key % 31;
        t.palette[8192 + 15 * 256 + key] = color;
        t.palette[12288 + 14 * 256 + key] = color << 5;
        t.palette[12288 + 15 * 256 + key] = color << 10;
    }
    g3::Vulkan gpu(1, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                   g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed, threads);
    CHECK(gpu.terrainStats().terrainThreads == (threads == g3::TerrainThreads::Paired ? 32u : 64u));
    gpu.loadTerrain(t);
    // All but the top-left cell are empty. The two background layers
    // must still be sampled in both single and paired workgroups.
    auto empty = g3::TerrainDamage::full();
    empty.tiles[0] = empty.tiles[1] = ~3u;
    gpu.submitTerrain({}, true, {}, g3::TerrainDamage::full(), empty);
    auto pixels = gpu.pixels();
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 0; x < 48; ++x) {
            unsigned u = std::min(x % 16, 15 - x % 16), v = std::min(y, 15 - y);
            unsigned key = index(v * 8 + u);
            unsigned color = key ? 1 + key % 31 : 0;
            auto pixel = pixels.subspan((y * 256 + x) * 4, 4);
            for (unsigned channel = 0; channel < 3; ++channel) {
                CHECK(unsigned(pixel[channel]) == (channel == x / 16 ? color * 8 + color / 8 : 0));
            }
            CHECK(unsigned(pixel[3]) == 255);
        }
    }
    // A single off-center panel has an unambiguous quarter- and
    // half-turn image. Verify the inverse transform independently of
    // damage tracking, including both lanes of the paired shader.
    t.cells[0][0] = 0;
    t.cells[5][6] = 1535;
    gpu.loadTerrain(t);
    for (unsigned step : {64u, 128u}) {
        g3::Camera turn{};
        turn.setRotation(step);
        CHECK(turn.rotationStep() == step && !turn.iris());
        gpu.submitTerrain(turn, true);
        auto result = gpu.pixels();
        for (unsigned y = 0; y < 16; ++y) {
            for (unsigned x = 0; x < 16; ++x) {
                unsigned px = step == 64 ? 143 - y : 159 - x;
                unsigned py = step == 64 ? 64 + x : 111 - y;
                unsigned key = index(std::min(y, 15 - y) * 8 + std::min(x, 15 - x));
                unsigned color = key ? 1 + key % 31 : 0;
                CHECK(unsigned(result[(py * 256 + px) * 4]) == color * 8 + color / 8);
            }
        }
    }
    terrainRows(gpu);
    panelEdges(gpu);
    backdropPairs(gpu);
}

static void atlasUpdates() {
    // Character 513 is also backdrop character 1. A single byte edit
    // must reach both maps and the last panel, in one dispatch with three runs.
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    t.cells[0][0] = 1535;
    t.panels[1535][3] = 513;
    t.distant[2 * 64 + 2] = 1;
    t.near[3 * 64 + 3] = 1 | (1 << 12);
    t.palette[8192 + 1] = 31;
    t.palette[12288 + 1] = 31 << 5;
    t.palette[12288 + 256 + 1] = 31 << 10;
    g3::Vulkan gpu(1);
    auto check = [&](unsigned rows, unsigned dispatches, g3::AtlasUpdate mode = g3::AtlasUpdate::ChangedRows) {
        auto before = gpu.terrainStats();
        gpu.loadTerrain(t, mode);
        gpu.submitTerrain({}, true);
        auto after = gpu.terrainStats();
        CHECK(after.atlasBuilds - before.atlasBuilds == unsigned(rows != 0));
        CHECK(after.atlasGroups - before.atlasGroups == 16 * rows);
        CHECK(after.atlasDispatches - before.atlasDispatches == dispatches);
    };
    auto rgb = [&](unsigned x, unsigned y) {
        auto p = gpu.pixels().subspan((y * 256 + x) * 4, 3);
        return unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16);
    };
    check(224, 1);
    CHECK(rgb(8, 8) == 0 && rgb(16, 16) == 0 && rgb(24, 24) == 0);
    t.characters[513 * 64] = 1;
    check(4, 1);
    CHECK(rgb(8, 8) == 251 && rgb(16, 16) == (251 << 8) && rgb(24, 24) == (251 << 16));

    // Accumulate a palette edit and a flipped map entry before submitting.
    t.palette[12288 + 1] = 31;
    gpu.loadTerrain(t);
    t.near[3 * 64 + 3] |= 1024;
    gpu.loadTerrain(t);
    check(2, 1);
    CHECK(rgb(8, 8) == 251 && rgb(16, 16) == 251);
    CHECK(rgb(24, 24) == 0 && rgb(31, 24) == (251 << 16));

    // Index zero, unreferenced graphics and a switch between blank
    // backdrop characters cannot change the expanded atlas.
    t.palette[12288] = 31;
    t.characters[88 * 64] = 1;
    t.distant[64] = 1023 | (15 << 12);
    check(0, 0);
    t.characters[32768 + 1023 * 64] = 1;
    t.palette[12288 + 15 * 256 + 1] = 31 << 5;
    check(1, 1);
    CHECK(rgb(0, 8) == (251 << 8));
    t.characters[32768 + 1023 * 64] = 0;
    check(1, 1);
    CHECK(rgb(0, 8) == 0);

    t.palette[8192 + 1] = 31 << 10;
    check(2, 1);
    CHECK(rgb(8, 8) == (251 << 16) && rgb(16, 16) == 251);
    t.palette[8192 + 1] = 31;
    check(224, 1, g3::AtlasUpdate::Full);
    CHECK(rgb(8, 8) == 251);
    check(0, 0, g3::AtlasUpdate::Full);

    // Nine runs with different lengths. The second and third dispatches
    // must restart their local row indices without filling any gaps.
    for (unsigned row : {0u, 1u, 3u, 5u, 6u, 7u, 9u, 11u, 12u, 14u, 16u, 19u, 22u, 23u}) {
        t.distant[row * 64 + 5] = 1;
    }
    check(14, 3);
    for (unsigned row = 0; row < 24; ++row) {
        CHECK(rgb(40, row * 8) == (t.distant[row * 64 + 5] ? 251u : 0u));
    }
}

static void animatedPixels(g3::TerrainThreads threads) {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    // Explicit source and frame-zero character IDs keep the reference
    // independent of the tag layout and animation lookup in the shader.
    constexpr unsigned source[]{2, 3, 4, 5, 6, 7, 8, 9, 14, 15, 16, 17, 34, 35, 36, 37};
    constexpr unsigned first[]{1440, 1441, 1448, 1449, 1424, 1425, 1432, 1433,
                               1408, 1409, 1416, 1417, 1424, 1425, 1432, 1433};
    for (unsigned y = 0; y < 32; ++y) {
        for (unsigned x = 0; x < 32; ++x) {
            unsigned panel = 1 + (y / 2) * 16 + x / 2;
            t.cells[y / 2][x / 2] = panel;
            unsigned flips = x / 16 + 2 * (y / 16);
            t.panels[panel][(y % 2) * 2 + x % 2] = source[x % 16] | (flips << 10) | ((y % 16) << 12);
        }
    }
    for (unsigned id = 0; id < 1456; ++id) {
        if (id < 38 || id >= 1408) {
            for (unsigned i = 0; i < 64; ++i) {
                t.characters[id * 64 + i] = (id * 37 + i * 11 + i / 8) & 255;
            }
        }
    }
    // Every bank and byte has a distinct color. Transparent indices
    // reveal a blue background even when palette entry zero has ink.
    for (unsigned i = 0; i < 4096; ++i) {
        t.palette[8192 + i] = 4096 + i;
    }
    std::fill_n(t.characters + 32768, 64, 255);
    t.palette[12288 + 255] = 31 << 10;
    g3::Vulkan gpu(1, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                   g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed, threads);
    gpu.loadTerrain(t);
    for (unsigned tick = 10; tick <= 14; ++tick) {
        unsigned coin = tick % 4, brick = (tick + 1) % 4, question = (tick + 2) % 4;
        unsigned options = (coin << 1) | (brick << 3) | (question << 5);
        for (unsigned half = 0; half < 2; ++half) {
            gpu.submitTerrain({0, half * 128, tick, options}, true);
            auto pixels = gpu.pixels();
            CHECK(pixels.size() == 256 * 192 * 4);
            for (unsigned y = 0; y < 128; ++y) {
                for (unsigned x = 0; x < 256; ++x) {
                    unsigned i = (x / 8) % 16;
                    unsigned frame = i < 4 ? question : (i >= 8 && i < 12 ? coin : brick);
                    unsigned id = i < 4 && tick < 11 ? source[i] : first[i] + 2 * frame;
                    unsigned u = x < 128 ? x % 8 : 7 - x % 8;
                    unsigned v = half ? 7 - y % 8 : y % 8;
                    unsigned index = t.characters[id * 64 + v * 8 + u];
                    unsigned color = index ? t.palette[8192 + y / 8 * 256 + index] : 31 << 10;
                    auto pixel = pixels.subspan((y * 256 + x) * 4, 4);
                    for (unsigned channel = 0; channel < 3; ++channel) {
                        unsigned c = (color >> (5 * channel)) & 31;
                        CHECK(unsigned(pixel[channel]) == c * 8 + c / 8);
                    }
                    CHECK(unsigned(pixel[3]) == 255);
                }
            }
        }
    }
    CHECK(gpu.terrainStats().atlasBuilds == 1);
}

static void projectionPixels(unsigned scale) {
    ProjectionFixture scene;
    auto &terrain = scene.room->terrain;
    FrameChanges changes(terrain);
    g3::Vulkan sparse(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                      g3::ColorBuffering::Shared, g3::ActorBatching::Instanced, g3::TerrainThreads::Paired,
                      g3::ActorClears::Spans, g3::NearMask::On);
    g3::Vulkan full(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                    g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed, g3::TerrainThreads::Single,
                    g3::ActorClears::Bounds, g3::NearMask::Off);
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{12, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{0, -12, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0}};
    g3::Index indices[] = {0, 1, 2};
    std::uint8_t pixel = 1;
    std::uint16_t palette[10]{};
    palette[1] = 31 | (31 << 5);
    palette[9] = 31 | (31 << 10);
    for (auto gpu : {&sparse, &full}) {
        gpu->loadTerrain(terrain);
        gpu->writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
        gpu->writePalette(0, std::as_bytes(std::span(palette)));
        gpu->loadActors(vertices, indices);
    }
    CHECK(sparse.terrainStats().nearMask && !full.terrainStats().nearMask);

    // Walk all 64 near-layer alignments, reversing direction each row.
    // On every other tick the distant layer moves alone. The actors
    // still uncover tiles on both sides of the previous silhouette.
    unsigned frame = 0;
    for (unsigned y = 504; y < 512; ++y) {
        for (unsigned i = 0; i < 16; ++i) {
            unsigned x = (y & 1) ? 1023 - i : 1008 + i;
            g3::Camera view{x, y, frame++, 0};
            auto actors = scene.models.draw(scene.stage, view);
            CHECK(actors.size() == 4 && changes.updateScene(view, actors, false));
            sparse.submitTerrain(view, true, actors, changes.sceneryDamage(), changes.emptyForeground(),
                                 changes.projection());
            full.submitTerrain(view, true, actors);
            auto got = sparse.pixels(), expected = full.pixels();
            CHECK(got.size() == 256 * 192 * 4 * scale * scale);
            CHECK(std::ranges::equal(got, expected));
            if (frame == 1) {
                // A red texel in the mixed tile and a blue distant texel
                // through the transparent tile across the horizontal seam.
                CHECK(unsigned(got[0]) == 251 && unsigned(got[2]) == 0);
                CHECK(unsigned(got[8 * scale * 4 + 2]) == 251);
            }
        }
    }
    auto stats = sparse.terrainStats();
    CHECK(stats.actorPasses == frame && stats.actorInstances == 4 * frame);
    CHECK(stats.terrainGroups < frame * 768 && full.terrainStats().terrainGroups == frame * 768);

    // Warm all three slots at x=0. At x=1 only the distant layer moves.
    // Fall back to per-line sampling there, then move the near layer alone.
    g3::TerrainScroll scroll;
    g3::TerrainDamage empty;
    auto submit = [&](unsigned x, unsigned distant, unsigned near, unsigned split = 24) {
        g3::Camera view{x, 0};
        scroll.rows[0].fill(distant);
        scroll.rows[1].fill(near);
        if (split < scroll.rows[0].size()) {
            scroll.rows[0][split] = 0;
        }
        auto before = sparse.terrainStats().terrainProjectionBytes;
        for (unsigned i = 0; i < 3; ++i) {
            sparse.submitTerrain(view, true, {}, g3::TerrainDamage::full(), empty, scroll);
            full.submitTerrain(view, true);
            CHECK(std::ranges::equal(sparse.pixels(), full.pixels()));
        }
        return sparse.terrainStats().terrainProjectionBytes - before;
    };
    submit(0, 0, 0);
    constexpr auto word = 3 * sizeof(scroll.top[0]);
    constexpr auto table = 3 * sizeof(scroll.rows[0]);
    // Column zero is transparent on both layers. Touch both ends of
    // a block, then cross the boundary on each side in all three slots.
    constexpr auto block = 3 * 2 * sizeof(empty.tiles[0]);
    empty.tiles[8] = empty.tiles[9] = scroll.emptyNear[12] = scroll.emptyNear[13] = 1;
    CHECK(submit(0, 0, 0) == 2 * block);
    empty.tiles[10] = 1;
    CHECK(submit(0, 0, 0) == block);
    scroll.emptyNear[11] = 1;
    CHECK(submit(0, 0, 0) == block);
    CHECK(submit(0, 0, 0) == 0);
    // Opposite halves of a single shader vector update independently.
    empty.tiles[0] = empty.tiles[3] = scroll.emptyNear[20] = scroll.emptyNear[23] = 1;
    CHECK(submit(0, 0, 0) == 4 * block);
    empty = {};
    scroll.emptyNear = {};
    CHECK(submit(0, 0, 0) == 8 * block);
    CHECK(submit(0, 1, 1) == 2 * word);
    auto beforePan = sparse.terrainStats().terrainViewBytes;
    CHECK(submit(1, 2, 1) == word);
    // The camera moves without changing the frame, options or actors.
    CHECK(sparse.terrainStats().terrainViewBytes - beforePan == block);
    CHECK(submit(1, 0, 1) == word);
    CHECK(submit(2, 0, 2) == word);
    CHECK(submit(2, 0, 2) == 0);

    // A single unknown row disables the fast path. Switching to two
    // uniform layers and back must keep the last mixed table resident.
    CHECK(submit(2, 3, 2, 23) == table);
    CHECK(submit(511, 512, 256) == 2 * word);
    CHECK(submit(2, 3, 2, 23) == 2 * word);
    // Moving the split rewrites only its old and new four-row blocks.
    CHECK(submit(2, 3, 2, 0) == 2 * block);
    CHECK(submit(2, 3, 2, 3) == block);
    CHECK(submit(2, 3, 2, 4) == 2 * block);
    CHECK(submit(2, 3, 2, 4) == 0);

    // The HBlank rate at line 190 changes only the final scanline.
    terrain.layers[0].rows[190].horizontalRate = 0;
    for (auto gpu : {&sparse, &full}) {
        gpu->loadTerrain(terrain);
    }
    submit(7, 8, 4, 23);
}

static void coveredPixels(unsigned scale) {
    auto room = ProjectionFixture::makeDriftRoom();
    FrameChanges changes(room->terrain);
    g3::Vulkan sparse(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                      g3::ColorBuffering::Shared, g3::ActorBatching::Instanced, g3::TerrainThreads::Paired,
                      g3::ActorClears::Spans, g3::NearMask::On);
    g3::Vulkan full(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                    g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed, g3::TerrainThreads::Single,
                    g3::ActorClears::Bounds, g3::NearMask::Off);
    sparse.loadTerrain(room->terrain);
    full.loadTerrain(room->terrain);
    unsigned skipped = 0;
    // Hold for 32 frames behind the wall, then expose eight columns.
    for (unsigned frame = 0; frame < 64; ++frame) {
        g3::Camera view{frame < 32 ? 0u : 64u, 0, frame};
        if (changes.updateScene(view, {}, false)) {
            sparse.submitTerrain(view, true, {}, changes.sceneryDamage(), changes.emptyForeground(),
                                 changes.projection());
        } else {
            ++skipped;
        }
        full.submitTerrain(view, true);
        auto got = sparse.pixels(), expected = full.pixels();
        CHECK(got.size() == 256 * 192 * 4 * scale * scale);
        CHECK(std::ranges::equal(got, expected));
        // The top-right pixel turns from green to a blue gradient.
        CHECK(unsigned(got[255 * scale * 4 + 2]) == (frame < 32 ? 0u : 251u));
    }
    CHECK(skipped == 31);
    CHECK(sparse.terrainStats().terrainGroups == 2 * 768 + 31 * 8 * 24);
    CHECK(full.terrainStats().terrainGroups == 64 * 768);
}

// Check the actual shader boundary samples against unconditional redraws.
// A moving triangle can disappear from the attachment during a wipe. Its
// last hidden pose must be drawn again as soon as the mask exposes it.
static void wipePixels(g3::ColorBuffering color, g3::ActorBatching batches, g3::ActorClears clears) {
    g3::Vulkan sparse(2, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                      color, batches, g3::TerrainThreads::Paired, clears);
    g3::Vulkan full(2, false);
    auto t = std::make_unique<g3::Terrain>();
    std::memset(t->wipe, 255, sizeof(t->wipe));
    std::memset(t->iris, 255, sizeof(t->iris));
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{6, 0, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0},
                             {{0, -6, 0, 1}, 0, 0, 0xffffffff, 4u << 26, 0}};
    g3::Index indices[] = {0, 1, 2};
    std::uint8_t pixel = 1;
    std::uint16_t palette[] = {0, 31};
    for (auto *gpu : {&sparse, &full}) {
        gpu->loadTerrain(*t);
        gpu->writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
        gpu->writePalette(0, std::as_bytes(std::span(palette)));
        gpu->loadActors(vertices, indices);
    }
    g3::Actor actor{0, 3, {32, 32, 1, .5f}};
    g3::Camera camera{};
    auto check = [&](g3::TerrainDamage damage, unsigned groups) {
        auto before = sparse.terrainStats();
        sparse.submitTerrain(camera, true, std::span(&actor, 1), damage);
        full.submitTerrain(camera, true, std::span(&actor, 1));
        CHECK(std::ranges::equal(sparse.pixels(), full.pixels()));
        CHECK(sparse.terrainStats().terrainGroups - before.terrainGroups == groups);
    };
    // Omit a tile black on both sides of each transition. All other
    // tiles request an update, even those entirely behind the mask.
    const auto all = g3::TerrainDamage::full();
    for (bool bottom : {false, true}) {
        auto damage = all;
        damage.tiles[bottom ? 23 : 0] &= ~1u;
        actor.anchor[1] = bottom ? 156 : 30;
        camera.setWipe(bottom, 7);
        check(all, 768);
        camera.setWipe(bottom, 14);
        check(damage, 22 * 32);
        actor.anchor[0] += 8;
        camera.setWipe(bottom, 23);
        check(damage, 15 * 32);
        camera.setWipe(bottom, 7);
        check(damage, 22 * 32);
    }
    camera.setIris(25);
    check(all, 768);
    auto damage = all;
    damage.tiles[0] &= ~1u;
    camera.setIris(28);
    check(damage, 8 * 8);
    camera.setIris(29);
    check(damage, 4 * 4);
    check(damage, 0);
    camera.setIris(25);
    check(damage, 8 * 8);
    check(all, 768);
}

static void pixels() {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    t.cells[1][1] = 2;
    t.panels[2][0] = 1 | 1024 | 2048;
    t.characters[64 + 63] = 1;
    t.palette[8192 + 1] = 31;
    t.flags[2] = 0x10000;
    t.flags[3] = 0x10000;
    t.near[0] = 1;
    t.distant[0] = 2;
    t.characters[32768 + 64 + 2] = 2;
    t.characters[32768 + 128 + 3] = 3;
    t.palette[12288 + 2] = 31 << 5;
    t.palette[12288 + 3] = 31 << 10;
    t.layers[0].rows[0].velocity = 4096;
    // A solid red screen in a distant part of the same test map.
    std::fill_n(t.characters + 64 * 64, 64, 1);
    std::fill_n(t.panels[4], 4, 64);
    for (unsigned y = 64; y < 76; ++y) {
        std::fill_n(t.cells[y] + 64, 16, 4);
    }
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
    // Each slot initializes its own indirect command, even for identical grids.
    CHECK(gpu.terrainStats().terrainDispatches == 3);
    CHECK(gpu.terrainStats().terrainDispatchBytes == 3 * 12);
    // Start with zero red, then change only the selected tiles. Check
    // all bands, the last run, holes within runs and the ends of both
    // lists. The 32-column full redraw uses no IDs.
    for (auto bits : {0x77777777u, 0xfffffff7u, 0x0000000fu, 0x88f0ff07u, 0xf00f08f0u}) {
        gpu.submitTerrain({256, 256}, true);
        g3::TerrainDamage damage;
        for (unsigned y = 0; y < damage.tiles.size(); ++y) {
            damage.tiles[y] = std::rotl(bits, int(4 * y));
        }
        auto start = gpu.terrainStats().terrainGroups;
        gpu.submitTerrain({1024, 1024}, true, {}, damage);
        CHECK(gpu.terrainStats().terrainGroups - start == 24u * std::popcount(bits));
        auto result = gpu.pixels();
        for (unsigned y = 0; y < 384; ++y) {
            for (unsigned x = 0; x < 512; ++x) {
                bool selected = (damage.tiles[y / 16] >> (x / 16)) & 1u;
                CHECK(unsigned(result[(512 * y + x) * 4]) == (selected ? 251u : 0u));
            }
        }
    }
    // The same byte ID can refer to three different vertical positions.
    // Change the camera so the red pixel lands in the selected band.
    // On row zero, 512 lower tiles precede the single top tile.
    for (unsigned y : {0u, 8u, 16u, 7u, 15u, 23u, 0u}) {
        gpu.submitTerrain({256, 256}, true, {}, g3::TerrainDamage::full(), g3::TerrainDamage::full());
        g3::TerrainDamage band;
        unsigned x = y & 1 ? 31 : 0;
        band.tiles[y] = 1u << x;
        if (!y) {
            std::fill(band.tiles.begin() + 8, band.tiles.end(), ~0u);
        }
        auto pixel = (y * 512 + x) * 16;
        CHECK(rgb(pixel) == 0);
        gpu.submitTerrain({(16 - x * 8) & 8191, (16 - y * 8) & 4095}, true, {}, band);
        CHECK(rgb(pixel) == 251);
    }
    gpu.updateCell(1, 1, 0);
    gpu.submitTerrain({16, 16, 0, 0}, true, {}, {}, g3::TerrainDamage::full());
    CHECK(rgb(0) == 0);
    // Collision highlighting reads the flags of an invisible panel.
    gpu.updateCell(1, 1, 3);
    gpu.submitTerrain({16, 16, 0, 1}, true, {}, g3::TerrainDamage::full(), g3::TerrainDamage::full());
    CHECK(rgb(0) == 0x204080);
    expectError<std::out_of_range>([&] { gpu.updateCell(512, 0, 0); });
    // A room change with the same atlas only uploads the changed pages.
    CHECK(gpu.terrainStats().atlasBuilds == 1);
    t.cells[1][1] = 0;
    t.layers[0].rows[5].velocity = 1024;
    std::memset(t.wipe, 128, sizeof(t.wipe));
    t.counters.columns[0] = 0x8300; // coin units, palette 3, even pixel
    t.counters.columns[1] = 0x8301; // same byte, transparent odd pixel
    t.counters.columns[2] = 0x86cf; // clock, palette 6, rightmost column
    t.counters.characters[7 * 128] = 1;
    t.counters.characters[12 * 128 + 127] = 0x20;
    t.counters.palette[3 * 16 + 1] = 31 << 5;
    t.counters.palette[6 * 16 + 2] = 31 << 10;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 0 && gpu.terrainStats().atlasBuilds == 1);
    t.cells[1][1] = 2;
    // One resident triangle at 2x, reused with a translated anchor.
    g3::Vertex vertices[] = {{{0, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                             {{4, 0, 0, 1}, 0, 0, 0xff123456, 0, 0},
                             {{0, -4, 0, 1}, 0, 0, 0xff123456, 0, 0}};
    g3::Index indices[] = {0, 1, 2};
    g3::Actor draws[] = {{0, 3, {0, 0, 1, 0.5f}}};
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, draws); });
    gpu.loadActors(vertices, indices);
    expectError<std::logic_error>([&] { gpu.presentTerrain({}, draws); });
    gpu.submitTerrain({}, true, draws);
    CHECK(rgb(0) == 0x123456 && rgb(1) == 0x123456);
    // The small corner draw fits one 16x16 native region at 2x.
    CHECK(gpu.terrainStats().actorPasses == 1 && gpu.terrainStats().actorPixels == 32 * 32);
    g3::Camera hud{};
    hud.setCounters(27, 400);
    gpu.submitTerrain(hud, true, draws);
    CHECK(rgb(0) == (251 << 8) && rgb(1) == (251 << 8) && rgb(2) == 0x123456);
    CHECK(rgb(31 * 512 + 5) == (251 << 16));
    hud.setCounters(28, 400);
    gpu.submitTerrain(hud, true, draws);
    CHECK(rgb(0) == 0x123456);
    hud.setWipe(false, 4);
    gpu.submitTerrain(hud, true, draws);
    CHECK(rgb(0) == 0x091a2b && rgb(1) == 0x091a2b);
    hud.setWipe(true, 4);
    gpu.submitTerrain(hud, true, draws);
    CHECK(rgb(0) == 0x123456);
    hud.setWipe(true, g3::Camera::blackPhase);
    gpu.submitTerrain(hud, true, draws);
    CHECK(!rgb(0) && !rgb(1));
    draws[0].anchor[0] = 2;
    gpu.submitTerrain({}, true, draws);
    CHECK(rgb(0) != 0x123456 && rgb(4) == 0x123456);
    // All three slots may reuse an indirect draw even after a change of
    // position. The actor crosses an 8x8 workgroup boundary in the same
    // render area. Clear the old position, including when only coverage moves.
    auto initial = gpu.terrainStats().reusedCommands;
    for (int i = 0; i < 9; ++i) {
        unsigned x = i % 2 ? 4 : 15;
        draws[0].anchor[0] = float(x);
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(x * 2) == 0x123456 && rgb(x == 4 ? 30 : 8) != 0x123456);
    }
    CHECK(gpu.terrainStats().reusedCommands >= initial + 6);
    // All three actor targets feed one retained terrain output.
    // Moving and then removing an actor must restore the previous location
    // even when no scenery changed. The last group exercises tile ID 767.
    g3::TerrainDamage none;
    g3::Actor corner[] = {{0, 3, {256, 192, -1, 0.5f}, -1}};
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, draws, none);
        CHECK(rgb(30) == 0x123456);
    }
    auto groups = gpu.terrainStats().terrainGroups;
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, corner, none);
        CHECK(rgb(30) != 0x123456 && rgb(512 * 384 - 1) == 0x123456);
    }
    // Two tiles under the old actor, one under the new actor.
    CHECK(gpu.terrainStats().terrainGroups - groups == 3);
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, {}, none);
        CHECK(rgb(512 * 384 - 1) != 0x123456);
    }
    CHECK(gpu.terrainStats().terrainGroups - groups == 4);
    // The next two slots inherit the two changed tiles. Captures of
    // the same scene need no further terrain dispatch.
    g3::TerrainDamage glyph;
    glyph.add(0, 0, 8, 16);
    hud.setCounters(27, 400);
    for (int i = 0; i < 6; ++i) {
        gpu.submitTerrain(hud, true, {}, i == 0 ? glyph : none);
        CHECK(rgb(0) == (251 << 8));
    }
    CHECK(gpu.terrainStats().terrainGroups - groups == 6);
    auto idle = gpu.terrainStats();
    gpu.submitTerrain(hud, true, {}, none);
    CHECK(gpu.terrainStats().terrainDispatches == idle.terrainDispatches);
    CHECK(gpu.terrainStats().terrainDispatchBytes == idle.terrainDispatchBytes);
    // A single complete row and a vertical strip both contain 32
    // groups. The dispatch width selects the addressing mode. Change
    // shapes on every submission, including when the ring wraps.
    g3::TerrainDamage top, strip;
    top.add(0, 0, 256, 8);
    strip.add(248, 0, 256, 192);
    strip.add(0, 0, 8, 64);
    auto reuse = gpu.terrainStats();
    for (int i = 0; i < 12; ++i) {
        auto view = hud;
        view.setCounters(i % 2 ? 27 : 28, 400);
        auto before = gpu.terrainStats().terrainDispatchBytes;
        gpu.submitTerrain(view, true, {}, i % 2 ? top : strip);
        CHECK(rgb(0) == (i % 2 ? (251u << 8) : 0u));
        if (i >= 3) {
            // The depth was initialized on the first lap.
            CHECK(gpu.terrainStats().terrainDispatchBytes == before + 8);
        }
    }
    CHECK(gpu.terrainStats().terrainGroups - reuse.terrainGroups == 32 * 12);
    CHECK(gpu.terrainStats().reusedCommands >= reuse.reusedCommands + 9);
    // Changing from a 32x1 grid to a single listed tile and back
    // leaves the height and depth intact on all three slots.
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain(hud, true, {}, top);
    }
    g3::TerrainDamage single;
    single.tiles[0] = 1;
    for (int i = 0; i < 6; ++i) {
        auto before = gpu.terrainStats().terrainDispatchBytes;
        hud.setCounters(i % 2 ? 27 : 28, 400);
        gpu.submitTerrain(hud, true, {}, i < 3 ? single : top);
        CHECK(rgb(0) == (i % 2 ? (251u << 8) : 0u));
        CHECK(gpu.terrainStats().terrainDispatchBytes == before + 4);
    }
    // Three slots retain a full bottom row and a sparse row above it.
    // Only the changed HUD row needs another upload on the next lap.
    g3::TerrainDamage ground;
    ground.tiles[0] = 1;
    ground.tiles[22] = 0x80000001u;
    ground.tiles[23] = ~0u;
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain(hud, true, {}, ground);
    }
    auto bytes = gpu.terrainStats().terrainIdBytes;
    auto projection = gpu.terrainStats().terrainProjectionBytes;
    auto retained = gpu.terrainStats().reusedProjectionBytes;
    auto dispatch = gpu.terrainStats();
    ground.tiles[0] = 3;
    for (int i = 0; i < 6; ++i) {
        hud.setCounters(i % 2 ? 27 : 28, 400);
        gpu.submitTerrain(hud, true, {}, ground);
        CHECK(rgb(0) == (i % 2 ? (251u << 8) : 0u));
    }
    CHECK(gpu.terrainStats().terrainIdBytes - bytes == 3 * 2);
    // One extra tile changes only Y on the first lap. The second lap
    // reuses all three commands, even as the counter pixels change.
    CHECK(gpu.terrainStats().terrainDispatches - dispatch.terrainDispatches == 6);
    CHECK(gpu.terrainStats().terrainDispatchBytes - dispatch.terrainDispatchBytes == 3 * 4);
    CHECK(gpu.terrainStats().terrainProjectionBytes == projection);
    CHECK(gpu.terrainStats().reusedProjectionBytes - retained >= 6 * 200);
    // A geometry submission overwrites the same upload range. Returning
    // to terrain must restore all three lists and their band boundaries.
    std::array<g3::Vertex, 24> unrelated{};
    for (int i = 0; i < 3; ++i) {
        gpu.submit({unrelated, {}, {}, 0, 0});
    }
    gpu.submitTerrain(hud, true);
    bytes = gpu.terrainStats().terrainIdBytes;
    dispatch = gpu.terrainStats();
    for (int i = 0; i < 6; ++i) {
        hud.setCounters(i % 2 ? 27 : 28, 400);
        gpu.submitTerrain(hud, true, {}, ground);
        CHECK(rgb(0) == (i % 2 ? (251u << 8) : 0u));
    }
    // The first terrain submission above restored one slot. Two
    // others still need full view data. Subsequent HUD changes only
    // affect the frame/options pair, leaving XY and actor coverage intact.
    CHECK(gpu.terrainStats().terrainViewBytes - dispatch.terrainViewBytes == 2 * 112 + 4 * 8);
    CHECK(gpu.terrainStats().reusedViewBytes - dispatch.reusedViewBytes == 4 * 104);
    // Four singles and eight aligned runs in the complete bottom row.
    CHECK(gpu.terrainStats().terrainIdBytes - bytes == 3 * (4 + 8 + sizeof(g3::TerrainDamage::TileHeader)));
    // Geometry left the commands intact. Only the slot that drew the
    // full grid above must switch back to the list shape.
    CHECK(gpu.terrainStats().terrainDispatchBytes - dispatch.terrainDispatchBytes == 8);
    CHECK(gpu.terrainStats().terrainProjectionBytes - projection >= 3 * 200);

    // Alter the run count, then the single-tile band ends, then both.
    // Each slot keeps the bottom two rows. Check every header transition
    // and a second lap where only the HUD contents change.
    auto checkHeader = [&](unsigned singles, unsigned runs, unsigned words) {
        auto start = gpu.terrainStats().terrainIdBytes;
        for (unsigned i = 0; i < 6; ++i) {
            hud.setCounters(i % 2 ? 27 : 28, 400);
            gpu.submitTerrain(hud, true, {}, ground);
            CHECK(rgb(0) == (i % 2 ? (251u << 8) : 0u));
            auto written = std::min(i + 1, 3u) * (singles + runs + 4 * words);
            CHECK(gpu.terrainStats().terrainIdBytes - start == written);
        }
    };
    ground.tiles[0] = 0xf3;
    checkHeader(2, 1, 1);
    ground.tiles[11] = 1;
    checkHeader(3, 1, 1);
    ground.tiles[11] = 15;
    checkHeader(2, 2, 2);
    ground.tiles[11] = 0;
    checkHeader(2, 1, 1);
    ground.tiles[0] = 3;
    checkHeader(2, 0, 1);
    // A lone top-band tile gives two zero header words. After geometry
    // neither word is resident, even though the new counts are zero.
    for (int i = 0; i < 3; ++i) {
        gpu.submit({unrelated, {}, {}, 0, 0});
    }
    // Restore the scene with a full grid before requesting a list.
    // The grid leaves all three slots' list headers uninitialized.
    gpu.submitTerrain(hud, true);
    ground = single;
    checkHeader(1, 0, 2);

    // Insert and remove a draw on either side of a stationary actor.
    // Only the lower-right tile changes on each insertion and removal.
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, draws, i ? none : g3::TerrainDamage::full());
    }
    auto stable = gpu.terrainStats().terrainGroups;
    for (bool prefix : {true, false}) {
        g3::Actor edit[] = {draws[0], corner[0]};
        if (!prefix) {
            std::swap(edit[0], edit[1]);
        }
        for (int i = 0; i < 3; ++i) {
            gpu.submitTerrain({}, true, edit, none);
            CHECK(rgb(30) == 0x123456 && rgb(512 * 384 - 1) == 0x123456);
        }
        for (int i = 0; i < 3; ++i) {
            gpu.submitTerrain({}, true, draws, none);
            CHECK(rgb(30) == 0x123456 && rgb(512 * 384 - 1) != 0x123456);
        }
    }
    CHECK(gpu.terrainStats().terrainGroups - stable == 4);

    // Each slot reuses its own actor attachment after the first lap.
    // Composite against the previous frame, even when this slot hits.
    auto lap = gpu.terrainStats();
    for (int i = 0; i < 12; ++i) {
        auto moving = draws[0];
        unsigned x = 40 + (i % 3) * 24;
        moving.anchor[0] = float(x);
        gpu.submitTerrain({}, true, std::span(&moving, 1), none);
        CHECK(rgb(x * 2) == 0x123456);
        if (i) {
            CHECK(rgb((40 + ((i - 1) % 3) * 24) * 2) != 0x123456);
        }
    }
    CHECK(gpu.terrainStats().reusedActors - lap.reusedActors == 9);
    CHECK(gpu.terrainStats().actorPasses - lap.actorPasses == 3);
    // Eight disjoint areas rotate through three slots. Each slot sees
    // every position, with different actor pixels on every visit.
    auto move = [&](unsigned x, unsigned y) {
        auto actor = draws[0];
        actor.anchor[0] = float(x);
        actor.anchor[1] = float(y);
        gpu.submitTerrain({}, true, std::span(&actor, 1), none);
        for (unsigned row : {56u, 168u}) {
            for (unsigned probe : {16u, 64u, 112u, 160u, 208u}) {
                CHECK((rgb(2 * (row * 512 + probe)) == 0x123456) == (probe == x && row == y));
            }
        }
    };
    auto cycle = [&] {
        for (unsigned i = 0; i < 24; ++i) {
            move(16 + 48 * (i % 4), i % 8 < 4 ? 56 : 168);
        }
    };
    auto scenery = [&] {
        // Exercise the non-capture path used during ordinary gameplay.
        for (int i = 0; i < 3; ++i) {
            gpu.submitTerrain({}, false, {}, g3::TerrainDamage::full());
        }
    };
    cycle();
    scenery();
    auto warm = gpu.terrainStats();
    cycle();
    // The scenery dispatch must survive all eight areas in each slot
    // without evicting an actor recording or taking its place in the LRU.
    scenery();
    auto hot = gpu.terrainStats();
    CHECK(hot.reusedCommands - warm.reusedCommands == 24 + 3);
    CHECK(hot.actorPasses - warm.actorPasses == 24);
    // A ninth area replaces each slot's oldest recording. Revisiting
    // those three areas must record fresh commands for the right slot.
    for (unsigned i = 0; i < 3; ++i) {
        move(208, 56);
    }
    for (unsigned i = 0; i < 3; ++i) {
        move(16 + 48 * i, 56);
    }
    CHECK(gpu.terrainStats().reusedCommands == hot.reusedCommands);
    // The wide recording still covers the narrow pose, but would clear
    // twice its area. Shrink from 64 to 32 native pixels in each slot.
    auto stretch = draws[0];
    stretch.anchor = {16, 120, 8, 0.5f};
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, std::span(&stretch, 1), none);
        CHECK(rgb(2 * (120 * 512 + 30)) == 0x123456);
    }
    auto wide = gpu.terrainStats();
    stretch.anchor[2] = 1;
    for (int i = 0; i < 3; ++i) {
        gpu.submitTerrain({}, true, std::span(&stretch, 1), none);
        CHECK(rgb(2 * (120 * 512 + 16)) == 0x123456);
        CHECK(rgb(2 * (120 * 512 + 30)) != 0x123456);
    }
    // At y=120 the eight-pixel margin now starts at the 112 boundary.
    CHECK(gpu.terrainStats().actorPixels - wide.actorPixels == 3 * 32 * 32 * 4);
    // A cell edit reaches the retained output once. Duplicate and
    // offscreen writes add no dispatches.
    auto checkCell = [&](g3::Camera camera, int sample, unsigned count) {
        for (int i = 0; i < 3; ++i) {
            gpu.submitTerrain(camera, true, {}, i ? none : g3::TerrainDamage::full());
            CHECK(rgb(sample) == 0);
        }
        auto start = gpu.terrainStats();
        auto before = start.terrainGroups;
        gpu.updateCell(1, 1, 2);
        gpu.updateCell(1, 1, 2);
        gpu.updateCell(250, 130, 2);
        for (int i = 0; i < 4; ++i) {
            gpu.submitTerrain(camera, true, {}, none);
            CHECK(rgb(sample) == 251);
        }
        CHECK(gpu.terrainStats().terrainGroups - before == count);
        gpu.updateCell(1, 1, 0);
        gpu.updateCell(250, 130, 0);
        for (int i = 0; i < 3; ++i) {
            gpu.submitTerrain(camera, true, {}, none);
            CHECK(rgb(sample) == 0);
        }
        CHECK(gpu.terrainStats().terrainGroups - before == count * 2);
        // Two disjoint pages, one aligned word per edit, twice. The
        // duplicate write and unchanged submissions transfer nothing.
        CHECK(gpu.terrainStats().vramPageBytes - start.vramPageBytes == 4 * g3::tilePageSize);
        CHECK(gpu.terrainStats().vramUploadBytes - start.vramUploadBytes == 16);
    };
    checkCell({16, 16}, 0, 4);
    checkCell({8191, 4095}, (17 * 512 + 17) * 2, 9);
    // Scatter across consecutive pages in reverse order. The two
    // columns share a word. Only one panel touches this camera.
    for (unsigned value : {2u, 0u}) {
        auto before = gpu.terrainStats();
        for (unsigned row = 64; row > 16; --row) {
            gpu.updateCell(201, row, value);
            gpu.updateCell(200, row, value);
        }
        gpu.updateCell(1, 1, value);
        gpu.submitTerrain({8191, 4095}, true, {}, none);
        CHECK(rgb((17 * 512 + 17) * 2) == (value ? 251u : 0u));
        CHECK(gpu.terrainStats().terrainGroups - before.terrainGroups == 9);
        CHECK(gpu.terrainStats().vramUploadBytes - before.vramUploadBytes == 49 * 4);
    }
    // A room load touches one word in each of four rows on the
    // same page and the last word of the entire map. Verify the
    // retained image and the transfer size in both directions.
    t.cells[1][1] = 0;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 0);
    for (unsigned value : {2u, 0u}) {
        auto before = gpu.terrainStats();
        t.cells[0][511] = t.cells[1][1] = t.cells[2][0] = t.cells[3][90] = t.cells[255][511] = value;
        gpu.loadTerrain(t);
        gpu.submitTerrain({16, 16}, true);
        CHECK(rgb(0) == (value ? 251u : 0u));
        CHECK(gpu.terrainStats().vramPageBytes - before.vramPageBytes == 2 * g3::tilePageSize);
        CHECK(gpu.terrainStats().vramUploadBytes - before.vramUploadBytes == 5 * 4);
    }
    // Interleave a pending room load and a live cell edit in one
    // page. Both changes must reach the GPU, in either order.
    t.cells[1][1] = 2;
    gpu.loadTerrain(t);
    gpu.updateCell(2, 1, 2);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 251 && rgb(32) == 251);
    gpu.updateCell(2, 1, 0);
    t.cells[1][1] = 0;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 0 && rgb(32) == 0);
    t.cells[1][1] = 2;
    // Remove a panel during a diagonal step across the world seam.
    // Only one of its old four tiles overlaps its new footprint.
    gpu.updateCell(1, 1, 2);
    gpu.submitTerrain({8192, 4096}, true);
    CHECK(rgb((16 * 512 + 16) * 2) == 251);
    auto edited = gpu.terrainStats().terrainGroups;
    gpu.updateCell(1, 1, 0);
    gpu.submitTerrain({8184, 4088}, true, {}, none);
    CHECK(rgb((16 * 512 + 16) * 2) == 0);
    CHECK(gpu.terrainStats().terrainGroups - edited == 7);
    auto reused = gpu.terrainStats().reusedCommands;
    // A changed cell forces a one-shot transfer. The transfer must not replay
    // once the ring wraps, even when the draw list and camera are identical.
    gpu.updateCell(1, 1, 2);
    gpu.submitTerrain({16, 16}, true, draws);
    CHECK(gpu.terrainStats().reusedCommands == reused && rgb(0) == 251);
    gpu.updateCell(1, 1, 0);
    for (int i = 0; i < 6; ++i) {
        gpu.submitTerrain({16, 16}, true, draws);
        CHECK(rgb(0) == 0 && rgb(30) == 0x123456);
    }
    // Different poses, opposite sides, mirrored X and negative Y scale.
    // Exercise the last mask bit, bottom row and a completely offscreen actor.
    g3::Actor pair[] = {draws[0], {0, 3, {256, 192, -1, 0.5f}, -1}};
    for (int i = 0; i < 7; ++i) {
        pair[0].anchor[0] = float(i);
        gpu.submitTerrain({}, true, pair);
        CHECK(rgb(i * 2) == 0x123456 && rgb(512 * 384 - 1) == 0x123456);
    }
    // Change only the first draw's clip while retaining the other one.
    // Cycling the scissors across the ring must not replay stale commands.
    pair[0].anchor[0] = 0;
    for (int i = 0; i < 12; ++i) {
        bool vertical = i % 2;
        auto &c = pair[0].clip;
        c.bottom = vertical ? 1 : 192;
        c.right = vertical ? 256 : 1;
        gpu.submitTerrain({}, true, pair);
        CHECK(rgb(0) == 0x123456 && rgb(1) == 0x123456);
        CHECK((rgb(2) == 0x123456) == vertical);
        CHECK((rgb(512 * 2) == 0x123456) != vertical);
        CHECK(rgb(512 * 384 - 1) == 0x123456);
    }
    pair[0].clip = {0, 0, 0, 0};
    gpu.submitTerrain({}, true, pair);
    CHECK(rgb(0) != 0x123456 && rgb(512 * 384 - 1) == 0x123456);
    pair[0].clip = {0, 0, 257, 192};
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, pair); });
    pair[0].clip = {0, 10, 5, 9};
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, pair); });
    pair[0].clip = {};
    pair[0].anchor[0] = -100;
    pair[1].anchor[0] = 300;
    gpu.submitTerrain({}, true, pair);
    CHECK(rgb(512 * 384 - 1) != 0x123456 && rgb(0) != 0x123456);
    pair[0].anchor[0] = std::numeric_limits<float>::quiet_NaN();
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, pair); });

    // Replace the immutable buffers with draws still in flight. The old
    // bindings must survive completion and be invalidated before reuse.
    for (int i = 0; i < 4; ++i) {
        gpu.submitTerrain({}, i != 0, draws);
    }
    for (auto &v : vertices) {
        v.rgba = 0xff224466;
    }
    gpu.loadActors(vertices, indices);
    CHECK(rgb(30) == 0x123456);
    reused = gpu.terrainStats().reusedCommands;
    gpu.submitTerrain({}, true, draws);
    CHECK(rgb(30) == 0x224466 && gpu.terrainStats().reusedCommands == reused);
    // A retained actor image is valid only while its source material is
    // unchanged. Rotate through all three slots between palette writes.
    for (auto &v : vertices) {
        v.rgba = 0xffffffff;
        v.texture = 4u << 26;
    }
    std::uint16_t palette[] = {0, 31, 31 << 5};
    std::uint8_t pixel = 1;
    gpu.writePalette(0, std::as_bytes(std::span(palette)));
    gpu.writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
    gpu.loadActors(vertices, indices);
    auto previous = gpu.terrainStats().reusedActors;
    for (int i = 0; i < 9; ++i) {
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(30) == 0xff);
    }
    CHECK(gpu.terrainStats().reusedActors == previous + 6);
    palette[1] = 31 << 10;
    gpu.writePalette(0, std::as_bytes(std::span(palette)));
    for (int i = 0; i < 6; ++i) {
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(30) == 0xff0000);
    }
    pixel = 2;
    gpu.writeTexture(0, std::as_bytes(std::span(&pixel, 1)));
    for (int i = 0; i < 6; ++i) {
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(30) == 0xff00);
    }
    // An unaligned write crosses two pages. Two other writes extend a
    // third range in reverse order. Preserve the untouched actor texel.
    auto transfers = gpu.terrainStats();
    constexpr std::array marker{std::byte{0x5a}, std::byte{0xa5}};
    auto edits = [&] {
        gpu.writeTexture(2 * g3::tilePageSize - 1, marker);
        gpu.writeTexture(5 * g3::tilePageSize + 13, marker);
        gpu.writeTexture(5 * g3::tilePageSize + 5, marker);
    };
    for (int i = 0; i < 2; ++i) {
        edits();
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(30) == 0xff00);
        CHECK(gpu.terrainStats().vramUploadBytes - transfers.vramUploadBytes == 8 + 12);
        CHECK(gpu.terrainStats().vramPageBytes - transfers.vramPageBytes == 3 * g3::tilePageSize);
    }
    // A 16-pixel camera step crosses a cell. Animate the coin atlas entry
    // using only the camera uniform, without uploading another map.
    t.cells[1][2] = 3;
    t.panels[3][0] = 14;
    t.characters[0x16000 + 128] = 1;
    gpu.loadTerrain(t);
    gpu.loadTerrain(t); // A repeat load cannot cancel a pending build.
    gpu.submitTerrain({32, 16, 0, 0}, true);
    CHECK(rgb(0) == 0 && gpu.terrainStats().atlasBuilds == 2);
    gpu.submitTerrain({32, 16, 8, 2}, true);
    CHECK(rgb(0) == 251);
    for (int i = 0; i < 7; i++) {
        gpu.submitTerrain({unsigned(i), 0, 0, 0});
    }
    expectError<std::logic_error>([&] { gpu.pixels(); });
    // Reload while uncaptured camera work is queued. The palette and
    // animation map change, while the resident mesh buffer stays valid.
    auto reload = gpu.terrainStats();
    t.palette[8192 + 1] = 31 << 5;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true, draws);
    CHECK(rgb(0) == (251 << 8) && rgb(30) == 0xff00);
    CHECK(gpu.terrainStats().vramUploadBytes - reload.vramUploadBytes == 4);
    // Change opposite ends of a graphics page and a scroll word
    // behind the map, alongside a visible palette replacement.
    reload = gpu.terrainStats();
    t.palette[8192 + 1] = 31;
    t.characters[0] = t.characters[g3::tilePageSize - 1] = 1;
    t.layers[1].rows[511].velocity = 1;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 251);
    CHECK(gpu.terrainStats().vramUploadBytes - reload.vramUploadBytes == 4 * 4);
    CHECK(gpu.terrainStats().vramPageBytes - reload.vramPageBytes == 3 * g3::tilePageSize);
    // Two loads before submission must retain the first change
    // when the second touches another row on the same page.
    t.characters[0] = 0;
    t.characters[64 + 63] = 0;
    gpu.loadTerrain(t);
    t.characters[g3::tilePageSize - 1] = 0;
    t.layers[1].rows[511].velocity = 0;
    gpu.loadTerrain(t);
    gpu.submitTerrain({16, 16}, true);
    CHECK(rgb(0) == 0);
    t.characters[64 + 63] = 1;

    auto display = std::make_unique<g3::Display>();
    // Rotate every slot between dual LCD storage and the smaller
    // retained terrain plane. The first native frame must be complete.
    for (int i = 0; i < 6; ++i) {
        gpu.submitScreens({}, *display, true);
        CHECK(rgb(0) == 0xffffff && gpu.secondaryPixels().size() == 512 * 384 * 4);
        expectError<std::logic_error>([&] { gpu.submitTerrain({}); });
        gpu.loadTerrain(t);
        gpu.submitTerrain({16, 16, 0, 0}, true, {}, none);
        CHECK(rgb(0) == 251);
    }
    // The same rigid triangle spans 4 pixels front-on and 12 after a
    // quarter turn. Local +Z normals rotate away from the light. Check
    // the far tile as well as the original tile across all three slots.
    for (auto &v : vertices) {
        v.texture = 0;
    }
    vertices[1].position[2] = 12;
    gpu.loadActors(vertices, indices);
    draws[0].anchor[0] = 0;
    for (int i = 0; i < 8; ++i) {
        bool side = i % 2;
        draws[0].turn = side ? std::array<std::int16_t, 2>{0, 4096} : std::array<std::int16_t, 2>{4096, 0};
        gpu.submitTerrain({}, true, draws);
        CHECK(rgb(0) == (side ? 0x848484u : 0xffffffu));
        CHECK((rgb(17) == 0x848484u) == side);
    }
    // A positive Z quarter turn sends the +X edge up the screen.
    // Preserve vertex color and restore the old edge on all slots.
    auto flat = draws[0];
    flat.anchor = {16, 16, 1, 0.5f};
    flat.rotateZ = true;
    for (int i = 0; i < 8; ++i) {
        flat.turn = i % 2 ? std::array<std::int16_t, 2>{0, 4096} : std::array<std::int16_t, 2>{4096, 0};
        gpu.submitTerrain({}, true, std::span(&flat, 1));
        CHECK((rgb(512 * 28 + 33) == 0xffffffu) == bool(i % 2));
        CHECK((rgb(512 * 34 + 33) == 0xffffffu) != bool(i % 2));
    }
    // At a quarter turn in depth the screen X coordinate comes from
    // local Z. Pitch still controls Y, including the tip two tiles away.
    flat.yaw = true;
    flat.anchor[2] = 0.f;
    flat.turn = {2896, 2896};
    for (int i = 0; i < 8; ++i) {
        flat.scaleY = i % 2 ? 1.f : -1.f;
        auto bytes = gpu.terrainStats().actorUploadBytes;
        gpu.submitTerrain({}, true, std::span(&flat, 1));
        if (i >= 3) {
            // A different scale only touches the scale and depth block.
            CHECK(gpu.terrainStats().actorUploadBytes - bytes == 12);
        }
        CHECK((rgb(512 * 29 + 48) == 0xffffffu) == bool(i % 2));
        CHECK((rgb(512 * 29 + 15) == 0xffffffu) != bool(i % 2));
    }
    // Last texel of a 16x32 OBJ, including a palette change on an
    // otherwise identical draw and index zero over a moving camera.
    for (auto &v : vertices) {
        v.texture = (1u << 20) | (2u << 23) | (4u << 26);
        v.paletteMode = 0x8000;
        v.s = 15.5f;
        v.t = 31.5f;
    }
    vertices[1].position[2] = 0;
    draws[0].turn = {};
    gpu.loadActors(vertices, indices);
    g3::Word expanded[512]{};
    expanded[0] = 0xffffffff;
    expanded[255] = 0xff4182fb;
    expanded[511] = 0xfffb8241;
    gpu.writePalette(0, std::as_bytes(std::span(expanded)));
    pixel = 255;
    gpu.writeTexture(511, std::as_bytes(std::span(&pixel, 1)));
    for (int i = 0; i < 12; ++i) {
        draws[0].paletteShift = i < 6 ? 0 : 64;
        gpu.submitTerrain({unsigned(i), 0}, true, draws);
        CHECK(rgb(0) == (i < 6 ? 0x4182fbu : 0xfb8241u));
    }
    pixel = 0;
    draws[0].paletteShift = 0;
    gpu.writeTexture(511, std::as_bytes(std::span(&pixel, 1)));
    gpu.submitTerrain({16, 16}, true, draws);
    CHECK(rgb(0) == 251);

    // One local index triplet, two poses more than 65,535 vertices
    // apart. Changing only the pose must invalidate a retained image.
    constexpr unsigned gap = 65536;
    std::vector<g3::Vertex> bank(gap + 3);
    for (unsigned j = 0; j < 3; ++j) {
        bank[j] = bank[gap + j] = {vertices[j].position, 0, 0, 0xff123456, 0, 0};
        bank[gap + j].rgba = 0xff224466;
    }
    g3::ActorPose poses[] = {{0, 3, 0}, {0, 3, gap}};
    gpu.loadActors(bank, indices, poses);
    g3::Actor shared[] = {{0, 3, {0, 0, 1, 0.5f}}};
    for (unsigned i = 0; i < 12; ++i) {
        shared[0].pose = i & 1;
        auto bytes = gpu.terrainStats().actorUploadBytes;
        gpu.submitTerrain({}, true, shared);
        if (i >= 3) {
            // Same local indices and instance, different base vertex.
            CHECK(gpu.terrainStats().actorUploadBytes - bytes == 4);
        }
        CHECK(rgb(0) == (i & 1 ? 0x224466u : 0x123456u));
    }
    shared[0].pose = 2;
    expectError<std::invalid_argument>([&] { gpu.submitTerrain({}, true, shared); });
    poses[1].baseVertex++;
    expectError<std::invalid_argument>([&] { gpu.loadActors(bank, indices, poses); });
}

// Isolate the opposite two directions from the World 1-1 route.
// Start at the contact surface in each room with its own cartridge tiles.
static void pipeContacts(const Cartridge &rom) {
    constexpr int unit = Body::unit;
    Level ceiling(rom, {1, 5, 1});
    Stage jump(ceiling);
    jump.player = {3248 * unit, 608 * unit};
    jump.step({0, false, false, -1});
    CHECK(jump.pipe() == Pipe::Down && jump.pipeEdge() == 592);
    for (int i = 0; i < 300 && jump.pipe() != Pipe::None; ++i) {
        jump.step({});
    }
    CHECK(jump.transfers == 1 && &jump.room() == ceiling.destination(2, 2));
    Level side(rom, {5, 6, 1}, 2);
    Stage left(side);
    for (int i = 0; i < 60 && left.pipe() != Pipe::None; ++i) {
        left.step({});
    }
    CHECK(left.pipe() == Pipe::None && !left.transfers);
    left.player = {3320 * unit, 256 * unit, 0, 0, true};
    for (int i = 0; i < 9; ++i) {
        left.step({-1});
        CHECK(left.pipe() == Pipe::None);
    }
    left.step({-1});
    CHECK(left.pipe() == Pipe::Right && left.pipeEdge() == 3312);
    for (int i = 0; i < 300 && left.pipe() != Pipe::None; ++i) {
        left.step({});
    }
    CHECK(left.transfers == 1 && &left.room() == side.destination(1, 3));
}

static std::uint32_t spriteHash(std::span<const std::byte> pixels, unsigned x, unsigned y, unsigned width) {
    std::uint32_t h = 2166136261u;
    for (unsigned row = y; row < y + 32; ++row) {
        for (unsigned col = x; col < x + width; ++col) {
            for (unsigned c = 0; c < 3; ++c) {
                h = (h ^ std::uint32_t(pixels[(row * 256 + col) * 4 + c])) * 16777619u;
            }
        }
    }
    return h;
}

// DS OBJ samples from World 1-1 on the damage route, ticks 1010 and 1090.
// Check the full 16x32 RGB rectangles with transparent pixels over black.
static void koopaPixels(Stage &s, Models &models, g3::Vulkan &gpu) {
    constexpr int u = Body::unit;
    s.player.x = 600 * u;
    s.koopas = {{{136 * u, 176 * u}, false, -1, Koopa::Phase::Walk, 51},
                {{192 * u, 112 * u}, true, 1, Koopa::Phase::Walk, 15}};
    gpu.loadTerrain(*std::make_unique<g3::Terrain>());
    gpu.submitTerrain({}, true, models.draw(s, {}));
    auto pixels = gpu.pixels();
    CHECK(spriteHash(pixels, 125, 144, 16) == 0xb30b3146u && spriteHash(pixels, 187, 80, 16) == 0x180b5e7fu);
}

// World 1-4, tick 485. The wings, feet and body are separate DS
// objects. Check the combined image and its mirror over black.
static void wingPixels(const Cartridge &rom) {
    constexpr int u = Body::unit;
    Level level(rom, {1, 4, 1});
    Stage s(level);
    g3::Vulkan gpu;
    Models models(rom, gpu, level);
    s.player.x = 600 * u;
    s.koopas = {{{80 * u, 100 * u}, false, -1, Koopa::Phase::Hop, 47},
                {{176 * u, 100 * u}, false, 1, Koopa::Phase::Hop, 47}};
    gpu.loadTerrain(*std::make_unique<g3::Terrain>());
    gpu.submitTerrain({}, true, models.draw(s, {}));
    auto pixels = gpu.pixels();
    CHECK(spriteHash(pixels, 64, 69, 32) == 0xade4175bu && spriteHash(pixels, 160, 69, 32) == 0x4ab80bbbu);
}

static void mushroomPixels(const Cartridge &rom) {
    Level level(rom, {1, 3, 1});
    Stage stage(level);
    g3::Vulkan gpu;
    Models models(rom, gpu, level);
    auto actors = models.draw(stage, stage.camera());
    auto found = std::ranges::find_if(actors, [](const auto &actor) { return actor.curved; });
    CHECK(found != actors.end());
    auto draw = *found;
    draw.anchor = {128, 164, 1, 0.68f};
    draw.turn = {4096, 0};
    draw.scaleY = 100;
    gpu.loadTerrain(*std::make_unique<g3::Terrain>());
    gpu.submitTerrain({}, true, {&draw, 1});
    auto pixels = gpu.pixels();
    // CurveBand clamps the last column after the first 32 texels.
    // Repeating the texture casts a dark stripe every 32 pixels.
    auto row = [&](int y) { return pixels.data() + (256 * y + 112) * 4; };
    CHECK(std::to_integer<unsigned>(row(100)[16 * 4]) > 100);
    for (int y = 101; y < 163; ++y) {
        CHECK(std::memcmp(row(100), row(y), 32 * 4) == 0);
    }
}

static void pipeRoute(const Cartridge &rom) {
    expectError<std::runtime_error>([&] { Level missing(rom, {1, 1, 1}, 255); });
    Level level(rom, {1, 1, 1});
    auto &surface = level.start();
    auto *cave = level.destination(3, 0);
    CHECK(level.size() == 2 && cave && level.destination(1, 5) == &surface);
    auto originalSurface = std::make_unique<g3::Terrain>(surface.terrain);
    auto originalCave = std::make_unique<g3::Terrain>(cave->terrain);
    Stage s(level);
    g3::Vulkan gpu;
    Models models(rom, gpu, level);
    auto *room = &surface;
    gpu.loadTerrain(room->terrain);
    for (unsigned tick = 0; tick < Controls::pipeTicks; ++tick) {
        auto previous = s.pipe();
        s.step(Controls::pipeRoute(tick));
        if (room != &s.room()) {
            room = &s.room();
            gpu.loadTerrain(room->terrain);
        }
        for (auto p : s.dirty) {
            gpu.updateCell(p.x, p.y, room->terrain.cells[p.y][p.x]);
        }
        s.dirty.clear();
        if (tick == 1552) {
            CHECK(s.items.size() == 2 && s.items[0].pending && s.items[1].pending);
            CHECK(!room->terrain.cells[10][7] && !room->terrain.cells[10][8]);
            CHECK(!room->terrain.cells[9][7] && !room->terrain.cells[9][8]);
        }
        if (previous == s.pipe() && tick != 1305 && tick != 1395 && tick != 1807) {
            continue;
        }
        auto view = s.camera();
        auto actors = models.draw(s, view);
        if (view.wipePhase() == g3::Camera::blackPhase) {
            CHECK(actors.empty() && (tick == 1370 || tick == 1783));
            gpu.submitTerrain(view, true, actors);
            auto data = gpu.pixels();
            CHECK(data.size() == 4 * 256 * 192);
            for (unsigned i = 0; i < data.size(); i += 4) {
                CHECK(!int(data[i]) && !int(data[i + 1]) && !int(data[i + 2]) && int(data[i + 3]) == 255);
            }
            continue;
        }
        CHECK(!actors.empty() && s.form == Form::Super);
        auto clip = actors[0].clip;
        if (s.pipe() == Pipe::Down) {
            CHECK(s.transfers == 1 && room == cave && view.x == 0 && view.y == 48);
            CHECK(clip.top == 32 && s.coins == 16);
        } else if (s.pipe() == Pipe::Left) {
            CHECK(room == cave && clip.right == 192 && s.coins == 26);
        } else if (s.pipe() == Pipe::Up) {
            CHECK(room == &surface && clip.bottom == 144);
        } else {
            CHECK(s.pipe() == Pipe::None && clip == g3::Actor::Clip{});
        }
        gpu.submitTerrain(view, true, actors);
        CHECK(!gpu.pixels().empty());
    }
    CHECK(s.transfers == 2 && s.pipe() == Pipe::None && &s.room() == &surface && s.starCoinMask == 1);
    CHECK(s.coins == 26 && s.deaths == 0 && s.stomps == 2 && s.form == Form::Super);
    CHECK(s.player.column() == 3336 && s.player.row() == 451);
    CHECK(surface.terrain.cells[26][22] == 0x18 && surface.terrain.cells[27][29] == 0);
    CHECK(cave->terrain.cells[10][7] == 0 && cave->terrain.cells[9][12] == 0);
    CHECK(gpu.terrainStats().atlasBuilds == 3);
    CHECK(surface.goal && surface.goal->x == 4032 && surface.goal->y == 448 && !surface.goal->secret);
    CHECK(!cave->goal);
    for (unsigned tick = Controls::pipeTicks; tick < Controls::finishTicks; ++tick) {
        auto phase = s.goal.phase;
        s.step(Controls::finishRoute(tick));
        for (auto p : s.dirty) {
            gpu.updateCell(p.x, p.y, room->terrain.cells[p.y][p.x]);
        }
        s.dirty.clear();
        if (phase != s.goal.phase) {
            auto view = s.camera();
            auto actors = models.draw(s, view);
            CHECK(actors.size() >= 2 && actors[0].clip == g3::Actor::Clip{});
            gpu.submitTerrain(view, true, actors);
            CHECK(!gpu.pixels().empty());
        }
    }
    CHECK(s.cleared() && s.goal.oneUp && s.coins == 29 && s.deaths == 0);
    auto restart = [&] {
        s.restart();
        CHECK(!s.cleared() && s.goal.phase == Finish::Playing && !s.extraLives && !s.goal.oneUp);
        CHECK(!s.starCoinMask && s.starCoins.size() == 2 && s.pound.phase == GroundPound::Phase::None);
        CHECK(&s.room() == &surface && s.transfers == 0 && !s.coins && s.form == Form::Small);
        CHECK(s.player.column() == 88 && s.player.row() == 480);
        CHECK(std::memcmp(originalSurface.get(), &surface.terrain, sizeof(g3::Terrain)) == 0);
        CHECK(std::memcmp(originalCave.get(), &cave->terrain, sizeof(g3::Terrain)) == 0);
    };
    restart();
    // Home must also undo both rooms when pressed underground.
    for (unsigned tick = 0; tick < 1602; ++tick) {
        s.step(Controls::pipeRoute(tick));
    }
    CHECK(&s.room() == cave && s.coins == 22);
    restart();
    // Replay the detour. Verify that rotating a coin alone invalidates
    // retained actor images and that the transform is reversible.
    gpu.loadTerrain(surface.terrain);
    bool checkedTurn = false;
    for (unsigned tick = 0; tick < Controls::starTicks; ++tick) {
        auto phase = s.pound.phase;
        auto collected = s.starCoinMask;
        s.step(Controls::starRoute(tick));
        if (room != &s.room()) {
            room = &s.room();
            gpu.loadTerrain(room->terrain);
        }
        for (auto p : s.dirty) {
            gpu.updateCell(p.x, p.y, room->terrain.cells[p.y][p.x]);
        }
        s.dirty.clear();
        if (phase == s.pound.phase && collected == s.starCoinMask) {
            continue;
        }
        auto view = s.camera();
        auto actors = models.draw(s, view);
        gpu.submitTerrain(view, true, actors);
        CHECK(!gpu.pixels().empty());
        if (collected != s.starCoinMask && !checkedTurn) {
            auto coin =
                std::find_if(actors.begin(), actors.end(), [](const g3::Actor &a) { return a.turn[0] || a.turn[1]; });
            CHECK(coin != actors.end());
            auto draw = *coin;
            auto render = [&](std::int16_t c, std::int16_t sn) {
                draw.turn = {c, sn};
                gpu.submitTerrain(view, true, {&draw, 1});
                auto pixels = gpu.pixels();
                return std::vector<std::byte>(pixels.begin(), pixels.end());
            };
            auto front = render(4096, 0);
            CHECK(front != render(0, 4096));
            CHECK(front == render(4096, 0));
            checkedTurn = true;
        }
    }
    CHECK(checkedTurn && s.cleared() && s.starCoinMask == 7 && s.deaths == 0);
    restart();
}

// Optional integration test with a cartridge. Validate every retained
// pixel, including ticks skipped by the interactive path. Readbacks and
// the second Vulkan device belong only to this test.
static void verifyTiles(const char *path, std::string_view mode, unsigned scale, bool compact) {
    bool stars = mode == "--verify-castle-stars";
    bool desertStarsMode = mode == "--verify-desert-stars";
    bool desert = mode == "--verify-desert" || desertStarsMode;
    bool dunes = mode == "--verify-dunes";
    bool cloudStarsMode = mode == "--verify-cloud-stars";
    bool cloud = mode == "--verify-cloud" || cloudStarsMode;
    bool cloudRun = mode == "--verify-cloud-run";
    bool rectangles = mode == "--verify-rectangles" || mode == "--verify-rectangles-run";
    bool caps = mode == "--verify-caps" || mode == "--verify-caps-run";
    bool manorSecretMode = mode == "--verify-manor-secret";
    bool manorStarsMode = mode == "--verify-manor-stars";
    bool manor = manorStarsMode || manorSecretMode || mode == "--verify-manor" || mode == "--verify-manor-run";
    bool sandStarsMode = mode == "--verify-sand-stars";
    bool sandSpin = mode == "--verify-sand-spin" || sandStarsMode;
    bool swingStarsMode = mode == "--verify-swing-stars";
    bool swingPath = mode == "--verify-swing-path" || swingStarsMode;
    bool swampSecretMode = mode == "--verify-swamp-secret";
    bool swampRide = swampSecretMode || mode == "--verify-swamp-ride";
    bool cloudClimb = mode == "--verify-cloud-climb";
    bool eelCrossing = mode == "--verify-eel-crossing";
    bool batterySecret = mode == "--verify-bomb-battery-secret";
    bool megaBatteryMode = mode == "--verify-mega-battery";
    bool miniBatteryMode = megaBatteryMode || mode == "--verify-mini-battery";
    bool bombBattery = batterySecret || miniBatteryMode || mode == "--verify-bomb-battery";
    bool thunderCastle = mode == "--verify-thunder-castle";
    bool swingCastle = mode == "--verify-swing-castle";
    bool frameTower = mode == "--verify-frame-tower";
    bool ghostStarsMode = mode == "--verify-ghost-stars";
    bool tinyHaunt = mode == "--verify-mini-haunt" || ghostStarsMode;
    bool ghostSwitchMode = mode == "--verify-ghost-switch";
    bool ghostLoop = mode == "--verify-ghost-return" || ghostSwitchMode;
    bool turntableHouse = ghostLoop || tinyHaunt || mode == "--verify-turntable-house";
    bool fingerSecret = mode == "--verify-finger-house-secret";
    bool dipRoom = mode == "--verify-finger-dip";
    bool fingerStarsMode = mode == "--verify-finger-stars";
    bool fingerHouse = fingerStarsMode || dipRoom || fingerSecret || mode == "--verify-finger-house";
    bool skyPipes = mode == "--verify-sky-pipes";
    bool waveRide = mode == "--verify-wave-ride";
    bool steerAll = mode == "--verify-steer-stars";
    bool steer = steerAll || mode == "--verify-steer";
    bool cloudBonus = mode == "--verify-cloud-rails-bonus";
    bool cloudRails = cloudBonus || mode == "--verify-cloud-rails";
    bool skyRails = mode == "--verify-sky-rails";
    bool stoneTower = mode == "--verify-stone-tower";
    bool tinySky = mode == "--verify-mini-sky";
    bool bonusSky = mode == "--verify-sky-bonus";
    bool skySpin = tinySky || bonusSky || mode == "--verify-sky-spin";
    bool skySecret = mode == "--verify-sky-vine-secret";
    bool skyVine = skySecret || mode == "--verify-sky-vine";
    bool vineWheels = mode == "--verify-vine-wheels";
    bool deepSwamp = mode == "--verify-deep-swamp";
    bool bombPassageMode = mode == "--verify-bomb-passage";
    bool bombStarsMode = mode == "--verify-bomb-stars";
    bool bombBridges = bombStarsMode || bombPassageMode || mode == "--verify-bomb-bridges";
    bool wigglerTrail = mode == "--verify-wiggler-trail";
    bool brickRun = mode == "--verify-brick-run";
    bool vineRoom = mode == "--verify-pulse-caps-stars";
    bool pulseCaps = mode == "--verify-pulse-caps";
    bool iceShellMode = mode == "--verify-ice-shell";
    bool iceFields = iceShellMode || mode == "--verify-ice-fields";
    bool riverSecret = mode == "--verify-spin-river-secret";
    bool spinRiver = riverSecret || mode == "--verify-spin-river";
    bool sharkShellMode = mode == "--verify-shark-shell";
    bool sharks = sharkShellMode || mode == "--verify-sharks";
    bool miniStridersMode = mode == "--verify-mini-striders";
    bool striders = miniStridersMode || mode == "--verify-striders";
    bool jumpingFish = mode == "--verify-jumping-fish";
    bool pipeAll = mode == "--verify-pipe-stars";
    bool pipeMaze = pipeAll || mode == "--verify-pipe-maze";
    bool spareWarp = mode == "--verify-warp-6";
    bool warp = mode == "--verify-warp" || spareWarp;
    bool rescueRun = mode == "--verify-rescue-run";
    bool castleSteps = mode == "--verify-castle-stairs";
    bool rescue = castleSteps || rescueRun || mode == "--verify-rescue";
    bool maze = rescue || mode == "--verify-maze";
    bool burner = mode == "--verify-burner";
    bool mirror = maze || burner || mode == "--verify-mirror";
    bool snake = rescueRun || mode == "--verify-snake" || mode == "--verify-snake-run";
    bool miniEruptionMode = mode == "--verify-mini-eruption";
    bool eruption = miniEruptionMode || mode == "--verify-eruption" || mode == "--verify-eruption-run";
    bool brigade = mode == "--verify-brigade" || mode == "--verify-brigade-run";
    bool volcano = mode == "--verify-volcano" || mode == "--verify-volcano-run";
    bool toss = mode == "--verify-balance-toss";
    bool balance = toss || mode == "--verify-balance" || mode == "--verify-balance-run";
    bool dryAll = mode == "--verify-dry-stars";
    bool dryCastle = dryAll || mode == "--verify-dry-castle" || mode == "--verify-dry-castle-run";
    bool miniScuttleMode = mode == "--verify-mini-scuttle";
    bool scuttle = miniScuttleMode || mode == "--verify-scuttle" || mode == "--verify-scuttle-run";
    bool morayAll = mode == "--verify-moray-stars";
    bool moray = morayAll || mode == "--verify-moray" || mode == "--verify-moray-run";
    bool crusherAll = mode == "--verify-crusher-stars";
    bool crusher = crusherAll || mode == "--verify-crusher-tower" || mode == "--verify-crusher-tower-run";
    bool miniGlideMode = mode == "--verify-mini-glide";
    bool miniCisternMode = mode == "--verify-mini-cistern";
    bool cisternStarsMode = mode == "--verify-cistern-stars";
    bool cistern = miniCisternMode || cisternStarsMode || mode == "--verify-cistern" || mode == "--verify-cistern-run";
    bool allStars = mode == "--verify-graveyard-stars" || mode == "--verify-graveyard-stars-run";
    bool graveyard = allStars || mode == "--verify-graveyard" || mode == "--verify-graveyard-run";
    bool tank = mode == "--verify-tank-castle" || mode == "--verify-tank-castle-run";
    bool spinCliffs = mode == "--verify-spin-cliffs" || mode == "--verify-spin-cliffs-run";
    bool whirlpool = mode == "--verify-whirlpool" || mode == "--verify-whirlpool-run";
    bool lavaTower = mode == "--verify-lava-tower" || mode == "--verify-lava-tower-run";
    bool firebars = mode == "--verify-firebars" || mode == "--verify-firebars-run";
    bool forest = mode == "--verify-forest" || mode == "--verify-forest-run";
    bool tower6 = mode == "--verify-tower6" || mode == "--verify-tower6-run";
    bool tideCloudsMode = mode == "--verify-tide-clouds";
    bool tide = tideCloudsMode || mode == "--verify-tide" || mode == "--verify-tide-run";
    bool miniCliffMode = mode == "--verify-mini-cliff";
    bool cliffHangMode = mode == "--verify-cliff-hang";
    bool cliff = miniCliffMode || cliffHangMode || mode == "--verify-cliff" || mode == "--verify-cliff-run";
    bool petey = mode == "--verify-petey" || mode == "--verify-petey-run";
    bool iceGate = mode == "--verify-ice-gate";
    bool shaft = mode == "--verify-shaft";
    bool tower5 = mode == "--verify-tower5" || mode == "--verify-tower5-run";
    bool glide = miniGlideMode || snake || eruption || brigade || volcano || balance || dryCastle || scuttle || moray || crusher ||
                 cistern || graveyard || tank || spinCliffs || whirlpool || lavaTower || firebars || forest || tower6 ||
                 tide || cliff || petey || caps || manor || tower5 || mode == "--verify-glide" ||
                 mode == "--verify-glide-run";
    bool frostSecretMode = mode == "--verify-frost-secret";
    bool frost = frostSecretMode || glide || mode == "--verify-frost" || mode == "--verify-frost-run";
    bool snow = frost || mode == "--verify-snow" || mode == "--verify-snow-run";
    bool skipper = snow || mode == "--verify-skipper" || mode == "--verify-skipper-run";
    bool castleGate = skipper || mode == "--verify-castle-gate" || mode == "--verify-castle-gate-run";
    bool whomps = castleGate || mode == "--verify-whomps" || mode == "--verify-whomps-run";
    bool skewers = whomps || mode == "--verify-skewers" || mode == "--verify-skewers-run";
    bool shortcut = mode == "--verify-shortcut" || mode == "--verify-shortcut-run";
    bool haunt = skewers || shortcut || mode == "--verify-haunt" || mode == "--verify-haunt-run";
    bool stairwell = haunt || mode == "--verify-stairwell" || mode == "--verify-stairwell-run";
    bool gallery = stairwell || mode == "--verify-gallery" || mode == "--verify-gallery-run";
    bool bounds = gallery || mode == "--verify-bounds" || mode == "--verify-bounds-run";
    bool pumpkin = gallery || mode == "--verify-pumpkin" || mode == "--verify-pumpkin-run";
    bool parlor = pumpkin || mode == "--verify-parlor" || mode == "--verify-parlor-run";
    bool stairs = parlor || mode == "--verify-stairs" || mode == "--verify-stairs-run";
    bool foyer = stairs || mode == "--verify-foyer" || mode == "--verify-foyer-run";
    bool lagoonStarsMode = mode == "--verify-lagoon-stars";
    bool lagoon = lagoonStarsMode || foyer || mode == "--verify-lagoon" || mode == "--verify-lagoon-run";
    bool surge = lagoon || mode == "--verify-surge" || mode == "--verify-surge-run";
    bool coral = surge || mode == "--verify-coral" || mode == "--verify-coral-run";
    bool reef = coral || mode == "--verify-reef" || mode == "--verify-reef-run";
    bool towerAll = mode == "--verify-tower3-stars";
    bool tower3 = towerAll || mode == "--verify-tower3" || mode == "--verify-tower3-run";
    // Exercise the sparse clear path through the boss fight as well
    // as the earlier courses. The loft and gallery routes use box clears.
    bool retainedRects = (!bounds && (reef || tower3)) || mode == "--verify-retained-rectangles" ||
                         mode == "--verify-retained-rectangles-run";
    bool loft = mode == "--verify-loft" || mode == "--verify-loft-run";
    bool doorway = mode == "--verify-doorway" || mode == "--verify-doorway-run";
    bool dodge = mode == "--verify-dodge" || mode == "--verify-dodge-run";
    bool fenceRun =
        rescueRun || mode == "--verify-snake-run" || mode == "--verify-eruption-run" ||
        mode == "--verify-brigade-run" || mode == "--verify-volcano-run" || mode == "--verify-balance-run" ||
        mode == "--verify-dry-castle-run" || mode == "--verify-scuttle-run" || mode == "--verify-moray-run" ||
        mode == "--verify-crusher-tower-run" || mode == "--verify-cistern-run" ||
        mode == "--verify-graveyard-stars-run" || mode == "--verify-graveyard-run" ||
        mode == "--verify-tank-castle-run" || mode == "--verify-spin-cliffs-run" || mode == "--verify-whirlpool-run" ||
        mode == "--verify-lava-tower-run" || mode == "--verify-firebars-run" || mode == "--verify-forest-run" ||
        mode == "--verify-tower6-run" || mode == "--verify-tide-run" || mode == "--verify-cliff-run" ||
        mode == "--verify-petey-run" || mode == "--verify-caps-run" || mode == "--verify-manor-run" ||
        mode == "--verify-tower5-run" || mode == "--verify-glide-run" || mode == "--verify-frost-run" ||
        mode == "--verify-snow-run" || mode == "--verify-skipper-run" || mode == "--verify-castle-gate-run" ||
        mode == "--verify-whomps-run" || mode == "--verify-skewers-run" || mode == "--verify-shortcut-run" ||
        mode == "--verify-haunt-run" || mode == "--verify-stairwell-run" || mode == "--verify-gallery-run" ||
        mode == "--verify-pumpkin-run" || mode == "--verify-parlor-run" || mode == "--verify-stairs-run" ||
        mode == "--verify-foyer-run" || mode == "--verify-lagoon-run" || mode == "--verify-surge-run" ||
        mode == "--verify-coral-run" || mode == "--verify-reef-run" || mode == "--verify-tower3-run" ||
        mode == "--verify-loft-run" || mode == "--verify-doorway-run" || mode == "--verify-fence-run" ||
        mode == "--verify-dodge-run" || mode == "--verify-retained-rectangles-run" || mode == "--verify-bounds-run";
    bool fence = tower3 || loft || doorway || dodge || fenceRun || mode == "--verify-fence" || retainedRects || bounds;
    bool skywaySecretMode = mode == "--verify-skyway-secret";
    bool skywayAll = mode == "--verify-skyway-stars";
    bool skyway = skywayAll || skywaySecretMode || mode == "--verify-skyway" || mode == "--verify-skyway-run";
    bool treetopsRun = fenceRun || mode == "--verify-treetops-run" || mode == "--verify-skyway-run";
    bool treetops = fence || skyway || treetopsRun || mode == "--verify-treetops";
    bool coastAll = mode == "--verify-coast-stars";
    bool coast = coastAll || mode == "--verify-coast" || mode == "--verify-coast-run";
    bool chomp = mode == "--verify-chomp";
    bool swimHit = chomp || mode == "--verify-swim-hit";
    bool jets = mode == "--verify-jets" || mode == "--verify-jets-run";
    bool shoal = mode == "--verify-shoal" || mode == "--verify-shoal-run";
    bool shore = coastAll || swimHit || mode == "--verify-coast" || mode == "--verify-jets" || mode == "--verify-shoal" ||
                 mode == "--verify-shore" || mode == "--verify-rectangles";
    bool shoreRun = mode == "--verify-coast-run" || mode == "--verify-jets-run" || mode == "--verify-shoal-run" ||
                    mode == "--verify-shore-run" || mode == "--verify-rectangles-run";
    bool firstVine = mode == "--verify-opening-vine";
    bool allSkyStars = mode == "--verify-sky-stars";
    bool allRidgeStars = mode == "--verify-ridge-stars";
    bool narrow = mode == "--verify-mini-pipe" || allRidgeStars;
    bool mini = mode == "--verify-mini-castle";
    bool mummy = mode == "--verify-mummy" || mode == "--verify-mummy-run";
    bool tomb = mode == "--verify-tomb" || mode == "--verify-tomb-run";
    bool barrage = mode == "--verify-barrage" || mode == "--verify-barrage-run";
    bool iron = mini || mode == "--verify-iron" || mode == "--verify-barrage" || mode == "--verify-tomb" ||
                mode == "--verify-mummy";
    bool ironRun = mode == "--verify-iron-run" || mode == "--verify-barrage-run" || mode == "--verify-tomb-run" ||
                   mode == "--verify-mummy-run";
    bool drift = mode == "--verify-drift";
    bool driftRun = mode == "--verify-drift-run";
    bool blocks = mode == "--verify-blocks";
    bool blocksRun = mode == "--verify-blocks-run";
    bool wheelBonusMode = mode == "--verify-wheel-bonus";
    bool boardThrowMode = mode == "--verify-board-throw";
    bool wheels = wheelBonusMode || boardThrowMode || mode == "--verify-wheels";
    bool wheelsRun = mode == "--verify-wheels-run";
    bool tinyOasis = mode == "--verify-mini-oasis";
    bool starsOasis = mode == "--verify-oasis-stars";
    bool oasis = starsOasis || tinyOasis || mode == "--verify-oasis";
    bool oasisRun = mode == "--verify-oasis-run";
    bool drainSecretMode = mode == "--verify-drain-secret";
    bool drain = mode == "--verify-drain";
    bool drainRun = mode == "--verify-drain-run";
    bool flood = mode == "--verify-flood";
    bool floodRun = mode == "--verify-flood-run";
    bool sewer = mode == "--verify-sewer";
    bool sewerRun = mode == "--verify-sewer-run";
    bool chute = mode == "--verify-chute" || sewer || flood || drain || drainSecretMode;
    bool chuteRun = mode == "--verify-chute-run" || sewerRun || floodRun || drainRun;
    bool clear = mode == "--verify-castle-clear";
    bool castleAll = mode == "--verify-castle-stars-clear";
    bool bridge = castleAll || mode == "--verify-bridge";
    bool hall = mode == "--verify-hall" || stars || bridge;
    bool shellPassageMode = mode == "--verify-shell-passage";
    bool towerPassageMode = shellPassageMode || mode == "--verify-tower-passage";
    bool walls = towerPassageMode || mode == "--verify-walls";
    bool reserve = mode == "--verify-reserve";
    bool fire = mode == "--verify-fire";
    bool isolated = firstVine || narrow || allSkyStars || thunderCastle || swingCastle || frameTower || turntableHouse || fingerHouse || skyPipes ||
                    waveRide || steer || cloudRails || skyRails || stoneTower || bombBattery || skySpin || skyVine ||
                    swingPath || cloudClimb || eelCrossing || vineWheels || deepSwamp || bombBridges || wigglerTrail ||
                    swampRide || sandSpin || brickRun || vineRoom || pulseCaps || iceFields || spinRiver || sharks ||
                    striders || jumpingFish || pipeMaze || warp || (mirror && !rescueRun) || iceGate || shaft || fire ||
                    reserve || (treetops && !treetopsRun) || hall || walls || desert || cloud || chute || oasis ||
                    wheels || blocks || drift || iron || shore;
    bool retained = (treetops && !bounds) || mode == "--verify-retained" || stars || bridge || clear || desert ||
                    dunes || cloud || cloudRun || chute || chuteRun || oasis || oasisRun || wheels || wheelsRun ||
                    blocks || blocksRun || drift || driftRun || iron || ironRun || ((shore || shoreRun) && !rectangles);
    bool castle = treetopsRun || mode == "--verify-retained" || mode == "--verify-castle" || clear || dunes ||
                  cloudRun || chuteRun || oasisRun || wheelsRun || blocksRun || driftRun || ironRun || shoreRun;
    bool sky = castle || mode == "--verify-sky";
    bool ridge = sky || mode == "--verify-ridge";
    bool duel = ridge || mode == "--verify-duel";
    bool spire = duel || mode == "--verify-spire";
    bool vault = spire || mode == "--verify-vault";
    bool ascent = vault || mode == "--verify-ascent";
    bool tower = ascent || mode == "--verify-tower";
    bool summit = tower || mode == "--verify-summit";
    bool caveBonus = mode == "--verify-relay-bonus";
    bool relayAll = caveBonus || mode == "--verify-relay-stars";
    bool relaySecretMode = relayAll || mode == "--verify-relay-secret";
    bool third = !isolated && !relaySecretMode && mode != "--verify-tiles";
    Cartridge cart(path);
    Level level(cart,
                {thunderCastle || fingerHouse || skyPipes || waveRide || steer || cloudRails || skyRails ||
                         stoneTower || bombBattery || skySpin || skyVine
                     ? 7u
                 : (mirror || snake || eruption || brigade || volcano || balance || dryCastle || scuttle || moray ||
                    crusher || cistern || graveyard) &&
                         !fenceRun
                     ? 8u
                 : (spareWarp || swingPath || sandSpin || tank || spinCliffs || whirlpool || lavaTower || firebars ||
                    forest || tower6 || tide || cliff) &&
                         !fenceRun
                     ? 6u
                 : brickRun || vineRoom || pulseCaps || iceFields || iceGate || shaft || (snow && !fenceRun)        ? 5u
                 : swingCastle                                                                                      ? 4u
                 : frameTower                                                                                       ? 4u
                 : turntableHouse                                                                                   ? 4u
                 : vineWheels || deepSwamp || bombBridges || wigglerTrail || eelCrossing || cloudClimb || swampRide ? 4u
                 : striders || jumpingFish || pipeMaze || shore || (treetops && !treetopsRun)                       ? 3u
                 : (spinRiver || desert || cloud || chute || oasis || wheels || blocks || drift || iron) ? 2u
                                                                                                         : 1u,
                 thunderCastle                            ? 11u
                 : swingCastle                            ? 10u
                 : frameTower                             ? 9u
                 : turntableHouse                         ? 8u
                 : fingerHouse                            ? 9u
                 : skyPipes                               ? 8u
                 : waveRide                               ? 3u
                 : steer                                  ? 2u
                 : cloudRails                             ? 1u
                 : skyRails                               ? 7u
                 : stoneTower                             ? 10u
                 : swingPath                              ? 8u
                 : cloudClimb                             ? 2u
                 : eelCrossing                            ? 3u
                 : vineWheels                             ? 7u
                 : deepSwamp || skyVine                   ? 6u
                 : bombBridges || bombBattery             ? 5u
                 : wigglerTrail || skySpin                ? 4u
                 : sandSpin || brickRun                   ? 7u
                 : vineRoom                               ? 5u
                 : pulseCaps                              ? 5u
                 : iceFields                              ? 6u
                 : spinRiver                              ? 7u
                 : sharks                                 ? 6u
                 : striders                               ? 4u
                 : jumpingFish                            ? 6u
                 : pipeMaze                               ? 5u
                 : spareWarp                              ? 12u
                 : warp                                   ? 9u
                 : mirror && !rescueRun                   ? 12u
                 : snake && !fenceRun                     ? 10u
                 : eruption && !fenceRun                  ? 8u
                 : brigade && !fenceRun                   ? 7u
                 : volcano && !fenceRun                   ? 6u
                 : balance && !fenceRun                   ? 5u
                 : dryCastle && !fenceRun                 ? 11u
                 : scuttle && !fenceRun                   ? 4u
                 : moray && !fenceRun                     ? 3u
                 : crusher && !fenceRun                   ? 9u
                 : cistern && !fenceRun                   ? 2u
                 : graveyard && !fenceRun                 ? 1u
                 : tank && !fenceRun                      ? 11u
                 : spinCliffs && !fenceRun                ? 6u
                 : whirlpool && !fenceRun                 ? 5u
                 : lavaTower && !fenceRun                 ? 10u
                 : firebars && !fenceRun                  ? 4u
                 : forest && !fenceRun                    ? 3u
                 : tower6 && !fenceRun                    ? 9u
                 : tide && !fenceRun                      ? 2u
                 : cliff && !fenceRun                     ? 1u
                 : iceGate || (petey && !fenceRun)        ? 10u
                 : shaft || (manor && !fenceRun)          ? 8u
                 : caps && !fenceRun                      ? 4u
                 : tower5 && !fenceRun                    ? 9u
                 : glide && !fenceRun                     ? 3u
                 : frost && !fenceRun                     ? 2u
                 : snow && !fenceRun                      ? 1u
                 : skewers && !fenceRun                   ? 9u
                 : foyer && !fenceRun                     ? 7u
                 : reef && !fenceRun                      ? 3u
                 : iron                                   ? 9u
                 : hall || wheels || (fence && !fenceRun) ? 8u
                 : walls                                  ? 7u
                 : drift                                  ? 6u
                 : blocks || allSkyStars                  ? 5u
                 : oasis || narrow                        ? 4u
                 : chute                                  ? 3u
                 : cloud || (treetops && !treetopsRun)    ? 2u
                                                          : 1u,
                 shaft ? 2u : 1u});
    if (!isolated) {
        level.preloadNext(cart, rescueRun     ? 48
                                : snake       ? 47
                                : eruption    ? 46
                                : brigade     ? 45
                                : volcano     ? 44
                                : balance     ? 43
                                : dryCastle   ? 42
                                : scuttle     ? 41
                                : moray       ? 40
                                : crusher     ? 39
                                : cistern     ? 38
                                : graveyard   ? 37
                                : tank        ? 36
                                : spinCliffs  ? 35
                                : whirlpool   ? 34
                                : lavaTower   ? 33
                                : firebars    ? 32
                                : forest      ? 31
                                : tower6      ? 30
                                : tide        ? 29
                                : cliff       ? 28
                                : petey       ? 27
                                : caps        ? 26
                                : manor       ? 25
                                : tower5      ? 23
                                : glide       ? 24
                                : frost       ? 22
                                : snow        ? 21
                                : skewers     ? 20
                                : foyer       ? 19
                                : reef        ? 18
                                : fenceRun    ? 17
                                : treetopsRun ? 16
                                : shoreRun    ? 15
                                : ironRun     ? 14
                                : driftRun    ? 13
                                : blocksRun   ? 12
                                : wheelsRun   ? 11
                                : oasisRun    ? 10
                                : chuteRun    ? 9
                                : cloudRun    ? 8
                                : dunes       ? 7
                                : castle      ? 6
                                : sky         ? 5
                                : ridge       ? 4
                                : tower       ? 3
                                : third       ? 2
                                              : 1);
    }
    Stage stage(level);
    const bool withShell = iceShellMode || shellPassageMode || steerAll;
    if (withShell) {
        CourseProgress{.reserve = Reward::Shell}.restore(stage);
    }
    if (miniScuttleMode || miniBatteryMode || miniEruptionMode || miniStridersMode || miniCliffMode ||
        miniGlideMode || miniCisternMode || cisternStarsMode || ghostStarsMode) {
        CourseProgress{.reserve = Reward::Mini}.restore(stage);
    }
    if (coastAll || towerAll || morayAll) {
        CourseProgress{.reserve = Reward::Mushroom}.restore(stage);
    } else if (bonusSky) {
        CourseProgress{.form = Form::Super}.restore(stage);
    } else if (tinyOasis || (tinyHaunt && !ghostStarsMode) || tinySky) {
        CourseProgress{.form = Form::Mini}.restore(stage);
    }
    auto *room = &stage.room();
    g3::Vulkan sparse(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                      g3::ColorBuffering::Shared,
                      swimHit || retainedRects || bounds ? g3::ActorBatching::Auto : g3::ActorBatching::Instanced,
                      g3::TerrainThreads::Paired,
                      bounds          ? g3::ActorClears::Bounds
                      : retainedRects ? g3::ActorClears::RetainedRectangles
                      : rectangles    ? g3::ActorClears::Rectangles
                      : retained      ? g3::ActorClears::Retained
                                      : g3::ActorClears::Spans,
                      g3::NearMask::On, compact ? g3::ActorVertices::Compact : g3::ActorVertices::Shared),
        full(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
             g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed, g3::TerrainThreads::Single, g3::ActorClears::Bounds,
             g3::NearMask::Off, g3::ActorVertices::Direct);
    CHECK(sparse.terrainStats().nearMask && !full.terrainStats().nearMask);
    CHECK(sparse.terrainStats().terrainThreads == 32 && full.terrainStats().terrainThreads == 64);
    CHECK(sparse.terrainStats().colorBytes && full.terrainStats().colorBytes == 3 * sparse.terrainStats().colorBytes);
    CHECK(full.terrainStats().actorBatchLimit == 0);
    Models models(cart, sparse, level, false, withShell);
    Models reference(cart, full, level, false, withShell);
    auto sharedMesh = sparse.terrainStats(), directMesh = full.terrainStats();
    CHECK(sharedMesh.actorTableBytes && !directMesh.actorTableBytes);
    CHECK(sharedMesh.actorIndexBytes == directMesh.actorIndexBytes &&
          sharedMesh.actorVertexCount == directMesh.actorVertexCount);
    CHECK(sharedMesh.actorMeshBytes < directMesh.actorMeshBytes);
    CHECK(sharedMesh.actorMeshBytes == sharedMesh.actorTableBytes + sharedMesh.actorIndexBytes +
                                           sharedMesh.actorVertexCount * (compact ? 16u : 20u));
    std::optional<FrameChanges> changes;
    unsigned skipped = 0;
    auto ticks = snake        ? (fenceRun ? Controls::snakeRunTicks : Controls::snakeTicks)
                 : eruption   ? (fenceRun ? Controls::eruptionRunTicks : Controls::eruptionTicks)
                 : brigade    ? (fenceRun ? Controls::brigadeRunTicks : Controls::brigadeTicks)
                 : volcano    ? (fenceRun ? Controls::volcanoRunTicks : Controls::volcanoTicks)
                 : balance    ? (fenceRun ? Controls::balanceRunTicks : Controls::balanceTicks)
                 : dryAll     ? native::dryStarsTicks
                 : dryCastle  ? (fenceRun ? Controls::dryCastleRunTicks : Controls::dryCastleTicks)
                 : scuttle    ? (fenceRun ? Controls::scuttleRunTicks : Controls::scuttleTicks)
                 : morayAll   ? native::morayStarsTicks
                 : moray      ? (fenceRun ? Controls::morayRunTicks : Controls::morayTicks)
                 : crusherAll ? native::crusherStarsTicks
                 : crusher    ? (fenceRun ? Controls::crusherTowerRunTicks : Controls::crusherTowerTicks)
                 : cistern    ? (fenceRun ? Controls::cisternRunTicks : Controls::cisternTicks)
                 : allStars   ? (fenceRun ? Controls::graveyardStarsRunTicks : Controls::graveyardStarsTicks)
                 : graveyard  ? (fenceRun ? Controls::graveyardRunTicks : Controls::graveyardTicks)
                 : tank       ? (fenceRun ? Controls::tankRunTicks : Controls::tankTicks)
                 : spinCliffs ? (fenceRun ? Controls::spinCliffsRunTicks : Controls::spinCliffsTicks)
                 : whirlpool  ? (fenceRun ? Controls::whirlpoolRunTicks : Controls::whirlpoolTicks)
                 : lavaTower  ? (fenceRun ? Controls::lavaTowerRunTicks : Controls::lavaTowerTicks)
                 : firebars   ? (fenceRun ? Controls::firebarsRunTicks : Controls::firebarsTicks)
                 : forest     ? (fenceRun ? Controls::forestRunTicks : Controls::forestTicks)
                 : tower6     ? (fenceRun ? Controls::tower6RunTicks : Controls::tower6Ticks)
                 : tide       ? (fenceRun ? Controls::tideRunTicks : Controls::tideTicks)
                 : cliff      ? (fenceRun ? Controls::cliffRunTicks : Controls::cliffTicks)
                 : petey      ? (fenceRun ? Controls::peteyRunTicks : Controls::peteyTicks)
                 : caps       ? (fenceRun ? Controls::capsRunTicks : Controls::capsTicks)
                 : manorStarsMode ? native::manorStarsTicks
                 : manorSecretMode ? native::manorSecretTicks
                 : manor      ? (fenceRun ? Controls::manorRunTicks : Controls::manorTicks)
                 : iceGate    ? Controls::iceGateTicks
                 : shaft      ? Controls::shaftTicks
                 : tower5     ? (fenceRun ? Controls::tower5RunTicks : Controls::tower5Ticks)
                 : glide      ? (fenceRun ? Controls::glideRunTicks : Controls::glideTicks)
                 : frost      ? (fenceRun ? Controls::frostRunTicks : Controls::frostTicks)
                 : snow       ? (fenceRun ? Controls::snowRunTicks : Controls::snowTicks)
                 : skipper    ? (fenceRun ? Controls::skipperRunTicks : Controls::skipperTicks)
                 : castleGate ? (fenceRun ? Controls::castleGateRunTicks : Controls::castleGateTicks)
                 : whomps     ? (fenceRun ? Controls::whompsRunTicks : Controls::whompsTicks)
                 : skewers    ? (fenceRun ? Controls::skewerRunTicks : Controls::skewerTicks)
                 : shortcut   ? (fenceRun ? Controls::shortcutRunTicks : Controls::shortcutTicks)
                 : haunt      ? (fenceRun ? Controls::hauntRunTicks : Controls::hauntTicks)
                 : stairwell  ? (fenceRun ? Controls::stairwellRunTicks : Controls::stairwellTicks)
                 : gallery    ? (fenceRun ? Controls::galleryRunTicks : Controls::galleryTicks)
                 : pumpkin    ? (fenceRun ? Controls::pumpkinRunTicks : Controls::pumpkinTicks)
                 : parlor     ? (fenceRun ? Controls::parlorRunTicks : Controls::parlorTicks)
                 : stairs     ? (fenceRun ? Controls::stairsRunTicks : Controls::stairsTicks)
                 : foyer      ? (fenceRun ? Controls::foyerRunTicks : Controls::foyerTicks)
                 : lagoon     ? (fenceRun ? Controls::lagoonRunTicks : Controls::lagoonTicks)
                 : surge      ? (fenceRun ? Controls::surgeRunTicks : Controls::surgeTicks)
                 : coral      ? (fenceRun ? Controls::coralRunTicks : Controls::coralTicks)
                 : reef       ? (fenceRun ? Controls::reefRunTicks : Controls::reefTicks)
                 : towerAll   ? native::towerStarsTicks
                 : tower3     ? (fenceRun ? Controls::tower3RunTicks : Controls::tower3Ticks)
                 : loft       ? (fenceRun ? Controls::loftRunTicks : Controls::loftTicks)
                 : doorway    ? (fenceRun ? Controls::doorwayRunTicks : Controls::doorwayTicks)
                 : dodge      ? (fenceRun ? Controls::dodgeRunTicks : Controls::dodgeTicks)
                 : fence      ? (fenceRun ? Controls::fenceRunTicks : Controls::fenceTicks)
                 : skywaySecretMode ? native::skywaySecretTicks
                 : skywayAll ? native::skywayStarsTicks
                 : skyway     ? (treetopsRun ? Controls::skywayRunTicks : Controls::skywayTicks)
                 : treetops   ? (treetopsRun ? Controls::treetopsRunTicks : Controls::treetopsTicks)
                 : coastAll ? native::coastStarsTicks
                 : coast      ? (shoreRun ? Controls::coastRunTicks : Controls::coastTicks)
                 : chomp      ? Controls::chompTicks
                 : swimHit    ? Controls::swimHitTicks
                 : jets       ? (shoreRun ? Controls::jetsRunTicks : Controls::jetsTicks)
                 : shoal      ? (shoreRun ? Controls::shoalRunTicks : Controls::shoalTicks)
                 : shoreRun   ? Controls::shoreRunTicks
                 : shore      ? Controls::shoreTicks
                 : mummy      ? (ironRun ? Controls::mummyRunTicks : Controls::mummyTicks)
                 : tomb       ? (ironRun ? Controls::tombRunTicks : Controls::tombTicks)
                 : barrage    ? (ironRun ? Controls::barrageRunTicks : Controls::barrageTicks)
                 : ironRun    ? Controls::ironRunTicks
                 : iron       ? Controls::ironTicks
                 : driftRun   ? Controls::driftRunTicks
                 : drift      ? Controls::driftTicks
                 : blocksRun  ? Controls::blocksRunTicks
                 : blocks     ? Controls::blocksTicks
                 : wheelsRun  ? Controls::wheelsRunTicks
                 : wheels     ? Controls::wheelsTicks
                 : oasisRun   ? Controls::oasisRunTicks
                 : oasis      ? Controls::oasisTicks
                 : drainRun   ? Controls::drainRunTicks
                 : drainSecretMode ? native::drainSecretTicks
                 : drain      ? Controls::drainTicks
                 : floodRun   ? Controls::floodRunTicks
                 : flood      ? Controls::floodTicks
                 : sewerRun   ? Controls::sewerRunTicks
                 : sewer      ? Controls::sewerTicks
                 : chuteRun   ? Controls::chuteRunTicks
                 : chute      ? Controls::chuteTicks
                 : cloudRun   ? Controls::cloudRunTicks
                 : cloudStarsMode ? native::cloudStarsTicks
                 : cloud      ? Controls::cloudTicks
                 : dunes      ? Controls::dunesTicks
                 : desertStarsMode ? native::desertStarsTicks
                 : desert     ? Controls::desertTicks
                 : clear      ? Controls::castleClearTicks
                 : bridge     ? Controls::bridgeTicks
                 : stars      ? Controls::castleStarTicks
                 : hall       ? Controls::hallTicks
                 : walls      ? Controls::wallsTicks
                 : castle     ? Controls::castleTicks
                 : sky        ? Controls::skyTicks
                 : ridge      ? Controls::ridgeTicks
                 : duel       ? Controls::duelTicks
                 : spire      ? Controls::spireTicks
                 : vault      ? Controls::vaultTicks
                 : ascent     ? Controls::ascentTicks
                 : tower      ? Controls::towerTicks
                 : summit     ? Controls::summitTicks
                 : third      ? Controls::canopyTicks
                              : Controls::relayTicks;
    auto controls = snake        ? (fenceRun ? Controls::snakeRun : Controls::snake)
                    : eruption   ? (fenceRun ? Controls::eruptionRun : Controls::eruption)
                    : brigade    ? (fenceRun ? Controls::brigadeRun : Controls::brigade)
                    : volcano    ? (fenceRun ? Controls::volcanoRun : Controls::volcano)
                    : toss       ? Controls::balanceToss
                    : balance    ? (fenceRun ? Controls::balanceRun : Controls::balance)
                    : dryAll     ? native::dryStars
                    : dryCastle  ? (fenceRun ? Controls::dryCastleRun : Controls::dryCastle)
                    : scuttle    ? (fenceRun ? Controls::scuttleRun : Controls::scuttle)
                    : morayAll   ? native::morayStars
                    : moray      ? (fenceRun ? Controls::morayRun : Controls::moray)
                    : crusherAll ? native::crusherStars
                    : crusher    ? (fenceRun ? Controls::crusherTowerRun : Controls::crusherTower)
                    : cistern    ? (fenceRun ? Controls::cisternRun : Controls::cistern)
                    : allStars   ? (fenceRun ? Controls::graveyardStarsRun : Controls::graveyardStars)
                    : graveyard  ? (fenceRun ? Controls::graveyardRun : Controls::graveyard)
                    : tank       ? (fenceRun ? Controls::tankRun : Controls::tank)
                    : spinCliffs ? (fenceRun ? Controls::spinCliffsRun : Controls::spinCliffs)
                    : whirlpool  ? (fenceRun ? Controls::whirlpoolRun : Controls::whirlpool)
                    : lavaTower  ? (fenceRun ? Controls::lavaTowerRun : Controls::lavaTower)
                    : firebars   ? (fenceRun ? Controls::firebarsRun : Controls::firebars)
                    : forest     ? (fenceRun ? Controls::forestRun : Controls::forest)
                    : tower6     ? (fenceRun ? Controls::tower6Run : Controls::tower6)
                    : tide       ? (fenceRun ? Controls::tideRun : Controls::tide)
                    : cliff      ? (fenceRun ? Controls::cliffRun : Controls::cliff)
                    : petey      ? (fenceRun ? Controls::peteyRun : Controls::petey)
                    : caps       ? (fenceRun ? Controls::capsRun : Controls::caps)
                    : manorStarsMode ? native::manorStars
                    : manorSecretMode ? native::manorSecret
                    : manor      ? (fenceRun ? Controls::manorRun : Controls::manor)
                    : iceGate    ? Controls::iceGate
                    : shaft      ? Controls::shaft
                    : tower5     ? (fenceRun ? Controls::tower5Run : Controls::tower5)
                    : glide      ? (fenceRun ? Controls::glideRun : Controls::glide)
                    : frost      ? (fenceRun ? Controls::frostRun : Controls::frost)
                    : snow       ? (fenceRun ? Controls::snowRun : Controls::snow)
                    : skipper    ? (fenceRun ? Controls::skipperRun : Controls::skipper)
                    : castleGate ? (fenceRun ? Controls::castleGateRun : Controls::castleGate)
                    : whomps     ? (fenceRun ? Controls::whompsRun : Controls::whomps)
                    : skewers    ? (fenceRun ? Controls::skewerRun : Controls::skewers)
                    : shortcut   ? (fenceRun ? Controls::shortcutRun : Controls::shortcut)
                    : haunt      ? (fenceRun ? Controls::hauntRun : Controls::haunt)
                    : stairwell  ? (fenceRun ? Controls::stairwellRun : Controls::stairwell)
                    : gallery    ? (fenceRun ? Controls::galleryRun : Controls::gallery)
                    : pumpkin    ? (fenceRun ? Controls::pumpkinRun : Controls::pumpkin)
                    : parlor     ? (fenceRun ? Controls::parlorRun : Controls::parlor)
                    : stairs     ? (fenceRun ? Controls::stairsRun : Controls::stairs)
                    : foyer      ? (fenceRun ? Controls::foyerRun : Controls::foyer)
                    : lagoon     ? (fenceRun ? Controls::lagoonRun : Controls::lagoon)
                    : surge      ? (fenceRun ? Controls::surgeRun : Controls::surge)
                    : coral      ? (fenceRun ? Controls::coralRun : Controls::coral)
                    : reef       ? (fenceRun ? Controls::reefRun : Controls::reef)
                    : towerAll   ? native::towerStars
                    : tower3     ? (fenceRun ? Controls::tower3Run : Controls::tower3)
                    : loft       ? (fenceRun ? Controls::loftRun : Controls::loft)
                    : doorway    ? (fenceRun ? Controls::doorwayRun : Controls::doorway)
                    : dodge      ? (fenceRun ? Controls::dodgeRun : Controls::dodge)
                    : fence      ? (fenceRun ? Controls::fenceRun : Controls::fence)
                    : skywaySecretMode ? native::skywaySecret
                    : skywayAll ? native::skywayStars
                    : skyway     ? (treetopsRun ? Controls::skywayRun : Controls::skyway)
                    : treetops   ? (treetopsRun ? Controls::treetopsRun : Controls::treetops)
                    : coastAll ? native::coastStars
                    : coast      ? (shoreRun ? Controls::coastRun : Controls::coast)
                    : chomp      ? Controls::chomp
                    : swimHit    ? Controls::swimHit
                    : jets       ? (shoreRun ? Controls::jetsRun : Controls::jets)
                    : shoal      ? (shoreRun ? Controls::shoalRun : Controls::shoal)
                    : shoreRun   ? Controls::shoreRun
                    : shore      ? Controls::shore
                    : mummy      ? (ironRun ? Controls::mummyRun : Controls::mummy)
                    : tomb       ? (ironRun ? Controls::tombRun : Controls::tomb)
                    : barrage    ? (ironRun ? Controls::barrageRun : Controls::barrage)
                    : ironRun    ? Controls::ironRun
                    : iron       ? Controls::iron
                    : driftRun   ? Controls::driftRun
                    : drift      ? Controls::drift
                    : blocksRun  ? Controls::blocksRun
                    : blocks     ? Controls::blocks
                    : wheelsRun  ? Controls::wheelsRun
                    : wheels     ? Controls::wheels
                    : oasisRun   ? Controls::oasisRun
                    : oasis      ? Controls::oasis
                    : drainRun   ? Controls::drainRun
                    : drainSecretMode ? native::drainSecret
                    : drain      ? Controls::drain
                    : floodRun   ? Controls::floodRun
                    : flood      ? Controls::flood
                    : sewerRun   ? Controls::sewerRun
                    : sewer      ? Controls::sewer
                    : chuteRun   ? Controls::chuteRun
                    : chute      ? Controls::chute
                    : cloudRun   ? Controls::cloudRun
                    : cloudStarsMode ? native::cloudStars
                    : cloud      ? Controls::cloud
                    : dunes      ? Controls::dunes
                    : desertStarsMode ? native::desertStars
                    : desert     ? Controls::desert
                    : clear      ? Controls::castleClear
                    : bridge     ? Controls::bridge
                    : stars      ? Controls::castleStars
                    : hall       ? Controls::hall
                    : walls      ? Controls::walls
                    : vault      ? Controls::castle
                    : summit     ? Controls::ascent
                                 : Controls::canopy;
    if (boardThrowMode) {
        ticks = boardThrowTicks;
        controls = boardThrow;
    } else if (wheelBonusMode) {
        ticks = wheelBonusTicks;
        controls = wheelBonus;
    }
    if (towerPassageMode) {
        ticks = shellPassageMode ? shellPassageTicks : towerPassageTicks;
        controls = shellPassageMode ? shellPassage : towerPassage;
    } else if (miniEruptionMode) {
        ticks = miniEruptionTicks;
        controls = miniEruption;
    } else if (miniScuttleMode) {
        ticks = miniScuttleTicks;
        controls = miniScuttle;
    } else if (tideCloudsMode) {
        ticks = tideCloudsTicks;
        controls = tideClouds;
    } else if (firstVine) {
        ticks = openingVineTicks;
        controls = openingVine;
    } else if (caveBonus) {
        ticks = relayBonusTicks;
        controls = relayBonus;
    } else if (relaySecretMode) {
        ticks = relayAll ? relayStarsTicks : relaySecretTicks;
        controls = relayAll ? relayStars : relaySecret;
    } else if (castleAll) {
        ticks = castleStarsClearTicks;
        controls = castleStarsClear;
    } else if (swingPath) {
        ticks = swingStarsMode ? native::swingStarsTicks : Controls::swingPathTicks;
        controls = swingStarsMode ? native::swingStars : Controls::swingPath;
    } else if (cloudClimb) {
        ticks = Controls::cloudClimbTicks;
        controls = Controls::cloudClimb;
    } else if (eelCrossing) {
        ticks = Controls::eelCrossingTicks;
        controls = Controls::eelCrossing;
    } else if (cisternStarsMode) {
        ticks = cisternStarsTicks;
        controls = cisternStars;
    } else if (miniGlideMode || miniCisternMode) {
        ticks = miniGlideMode ? miniGlideTicks : miniCisternTicks;
        controls = miniGlideMode ? miniGlide : miniCistern;
    } else if (miniCliffMode || cliffHangMode) {
        ticks = miniCliffMode ? miniCliffTicks : cliffHangTicks;
        controls = miniCliffMode ? miniCliff : cliffHang;
    } else if (miniBatteryMode) {
        ticks = megaBatteryMode ? megaBatteryTicks : miniBatteryTicks;
        controls = megaBatteryMode ? megaBattery : miniBattery;
    } else if (bombBattery) {
        ticks = batterySecret ? Controls::bombBatterySecretTicks : Controls::bombBatteryTicks;
        controls = batterySecret ? Controls::bombBatterySecret : Controls::bombBattery;
    } else if (thunderCastle) {
        ticks = Controls::thunderCastleTicks;
        controls = Controls::thunderCastle;
    } else if (swingCastle) {
        ticks = Controls::swingCastleTicks;
        controls = Controls::swingCastle;
    } else if (frameTower) {
        ticks = Controls::frameTowerTicks;
        controls = Controls::frameTower;
    } else if (tinyHaunt) {
        ticks = ghostStarsMode ? ghostStarsTicks : miniHauntTicks;
        controls = ghostStarsMode ? ghostStars : miniHaunt;
    } else if (ghostLoop) {
        ticks = ghostSwitchMode ? native::ghostSwitchTicks : native::ghostReturnTicks;
        controls = ghostSwitchMode ? native::ghostSwitch : native::ghostReturn;
    } else if (turntableHouse) {
        ticks = Controls::turntableHouseTicks;
        controls = Controls::turntableHouse;
    } else if (fingerStarsMode) {
        ticks = native::fingerStarsTicks;
        controls = native::fingerStars;
    } else if (fingerHouse) {
        ticks = dipRoom ? native::fingerDipTicks : fingerSecret ? Controls::fingerSecretTicks : Controls::fingerHouseTicks;
        controls = dipRoom ? native::fingerDip : fingerSecret ? Controls::fingerSecret : Controls::fingerHouse;
    } else if (skyPipes) {
        ticks = Controls::skyPipesTicks;
        controls = Controls::skyPipes;
    } else if (waveRide) {
        ticks = Controls::waveRideTicks;
        controls = Controls::waveRide;
    } else if (steer) {
        ticks = steerAll ? steerStarsTicks : Controls::steerTicks;
        controls = steerAll ? steerStars : Controls::steer;
    } else if (cloudRails) {
        ticks = cloudBonus ? Controls::cloudRailsBonusTicks : Controls::cloudRailsTicks;
        controls = cloudBonus ? Controls::cloudRailsBonus : Controls::cloudRails;
    } else if (skyRails) {
        ticks = Controls::skyRailsTicks;
        controls = Controls::skyRails;
    } else if (stoneTower) {
        ticks = Controls::stoneTowerTicks;
        controls = Controls::stoneTower;
    } else if (skySpin) {
        ticks = tinySky ? miniSkyTicks : bonusSky ? skyBonusTicks : Controls::skySpinTicks;
        controls = tinySky ? miniSky : bonusSky ? skyBonus : Controls::skySpin;
    } else if (skyVine) {
        ticks = skySecret ? Controls::skyVineSecretTicks : Controls::skyVineTicks;
        controls = skySecret ? Controls::skyVineSecret : Controls::skyVine;
    } else if (vineWheels) {
        ticks = Controls::vineWheelsTicks;
        controls = Controls::vineWheels;
    } else if (deepSwamp) {
        ticks = Controls::deepSwampTicks;
        controls = Controls::deepSwamp;
    } else if (lagoonStarsMode) {
        ticks = lagoonStarsTicks;
        controls = lagoonStars;
    } else if (bombStarsMode) {
        ticks = bombStarsTicks;
        controls = bombStars;
    } else if (bombPassageMode) {
        ticks = bombPassageTicks;
        controls = bombPassage;
    } else if (bombBridges) {
        ticks = Controls::bombBridgesTicks;
        controls = Controls::bombBridges;
    } else if (wigglerTrail) {
        ticks = Controls::wigglerTrailTicks;
        controls = Controls::wigglerTrail;
    } else if (swampSecretMode) {
        ticks = swampSecretTicks;
        controls = swampSecret;
    } else if (swampRide) {
        ticks = Controls::swampRideTicks;
        controls = Controls::swampRide;
    } else if (sandSpin) {
        ticks = sandStarsMode ? native::sandStarsTicks : Controls::sandSpinTicks;
        controls = sandStarsMode ? native::sandStars : Controls::sandSpin;
    } else if (brickRun) {
        ticks = Controls::brickRunTicks;
        controls = Controls::brickRun;
    } else if (vineRoom) {
        ticks = Controls::vineRoomTicks;
        controls = Controls::vineRoom;
    } else if (pulseCaps) {
        ticks = Controls::pulseCapsTicks;
        controls = Controls::pulseCaps;
    } else if (iceFields) {
        ticks = iceShellMode ? iceShellTicks : Controls::iceFieldsTicks;
        controls = iceShellMode ? iceShell : Controls::iceFields;
    } else if (spinRiver) {
        ticks = riverSecret ? Controls::spinRiverSecretTicks : Controls::spinRiverTicks;
        controls = riverSecret ? Controls::spinRiverSecret : Controls::spinRiver;
    } else if (sharks) {
        ticks = sharkShellMode ? sharkShellTicks : Controls::sharkTicks;
        controls = sharkShellMode ? sharkShell : Controls::sharks;
    } else if (striders) {
        ticks = miniStridersMode ? miniStridersTicks : Controls::striderTicks;
        controls = miniStridersMode ? miniStriders : Controls::striders;
    } else if (jumpingFish) {
        ticks = Controls::jumpingFishTicks;
        controls = Controls::jumpingFish;
    } else if (pipeMaze) {
        ticks = pipeAll ? pipeStarsTicks : Controls::pipeMazeTicks;
        controls = pipeAll ? pipeStars : Controls::pipeMaze;
    } else if (warp) {
        ticks = spareWarp ? Controls::spareWarpTicks : Controls::warpTicks;
        controls = spareWarp ? Controls::spareWarp : Controls::warp;
    } else if (castleSteps) {
        ticks = native::castleStairsTicks;
        controls = native::castleStairs;
    } else if (rescue) {
        ticks = rescueRun ? Controls::rescueRunTicks : Controls::rescueTicks;
        controls = rescueRun ? Controls::rescueRun : Controls::rescue;
    } else if (maze) {
        ticks = Controls::mazeTicks;
        controls = Controls::maze;
    } else if (mirror) {
        ticks = burner ? Controls::burnerTicks : Controls::mirrorTicks;
        controls = burner ? Controls::burner : Controls::mirror;
    }
    if (frostSecretMode) {
        ticks = frostSecretTicks;
        controls = frostSecret;
    } else if (starsOasis) {
        ticks = oasisStarsTicks;
        controls = oasisStars;
    } else if (tinyOasis) {
        ticks = miniOasisTicks;
        controls = miniOasis;
    } else if (allSkyStars) {
        ticks = skyStarsTicks;
        controls = skyStars;
    } else if (narrow) {
        ticks = allRidgeStars ? ridgeStarsTicks : miniPipeTicks;
        controls = allRidgeStars ? ridgeStars : miniPipe;
    } else if (mini) {
        ticks = miniCastleTicks;
        controls = miniCastle;
    } else if (reserve) {
        ticks = ReserveRoute::ticks;
        controls = ReserveRoute::input;
    } else if (fire) {
        ticks = Controls::fireTicks;
        controls = Controls::fireRoute;
    }
    for (unsigned i = 0; i < ticks; ++i) {
        if ((reserve && ReserveRoute::release(i)) || (shellPassageMode && i == shellReleaseTick) ||
            (steerAll && i == steerStarsRelease) ||
            (iceShellMode && i == iceShellReleaseTick) || (miniScuttleMode && i == miniScuttleRelease) ||
            (towerAll && i == towerStarsRelease) || (morayAll && i == morayStarsRelease) ||
            (coastAll && i == coastStarsRelease) || (cisternStarsMode && i == cisternStarsRelease) ||
            (miniGlideMode && i == miniGlideRelease) || (miniCisternMode && i == miniCisternRelease) ||
            (miniCliffMode && i == miniCliffRelease) || (ghostStarsMode && i == ghostStarsRelease) ||
            (miniStridersMode && i == miniStridersRelease) ||
            (miniBatteryMode && i == miniBatteryRelease) || (miniEruptionMode && i == miniEruptionRelease)) {
            CHECK(stage.useReserve());
        }
        // The bonus-room detour in 8-1 runs past the normal flag time.
        // The secret exit also passes the normal 1-2 clear time while
        // the player is still inside the pipe.
        if (!isolated && Controls::startsNextCourse(i) && !(allStars && i == Controls::graveyardRunTicks) &&
            !(relaySecretMode && i == Controls::relayTicks)) {
            CHECK(
                stage.cleared() &&
                stage.starCoinMask ==
                    (i == Controls::eruptionRunTicks                                           ? 5u
                     : (i == Controls::brigadeRunTicks || i == Controls::volcanoRunTicks)      ? 7u
                     : i == Controls::balanceRunTicks                                          ? 7u
                     : i == Controls::dryCastleRunTicks                                        ? 0u
                     : i == Controls::scuttleRunTicks                                          ? 3u
                     : i == Controls::morayRunTicks                                            ? 5u
                     : (i == Controls::crusherTowerRunTicks || i == Controls::cisternRunTicks) ? 0u
                     : i == Controls::graveyardRunTicks                                        ? 6u
                     : i == Controls::capsRunTicks                                             ? 4u
                     : (i == Controls::peteyRunTicks || i == Controls::glideRunTicks)          ? 1u
                     : (i == Controls::lavaTowerRunTicks || i == Controls::firebarsRunTicks ||
                        i == Controls::forestRunTicks || i == Controls::tower6RunTicks || i == Controls::tideRunTicks ||
                        i == Controls::cliffRunTicks || i == Controls::manorRunTicks || i == Controls::frostRunTicks ||
                        i == Controls::snowRunTicks || i == Controls::skipperRunTicks ||
                        i == Controls::tower3RunTicks || i == Controls::coastRunTicks || i == Controls::mummyRunTicks ||
                        i == Controls::driftRunTicks || i == Controls::blocksRunTicks ||
                        i == Controls::wheelsRunTicks || i == Controls::oasisRunTicks || i == Controls::drainRunTicks ||
                        i == Controls::cloudRunTicks)
                         ? 0u
                     : (i == Controls::dunesTicks || i == Controls::lagoonRunTicks) ? 1u
                     : (i == Controls::castleClearTicks || i == Controls::skywayRunTicks ||
                        i == Controls::tower5RunTicks || i == Controls::tankRunTicks)
                         ? 2u
                     : (i == Controls::skyTicks || i == Controls::hauntRunTicks) ? 3u
                     : i == Controls::ridgeTicks                                 ? 0u
                     : (i == Controls::relayTicks)                               ? 1u
                                                                                 : 7u));
            CHECK(stage.advance());
        }
        bool carried = stage.ridingTable != 0;
        int oldX = turntableHouse ? int(stage.camera().x) : 0;
        stage.step(controls(i));
        if (fire && i == 1244) {
            CHECK(stage.shots.size() == 2 && stage.fireAttack().frame == 5);
        }
        if (turntableHouse && (carried || stage.ridingTable)) {
            CHECK(std::abs(int(stage.camera().x) - oldX) <= 4);
        }
        if (!changes || room != &stage.room()) {
            room = &stage.room();
            FrameChanges::enter(changes, room->terrain);
            // Keep an independent reference even if both renders use the
            // same sequence of rooms and cartridge graphics.
            full.loadTerrain(room->terrain, g3::AtlasUpdate::Full);
            sparse.loadTerrain(room->terrain);
        }
        for (auto p : stage.dirty) {
            auto id = room->terrain.cells[p.y][p.x];
            full.updateCell(p.x, p.y, id);
            sparse.updateCell(p.x, p.y, id);
        }
        auto view = stage.camera();
        auto [actors, changed] = changes->prepare(models, stage, view, !stage.dirty.empty());
        if (view.iris() && !view.irisRadius()) {
            CHECK(actors.empty());
        }
        stage.dirty.clear();
        if (changed) {
            sparse.submitTerrain(view, true, actors, changes->sceneryDamage(), changes->emptyForeground(),
                                 changes->projection());
        } else {
            ++skipped;
        }
        full.submitTerrain(view, true, reference.draw(stage, view));
        auto got = sparse.pixels(), expected = full.pixels();
        unsigned width = 256 * scale;
        CHECK(got.size() == width * 192 * scale * 4 && expected.size() == got.size());
        if (std::memcmp(got.data(), expected.data(), got.size()) != 0) {
            auto mismatch = std::mismatch(got.begin(), got.end(), expected.begin());
            auto pixel = (mismatch.first - got.begin()) / 4;
            throw std::runtime_error("Redraw differs at tick " + std::to_string(i) + " and pixel " +
                                     std::to_string(pixel % width) + "," + std::to_string(pixel / width));
        }
    }
    auto groups = sparse.terrainStats().terrainGroups;
    auto stats = sparse.terrainStats();
    CHECK(stats.actorRetention == retained);
    if (rectangles || retainedRects) {
        CHECK(!stats.clearSpansPerRow && stats.clearInstances >= stats.actorPasses);
        CHECK(stats.clearUploadBytes && stats.reusedClearLists);
    }
    CHECK(stats.actorPasses && stats.rowClears == (bounds || (retained && !retainedRects) ? 0 : stats.actorPasses));
    CHECK(full.terrainStats().rowClears == 0);
    CHECK(full.terrainStats().terrainGroups == ticks * 768u);
    CHECK(full.terrainStats().atlasGroups == full.terrainStats().atlasBuilds * 3584);
    CHECK(stats.atlasGroups <= full.terrainStats().atlasGroups);
    CHECK(stage.deaths == unsigned(swimHit) && groups < (ticks - skipped) * 768u);
    // Every tick changes the view or a visible actor on these routes.
    // In 4-1 the poison wave keeps moving even when the camera stops.
    CHECK(((bombBattery && !batterySecret && !miniBatteryMode) || (swampRide && !swampSecretMode) || iceGate || (skewers && !skipper && !fenceRun) ||
           (hall && !stars && !bridge) || (treetops && !fence && !skyway && !treetopsRun))
              ? skipped == 0
              : skipped > 0);
    if (reserve) {
        CHECK(stage.storedPower() == Reward::None && stage.form == Form::Super && stage.items.empty() &&
              stage.coins == 16);
        CHECK(stage.player.x == 3328575 && stage.player.row() == 480);
    } else if (fire) {
        CHECK(stage.cleared() && stage.form == Form::Fire && stage.transfers == 2);
        CHECK(stage.coins == 29 && stage.stomps == 2 && !stage.starCoinMask && stage.goal.oneUp);
    } else if (swingPath) {
        CHECK(stage.cleared() && stage.room().viewId == 0 && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && !stage.transfers && !stage.sideExits);
        CHECK(stage.starCoinMask == (swingStarsMode ? 7 : 0) && stage.coins == 59 && stage.stomps == (swingStarsMode ? 5 : 4));
        CHECK(stage.player.column() == 7368 && stage.player.row() == 752);
    } else if (cloudClimb) {
        CHECK(stage.cleared() && stage.room().seesawCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 1 && stage.sideExits == 1);
        CHECK(stage.starCoinMask == 7 && stage.coins == 29 && stage.stomps == 0);
        CHECK(stage.player.column() == 5096 && stage.player.row() == 736);
    } else if (eelCrossing) {
        CHECK(stage.cleared() && stage.room().eelCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 4 && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 26 && stage.stomps == 1);
        CHECK(stage.player.column() == 680 && stage.player.row() == 240);
    } else if (megaBatteryMode) {
        CHECK(stage.room().bombBattery() && stage.cleared() && !stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 2 && stage.starCoinMask == 7 && stage.coins == 21 && stage.stomps == 9);
        CHECK(stage.form == Form::Small && stage.storedPower() == Reward::None && stage.goal.timeBonus == 15450);
    } else if (miniBatteryMode) {
        CHECK(stage.room().bombBattery() && stage.cleared() && !stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 2 && stage.starCoinMask == 5 && stage.coins == 18 && stage.stomps == 6);
        CHECK(stage.form == Form::Mini && stage.storedPower() == Reward::None && stage.goal.timeBonus == 16850);
    } else if (bombBattery) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && stage.room().goal->secret == batterySecret &&
              stage.room().viewId == (batterySecret ? 1u : 0u));
        CHECK(stage.transfers == (batterySecret ? 2u : 0u) && !stage.sideExits);
        CHECK(stage.starCoinMask == 5 && stage.coins == (batterySecret ? 38u : 23u) &&
              stage.stomps == (batterySecret ? 15u : 10u));
        CHECK(stage.player.column() == (batterySecret ? 840 : 5128) &&
              stage.player.row() == (batterySecret ? 1008 : 496));
    } else if (thunderCastle) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().thunderRoom() && stage.thunder.phase == Thunder::Victory && stage.thunder.damage == 150);
        CHECK(stage.doors == 1 && !stage.transfers && stage.stomps == 3 && stage.starCoinMask == 7 &&
              stage.coins == 11);
        CHECK(stage.player.column() == 1173 && stage.player.row() == 224 && stage.goal.timeBonus == 16250);
    } else if (swingCastle) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().kuriboRoom() && stage.kuribo.phase == Kuribo::Victory && stage.kuribo.damage == 270);
        CHECK(stage.doors == 1 && !stage.transfers && stage.stomps == 4 && !stage.starCoinMask && stage.coins == 9);
        CHECK(stage.player.column() == 900 && stage.player.row() == 448 && stage.goal.timeBonus == 21300);
    } else if (frameTower) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().frameArena() && stage.boss.phase == TowerBoss::Gone && stage.boss.damage == 0x90);
        CHECK(stage.doors == 2 && !stage.transfers && stage.stomps == 4 && stage.starCoinMask == 1 && stage.coins == 9);
        CHECK(stage.player.column() == 445 && stage.player.row() == 432 && stage.goal.timeBonus == 21950);
    } else if (tinyHaunt) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.form == Form::Mini && !stage.deaths);
        CHECK(stage.room().address.area == 3 && stage.room().viewId == 1 && !stage.stomps);
        CHECK(stage.starCoinMask == (ghostStarsMode ? 7 : 6) && stage.coins == (ghostStarsMode ? 15 : 7));
        CHECK(stage.doors == (ghostStarsMode ? 4u : 2u) && stage.transfers == 1);
        CHECK(stage.goal.oneUp && stage.extraLives == 1 && stage.goal.timeBonus == (ghostStarsMode ? 13500 : 15150));
        auto next = stage.nextAddress();
        CHECK(next && next->world == 4 && next->course == 11);
    } else if (turntableHouse) {
        CHECK(stage.cleared() && !stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.doors == (ghostLoop ? 4u : 2u) && stage.transfers == 2 && !stage.stomps && stage.room().address.area == 3);
        CHECK(!stage.room().viewId && !stage.room().goal->secret && stage.starCoinMask == 2 && stage.coins == 15);
        CHECK(stage.player.column() == 1576 && stage.player.row() == 224 && stage.goal.timeBonus == (ghostSwitchMode ? 14350 : ghostLoop ? 15150 : 15300));
    } else if (fingerHouse) {
        CHECK(stage.cleared() && !stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(!stage.transfers && !stage.stomps && stage.room().address.area == 3);
        CHECK(stage.doors == (fingerStarsMode ? 11u : dipRoom ? 5u : 3u));
        CHECK(stage.room().viewId == unsigned(fingerSecret) && stage.room().goal->secret == fingerSecret);
        CHECK(stage.starCoinMask == (fingerStarsMode ? 7u : dipRoom ? 6u : fingerSecret ? 0u : 4u));
        CHECK(stage.coins == (fingerStarsMode ? 22u : dipRoom ? 14u : fingerSecret ? 1u : 8u));
        CHECK(stage.player.column() == (fingerSecret ? 1992 : 728) && stage.player.row() == 224);
        CHECK(stage.goal.timeBonus == (fingerStarsMode ? 14700u : dipRoom ? 16150u : fingerSecret ? 18050u : 17550u));
    } else if (skyPipes) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().viewId == 1 && stage.transfers == 10 && stage.starCoinMask == 3);
        CHECK(stage.coins == 21 && !stage.stomps && stage.goal.points == 400);
        CHECK(stage.player.column() == 1048 && stage.player.row() == 240 && stage.goal.timeBonus == 21800);
    } else if (waveRide) {
        CHECK(stage.cleared() && !stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().viewId == 1 && stage.transfers == 2 && stage.starCoinMask == 3);
        CHECK(stage.coins == 10 && stage.stomps == 12 && stage.goal.points == 400);
        CHECK(stage.player.column() == 1256 && stage.player.row() == 240 && stage.goal.timeBonus == 8600);
    } else if (steer) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().viewId == 1 && stage.transfers == 2 && stage.starCoinMask == (steerAll ? 7 : 4));
        CHECK(stage.form == (steerAll ? Form::Shell : Form::Small));
        CHECK(stage.coins == (steerAll ? 15 : 9) && stage.stomps == (steerAll ? 7 : 5) && !stage.extraLives);
        CHECK(stage.player.column() == 1256 && stage.player.row() == 496);
        CHECK(stage.goal.points == 200 && stage.goal.timeBonus == (steerAll ? 9400 : 9600));
    } else if (cloudRails) {
        CHECK(stage.cleared() && !stage.deaths && stage.room().railClouds() && stage.room().viewId == 2);
        CHECK(stage.atCheckpoint() == !cloudBonus && stage.transfers == (cloudBonus ? 3u : 2u));
        CHECK(stage.starCoinMask == (cloudBonus ? 3u : 5u) && stage.coins == (cloudBonus ? 10u : 8u));
        CHECK(stage.stomps == 1 && stage.player.column() == 3064 && stage.player.row() == 1248);
        CHECK(stage.goal.points == 400 && stage.goal.timeBonus == (cloudBonus ? 14900u : 14250u));
    } else if (skyRails) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.room().switchbackCourse());
        CHECK(stage.starCoinMask == 7 && stage.coins == 28 && stage.stomps == 3);
        CHECK(stage.player.column() == 2376 && stage.player.row() == 208);
        CHECK(stage.goal.points == 400 && stage.goal.timeBonus == 11000);
    } else if (stoneTower) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().stoneArena() && stage.boss.masked && stage.boss.phase == TowerBoss::Gone);
        CHECK(stage.boss.damage == 0x90 && stage.doors == 3 && stage.transfers == 1 && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 5 && stage.stomps == 3);
        CHECK(stage.player.column() == 416 && stage.player.row() == 464);
    } else if (tinySky) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.form == Form::Mini);
        CHECK(stage.alternateExit() && stage.room().viewId == 2 && stage.transfers == 1);
        CHECK(stage.starCoinMask == 7 && stage.coins == 6 && stage.goal.points == 1000);
        CHECK(stage.player.column() == 2088 && stage.player.row() == 2288);
        auto next = stage.nextAddress();
        CHECK(next && next->world == 7 && next->course == 11);
    } else if (skySpin) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.room().viewId == 1);
        CHECK(stage.transfers == (bonusSky ? 3u : 1u) && !stage.sideExits && stage.starCoinMask == 7);
        CHECK(stage.coins == (bonusSky ? 40u : 17u) && stage.extraLives == (bonusSky ? 2u : 0u));
        CHECK(stage.form == (bonusSky ? Form::Super : Form::Small));
        CHECK(stage.player.column() == 2136 && stage.player.row() == 560);
    } else if (skyVine) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && stage.room().goal->secret == skySecret &&
              stage.room().viewId == (skySecret ? 3u : 0u));
        CHECK(stage.transfers == (skySecret ? 1u : 2u) && stage.sideExits == stage.transfers);
        CHECK(stage.starCoinMask == (skySecret ? 1u : 7u) && !stage.coins && stage.stomps == (skySecret ? 4u : 6u));
        CHECK(stage.player.column() == (skySecret ? 5608 : 4376) && stage.player.row() == 992);
    } else if (vineWheels) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 5 && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 34 && stage.stomps == 5);
        CHECK(stage.player.column() == 4328 && stage.player.row() == 1264);
    } else if (deepSwamp) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 3 && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 27 && stage.stomps == 4);
        CHECK(stage.player.column() == 1560 && stage.player.row() == 240);
    } else if (bombStarsMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.transfers == 4);
        CHECK(stage.starCoinMask == 7 && stage.coins == 1 && stage.stomps == 5 && stage.goal.timeBonus == 14650);
    } else if (bombPassageMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.transfers == 4);
        CHECK(stage.starCoinMask == 4 && stage.coins == 1 && stage.stomps == 4 && stage.goal.timeBonus == 15850);
    } else if (bombBridges) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 2 && !stage.sideExits);
        CHECK(!stage.starCoinMask && stage.coins == 1 && stage.stomps == 2);
        CHECK(stage.player.column() == 648 && stage.player.row() == 736);
    } else if (wigglerTrail) {
        CHECK(stage.cleared() && stage.room().wigglerCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 1 && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 21 && stage.stomps == 15);
        CHECK(stage.player.column() == 4472 && stage.player.row() == 752);
    } else if (swampSecretMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.room().viewId == 1);
        CHECK(stage.atCheckpoint() && stage.transfers == 1 && stage.starCoinMask == 3);
        CHECK(stage.goal.points == 800 && stage.goal.timeBonus == 12200);
        auto next = stage.nextAddress();
        CHECK(next && next->world == 4 && next->course == 9);
    } else if (swampRide) {
        CHECK(stage.cleared() && stage.room().viewId == 0 && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && !stage.transfers && !stage.sideExits);
        CHECK(stage.starCoinMask == 7 && stage.coins == 7 && stage.stomps == 7);
        CHECK(stage.player.column() == 4584 && stage.player.row() == 736);
    } else if (sandSpin) {
        CHECK(stage.cleared() && stage.room().viewId == 1 && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.stomps == 1);
        CHECK(stage.transfers == (sandStarsMode ? 4u : 1u) && stage.sideExits == unsigned(sandStarsMode));
        CHECK(stage.starCoinMask == (sandStarsMode ? 7 : 1) && stage.coins == (sandStarsMode ? 22 : 20));
        CHECK(stage.player.column() == 792 && stage.player.row() == 1232);
    } else if (brickRun) {
        CHECK(stage.cleared() && stage.room().brickCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.transfers == 2 && !stage.sideExits);
        CHECK(stage.starCoinMask == 0 && stage.coins == 5 && stage.stomps == 1);
        CHECK(stage.player.column() == 1384 && stage.player.row() == 784);
    } else if (vineRoom) {
        CHECK(stage.cleared() && stage.room().pulseCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && !stage.transfers && stage.sideExits == 2);
        CHECK(stage.starCoinMask == 7 && stage.coins == 22 && stage.stomps == 1);
        CHECK(stage.player.column() == 3384 && stage.player.row() == 480);
    } else if (pulseCaps) {
        CHECK(stage.cleared() && stage.room().pulseCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && !stage.transfers);
        CHECK(stage.starCoinMask == 5 && stage.coins == 10 && stage.stomps == 1);
        CHECK(stage.player.column() == 3384 && stage.player.row() == 480);
    } else if (iceShellMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().viewId == 1 && stage.starCoinMask == 7 && stage.coins == 13 && stage.transfers == 1);
        CHECK(stage.form == Form::Shell && stage.stomps == 7 && stage.goal.timeBonus == 15550);
    } else if (iceFields) {
        CHECK(stage.cleared() && stage.room().iceFields() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().goal && !stage.room().goal->secret && !stage.transfers);
        CHECK(stage.starCoinMask == 7 && stage.coins == 13 && stage.stomps == 7);
        CHECK(stage.player.column() == 4328 && stage.player.row() == 448);
    } else if (spinRiver) {
        CHECK(stage.cleared() && stage.room().spinRiver() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.room().address.area == (riverSecret ? 3u : 2u) && stage.transfers == (riverSecret ? 2u : 1u));
        CHECK(stage.starCoinMask == (riverSecret ? 7u : 3u) && stage.coins == 8 &&
              stage.stomps == (riverSecret ? 2u : 1u));
        CHECK(stage.player.column() == (riverSecret ? 840 : 1448) && stage.player.row() == (riverSecret ? 496 : 480));
    } else if (sharks) {
        CHECK(stage.cleared() && stage.room().sharkCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 4 && stage.starCoinMask == 7 && stage.coins == (sharkShellMode ? 8u : 9u) && !stage.stomps);
        CHECK(stage.form == (sharkShellMode ? Form::Shell : Form::Small));
        if (sharkShellMode) {
            CHECK(stage.storedPower() == Reward::None && stage.goal.points == 400 && stage.goal.timeBonus == 9350);
        }
        CHECK(stage.player.column() == 744 && stage.player.row() == 224);
    } else if (miniStridersMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.form == Form::Mini);
        CHECK(stage.transfers == 6 && stage.starCoinMask == 7 && stage.coins == 20 && stage.stomps == 9);
        CHECK(stage.player.column() == 792 && stage.player.row() == 224 && stage.room().address.area == 2);
        CHECK(stage.goal.points == 100 && stage.goal.timeBonus == 15700 && stage.ticks == 4251);
    } else if (striders) {
        CHECK(stage.cleared() && stage.room().striderCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 4 && stage.starCoinMask == 2 && stage.coins == 15 && stage.stomps == 9);
        CHECK(stage.player.column() == 792 && stage.player.row() == 224);
    } else if (jumpingFish) {
        CHECK(stage.cleared() && stage.room().jumpingFishCourse() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 1 && stage.starCoinMask == 7 && stage.coins == 16 && stage.stomps == 6);
        CHECK(stage.player.column() == 1048 && stage.player.row() == 320);
    } else if (pipeMaze) {
        CHECK(stage.cleared() && stage.room().pipeMaze() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.starCoinMask == (pipeAll ? 7 : 0) && stage.transfers == (pipeAll ? 4u : 0u));
        CHECK(stage.form == Form::Small && !stage.stomps && !stage.alternateExit());
        CHECK(stage.player.column() == 3352 && stage.player.row() == 480 && stage.coins == 3);
    } else if (warp) {
        CHECK(stage.cleared() && !stage.deaths && stage.room().warp && stage.room().warp->world == (spareWarp ? 8u : 5u));
        CHECK(stage.warp.phase == WorldCannon::Hidden && stage.camera().wipePhase() == g3::Camera::blackPhase);
    } else if (rescue) {
        CHECK(stage.room().finalArena() && stage.cleared() && !stage.deaths && stage.doors == 9);
        CHECK(stage.starCoinMask == (castleSteps ? 5u : 7u) && stage.castle.clearedTiles == 20 && stage.player.row() == 416);
    } else if (maze) {
        CHECK(!stage.cleared() && !stage.deaths && stage.atCheckpoint() && stage.doors == 8);
        CHECK(stage.room().finalMaze() && stage.form == Form::Super && stage.starCoinMask == 7);
        CHECK(stage.player.column() == 2624 && stage.player.row() == 416 && !stage.player.vx);
    } else if (burner) {
        CHECK(!stage.cleared() && !stage.deaths && stage.doors == 5 && !stage.door.exitWait);
        CHECK(stage.room().finalHall() && stage.room().viewId == 5 && stage.form == Form::Super);
        CHECK(stage.starCoinMask == 1 && stage.player.column() == 40 && stage.player.row() == 1744);
    } else if (mirror) {
        CHECK(!stage.cleared() && !stage.deaths && stage.doors == 2 && !stage.door.exitWait);
        CHECK(stage.room().finalHall() && stage.room().viewId == 2);
        CHECK(stage.player.column() == 1344 && stage.player.row() == 240);
    } else if (snake) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && !stage.transfers && !stage.sideExits && stage.doors == 1);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.stomps == 3);
        CHECK(stage.player.column() == 387 && stage.player.row() == 464);
        CHECK(stage.coins == (fenceRun ? 33u : 27u) && stage.extraLives == (fenceRun ? 10u : 0u));
        CHECK(stage.starCoinMask == 7 && stage.completedStars == (fenceRun ? 46u : 0u));
        CHECK(stage.goal.timeBonus == 15850 && stage.goal.points == 0);
    } else if (miniEruptionMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.extraLives);
        CHECK(stage.room().eruptionCourse() && stage.transfers == 2 && stage.starCoinMask == 7);
        CHECK(stage.form == Form::Mini && stage.coins == 21 && stage.stomps == 2);
        CHECK(stage.goal.points == 800 && stage.goal.timeBonus == 14900 && stage.storedPower() == Reward::None);
    } else if (eruption) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && !stage.transfers && !stage.sideExits && !stage.doors);
        CHECK(stage.form == Form::Super && stage.stomps == 6);
        CHECK(stage.player.column() == 3880 && stage.player.row() == 464);
        CHECK(stage.coins == (fenceRun ? 3u : 23u) && stage.extraLives == (fenceRun ? 10u : 0u));
        CHECK(stage.starCoinMask == 5 && stage.completedStars == (fenceRun ? 44u : 0u));
        CHECK(stage.goal.timeBonus == 16750 && stage.goal.points == 400);
    } else if (brigade) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && !stage.transfers && !stage.sideExits && !stage.doors);
        CHECK(stage.form == Form::Super && stage.stomps == 10);
        CHECK(stage.player.column() == 5096 && stage.player.row() == 608);
        CHECK(stage.coins == (fenceRun ? 79u : 9u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == 7 && stage.completedStars == (fenceRun ? 41u : 0u));
        CHECK(stage.goal.timeBonus == 16450 && stage.goal.points == 800);
    } else if (volcano) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && !stage.transfers && stage.sideExits == 1 && !stage.doors);
        CHECK(stage.form == Form::Super && stage.stomps == 2);
        CHECK(stage.player.column() == 792 && stage.player.row() == 448);
        CHECK(stage.coins == (fenceRun ? 70u : 5u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == 7 && stage.completedStars == (fenceRun ? 38u : 0u));
        CHECK(stage.goal.timeBonus == 16350 && stage.goal.points == 800);
    } else if (balance) {
        CHECK(stage.cleared() && !stage.deaths && !stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && stage.transfers == 1 && !stage.doors && !stage.sideExits);
        CHECK(stage.form == Form::Small && stage.stomps == 4);
        CHECK(stage.player.column() == 408 && stage.player.row() == 496);
        CHECK(stage.coins == (fenceRun ? 65u : 18u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == 7 && stage.completedStars == (fenceRun ? 35u : 0u));
        CHECK(stage.goal.timeBonus == 13100 && stage.goal.points == 400);
    } else if (dryCastle) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().dryBridge() && !stage.transfers && stage.doors == 1 && !stage.sideExits);
        CHECK(stage.form == Form::Small && !stage.stomps);
        CHECK(stage.player.column() == 1288 && stage.player.row() == 464);
        CHECK(stage.coins == (fenceRun ? 47u : dryAll ? 12u : 13u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == (dryAll ? 7u : 0u) && stage.completedStars == (fenceRun ? 35u : 0u));
        CHECK(stage.goal.timeBonus == (dryAll ? 20850 : 22100) && !stage.goal.points);
    } else if (miniScuttleMode) {
        CHECK(stage.room().scuttleCourse() && stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 2 && stage.starCoinMask == 7 && stage.coins == 25 && stage.stomps == 4);
        CHECK(stage.form == Form::Mini && stage.storedPower() == Reward::None && stage.goal.timeBonus == 11300);
    } else if (scuttle) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().scuttleCourse() && !stage.transfers && !stage.doors && !stage.sideExits);
        CHECK(stage.form == Form::Small && stage.stomps == 4);
        CHECK(stage.player.column() == 4472 && stage.player.row() == 752);
        CHECK(stage.coins == (fenceRun ? 34u : 26u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == 3 && stage.completedStars == (fenceRun ? 33u : 0u));
        CHECK(stage.goal.timeBonus == 12800 && stage.goal.points == 800);
    } else if (moray) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && stage.room().viewId == 1 && stage.transfers == 2);
        CHECK(!stage.doors && !stage.sideExits && stage.form == Form::Small && !stage.stomps);
        CHECK(stage.player.column() == 632 && stage.player.row() == 240);
        CHECK(stage.coins == (fenceRun ? 8u : morayAll ? 15u : 14u) && stage.extraLives == (fenceRun ? 9u : 0u));
        CHECK(stage.starCoinMask == (morayAll ? 7u : 5u) && stage.completedStars == (fenceRun ? 31u : 0u));
        CHECK(stage.goal.timeBonus == (morayAll ? 12900 : 13350) && stage.goal.points == 2000);
    } else if (crusher) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().crusherArena() && stage.boss.phase == TowerBoss::Gone && stage.boss.damage == 0x90);
        CHECK(stage.doors == 1 && !stage.transfers && !stage.sideExits && stage.form == Form::Small);
        CHECK(stage.player.column() == 424 && stage.player.row() == 432 && stage.stomps == (crusherAll ? 7u : 8u));
        CHECK(stage.coins == (fenceRun ? 94u : crusherAll ? 25u : 22u) && stage.extraLives == (fenceRun ? 8u : 0u));
        CHECK(stage.starCoinMask == (crusherAll ? 7u : 0u) && stage.completedStars == (fenceRun ? 31u : 0u));
        CHECK(stage.goal.timeBonus == (crusherAll ? 18500 : 19150) && !stage.goal.points);
    } else if (cisternStarsMode) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.form == Form::Mini && stage.starCoinMask == 7 && stage.transfers == 6);
        CHECK(stage.coins == 12 && stage.goal.points == 200 && stage.goal.timeBonus == 9400);
    } else if (miniCisternMode || miniGlideMode) {
        CHECK(stage.cleared() && !stage.deaths && !stage.remainingFixed() && stage.form == Form::Mini);
        CHECK(stage.room().address.area == 1 && stage.room().viewId == unsigned(miniCisternMode));
        CHECK(stage.atCheckpoint() == miniCisternMode);
        CHECK(stage.transfers == (miniGlideMode ? 2u : 7u) && stage.starCoinMask == (miniGlideMode ? 5u : 6u));
        CHECK(stage.coins == (miniGlideMode ? 9u : 13u) && stage.stomps == (miniGlideMode ? 5u : 0u));
        CHECK(stage.goal.timeBonus == (miniGlideMode ? 11700 : 9950) && stage.goal.points == (miniGlideMode ? 100 : 200));
    } else if (cistern) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && stage.room().viewId == 1 && stage.transfers == 6);
        CHECK(!stage.doors && !stage.sideExits && stage.form == Form::Small);
        CHECK(stage.player.column() == 536 && stage.player.row() == 224 && !stage.stomps);
        CHECK(stage.coins == (fenceRun ? 72u : 12u) && stage.extraLives == (fenceRun ? 8u : 0u));
        CHECK(!stage.starCoinMask && stage.completedStars == (fenceRun ? 31u : 0u));
        CHECK(stage.goal.timeBonus == 10850 && stage.goal.points == 200);
    } else if (graveyard) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().graveyard() && !stage.doors && !stage.transfers);
        CHECK(stage.form == Form::Small && stage.completedStars == (fenceRun ? 29u : 0u));
        CHECK(stage.player.column() == 4136 && stage.player.row() == 736 && stage.stomps == 9);
        CHECK(stage.coins == (fenceRun ? 60u : 7u) + allStars && stage.extraLives == (fenceRun ? 8u : 0u));
        CHECK(stage.starCoinMask == (allStars ? 7u : 6u) && stage.sideExits == (allStars ? 2u : 0u));
        CHECK(stage.goal.timeBonus == (allStars ? 12850u : 13300u));
        CHECK(stage.goal.points == (allStars ? 800u : 2000u));
    } else if (tank) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().tankArena && stage.doors == 2 && !stage.transfers);
        CHECK(stage.form == Form::Small && stage.completedStars == (fenceRun ? 28u : 0u));
        CHECK(stage.player.column() == 941 && stage.player.row() == 496 && !stage.goal.points);
        CHECK(stage.coins == (fenceRun ? 53u : 26u) && stage.extraLives == (fenceRun ? 8u : 0u));
        CHECK(stage.starCoinMask == 2 && stage.goal.timeBonus == 20400 && stage.stomps == 11);
    } else if (spinCliffs) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().spinCliffs() && stage.room().address.area == 3 && stage.transfers == 2);
        CHECK(stage.form == Form::Small && stage.completedStars == (fenceRun ? 25u : 0u));
        CHECK(stage.player.column() == 1704 && stage.player.row() == 672 && stage.goal.points == 400);
        CHECK(stage.coins == (fenceRun ? 27u : 48u) && stage.extraLives == (fenceRun ? 8u : 0u));
        CHECK(stage.starCoinMask == 7 && stage.goal.timeBonus == 14150 && stage.stomps == 1);
    } else if (whirlpool || lavaTower) {
        CHECK(stage.cleared() && !stage.deaths && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.form == Form::Small && stage.completedStars == (fenceRun ? 22u : 0u));
        if (whirlpool) {
            CHECK(stage.room().whirlpoolCourse() && stage.room().viewId == 1);
            CHECK(stage.player.column() == 552 && stage.player.row() == 240 && stage.goal.points == 400);
            CHECK(stage.transfers == 5 && stage.sideExits == 1 && stage.starCoinMask == 7);
            CHECK(stage.coins == (fenceRun ? 79u : 18u) && stage.goal.timeBonus == 12550);
        } else {
            CHECK(stage.room().lavaArena() && stage.boss.phase == TowerBoss::Gone);
            CHECK(stage.player.column() == 476 && stage.player.row() == 467 && stage.stomps == 5);
            CHECK(stage.coins == (fenceRun ? 61u : 8u) && stage.goal.timeBonus == (fenceRun ? 18100 : 18500));
        }
    } else if (firebars) {
        CHECK(stage.room().firebarCourse() && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == 3880 && stage.player.row() == 480 && stage.room().viewId == 2);
        CHECK(stage.transfers == (fenceRun ? 2u : 4u) && stage.starCoinMask == (fenceRun ? 0u : 4u));
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.goal.points == (fenceRun ? 400 : 400));
        CHECK(stage.coins == (fenceRun ? 52u : 15u) && stage.completedStars == (fenceRun ? 22u : 0u));
        CHECK(!stage.remainingFixed() && stage.goal.timeBonus == (fenceRun ? 10750 : 10250));
    } else if (forest) {
        CHECK(stage.room().pipeForest() && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == 3272 && stage.player.row() == 768 && stage.room().address.area == 1);
        CHECK(stage.transfers == (fenceRun ? 4u : 6u) && stage.starCoinMask == (fenceRun ? 0u : 2u));
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.goal.points == (fenceRun ? 100 : 800));
        CHECK(stage.coins == (fenceRun ? 34u : 23u) && stage.completedStars == (fenceRun ? 22u : 0u));
        CHECK(!stage.remainingFixed() && stage.goal.timeBonus == (fenceRun ? 17550 : 17450));
    } else if (tower6) {
        CHECK(stage.room().tiltPlatform && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == (fenceRun ? 374 : 369) && stage.player.row() == (fenceRun ? 436 : 439));
        CHECK(stage.boss.phase == TowerBoss::Gone && stage.boss.damage == 0x90 && stage.doors == 3);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.stomps == 3);
        CHECK(stage.coins == (fenceRun ? 5u : 12u) && stage.completedStars == (fenceRun ? 22u : 0u));
        CHECK(!stage.starCoinMask && !stage.remainingFixed() && stage.goal.timeBonus == (fenceRun ? 21350 : 21850));
    } else if (tideCloudsMode) {
        CHECK(stage.room().tideCourse() && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == 2536 && stage.player.row() == 208 && stage.transfers == 3);
        CHECK(stage.sideExits == 1 && stage.form == Form::Small && stage.coins == 30 && stage.extraLives == 1);
        CHECK(!stage.starCoinMask && !stage.remainingFixed() && stage.goal.timeBonus == 17350);
    } else if (tide) {
        CHECK(stage.room().tideCourse() && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == 2536 && stage.player.row() == 208 && stage.transfers == 2);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (fenceRun ? 90u : 28u) && stage.completedStars == (fenceRun ? 22u : 0u));
        CHECK(!stage.starCoinMask && !stage.remainingFixed() && stage.goal.timeBonus == (fenceRun ? 20750 : 20800));
    } else if (miniCliffMode || cliffHangMode) {
        CHECK(stage.room().cliffCourse() && stage.cleared() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.player.column() == 4296 && stage.player.row() == 480 && !stage.remainingFixed());
        CHECK(stage.form == (miniCliffMode ? Form::Mini : Form::Small));
        CHECK(stage.transfers == (miniCliffMode ? 2u : 0u) && stage.starCoinMask == (miniCliffMode ? 0u : 4u));
        CHECK(stage.coins == (miniCliffMode ? 12u : 10u) && stage.stomps == (miniCliffMode ? 2u : 3u));
        CHECK(stage.goal.timeBonus == (miniCliffMode ? 12300 : 12850));
    } else if (cliff) {
        CHECK(stage.room().cliffCourse() && stage.cleared() && !stage.deaths && stage.atCheckpoint());
        CHECK(stage.player.column() == 4296 && stage.player.row() == 480 && stage.stomps == 3);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (fenceRun ? 74u : 10u) && stage.completedStars == (fenceRun ? 22u : 0u));
        CHECK(!stage.starCoinMask && !stage.remainingFixed() && stage.goal.timeBonus == 12950);
    } else if (petey) {
        CHECK(stage.room().peteyRoom() && stage.cleared() && stage.petey.damage == 90);
        CHECK(stage.doors == 1 && stage.petey.phase == Petey::Victory && !stage.deaths);
        CHECK(stage.player.column() == 789 && stage.player.row() == 480 && stage.stomps == 13);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (fenceRun ? 59u : 21u) && stage.completedStars == (fenceRun ? 21u : 0u));
        CHECK(stage.starCoinMask == 1 && !stage.remainingFixed());
    } else if (caps) {
        CHECK(stage.room().mushroomRun() && stage.atCheckpoint() && stage.starCoinMask == 4 && stage.stomps == 6);
        CHECK(stage.cleared() && !stage.deaths && stage.goal.timeBonus == 10600 && stage.goal.points == 200);
        CHECK(stage.coins == (fenceRun ? 36u : 12u) && stage.completedStars == (fenceRun ? 20u : 0u));
        CHECK(stage.player.column() == 4120 && stage.player.row() == 480);
    } else if (manorSecretMode || manorStarsMode) {
        CHECK(stage.room().ghostExit() && stage.room().viewId == 1 && stage.alternateExit());
        CHECK(stage.cleared() && !stage.deaths && stage.goal.points == 400);
        if (manorStarsMode) {
            CHECK(stage.doors == 4 && stage.coins == 21 && stage.starCoinMask == 7);
            CHECK(stage.stomps == 5 && stage.goal.timeBonus == 13000);
        } else {
            CHECK(stage.doors == 2 && stage.coins == 22 && stage.starCoinMask == 4);
            CHECK(stage.stomps == 2 && stage.goal.timeBonus == 14650);
        }
        CHECK(stage.player.column() == 712 && stage.player.row() == 240);
    } else if (manor) {
        CHECK(stage.room().winterHouse() && stage.room().ghostExit() && !stage.room().goal->secret);
        CHECK(stage.cleared() && stage.doors == 1 && !stage.deaths && stage.goal.timeBonus == 15350);
        CHECK(stage.coins == (fenceRun ? 22u : 40u) && stage.completedStars == (fenceRun ? 20u : 0u));
        CHECK(stage.player.column() == 1992 && stage.player.row() == 224);
    } else if (iceGate) {
        CHECK(stage.room().iceCastleHall() && stage.atCheckpoint() && stage.starCoinMask == 1);
        CHECK(stage.stomps == 10 && stage.coins == 21 && !stage.deaths && !stage.cleared());
        CHECK(stage.player.column() == 5040 && stage.player.row() == 384);
    } else if (shaft) {
        CHECK(stage.room().winterHouse() && stage.room().ghostExit() && stage.room().goal->secret);
        CHECK(stage.cleared() && stage.doors == 1 && stage.coins == 15 && !stage.deaths);
        CHECK(stage.player.column() == 712 && stage.player.row() == 240);
    } else if (tower5) {
        CHECK(stage.room().liftArena() && stage.room().towerBoss && stage.boss.damage == 0x90);
        CHECK(stage.cleared() && !stage.deaths && !stage.seconds());
        CHECK(stage.doors == 1 && stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (fenceRun ? 71u : 12u) && stage.completedStars == (fenceRun ? 18u : 0u));
        CHECK(stage.starCoinMask == 2);
    } else if (glide) {
        CHECK(stage.room().iceHills() && stage.room().viewId == 0 && stage.room().address.area == 1);
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.seconds());
        CHECK(stage.transfers == 0 && stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (fenceRun ? 84u : 7u) && stage.completedStars == (fenceRun ? 19u : 0u));
        CHECK(stage.starCoinMask == 1);
    } else if (frostSecretMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.room().viewId == 2);
        CHECK(stage.starCoinMask == 6 && stage.transfers == 4 && !stage.deaths);
        CHECK(stage.goal.points == 800 && stage.goal.timeBonus == 17150);
        auto next = stage.nextAddress();
        CHECK(next && next->world == 5 && next->course == 3);
    } else if (frost) {
        CHECK(stage.room().frostCourse() && stage.room().viewId == 0 && stage.room().address.area == 1);
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && !stage.seconds());
        CHECK(stage.transfers == 2 && stage.form == (fenceRun ? Form::Super : Form::Small));
    } else if (snow) {
        CHECK(stage.room().snowCourse() && stage.cleared() && stage.atCheckpoint());
        CHECK(stage.player.column() == 4792 && stage.player.row() == 480 && !stage.seconds());
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.coins == (fenceRun ? 53u : 10u));
        CHECK(stage.completedStars == (fenceRun ? 18u : 0u));
    } else if (skipper) {
        CHECK(stage.room().skipperRoom() && stage.cleared() && stage.skipper.damage == 90);
        CHECK(stage.player.column() == 1029 && stage.player.row() == 336 && !stage.seconds());
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small) && stage.coins == (fenceRun ? 41u : 13u));
        CHECK(stage.completedStars == (fenceRun ? 18u : 0u));
    } else if (skewers) {
        CHECK(stage.room().skewerHall() && stage.atCheckpoint() && !stage.cleared());
        CHECK(stage.player.column() == (castleGate ? 3608
                                        : whomps   ? 1919
                                                   : 1412) &&
              stage.player.row() == (castleGate ? 480
                                     : whomps   ? 384
                                                : 448) &&
              stage.player.grounded);
        CHECK(stage.form == (fenceRun ? Form::Super : Form::Small));
        CHECK(stage.coins == (castleGate ? (fenceRun ? 41u : 13u) : (fenceRun ? 33u : 6u)) &&
              stage.completedStars == (fenceRun ? 18u : 0u));
    } else if (shortcut) {
        CHECK(stage.room().ghostExit() && stage.cleared() && !stage.transfers && stage.doors == 5);
        CHECK(stage.room().viewId == 1 && stage.room().goal && stage.room().goal->secret);
        CHECK(stage.goal.points == 200 && !stage.goal.oneUp && stage.goal.timeBonus == 14950);
        CHECK(stage.player.x == 744 * Body::unit && stage.player.y == 224 * Body::unit);
        CHECK(stage.form == Form::Super && stage.ticks == 4950 && !stage.remainingFixed());
        CHECK(stage.coins == (fenceRun ? 27u : 18u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.starCoinMask == 3 && stage.stomps == 4);
    } else if (haunt) {
        CHECK(stage.room().ghostExit() && stage.cleared() && !stage.transfers && stage.doors == 6);
        CHECK(stage.room().goal && !stage.room().goal->secret && stage.goal.oneUp && stage.goal.timeBonus == 14200);
        CHECK(stage.player.x == 1672 * Body::unit + Body::unit / 2 && stage.player.y == 208 * Body::unit);
        CHECK(stage.form == Form::Super && stage.ticks == 5642 && !stage.remainingFixed());
        CHECK(stage.coins == (fenceRun ? 27u : 18u) && stage.extraLives == (fenceRun ? 5u : 1u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.starCoinMask == 3 && stage.stomps == 4);
    } else if (stairwell) {
        CHECK(stage.room().ghostStairwell() && !stage.cleared() && !stage.transfers && stage.doors == 5);
        CHECK(stage.player.x == 216 * Body::unit && stage.player.y == 960 * Body::unit && stage.player.grounded);
        CHECK(stage.form == Form::Super && stage.ticks == 4415 && stage.remainingFixed() == 1228816);
        CHECK(stage.coins == (fenceRun ? 27u : 18u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.starCoinMask == 3 && stage.stomps == 4);
    } else if (gallery) {
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 4);
        CHECK(stage.player.x == 1608 * Body::unit && stage.player.y == 960 * Body::unit && stage.player.grounded);
        CHECK(stage.form == Form::Super && stage.ticks == 3037 && stage.remainingFixed() == 1355500);
        CHECK(stage.coins == (fenceRun ? 27u : 18u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.starCoinMask == 3 && stage.stomps == 4);
    } else if (pumpkin) {
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 4);
        CHECK(stage.player.x == 1920 * Body::unit && stage.player.y == 1264 * Body::unit && stage.player.grounded);
        CHECK(stage.form == Form::Super && stage.ticks == 2037 && stage.remainingFixed() == 1447500);
        CHECK(stage.coins == (fenceRun ? 27u : 18u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.starCoinMask == 1 && stage.stomps == 4);
    } else if (parlor) {
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 2);
        CHECK(stage.player.x == 7433181 && stage.player.y == 1264 * Body::unit && stage.player.grounded);
        CHECK(stage.form == Form::Super && stage.ticks == 1427 && stage.remainingFixed() == 1503436);
        CHECK(stage.coins == (fenceRun ? 19u : 10u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && !stage.starCoinMask);
    } else if (stairs) {
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.atCheckpoint() && !stage.transfers);
        CHECK(stage.player.x == 5837002 && stage.player.y == 1200 * Body::unit && stage.player.grounded);
        CHECK(stage.ticks == 1046 && stage.remainingFixed() == 1542168 && !stage.starCoinMask);
        CHECK(stage.coins == (fenceRun ? 19u : 10u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && !stage.stairs.raised && stage.stairs.step == 3);
    } else if (foyer) {
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.atCheckpoint() && !stage.transfers);
        CHECK(stage.player.x == 1691600 && stage.player.y == 1216 * Body::unit && stage.player.grounded);
        CHECK(stage.ticks == 407 && stage.remainingFixed() == 1600956 && !stage.deaths && !stage.starCoinMask);
        CHECK(stage.coins == (fenceRun ? 9u : 0u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 16u : 0u) && stage.sandButtons.front().remaining == 364);
    } else if (lagoonStarsMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.deaths && stage.transfers == 4);
        CHECK(stage.starCoinMask == 7 && stage.coins == 50 && !stage.stomps && stage.goal.timeBonus == 18850);
    } else if (lagoon) {
        CHECK(stage.cleared() && stage.room().reefCourse() && stage.room().address.area == 1 && stage.atCheckpoint());
        CHECK(stage.player.x == 760 * Body::unit && stage.player.y == 224 * Body::unit && !stage.swimming);
        CHECK(stage.transfers == 2 && stage.ticks == 4299 && !stage.remainingFixed());
        CHECK(stage.coins == (fenceRun ? 9u : 16u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u) && stage.starCoinMask == 1 && !stage.deaths);
        CHECK(stage.goal.points == 200 && stage.goal.timeBonus == 20700 && !stage.goal.oneUp);
    } else if (surge) {
        CHECK(stage.room().reefCourse() && stage.room().address.area == 2 && stage.room().underwater);
        CHECK(stage.player.x == 7015104 && stage.player.y == 142400 && stage.swimming && stage.atCheckpoint());
        CHECK(stage.transfers == 1 && stage.ticks == 2063 && stage.remainingFixed() == 1858296);
        CHECK(stage.coins == (fenceRun ? 0u : 7u) && stage.extraLives == (fenceRun ? 4u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u) && stage.starCoinMask == 1 && !stage.deaths);
    } else if (coral) {
        CHECK(stage.room().reefCourse() && stage.room().address.area == 2 && stage.room().underwater);
        CHECK(stage.player.x == 1224 * Body::unit && stage.player.y == 496 * Body::unit && stage.player.grounded);
        CHECK(stage.transfers == 1 && stage.ticks == 1519 && stage.remainingFixed() == 1908344);
        CHECK(stage.coins == (fenceRun ? 97u : 4u) && stage.extraLives == (fenceRun ? 3u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u) && stage.starCoinMask == 1 && !stage.deaths);
    } else if (reef) {
        CHECK(stage.room().reefCourse() && stage.room().address.area == 2 && stage.room().underwater);
        CHECK(stage.player.x == 1222320 && stage.player.y == 700256 && stage.swimming);
        CHECK(stage.transfers == 1 && stage.ticks == 359 && stage.remainingFixed() == 2015064);
        CHECK(stage.bloopers.size() == 1 && stage.bloopers[0].rises == 2);
        CHECK(stage.coins == (fenceRun ? 94u : 1u) && stage.extraLives == (fenceRun ? 3u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u) && !stage.starCoinMask);
    } else if (towerAll) {
        CHECK(stage.room().netArena() && stage.cleared() && !stage.dying() && !stage.deaths);
        CHECK(stage.boss.phase == TowerBoss::Gone && stage.boss.damage == 0x90 && stage.stomps == 3);
        CHECK(stage.form == Form::Super && stage.storedPower() == Reward::None && stage.starCoinMask == 7);
        CHECK(stage.doors == 3 && stage.ticks == 5135 && stage.goal.timeBonus == 19950 && stage.coins == 1);
    } else if (tower3) {
        CHECK(stage.room().netArena() && stage.cleared() && !stage.dying() && !stage.atCheckpoint());
        CHECK(stage.boss.phase == TowerBoss::Gone && stage.boss.damage == 0x90 && stage.stomps == 2);
        CHECK(stage.player.x == 1579936 && stage.player.y == 448 * Body::unit && stage.player.grounded);
        CHECK(stage.doors == 3 && stage.ticks == 3328 && stage.goal.timeBonus == 22050 && !stage.seconds());
        CHECK(stage.coins == (fenceRun ? 93u : 0u) && stage.extraLives == (fenceRun ? 3u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u) && !stage.starCoinMask);
    } else if (fence) {
        CHECK(stage.room().netTower() && !stage.atCheckpoint() && !stage.cleared() && !stage.dying());
        CHECK(!stage.net.turning && !stage.stomps && !stage.starCoinMask);
        CHECK(stage.net.active == !loft && stage.net.behind == !loft);
        if (loft) {
            CHECK(stage.doors == 2 && stage.room().viewId == 3 && stage.player.grounded);
            CHECK(stage.player.x == 1064 * Body::unit && stage.player.y == 1120 * Body::unit);
            CHECK(stage.ticks == 1856 && stage.seconds() == 459);
        } else if (doorway) {
            CHECK(stage.doors == 1 && stage.room().viewId == 2 && !stage.net.flipped);
            CHECK(stage.player.x == 202640 && stage.player.y == 1864 * Body::unit);
            CHECK(stage.ticks == 1361 && stage.seconds() == 470);
        } else {
            CHECK(stage.net.flipped && !stage.doors);
            int x = dodge ? 1382 * Body::unit + Body::unit / 2 : 1360 * Body::unit;
            CHECK(stage.player.x == x && stage.player.y == (dodge ? 2088 : 2248) * Body::unit);
            CHECK(stage.ticks + 1 == (dodge ? Controls::dodgeTicks : Controls::fenceTicks));
            CHECK(stage.seconds() == (dodge ? 485u : 487u));
        }
        CHECK(stage.coins == (fenceRun ? 93u : 0u) && stage.extraLives == (fenceRun ? 3u : 0u));
        CHECK(stage.completedStars == (fenceRun ? 15u : 0u));
    } else if (skywayAll || coastAll) {
        CHECK(stage.cleared() && !stage.alternateExit() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.starCoinMask == 7 && stage.transfers == (coastAll ? 4u : 2u));
        CHECK(stage.coins == (coastAll ? 12u : 10u) && stage.stomps == (coastAll ? 0u : 2u));
        CHECK(stage.form == (coastAll ? Form::Super : Form::Small) && stage.storedPower() == Reward::None);
        CHECK(stage.goal.points == (coastAll ? 200 : 800) && stage.goal.timeBonus == (coastAll ? 9250 : 17200));
    } else if (skywaySecretMode) {
        CHECK(stage.room().treetopsCourse() && stage.room().viewId == 2 && stage.alternateExit());
        CHECK(stage.cleared() && stage.transfers == 2 && stage.coins == 7 && stage.starCoinMask == 2);
        CHECK(stage.player.column() == 5096 && stage.player.row() == 1248);
        CHECK(stage.goal.timeBonus == 17950 && stage.goal.points == 400);
    } else if (skyway) {
        CHECK(stage.room().treetopsCourse() && stage.atCheckpoint() && stage.cleared());
        CHECK(stage.ticks == 2898 && stage.stomps == 2 && stage.starCoinMask == 2);
        CHECK(stage.coins == (treetopsRun ? 93u : 11u) && stage.extraLives == (treetopsRun ? 3u : 0u));
        CHECK(stage.completedStars == (treetopsRun ? 14u : 0u));
        CHECK(stage.goal.timeBonus == 17250 && stage.goal.points == 800 && !stage.goal.oneUp);
        CHECK(stage.player.x == 21790720 && stage.player.y == 1966080);
    } else if (treetops) {
        CHECK(stage.room().treetopsCourse() && stage.atCheckpoint() && !stage.cleared() && !stage.dying());
        CHECK(stage.ticks == 739 && stage.stomps == 1 && stage.seconds() == 384);
        CHECK(stage.coins == (treetopsRun ? 85u : 3u) && stage.extraLives == (treetopsRun ? 3u : 0u));
        CHECK(stage.completedStars == (treetopsRun ? 14u : 0u));
        CHECK(stage.player.x == 7750009 && stage.player.y == 1966080);
    } else if (coast) {
        CHECK(stage.cleared() && stage.room().coastCourse() && stage.transfers == 2 && !stage.doors);
        CHECK(stage.room().address.area == 1 && stage.room().viewId == 1 && stage.atCheckpoint());
        CHECK(stage.ticks == 4351 && !stage.seconds() && !stage.starCoinMask && !stage.stomps);
        CHECK(stage.goal.points == 400 && !stage.goal.oneUp && stage.goal.timeBonus == 10650);
        CHECK(stage.coins == (shoreRun ? 82u : 4u) && stage.extraLives == (shoreRun ? 3u : 0u));
        CHECK(stage.completedStars == (shoreRun ? 14u : 0u));
        CHECK(stage.player.x == 1998848 && stage.player.y == 917504);
    } else if (swimHit) {
        CHECK(!stage.dying() && !stage.ticks && !stage.transfers && stage.atCheckpoint());
        CHECK(stage.room().underwater && stage.room().address.area == 2 && stage.coins == 2);
        CHECK(stage.player.x == 5341184 && stage.player.y == 2031616 && stage.seconds() == 300);
    } else if (shore || shoreRun) {
        CHECK(!stage.cleared() && stage.room().underwater && stage.swimming && stage.transfers == 1);
        CHECK(stage.room().coastCourse() && !stage.starCoinMask && stage.atCheckpoint() == (shoal || jets));
        if (jets) {
            CHECK(stage.ticks == 2756 && stage.seconds() == 239);
            CHECK(stage.player.x == 10784128 && stage.player.y == 2008384);
        } else if (shoal) {
            CHECK(stage.ticks == 1556 && stage.fish.size() == 3);
            CHECK(stage.player.x == 5407264 && stage.player.y == 1607488);
        } else {
            CHECK(stage.ticks == 356 && stage.fish.size() == 5);
            CHECK(stage.player.x == 1345984 && stage.player.y == 1805456);
        }
        CHECK(stage.completedStars == (shoreRun ? 14u : 0u) &&
              stage.coins == (shoreRun ? 78u : 0u) + unsigned(shoal) + 2 * unsigned(jets));
        CHECK(stage.extraLives == (shoreRun ? 3u : 0u));
    } else if (allSkyStars) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.starCoinMask == 7 && !stage.deaths);
        CHECK(stage.room().address.area == 1 && stage.transfers == 1 && stage.sideExits == 1);
        CHECK(stage.form == Form::Small && stage.coins == 23 && stage.stomps == 4);
        CHECK(stage.goal.points == 1000 && stage.goal.timeBonus == 16950);
    } else if (allRidgeStars) {
        CHECK(stage.cleared() && stage.form == Form::Super && stage.starCoinMask == 7);
        CHECK(stage.room().address.area == 1 && stage.transfers == 4 && !stage.deaths);
    } else if (narrow) {
        CHECK(stage.cleared() && stage.form == Form::Mini && stage.starCoinMask == 5);
        CHECK(stage.room().address.area == 1 && stage.transfers == 2 && !stage.deaths);
    } else if (mini) {
        CHECK(stage.cleared() && stage.room().mummyRoom() && stage.form == Form::Mini);
        CHECK(stage.worm.damage == 150 && !stage.worm.stomped && stage.worm.pounded);
        auto next = stage.nextAddress();
        CHECK(next && next->world == 4 && next->course == 1 && !stage.deaths && stage.doors == 2);
    } else if (mummy) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.transfers && stage.doors == 2);
        CHECK(stage.room().mummyRoom() && stage.ticks == 4728 && !stage.seconds());
        CHECK(stage.goal.timeBonus == 21200 && !stage.goal.points && !stage.goal.oneUp);
        CHECK(stage.completedStars == (ironRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (ironRun ? 78u : 17u) && stage.extraLives == (ironRun ? 3u : 0u));
        CHECK(stage.stomps == 2 && stage.player.column() == 1012 && stage.player.y == 1900544);
    } else if (tomb) {
        CHECK(!stage.cleared() && stage.atCheckpoint() && !stage.transfers && stage.doors == 2);
        CHECK(stage.room().mummyRoom() && stage.ticks == 3137 && stage.seconds() == 430);
        CHECK(stage.completedStars == (ironRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (ironRun ? 78u : 17u) && stage.extraLives == (ironRun ? 3u : 0u));
        CHECK(stage.stomps == 1 && stage.player.x == 2457424 && stage.player.y == 1900544);
    } else if (iron || ironRun) {
        CHECK(!stage.cleared() && stage.atCheckpoint() && !stage.transfers && stage.doors == 1);
        CHECK(stage.room().batteryHall() && stage.ticks == (barrage ? 2044u : 1366u));
        CHECK(stage.completedStars == (ironRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (ironRun ? 75u : 14u) && stage.extraLives == (ironRun ? 3u : 0u));
        if (barrage) {
            CHECK(stage.stomps == 1 && stage.player.x == 3911024 && stage.player.y == 1675595);
            CHECK(stage.dunes.front().fraction == 3834 && stage.ironBalls.size() == 1);
        } else {
            CHECK(!stage.stomps && stage.player.column() == 64 && stage.player.row() == 384);
        }
    } else if (drift || driftRun) {
        CHECK(stage.cleared() && !stage.atCheckpoint() && stage.transfers == 2 && !stage.doors);
        CHECK(stage.room().skyLiftCourse() && stage.room().address.area == 1 && stage.room().goal);
        CHECK(stage.goal.timeBonus == 6200 && stage.goal.points == 200 && !stage.seconds() && stage.ticks == 8301);
        CHECK(stage.completedStars == (driftRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (driftRun ? 61u : 13u) && stage.extraLives == (driftRun ? 3u : 0u));
        CHECK(!stage.stomps && stage.player.column() == 1768 && stage.player.row() == 496);
    } else if (blocks || blocksRun) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.transfers == 1 && !stage.doors);
        CHECK(stage.room().blockCourse() && stage.room().address.area == 2);
        CHECK(stage.goal.timeBonus == 18200 && !stage.seconds() && stage.ticks == 2056);
        CHECK(stage.completedStars == (blocksRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (blocksRun ? 48u : 17u) && stage.extraLives == (blocksRun ? 3u : 0u));
        CHECK(!stage.stomps && stage.player.column() == 1256 && stage.player.row() == 480);
    } else if (boardThrowMode) {
        const auto &board = stage.boardMotion;
        CHECK(stage.room().wheelRoom() && !stage.deaths && !stage.dying() && !stage.cleared());
        CHECK(board.active && !board.carried && board.body.grounded && !board.landingsLeft);
        CHECK(board.body.column() == 1170 && board.body.row() == 672);
        CHECK(stage.player.column() == 1161 && stage.player.row() == 637 && stage.player.vy == -0x4000);
    } else if (wheelBonusMode) {
        CHECK(stage.cleared() && !stage.atCheckpoint() && stage.transfers == 1 && stage.doors == 3);
        CHECK(stage.room().secondTower() && stage.room().address.area == 3 && stage.boss.phase == TowerBoss::Gone);
        CHECK(stage.goal.timeBonus == 10650 && !stage.seconds() && stage.ticks == 4502);
        CHECK(stage.starCoinMask == 2 && stage.coins == 20 && !stage.extraLives && stage.stomps == 3);
    } else if (wheels || wheelsRun) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.transfers == 2 && stage.doors == 1);
        CHECK(stage.room().secondTower() && stage.room().address.area == 3 && stage.boss.phase == TowerBoss::Gone);
        CHECK(stage.goal.timeBonus == 11200 && !stage.seconds() && stage.ticks == 4053);
        CHECK(stage.completedStars == (wheelsRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (wheelsRun ? 31u : 23u) && stage.extraLives == (wheelsRun ? 3u : 0u));
        CHECK(stage.stomps == 2 && stage.player.column() == 353 && stage.player.row() == 448);
    } else if (tinyOasis) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.form == Form::Mini);
        CHECK(stage.transfers == 1 && stage.room().viewId == 1 && !stage.deaths && stage.goal.points == 800);
        auto next = stage.nextAddress();
        CHECK(next && next->world == 2 && next->course == 6);
    } else if (starsOasis) {
        CHECK(stage.cleared() && !stage.alternateExit() && stage.atCheckpoint() && !stage.deaths);
        CHECK(stage.transfers == 2 && stage.room().address.area == 1 && stage.room().viewId == 0);
        CHECK(stage.starCoinMask == 7 && stage.totalStars() == 3 && stage.coins == 4 && stage.stomps == 4);
        CHECK(stage.goal.points == 400 && stage.goal.timeBonus == 14550 && stage.ticks == 5326);
        CHECK(stage.player.column() == 4696 && stage.player.row() == 480 && stage.form == Form::Small);
    } else if (oasis || oasisRun) {
        CHECK(stage.room().duneCourse() && stage.cleared() && stage.atCheckpoint() && !stage.transfers);
        CHECK(stage.goal.points == 400 && stage.goal.timeBonus == 16750 && !stage.seconds() && stage.ticks == 3381);
        CHECK(stage.completedStars == (oasisRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (oasisRun ? 8u : 2u) && stage.extraLives == (oasisRun ? 3u : 0u));
        CHECK(stage.stomps == 5 && stage.player.column() == 4696 && stage.player.row() == 480);
    } else if (drainSecretMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.atCheckpoint());
        CHECK(stage.room().address.area == 1 && stage.room().viewId == 2);
        CHECK(stage.transfers == 1 && stage.sideExits == 2 && !stage.starCoinMask);
        CHECK(stage.coins == 22 && !stage.extraLives && !stage.stomps && !stage.deaths);
        CHECK(stage.goal.points == 800 && stage.goal.timeBonus == 21200);
    } else if (drain || drainRun) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.transfers == 1 && stage.sideExits == 3);
        CHECK(stage.room().sewerCourse() && stage.room().address.area == 1 && stage.room().viewId == 1);
        CHECK(stage.goal.points == 800 && stage.goal.timeBonus == 20200 && !stage.seconds() && stage.ticks == 4736);
        CHECK(stage.completedStars == (drainRun ? 14u : 0u) && !stage.starCoinMask);
        CHECK(stage.coins == (drainRun ? 6u : 19u) && stage.extraLives == (drainRun ? 3u : 0u));
        CHECK(stage.slideHits == 5 && !stage.stomps && !stage.deaths);
    } else if (flood || floodRun) {
        CHECK(!stage.cleared() && stage.atCheckpoint() && stage.transfers == 1 && stage.sideExits == 2 &&
              !stage.starCoinMask);
        CHECK(stage.room().viewId == 2 && stage.room().address.area == 2 && stage.seconds() == 432);
        CHECK(stage.completedStars == (floodRun ? 14u : 0u) && stage.coins == (floodRun ? 96u : 9u));
        CHECK(stage.player.x == 7446400 && stage.player.y == 7143424 && stage.ticks == 3049);
        CHECK(stage.slideHits == 5 && !stage.stomps);
    } else if (sewer || sewerRun) {
        CHECK(!stage.cleared() && stage.atCheckpoint() && stage.transfers == 1 && stage.sideExits == 1 &&
              !stage.starCoinMask);
        CHECK(stage.room().viewId == 1 && stage.room().address.area == 2 && stage.seconds() == 460);
        CHECK(stage.completedStars == (sewerRun ? 14u : 0u) && stage.coins == (sewerRun ? 87u : 0u));
        CHECK(stage.player.x == 7611440 && stage.player.y == 1245184 && stage.ticks == 1812);
        CHECK(stage.slideHits == 5 && !stage.stomps);
    } else if (chute || chuteRun) {
        CHECK(!stage.cleared() && !stage.atCheckpoint() && stage.transfers == 1 && !stage.starCoinMask);
        CHECK(stage.room().slideChute && stage.room().address.area == 2 && stage.seconds() == 483);
        CHECK(stage.completedStars == (chuteRun ? 14u : 0u) && stage.coins == (chuteRun ? 87u : 0u));
        CHECK(stage.player.x == 2836240 && stage.player.y == 3801088 && stage.ticks == 786);
        CHECK(stage.slideHits == 5 && !stage.stomps && !stage.gateAges[1]);
        CHECK(std::ranges::count(stage.openManholes, true) == 1);
    } else if (cloudStarsMode) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.transfers == 2 && stage.starCoinMask == 7);
        CHECK(stage.room().cloudCourse() && stage.room().address.area == 1 && !stage.seconds());
        CHECK(stage.form == native::Form::Fire && !stage.deaths && !stage.stomps && stage.coins == 43);
        CHECK(stats.partialActorPasses && stats.retainedActors);
    } else if (cloud || cloudRun) {
        CHECK(stage.cleared() && stage.atCheckpoint() && !stage.transfers && !stage.starCoinMask && !stage.deaths);
        CHECK(stage.room().cloudCourse() && stage.room().address.area == 1 && !stage.seconds());
        CHECK(stage.completedStars == (cloudRun ? 14u : 0u) && stage.coins == (cloudRun ? 87u : 6u));
        CHECK(stage.stomps == 1 && stage.goal.timeBonus == 18400 && stage.goal.points == 100 && stage.ticks == 1895);
        CHECK(stats.partialActorPasses && stats.retainedActors);
    } else if (desert || dunes) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.transfers == 1);
        CHECK(stage.starCoinMask == (desertStarsMode ? 7u : 1u));
        CHECK(stage.room().address.world == 2 && stage.room().address.area == 2 && !stage.seconds());
        CHECK(stage.completedStars == (dunes ? 13u : 0u) && stage.coins == (dunes ? 81u : desertStarsMode ? 21u : 24u));
        CHECK(stage.goal.timeBonus == 13100 && stage.goal.points == 800);
        CHECK(stage.ticks == (desertStarsMode ? 2183 : 2159));
        // This sky has no near-layer mask. Unchanged instances still
        // survive partial redraws while the flag and player animate.
        CHECK(stats.partialActorPasses && stats.retainedActors);
    } else if (clear || bridge) {
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.doors == 1 && stage.starCoinMask == (castleAll ? 7u : 2u));
        CHECK(stage.room().address.area == 3 && stage.coins == (clear ? 57u : castleAll ? 20u : 16u) && stage.stomps == 2 &&
              !stage.seconds());
        CHECK(stage.completedStars == (clear ? 12u : 0u) && stage.extraLives == (clear ? 2u : 0u));
        CHECK(stage.goal.timeBonus == (castleAll ? 21500 : 22350) && stage.player.column() == 1288 && stage.player.row() == 464);
        CHECK(stats.reusedActorMasks && stats.partialActorPasses && stats.retainedActors);
    } else if (stars) {
        CHECK(!stage.cleared() && stage.atCheckpoint() && stage.transfers == 2 && stage.starCoinMask == 7);
        CHECK(stage.room().address.area == 1 && stage.coins == 20 && stage.stomps == 2 && stage.seconds() == 438);
        CHECK(stage.player.column() == 4278 && stage.player.row() == 432 && !stage.player.vx);
        CHECK(stats.reusedActorMasks && stats.partialActorPasses && stats.retainedActors);
    } else if (castle || hall) {
        CHECK(!stage.cleared() && stage.room().address.course == 8 && stage.atCheckpoint() && stage.starCoinMask == 2 &&
              stage.stomps == 2 && stage.player.column() == 4280 && stage.player.row() == 432 && !stage.player.vx &&
              stage.seconds() == 456);
        CHECK(stage.completedStars == (hall ? 0u : 12u) && stage.coins == (hall ? 16u : 57u) &&
              stage.extraLives == (hall ? 0u : 2u));
    } else if (sky) {
        CHECK(stage.cleared() && stage.starCoinMask == 3 && stage.completedStars == 10 && stage.coins == 41 &&
              stage.room().address.course == 5 && stage.atCheckpoint() && stage.goal.points == 1000 &&
              !stage.goal.oneUp && stage.extraLives == 2 && stage.goal.timeBonus == 17600 && stage.stomps == 4);
    } else if (ridge) {
        CHECK(stage.cleared() && !stage.starCoinMask && stage.completedStars == 10 && stage.coins == 27 &&
              stage.room().address.course == 4 && stage.atCheckpoint() && stage.goal.points == 8000 &&
              !stage.goal.oneUp && stage.extraLives == 2 && stage.goal.timeBonus == 18250 && stage.stomps == 2);
    } else if (duel) {
        CHECK(stage.cleared() && stage.starCoinMask == 7 && stage.completedStars == 7 && stage.coins == 17 &&
              stage.doors == 3 && stage.room().address.area == 2 && stage.boss.phase == TowerBoss::Gone &&
              stage.stomps == 4 && stage.goal.timeBonus == 19600);
    } else if (shellPassageMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.atCheckpoint() && stage.starCoinMask == 3);
        CHECK(stage.coins == 29 && stage.doors == 1 && stage.transfers == 1 && stage.sideExits == 1);
        CHECK(stage.form == Form::Shell && stage.stomps == 1 && stage.goal.timeBonus == 20700);
    } else if (towerPassageMode) {
        CHECK(stage.cleared() && !stage.alternateExit() && stage.atCheckpoint() && stage.starCoinMask == 3);
        CHECK(stage.coins == 29 && stage.doors == 2 && stage.transfers == 1 && stage.sideExits == 1);
        CHECK(stage.boss.phase == TowerBoss::Gone && stage.stomps == 4 && stage.goal.timeBonus == 20200);
    } else if (spire || walls) {
        CHECK(stage.completedStars == (walls ? 0u : 7u) && stage.coins == (walls ? 39u : 17u));
        CHECK(!stage.cleared() && stage.starCoinMask == 7 && stage.seconds() == 406 && stage.atCheckpoint() &&
              stage.doors == 2 && stage.player.column() == 327 && stage.player.row() == 224);
    } else if (vault) {
        CHECK(!stage.cleared() && stage.starCoinMask == 3 && stage.completedStars == 7 && stage.coins == 7 &&
              stage.atCheckpoint() && stage.doors == 2 && stage.room().viewId == 0);
    } else if (ascent) {
        CHECK(!stage.cleared() && stage.starCoinMask == 5 && stage.completedStars == 7 && stage.coins == 99 &&
              stage.atCheckpoint());
    } else if (tower) {
        CHECK(!stage.cleared() && stage.starCoinMask == 1 && stage.completedStars == 7 && stage.coins == 96);
    } else if (firstVine) {
        CHECK(stage.cleared() && stage.starCoinMask == 7 && stage.form == Form::Fire && stage.coins == 40);
        CHECK(stage.transfers == 2 && stage.sideExits == 2 && stage.goal.timeBonus == 16750);
    } else if (relaySecretMode) {
        CHECK(stage.cleared() && stage.alternateExit() && stage.room().viewId == 1);
        CHECK(stage.transfers == (caveBonus ? 3u : 1u));
        CHECK(stage.starCoinMask == (relayAll ? 7u : 5u) && stage.totalStars() == (relayAll ? 6u : 5u));
        CHECK(stage.goal.timeBonus == (caveBonus ? 16200 : relayAll ? 16400 : 16800));
    } else {
        CHECK(stage.cleared() &&
              stage.starCoinMask == (summit  ? 7u
                                     : third ? 0u
                                             : 1u) &&
              stage.completedStars == (third ? 4u : 3u));
    }
    std::cout << "verified_frames=" << ticks << " skipped=" << skipped << " terrain_groups=" << groups
              << " atlas_groups=" << stats.atlasGroups << " full_atlas_groups=" << full.terrainStats().atlasGroups
              << " full_groups=" << full.terrainStats().terrainGroups << " retained_actors=" << stats.retainedActors
              << " partial_actor_passes=" << stats.partialActorPasses << " vram_upload_bytes=" << stats.vramUploadBytes
              << " vram_page_bytes=" << stats.vramPageBytes << '\n';
}

// Exercise resource changes outside the playable routes, including
// transitions between different tilesets, palettes and map layouts.
static void verifyAtlas(const char *path) {
    Cartridge cart(path);
    auto area = std::make_unique<Course>();
    g3::Vulkan full(1), partial(1);
    unsigned areas = 0, views = 0;
    for (unsigned w = 1; w <= 8; ++w) {
        for (unsigned c = 1; auto count = Address::areaCount(w, c); ++c) {
            for (unsigned a = 1; a <= count; ++a) {
                cart.load({w, c, a}, *area);
                ++areas;
                full.loadTerrain(area->terrain, g3::AtlasUpdate::Full);
                partial.loadTerrain(area->terrain);
                auto check = [&](int x, int y, unsigned tick) {
                    auto view = area->camera(x, y, tick);
                    full.submitTerrain(view, true);
                    partial.submitTerrain(view, true);
                    auto expected = full.pixels(), got = partial.pixels();
                    CHECK(got.size() == 256 * 192 * 4);
                    if (!std::ranges::equal(expected, got)) {
                        throw std::runtime_error("Atlas differs in " + std::to_string(w) + "-" + std::to_string(c) +
                                                 "-" + std::to_string(a) + " at tick " + std::to_string(tick));
                    }
                    ++views;
                };
                check(area->spawnX - 32, area->spawnY - 160, 0);
                check(area->left, area->top, 10);
                check(area->left + area->width / 2 - 128, area->top + area->height / 2 - 96, 11);
                check(area->left + area->width - 256, area->top + area->height - 192, 47);
            }
        }
    }
    auto reference = full.terrainStats(), current = partial.terrainStats();
    CHECK(areas == 176 && reference.atlasGroups == reference.atlasBuilds * 3584);
    CHECK(current.atlasGroups < reference.atlasGroups);
    std::cout << "verified_areas=" << areas << " views=" << views << " atlas_builds=" << current.atlasBuilds
              << " atlas_dispatches=" << current.atlasDispatches << " atlas_groups=" << current.atlasGroups
              << " full_atlas_groups=" << reference.atlasGroups << '\n';
}

// The same list drives option validation and help without opening a
// cartridge or creating a Vulkan device.
// Run ordinary inputs up to a clear, then exercise the same course swap
// as Enter. Compare each destination against a fresh renderer so stale
// textures, mesh descriptors or terrain history cannot hide a bad handoff.
static void verifyProgression(const char *path, unsigned scale, bool compact) {
    Cartridge cart(path);
    g3::Vulkan live(scale, false, nullptr, g3::DevicePreference::Performance, g3::WindowTileMode::Auto,
                    g3::ColorBuffering::Shared, g3::ActorBatching::Auto, g3::TerrainThreads::Paired,
                    g3::ActorClears::Spans, g3::NearMask::On,
                    compact ? g3::ActorVertices::Compact : g3::ActorVertices::Shared);
    struct Exit {
        Controls (*controls)(unsigned);
        unsigned begin, end, world, slot;
    };
    unsigned transfers = 0, revisits = 0;
    auto play = [&](Address start, std::initializer_list<Exit> exits) {
        CourseSession session(cart, live, std::make_unique<Level>(cart, start));
        CourseProgress progress;
        auto &s = session.stage;
        auto *room = &s.room();
        std::optional<FrameChanges> changes(std::in_place, room->terrain);
        live.loadTerrain(room->terrain);
        CHECK(!s.nextAddress() && !session.advance(cart, live, changes, true));
        for (auto exit : exits) {
            for (unsigned t = exit.begin; t < exit.end; ++t) {
                s.step(exit.controls(t));
                CHECK(!s.deaths && s.cleared() == (t + 1 == exit.end));
                if (room != &s.room()) {
                    room = &s.room();
                    FrameChanges::enter(changes, room->terrain);
                    live.loadTerrain(room->terrain);
                }
                for (auto cell : s.dirty) {
                    live.updateCell(cell.x, cell.y, room->terrain.cells[cell.y][cell.x]);
                }
                s.dirty.clear();
            }
            auto camera = s.camera();
            auto frame = changes->prepare(*session.models, s, camera, true);
            live.submitTerrain(camera, false, frame.actors);
            live.wait();
            auto form = s.form;
            auto coins = s.coins, lives = s.extraLives;
            auto stars = s.totalStars();
            auto reserve = s.storedPower();
            progress.clear(s);
            CHECK(!s.canAdvance() && session.advance(cart, live, changes, true));
            room = &s.room();
            CHECK(room->address.world == exit.world && room->address.course == exit.slot && room->address.area == 1);
            CHECK(!s.ticks && !s.cleared() && s.completedStars == stars && !s.starCoinMask && !s.atCheckpoint());
            CHECK(s.form == form && s.coins == coins && s.extraLives == lives && s.storedPower() == reserve);
            live.loadTerrain(room->terrain);
            g3::Vulkan fresh(scale);
            // Room-specific poses (including the Tower's sliding stones)
            // are keyed by room address in memory. The fresh renderer needs
            // a player in its own level, with the same carried inventory.
            Level target(cart, progress.next);
            Stage restored(target);
            progress.restore(restored);
            Models reference(cart, fresh, target, true);
            fresh.loadTerrain(target.start().terrain, g3::AtlasUpdate::Full);
            camera = s.camera();
            frame = changes->prepare(*session.models, s, camera, false);
            CHECK(frame.changed);
            live.submitTerrain(camera, true, frame.actors, changes->sceneryDamage(), changes->emptyForeground(),
                               changes->projection());
            auto initial = restored.camera();
            fresh.submitTerrain(initial, true, reference.draw(restored, initial));
            CHECK(std::ranges::equal(live.pixels(), fresh.pixels()));
            if (s.rememberedStars()) {
                // Re-entering 7-4 must show the alternate model. Compare
                // the two renderers, then vary only this coin's model.
                CHECK(s.rememberedStars() == 7 && s.totalStars() == 8 && s.starCoins.size() == 3);
                CHECK(restored.starCoins.size() == 3 && s.starCoins.front().remembered);
                auto &coin = restored.starCoins.front();
                CHECK(coin.remembered);
                auto close = room->camera(coin.spawn.x - 128, coin.spawn.y - 96);
                live.submitTerrain(close, true, session.models->draw(s, close));
                fresh.submitTerrain(close, true, reference.draw(restored, close));
                CHECK(std::ranges::equal(live.pixels(), fresh.pixels()));
                coin.remembered = false;
                fresh.submitTerrain(close, true, reference.draw(restored, close));
                CHECK(!std::ranges::equal(live.pixels(), fresh.pixels()));
                coin.remembered = true;
                ++revisits;
            }
            ++transfers;
        }
    };
    play({1, 1, 1}, {{Controls::relay, 0, Controls::starTicks, 1, 2},
                     {Controls::relay, Controls::starTicks, Controls::relayTicks, 1, 3}});
    play({1, 1, 1}, {{relaySecret, 0, Controls::starTicks, 1, 2},
                     {relaySecret, Controls::starTicks, relaySecretTicks, 1, 7}});
    play({2, 7, 1}, {{Controls::spinRiver, 0, Controls::spinRiverTicks, 2, 9}});
    play({2, 7, 1}, {{Controls::spinRiverSecret, 0, Controls::spinRiverSecretTicks, 2, 10},
                     {Controls::warp, 0, Controls::warpTicks, 5, 1}});
    play({7, 5, 1}, {{Controls::bombBattery, 0, Controls::bombBatteryTicks, 7, 6}});
    play({7, 5, 1}, {{Controls::bombBatterySecret, 0, Controls::bombBatterySecretTicks, 7, 8}});
    play({7, 4, 1}, {{Controls::skySpin, 0, Controls::skySpinTicks, 7, 5},
                     {Controls::bombBattery, 0, Controls::bombBatteryTicks, 7, 6},
                     {Controls::skyVine, 0, Controls::skyVineTicks, 7, 4}});
    CHECK(revisits == 1);
    std::cout << "verified_course_changes=" << transfers << '\n';
}

static constexpr std::string_view verificationModes[]{
    "--verify-tiles",
    "--verify-relay-secret",
    "--verify-relay-stars",
    "--verify-opening-vine",
    "--verify-relay-bonus",
    "--verify-reserve",
    "--verify-fire",
    "--verify-canopy",
    "--verify-summit",
    "--verify-tower",
    "--verify-ascent",
    "--verify-vault",
    "--verify-spire",
    "--verify-walls",
    "--verify-shell-passage",
    "--verify-tower-passage",
    "--verify-duel",
    "--verify-ridge",
    "--verify-sky",
    "--verify-castle",
    "--verify-retained",
    "--verify-hall",
    "--verify-castle-stars",
    "--verify-castle-stars-clear",
    "--verify-castle-clear",
    "--verify-bridge",
    "--verify-desert",
    "--verify-desert-stars",
    "--verify-dunes",
    "--verify-cloud",
    "--verify-cloud-stars",
    "--verify-cloud-run",
    "--verify-chute",
    "--verify-chute-run",
    "--verify-sewer",
    "--verify-sewer-run",
    "--verify-flood",
    "--verify-flood-run",
    "--verify-drain",
    "--verify-drain-secret",
    "--verify-drain-run",
    "--verify-mini-oasis",
    "--verify-oasis",
    "--verify-oasis-stars",
    "--verify-oasis-run",
    "--verify-board-throw",
    "--verify-wheel-bonus",
    "--verify-wheels",
    "--verify-wheels-run",
    "--verify-blocks",
    "--verify-blocks-run",
    "--verify-drift",
    "--verify-drift-run",
    "--verify-iron",
    "--verify-iron-run",
    "--verify-barrage",
    "--verify-barrage-run",
    "--verify-tomb",
    "--verify-tomb-run",
    "--verify-ridge-stars",
    "--verify-sky-stars",
    "--verify-mini-pipe",
    "--verify-mini-castle",
    "--verify-mummy",
    "--verify-mummy-run",
    "--verify-shore",
    "--verify-shore-run",
    "--verify-shoal",
    "--verify-shoal-run",
    "--verify-jets",
    "--verify-jets-run",
    "--verify-coast",
    "--verify-coast-stars",
    "--verify-coast-run",
    "--verify-treetops",
    "--verify-treetops-run",
    "--verify-skyway",
    "--verify-skyway-stars",
    "--verify-skyway-secret",
    "--verify-skyway-run",
    "--verify-fence",
    "--verify-fence-run",
    "--verify-dodge",
    "--verify-dodge-run",
    "--verify-doorway",
    "--verify-doorway-run",
    "--verify-loft",
    "--verify-loft-run",
    "--verify-tower3",
    "--verify-tower3-stars",
    "--verify-tower3-run",
    "--verify-reef",
    "--verify-reef-run",
    "--verify-coral",
    "--verify-coral-run",
    "--verify-surge",
    "--verify-surge-run",
    "--verify-lagoon",
    "--verify-lagoon-stars",
    "--verify-lagoon-run",
    "--verify-foyer",
    "--verify-foyer-run",
    "--verify-stairs",
    "--verify-stairs-run",
    "--verify-parlor",
    "--verify-parlor-run",
    "--verify-pumpkin",
    "--verify-pumpkin-run",
    "--verify-gallery",
    "--verify-gallery-run",
    "--verify-stairwell",
    "--verify-stairwell-run",
    "--verify-manor",
    "--verify-manor-secret",
    "--verify-manor-stars",
    "--verify-manor-run",
    "--verify-caps",
    "--verify-caps-run",
    "--verify-mirror",
    "--verify-burner",
    "--verify-maze",
    "--verify-sand-spin",
    "--verify-sand-stars",
    "--verify-swing-path",
    "--verify-swing-stars",
    "--verify-swamp-secret",
    "--verify-swamp-ride",
    "--verify-cloud-climb",
    "--verify-eel-crossing",
    "--verify-bomb-battery",
    "--verify-mini-battery",
    "--verify-mega-battery",
    "--verify-bomb-battery-secret",
    "--verify-thunder-castle",
    "--verify-swing-castle",
    "--verify-frame-tower",
    "--verify-mini-haunt",
    "--verify-ghost-stars",
    "--verify-turntable-house",
    "--verify-ghost-return",
    "--verify-ghost-switch",
    "--verify-finger-house",
    "--verify-finger-dip",
    "--verify-finger-stars",
    "--verify-finger-house-secret",
    "--verify-sky-pipes",
    "--verify-wave-ride",
    "--verify-steer",
    "--verify-steer-stars",
    "--verify-cloud-rails",
    "--verify-cloud-rails-bonus",
    "--verify-sky-rails",
    "--verify-stone-tower",
    "--verify-sky-spin",
    "--verify-sky-bonus",
    "--verify-mini-sky",
    "--verify-sky-vine",
    "--verify-sky-vine-secret",
    "--verify-vine-wheels",
    "--verify-deep-swamp",
    "--verify-bomb-bridges",
    "--verify-bomb-passage",
    "--verify-bomb-stars",
    "--verify-wiggler-trail",
    "--verify-brick-run",
    "--verify-pulse-caps-stars",
    "--verify-pulse-caps",
    "--verify-ice-fields",
    "--verify-ice-shell",
    "--verify-spin-river",
    "--verify-spin-river-secret",
    "--verify-sharks",
    "--verify-shark-shell",
    "--verify-striders",
    "--verify-mini-striders",
    "--verify-jumping-fish",
    "--verify-pipe-maze",
    "--verify-pipe-stars",
    "--verify-warp",
    "--verify-warp-6",
    "--verify-progression",
    "--verify-rescue",
    "--verify-castle-stairs",
    "--verify-rescue-run",
    "--verify-snake",
    "--verify-snake-run",
    "--verify-eruption",
    "--verify-mini-eruption",
    "--verify-eruption-run",
    "--verify-brigade",
    "--verify-brigade-run",
    "--verify-volcano",
    "--verify-volcano-run",
    "--verify-balance",
    "--verify-balance-toss",
    "--verify-balance-run",
    "--verify-dry-castle",
    "--verify-dry-stars",
    "--verify-dry-castle-run",
    "--verify-scuttle",
    "--verify-mini-scuttle",
    "--verify-scuttle-run",
    "--verify-moray",
    "--verify-moray-stars",
    "--verify-moray-run",
    "--verify-crusher-tower",
    "--verify-crusher-stars",
    "--verify-crusher-tower-run",
    "--verify-cistern",
    "--verify-mini-cistern",
    "--verify-cistern-stars",
    "--verify-cistern-run",
    "--verify-graveyard-stars",
    "--verify-graveyard-stars-run",
    "--verify-graveyard",
    "--verify-graveyard-run",
    "--verify-tank-castle",
    "--verify-tank-castle-run",
    "--verify-spin-cliffs",
    "--verify-spin-cliffs-run",
    "--verify-whirlpool",
    "--verify-whirlpool-run",
    "--verify-lava-tower",
    "--verify-lava-tower-run",
    "--verify-firebars",
    "--verify-firebars-run",
    "--verify-forest",
    "--verify-forest-run",
    "--verify-tower6",
    "--verify-tower6-run",
    "--verify-tide",
    "--verify-tide-clouds",
    "--verify-tide-run",
    "--verify-cliff",
    "--verify-mini-cliff",
    "--verify-cliff-hang",
    "--verify-cliff-run",
    "--verify-petey",
    "--verify-petey-run",
    "--verify-ice-gate",
    "--verify-shaft",
    "--verify-tower5",
    "--verify-tower5-run",
    "--verify-glide",
    "--verify-mini-glide",
    "--verify-glide-run",
    "--verify-frost-secret",
    "--verify-frost",
    "--verify-frost-run",
    "--verify-snow",
    "--verify-snow-run",
    "--verify-skipper",
    "--verify-skipper-run",
    "--verify-castle-gate",
    "--verify-castle-gate-run",
    "--verify-whomps",
    "--verify-whomps-run",
    "--verify-skewers",
    "--verify-skewers-run",
    "--verify-haunt",
    "--verify-haunt-run",
    "--verify-shortcut",
    "--verify-shortcut-run",
    "--verify-swim-hit",
    "--verify-chomp",
    "--verify-bounds",
    "--verify-bounds-run",
    "--verify-rectangles",
    "--verify-rectangles-run",
    "--verify-retained-rectangles",
    "--verify-retained-rectangles-run",
};

int main(int argc, char **argv) {
    std::string_view mode = argc > 1 ? argv[1] : "";
    std::string_view path = argc >= 3 ? argv[2] : "";
    bool haveRom = !path.empty() && !path.starts_with("--") && path != "-h";
    bool help = argc == 2 && (mode == "--help" || mode == "-h");
    if (argc == 3 && haveRom && mode == "--verify-atlas") {
        verifyAtlas(argv[2]);
        return 0;
    }
    bool compact = argc >= 4 && std::string_view(argv[argc - 1]) == "--compact";
    if (compact) {
        --argc;
    }
    if (haveRom && (argc == 3 || (argc == 5 && std::string_view(argv[3]) == "--scale")) &&
        std::ranges::find(verificationModes, mode) != std::end(verificationModes)) {
        unsigned scale = 1;
        if (argc == 5) {
            std::string_view n = argv[4];
            auto [end, err] = std::from_chars(n.data(), n.data() + n.size(), scale);
            if (err != std::errc{} || end != n.data() + n.size() || !scale || scale > 12) {
                std::cerr << "Scale must be 1..12\n";
                return 1;
            }
        }
        if (mode == "--verify-progression") {
            verifyProgression(argv[2], scale, compact);
        } else {
            verifyTiles(argv[2], mode, scale, compact);
        }
        return 0;
    }
    if (help || argc > 2 || mode.starts_with("--")) {
        auto &out = help ? std::cout : std::cerr;
        out << "g3_course_tests [ROM]\n"
               "g3_course_tests --verify-atlas ROM\n"
               "g3_course_tests OPTION ROM [--scale N] [--compact]\n\n"
               "Vulkan comparison options (scale 1 to 12)\n";
        for (auto name : verificationModes) {
            out << "  " << name << '\n';
        }
        return help ? 0 : 2;
    }
    parser();
    movement();
    rewards();
    changes();
    surfacePixels(g3::ColorBuffering::PerSlot);
    surfacePixels(g3::ColorBuffering::Shared);
    stonePixels();
    atlasUpdates();
    atlasPixels(g3::TerrainThreads::Single);
    atlasPixels(g3::TerrainThreads::Paired);
    animatedPixels(g3::TerrainThreads::Single);
    animatedPixels(g3::TerrainThreads::Paired);
    pixels();
    retainedPixels(1, g3::ColorBuffering::Shared, g3::ActorBatching::Auto);
    retainedPixels(2, g3::ColorBuffering::Shared, g3::ActorBatching::Fixed);
    retainedPixels(4, g3::ColorBuffering::PerSlot, g3::ActorBatching::Instanced);
    retainedPixels(1, g3::ColorBuffering::Shared, g3::ActorBatching::Auto, g3::ActorClears::RetainedRectangles);
    retainedPixels(2, g3::ColorBuffering::Shared, g3::ActorBatching::Fixed, g3::ActorClears::RetainedRectangles);
    retainedPixels(4, g3::ColorBuffering::PerSlot, g3::ActorBatching::Instanced, g3::ActorClears::RetainedRectangles);
    interleavedPixels(1, g3::ColorBuffering::Shared, g3::ActorBatching::Instanced);
    interleavedPixels(4, g3::ColorBuffering::PerSlot, g3::ActorBatching::Fixed);
    projectionPixels(1);
    projectionPixels(4);
    coveredPixels(1);
    coveredPixels(4);
    wipePixels(g3::ColorBuffering::Shared, g3::ActorBatching::Auto, g3::ActorClears::Bounds);
    wipePixels(g3::ColorBuffering::PerSlot, g3::ActorBatching::Instanced, g3::ActorClears::RetainedRectangles);
    actorClearMotion();
    compactActorPixels();
    sharedActorPixels(g3::ActorBatching::Auto);
    sharedActorPixels(g3::ActorBatching::Instanced);
    sharedActorPixels(g3::ActorBatching::Instanced, g3::ActorClears::Rows);
    sharedActorPixels(g3::ActorBatching::Instanced, g3::ActorClears::Spans);
    sharedActorPixels(g3::ActorBatching::Instanced, g3::ActorClears::Rectangles);
    if (argc == 2) {
        Cartridge rom(argv[1]);
        pipeContacts(rom);
        pipeRoute(rom);
        mushroomPixels(rom);
        wingPixels(rom);
        unsigned entrances = 0, timedDoors = 0, links = 0, slides = 0, special = 0;
        auto area = std::make_unique<Course>();
        for (unsigned w = 1, index = 0; w <= 8; w++) {
            for (unsigned c = 1; auto count = Address::areaCount(w, c); ++c) {
                for (unsigned a = 1; a <= count; ++a) {
                    Address at{w, c, a};
                    CHECK(at.index() == index);
                    rom.load(at, *area);
                    for (const auto &e : area->entrances) {
                        // Entrance records have byte IDs. The two timed Ghost House
                        // doors are built from actor settings and use separate IDs.
                        if (e.id >= 256) {
                            CHECK(area->ghostHouse() && e.door() && e.timed);
                            ++timedDoors;
                            continue;
                        }
                        ++entrances;
                        if (e.pipe() == Pipe::None || !e.targetArea) {
                            continue;
                        }
                        Level rooms(rom, at, e.id);
                        CHECK(rooms.start().viewId == e.view && rooms.start().spawnId == e.id);
                        if (auto *to = rooms.destination(e.targetArea, e.targetId)) {
                            auto *exit = to->find(e.targetId);
                            CHECK(exit && to->viewId == exit->view && to->address.area == e.targetArea);
                            if (exit->slideEntry()) {
                                CHECK(to->slideChute && w == 2 && c == 3 && e.targetArea == 2);
                                ++slides;
                            } else {
                                CHECK(exit->pipe() != Pipe::None);
                                ++links;
                            }
                        } else {
                            Level target(rom, {w, c, e.targetArea}, e.targetId, false);
                            CHECK(target.start().find(e.targetId)->pipe() == Pipe::None);
                            ++special;
                        }
                    }
                    if (index == 0) {
                        CHECK(area->objects == 29 && area->width == 4224 && area->height == 320);
                        CHECK(area->walkers.size() == 10 && area->koopas.size() == 4);
                        CHECK(!area->koopas[0].red && area->koopas[1].red && !area->koopas[2].red &&
                              area->koopas[3].red);
                        Stage stage(*area);
                        g3::Vulkan gpu;
                        Level level(rom, at);
                        Models models(rom, gpu, level);
                        koopaPixels(stage, models, gpu);
                        stage.restart();
                        gpu.loadTerrain(area->terrain);
                        // Fixed12 player positions and whole-pixel scroll registers
                        // from frames 4200..4649 of the USA player benchmark.
                        std::uint32_t hash = 2166136261u, scroll = 2166136261u;
                        for (unsigned tick = 0; tick < 450; ++tick) {
                            stage.step(Controls::benchmark(tick));
                            for (int v : {stage.player.x, stage.player.y}) {
                                hash = (hash ^ std::uint32_t(v)) * 16777619u;
                            }
                            auto view = stage.camera();
                            auto actors = models.draw(stage, view);
                            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
                            // The jump from the upper brick row takes the player
                            // above the fixed horizon before the next walker enters.
                            bool empty = tick >= 385 && tick <= 397;
                            CHECK(actors.empty() == empty);
                            if (empty) {
                                CHECK(stage.player.y < int(view.y) * Body::unit);
                            }
                            if (tick == 110 || (tick >= 384 && tick <= 398)) {
                                if (tick == 110) {
                                    CHECK(actors.size() == 2);
                                }
                                gpu.submitTerrain(view, true, actors);
                                auto pixels = gpu.pixels();
                                constexpr unsigned row = 256 * 4;
                                CHECK(pixels.size() == row * 192);
                                // Sky and ground remain distinct even with no actor pass.
                                CHECK(std::memcmp(pixels.data(), pixels.data() + 191 * row, row) != 0);
                            }
                        }
                        CHECK(scroll == 0xac457b0du && hash == 0x3a2aee75u);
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
                        // The USA mushroom route covers the bump, rise, pickup,
                        // 40-tick power change and return to normal movement.
                        hash = 2166136261u;
                        for (unsigned tick = 0; tick < 450; ++tick) {
                            stage.step(Controls::mushroom(tick));
                            for (int v : {stage.player.x, stage.player.y, int(stage.form), int(stage.transform)}) {
                                hash = (hash ^ std::uint32_t(v)) * 16777619u;
                            }
                            for (auto cell : stage.dirty) {
                                gpu.updateCell(cell.x, cell.y, area->terrain.cells[cell.y][cell.x]);
                            }
                            stage.dirty.clear();
                            if (tick == 129 || tick == 170 || tick == 291 || tick == 335) {
                                auto view = stage.camera();
                                auto actors = models.draw(stage, view);
                                CHECK(!actors.empty());
                                gpu.submitTerrain(view, true, actors);
                                CHECK(!gpu.pixels().empty());
                            }
                        }
                        CHECK(hash == 0x7f9d851cu && stage.form == Form::Super && !stage.transform);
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
        CHECK(entrances == 698 && timedDoors == 2 && links == 182 && slides == 1 && special == 2);
        std::cout
            << "Loaded 176 main-world areas, resolved 182 pipe links and one slide entry, and cleared World 1-1\n";
    }
}
