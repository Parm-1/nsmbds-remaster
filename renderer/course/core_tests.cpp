#include "crusher_stars.hpp"
#include "door_detours.hpp"
#include "dry_stars.hpp"
#include "pipe_stars.hpp"
#include "moray_stars.hpp"
#include "test_scene.hpp"
#include "mini_pipe.hpp"
#include "mini_detours.hpp"
#include "finger_dip.hpp"
#include <bitset>
#include "coin_passages.hpp"
#include "sky_stars.hpp"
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
#include "final_castle.hpp"
#include "course_session.hpp"
#include "g3/actor_history.hpp"
#include "g3/actor_vertices.hpp"
#include "frame_clock.hpp"
#include "stone_textures.hpp"
#include "wave_texture.hpp"
#include "../src/atlas_damage.hpp"
#include "../tests/check.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <ctime>
#include <iostream>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

using namespace native;

static size_t verifyVertexTable(std::span<const g3::Vertex> vertices) {
    auto table = g3::ActorVertexTable::pack(vertices);
    CHECK(table && table->references.size() == vertices.size());
    CHECK(table->sizeBytes() < vertices.size_bytes());
    for (size_t i = 0; i < vertices.size(); ++i) {
        auto p = table->point(i, vertices[i]);
        unsigned id = p[3] & 0xffff;
        CHECK(id < table->attributes.size());
        auto attr = table->attributes[id];
        std::array<g3::Word, 9> decoded{p[0], p[1], p[2], attr[0], attr[1], attr[2], p[4], attr[3], p[3] >> 16};
        CHECK((decoded == std::bit_cast<std::array<g3::Word, 9>>(vertices[i])));
    }
    return table->attributes.size();
}

static size_t verifyCompactVertices(std::span<const g3::Vertex> vertices) {
    auto table = g3::CompactActorVertexTable::pack(vertices);
    CHECK(table && table->references.size() == vertices.size());
    CHECK(table->sizeBytes() < vertices.size_bytes());
    for (size_t i = 0; i < vertices.size(); ++i) {
        auto p = table->point(i, vertices[i]);
        // Decode independently in the same order as the vertex shader.
        bool flat = (p[2] >> 16) == 0xffffu;
        unsigned id = (flat ? p[2] : p[3]) & 0xffffu;
        CHECK(id < table->attributes.size());
        auto attr = table->attributes[id];
        auto color = flat ? p[3] : (p[3] & 0xff000000u) | (((p[3] >> 16) & 255u) * 0x010101u);
        std::array<g3::Word, 9> decoded{p[0],    p[1],  flat ? 0u : p[2], attr[0], attr[1],
                                        attr[2], color, attr[3],          attr[4]};
        CHECK((decoded == std::bit_cast<std::array<g3::Word, 9>>(vertices[i])));
    }
    return table->attributes.size();
}

static void actorVertexTable() {
    using Table = g3::ActorVertexTable;
    CHECK(!Table::pack({}));
    // Two different materials can share UVs. Signed zero, all color
    // channels, fractional UVs and every material bit must survive.
    std::array<g3::Vertex, 8> vertices{};
    vertices[1].position[3] = -0.f;
    vertices[2].s = -0.f;
    vertices[3].t = 1.f / 3.f;
    vertices[4].texture = ~0u;
    vertices[5].paletteMode = 0xffff;
    vertices[6].rgba = 0x80ff00aau;
    vertices[7].position = {-0.f, 5.f, -2.75f, 1.f / 7.f};
    CHECK(verifyVertexTable(vertices) == 6);
    // Palette variants use distinct records. The colored flat point
    // shares a record with opaque and translucent shades of gray.
    vertices[7].rgba = 0x40bcbcbcu;
    CHECK(verifyCompactVertices(vertices) == 7);
    auto incompatible = vertices;
    incompatible[6].position[2] = -0.f;
    CHECK(!g3::CompactActorVertexTable::pack(incompatible));
    incompatible[6].position[2] = 1.f;
    CHECK(!g3::CompactActorVertexTable::pack(incompatible));
    incompatible[6].position[2] = std::bit_cast<float>(0xffff0000u);
    incompatible[6].rgba = 0xffffffffu;
    CHECK(!g3::CompactActorVertexTable::pack(incompatible));
    vertices[5].paletteMode = 0x10000;
    CHECK(!Table::pack(vertices));
    CHECK(!g3::CompactActorVertexTable::pack(vertices));
    // One isolated vertex cannot save space. A large repeated bank may use
    // the very last address, then needs the direct format on overflow.
    CHECK(!Table::pack(std::span(vertices).first(1)));
    std::vector<g3::Vertex> bank(Table::capacity);
    for (unsigned i = 0; i < bank.size(); ++i) {
        bank[i].s = float(i);
    }
    bank.push_back(bank.back());
    CHECK(verifyVertexTable(bank) == Table::capacity);
    CHECK(verifyCompactVertices(bank) == Table::capacity);
    bank.back().t = 0.25f;
    CHECK(!Table::pack(bank));
    CHECK(!g3::CompactActorVertexTable::pack(bank));
}

static void pacing() {
    using Time = std::chrono::steady_clock::time_point;
    constexpr auto tick = FrameClock::period;
    constexpr auto zero = Time::duration::zero();
    auto origin = Time{} + 10 * tick;
    FrameClock clock(origin);
    CHECK(clock.advance(origin) == origin + tick);
    // A late presentation leaves the next deadline on its original schedule.
    auto late = origin + 2 * tick + tick / 2;
    CHECK(clock.advance(late) == origin + 2 * tick);
    CHECK(clock.advance(late) == origin + 3 * tick);
    auto stall = origin + 60 * tick;
    CHECK(clock.advance(stall) == stall - 2 * tick);
    CHECK(clock.advance(stall) == stall - tick);
    CHECK(clock.advance(stall) == stall);
    CHECK(clock.advance(stall) == stall + tick);
    CHECK(clock.stats().pending == zero);
    clock.resume(stall);
    CHECK(clock.advance(stall) == stall + tick);

    // A seven-tick stall leaves two immediate ticks and four to
    // recover gradually. No deadline can precede the original timeline.
    clock = FrameClock(origin);
    auto now = origin + 7 * tick;
    CHECK(clock.advance(now) == now - 2 * tick);
    CHECK(clock.stats().pending == 4 * tick && clock.stats().worstLate == 6 * tick);
    CHECK(clock.advance(now) == now - tick);
    CHECK(clock.advance(now) == now);
    CHECK(clock.stats().lateTicks == 2);
    for (unsigned i = 4; i <= 80; ++i) {
        auto deadline = clock.advance(now + tick / 2);
        CHECK(deadline >= now + tick - FrameClock::maxCorrection && deadline <= now + tick);
        CHECK(deadline == origin + i * tick + clock.stats().pending);
        CHECK(clock.stats().pending + clock.stats().recovered == 4 * tick);
        now = deadline;
    }
    CHECK(now == origin + 80 * tick && clock.stats().recovered == 4 * tick);

    // Near the deadline leave at least half the idle time available.
    clock = FrameClock(origin);
    now = origin + 11 * tick;
    CHECK(clock.advance(now) == now - 2 * tick);
    CHECK(clock.stats().pending == 6 * tick && clock.stats().dropped == 2 * tick);
    clock.advance(now);
    clock.advance(now);
    auto spare = FrameClock::maxCorrection / 2;
    CHECK(clock.advance(now + tick - spare) == now + tick - spare / 2);
    CHECK(clock.stats().recovered == spare / 2);
    clock.resume(stall);
    CHECK(clock.stats().dropped == 8 * tick - spare / 2);
    CHECK(clock.advance(stall) == stall + tick);

    // Sustained overload cannot increase the backlog indefinitely.
    clock = FrameClock(origin);
    for (unsigned i = 1; i <= 120; ++i) {
        now = origin + 2 * i * tick;
        auto target = clock.advance(now);
        CHECK(target >= now - 2 * tick && target <= now);
        CHECK(clock.stats().pending <= FrameClock::maxPending);
        CHECK(target == origin + i * tick + clock.stats().pending + clock.stats().dropped);
    }
    CHECK(clock.stats().lateTicks == 120 && clock.stats().recovered == zero);
    CHECK(clock.advance(now + 20 * tick) == now + 18 * tick);
    CHECK(clock.stats().pending == zero);
}

static void packedTiles() {
    g3::TerrainDamage damage;
    g3::TerrainDamage::TileIds ids;
    auto check = [&] {
        auto size = damage.packTiles(ids);
        unsigned count = 0;
        for (unsigned i = 0; i < ids.size(); ++i) {
            if (damage.tiles[i / 32] & (1u << (i & 31))) {
                CHECK(count < size && ids[count] == i);
                ++count;
            }
        }
        CHECK(count == size);
        std::array<std::uint32_t, 24> stripes{};
        unsigned selected = 0;
        for (unsigned y = 0; y < stripes.size(); ++y) {
            stripes[y] = std::rotl(0xd7724a03u, int(y));
            selected += std::popcount(stripes[y] & damage.tiles[y]);
        }
        CHECK(damage.countInside(stripes) == selected);
    };
    check();
    damage.tiles[23] = 1u << 31;
    check();
    damage = g3::TerrainDamage::full();
    check();
    // Exercise every byte mask at each horizontal position, including
    // odd list lengths and a partially filled final group.
    for (unsigned mask = 0; mask < 256; ++mask) {
        damage.tiles[0] = mask * 0x01010101u;
        damage.tiles[12] = (255 - mask) << 16;
        damage.tiles[23] = 0x00ffffffu | (mask << 24);
        check();
    }

    // Simulate a mapped frame slot. Only the returned range is copied.
    g3::TerrainDamage::TileCache byteCache;
    g3::TerrainDamage::BandIds packed, bytes{};
    auto upload = [&] {
        constexpr auto tail = g3::TerrainDamage::runOffset;
        auto compact = damage.prepareUpload(packed, byteCache);
        CHECK(compact.groups() == g3::TerrainDamage::countTiles(damage.tiles));
        CHECK(compact.groups() == damage.packTiles(ids));
        CHECK(compact.first <= compact.count && compact.count <= tail);
        CHECK(compact.firstRun <= compact.runCount && compact.runCount <= 192);
        std::copy(packed.begin() + compact.first, packed.begin() + compact.count, bytes.begin() + compact.first);
        std::copy(packed.begin() + tail + compact.firstRun, packed.begin() + tail + compact.runCount,
                  bytes.begin() + tail + compact.firstRun);
        auto [full, ends] = byteCache.header();
        unsigned lower = ends & 65535u, middle = ends >> 16;
        CHECK(full == compact.runCount * 4);
        CHECK(lower <= 192 && lower <= middle && middle <= 384 && middle <= compact.count);
        // Decode the GPU dispatch independently of CPU tile order.
        // Reconstructing the masks catches omissions and duplicates.
        g3::TerrainDamage decoded;
        for (unsigned group = 0; group < compact.groups(); ++group) {
            unsigned tile;
            if (group < full) {
                tile = 4u * bytes[tail + group / 4] + group % 4;
            } else {
                unsigned i = group - full;
                unsigned band = unsigned(i < lower) + unsigned(i < middle);
                tile = bytes[i] + band * 256;
            }
            CHECK(tile < ids.size());
            auto bit = 1u << (tile % 32);
            CHECK(!(decoded.tiles[tile / 32] & bit));
            decoded.tiles[tile / 32] |= bit;
        }
        CHECK(decoded.tiles == damage.tiles);
        return compact.first + 4 * compact.firstRun;
    };
    damage = g3::TerrainDamage::full();
    CHECK(upload() == 0 && upload() == 768);
    damage.tiles[0] = 1;
    CHECK(upload() == 736);
    damage.tiles[23] = 0x80000001u;
    CHECK(upload() == 0);
    damage.tiles[22] = 0;
    CHECK(upload() == 2);
    for (unsigned r = 0; r < 24; ++r) {
        for (unsigned mask = 0; mask < 256; ++mask) {
            damage.tiles[r] = mask * 0x01010101u;
            upload();
        }
    }
    // Distinct bytes catch a reversed group order even when the counts
    // match. Exercise every row of each band and a retained prefix.
    for (unsigned y = 0; y < 24; ++y) {
        damage.tiles[y] = std::rotl(0xff008105u, y);
    }
    check();
    upload();
    damage.tiles[8] ^= 0x01008000u;
    upload();
    // Three singles in every quartet. The final scratch store may
    // touch the unused beginning of the run area. Now add the first
    // possible run at opposite ends of the resident prefix.
    damage.tiles.fill(0x77777777u);
    CHECK(upload() == 0);
    CHECK(upload() == 576);
    damage.tiles[0] |= 0x80000000u;
    CHECK(upload() == 552);
    damage.tiles[0] = 0x77777777u;
    damage.tiles[23] |= 8;
    CHECK(upload() == 0);
    CHECK(upload() == 577);
    // Fill every partial row and exercise the last eight-byte store.
    // Then replace alternating rows, moving both retained prefixes.
    damage.tiles.fill(0x7fffffffu);
    upload();
    CHECK(upload() == 744);
    for (unsigned r = 0; r < 24; r += 2) {
        damage.tiles[r] = ~0u;
        upload();
    }
    // Exercise zero and coincident boundaries, including an empty list.
    for (unsigned bands = 0; bands < 8; ++bands) {
        for (unsigned y = 0; y < 24; ++y) {
            damage.tiles[y] = (bands & (1u << (y / 8))) ? ~0u : 0;
        }
        upload();
    }
    byteCache = {};
    CHECK(upload() == 0);
}

static void atlasBatches() {
    // One character supplies both maps and the panels. Activate every
    // other map row and every other panel row (two group rows each).
    auto old = std::make_unique<g3::Terrain>();
    auto next = std::make_unique<g3::Terrain>();
    next->characters[513 * 64] = 1;
    for (unsigned row = 0; row < 64; row += 2) {
        next->distant[row * 64] = 1;
        next->near[row * 64] = 1;
    }
    for (unsigned row = 1; row < 48; row += 2) {
        next->panels[row * 32][0] = 513;
    }
    g3::AtlasDamage damage;
    auto check = [&](bool full, unsigned expected) {
        std::array<bool, g3::AtlasDamage::height> seen{};
        unsigned batches = 0;
        damage.visit([&](const g3::AtlasDamage::Batch &batch, unsigned count) {
            ++batches;
            CHECK(count && count <= seen.size());
            for (unsigned i = 0; i < count; ++i) {
                unsigned run = 0;
                for (auto end : batch.ends) {
                    run += i >= end;
                }
                unsigned row = i + ((batch.skips >> (run * 8)) & 255);
                CHECK(row < seen.size() && !seen[row]);
                seen[row] = true;
            }
        });
        CHECK(batches == expected);
        for (unsigned i = 0; i < seen.size(); ++i) {
            bool changed = i < 128 ? !(i & 1) : (i & 2);
            CHECK(seen[i] == (full || (expected && changed)));
        }
    };
    check(false, 0);
    damage.include(reinterpret_cast<const std::byte *>(old.get()), *next);
    check(false, 22);
    damage.full();
    check(true, 1);
    damage.clear();
    check(false, 0);
}

static void courseDestinations() {
    unsigned mapped = 0;
    for (unsigned world = 1; world <= 8; ++world) {
        for (unsigned slot = 1; Address::areaCount(world, slot); ++slot) {
            auto normal = mapDestination({world, slot, 1}, false);
            auto secret = mapDestination({world, slot, 1}, true);
            CHECK(normal.has_value() == secret.has_value());
            if (normal) {
                ++mapped;
                for (auto target : {*normal, *secret}) {
                    CHECK(target.area == 1 && Address::areaCount(target.world, target.course));
                }
            }
        }
    }
    // Six cannon actors select their own destinations. The final rescue ends play.
    CHECK(mapped == 79 && !mapDestination({8, 12, 1}, false) && !mapDestination({6, 12, 1}, true));
    CHECK(!mapDestination({0, 1, 1}, false) && !mapDestination({1, 13, 1}, true));
    auto check = [](unsigned w, unsigned c, bool secret, unsigned world, unsigned slot) {
        auto target = mapDestination({w, c, 1}, secret);
        CHECK(target && target->world == world && target->course == slot);
    };
    check(1, 6, false, 1, 8);
    check(3, 7, true, 3, 10);
    check(4, 8, true, 4, 11);
    check(4, 10, false, 5, 1);
    check(5, 2, true, 5, 3);
    check(5, 6, true, 5, 10);
    check(5, 8, true, 5, 11);
    check(7, 11, false, 8, 1);
}

static void coverage() {
    {
        // A 32x16 OBJ with a 12x8 visible rectangle. Mirror it about
        // the original pivot, then hide everything except padding.
        g3::Vertex quad[] = {{{-16, 0}}, {{16, 0}}, {{-16, 16}}, {{16, 16}}};
        g3::Index triangles[] = {0, 1, 2, 2, 1, 3};
        g3::ActorPose pose[] = {{0, 6, 0, {4, 16, 2, 6}}};
        g3::ActorCoverage sprites(quad, triangles, pose);
        g3::Actor actor[] = {{0, 6, {16, 18, 1, 0.5f}}};
        std::uint32_t mask[24]{};
        auto clip = sprites.mask(mask, actor);
        CHECK(clip.left == 4 && clip.right == 16 && clip.top == 8 && clip.bottom == 16);
        CHECK(!mask[0] && mask[1] == 3 && !mask[2]);
        actor[0].anchor[2] = -1;
        clip = sprites.mask(mask, actor);
        CHECK(clip.left == 16 && clip.right == 28 && mask[1] == 15);
        actor[0].anchor[0] = 256;
        CHECK(!sprites.mask(mask, actor).right);
        pose[0].transparent.right = 29;
        expectError<std::invalid_argument>([&] { g3::ActorCoverage bad(quad, triangles, pose); });
    }
    // Two disjoint meshes, including a much larger shape in the same bank.
    g3::Vertex vertices[] = {{{0, 0, -8}}, {{2, 0, 8}}, {{0, 2}}, {{0, 0}}, {{120, 0}}, {{0, 120}}};
    g3::Index indices[] = {0, 1, 2};
    g3::ActorPose poses[] = {{0, 3, 0}, {0, 3, 3}};
    g3::ActorCoverage coverage(vertices, indices, poses);
    g3::Actor draw[] = {{0, 3, {4, 4, 1, 0.5f}}};
    std::uint32_t rows[24]{};
    std::uint32_t ids[32 * 24]{};
    CHECK(!g3::ActorCoverage::listTiles(rows, ids));
    auto box = coverage.mask(rows, draw);
    CHECK(rows[0] == 1 && rows[1] == 0 && box.right == 6);
    std::uint32_t rotated[24]{};
    draw[0].turn = {0, 4096};
    box = coverage.mask(rotated, draw);
    CHECK(rotated[0] == 3 && rotated[1] == 0 && box.left == 0 && box.right == 12);
    draw[0].turn = {};
    draw[0].anchor = {254, 188, -1, 0.5f};
    draw[0].scaleY = -1;
    coverage.mask(rows, draw);
    CHECK(rows[23] == 0x80000000u);
    CHECK(g3::ActorCoverage::listTiles(rows, ids) == 2 && ids[0] == 0 && ids[1] == 767);
    std::fill_n(rows, 24, 0u);
    CHECK(coverage.valid(draw[0]) && !coverage.baseVertex(draw[0]));
    draw[0].pose = 1;
    CHECK(coverage.valid(draw[0]) && coverage.baseVertex(draw[0]) == 3);
    coverage.mask(rows, draw);
    CHECK(rows[23] != 0x80000000u);

    CHECK(coverage.mask(rows, draw).left == 134);
    draw[0].clip.left = 256;
    CHECK(coverage.mask(rows, draw).right == 0);
    std::fill_n(rows, 24, ~0u);
    CHECK(g3::ActorCoverage::listTiles(rows, ids) == std::size(ids));
    for (unsigned id = 0; id < std::size(ids); ++id) {
        CHECK(ids[id] == id);
    }
    draw[0].pose = 2;
    CHECK(!coverage.valid(draw[0]));
    draw[0].pose = 1;
    draw[0].first = 1;
    CHECK(!coverage.valid(draw[0]));
    draw[0].count = 2;
    CHECK(coverage.valid(draw[0]));
    for (auto invalid : {g3::ActorPose{0, 3, 4}, {1, 3, 0}, {0, 0, 0}, {~0u, 1, 0}, {0, ~0u, 0}, {0, 3, ~0u}}) {
        poses[0] = invalid;
        expectError<std::invalid_argument>([&] { g3::ActorCoverage bad(vertices, indices, poses); });
    }
    poses[0] = {0, 3, 0};
    indices[0] = 99;
    expectError<std::invalid_argument>([&] { g3::ActorCoverage bad(vertices, indices, poses); });
}

static void actorEdges() {
    g3::Vertex mesh[] = {{{0, 0}}, {{8, 0}}, {{0, -8}}, {{8, -8}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    g3::Actor draw{0, 6, {8, 8, 1, .5f}};
    auto check = [&](g3::Actor::Clip wanted, unsigned first, unsigned end, std::uint32_t mask) {
        std::uint32_t rows[24]{};
        bool visible = false;
        auto box = bounds.mask(rows, {&draw, 1}, [&](const auto &, bool hit) { visible = hit; });
        CHECK(box == wanted && visible == (mask != 0));
        for (unsigned y = 0; y < 24; ++y) {
            CHECK(rows[y] == (first <= y && y < end ? mask : 0u));
        }
    };
    // Aligned edges occupy exactly one tile even after both axes flip.
    check({8, 8, 16, 16}, 1, 2, 2);
    draw.anchor = {16, 16, -1, .5f};
    draw.scaleY = -1;
    check({8, 8, 16, 16}, 1, 2, 2);
    // The horizontal plant rotates before scaling and clipping.
    draw.swapAxes = true;
    check({16, 16, 24, 24}, 2, 3, 4);
    draw.clip = {18, 16, 24, 22};
    check({18, 16, 24, 22}, 2, 3, 4);
    draw.clip = {};
    draw.swapAxes = false;
    // Include the first and last possible sample centers at 16x.
    draw.anchor = {16 + 1.f / 32, 16 - 1.f / 32, -1, .5f};
    check({8, 7, 17, 16}, 0, 2, 6);
    draw.anchor = {16 - 1.f / 32, 16 + 1.f / 32, -1, .5f};
    check({7, 8, 16, 17}, 1, 3, 3);
    draw.clip = {8, 8, 16, 16};
    check({8, 8, 16, 16}, 1, 2, 2);
    draw.anchor[0] = 8;
    check({0, 0, 0, 0}, 0, 0, 0);
    draw.clip = {};
    draw.anchor = {0, 8, -1, .5f};
    check({0, 0, 0, 0}, 0, 0, 0);
    draw.anchor[0] = 1.f / 32;
    check({0, 0, 1, 8}, 0, 1, 1);
    draw.anchor = {264 - 1.f / 32, 200 - 1.f / 32, -1, .5f};
    check({255, 191, 256, 192}, 23, 24, 1u << 31);
}

static void movingActorBounds() {
    // A diamond reaches its extreme X or Y at a tip. At 45 degrees
    // the old rectangular projection also included the empty corners.
    using g3::Actor;
    using g3::ActorCoverage;
    using g3::Index;
    using g3::TerrainDamage;
    using g3::Vertex;
    const Vertex wheel[] = {{{-32, 0, 0}}, {{0, 32, 0}}, {{32, 0, 0}}, {{0, -32, 0}}};
    const Vertex spinner[] = {{{-32, -4, 0}}, {{0, 4, 32}}, {{32, 4, 0}}, {{0, -4, -32}}};
    const Index quad[] = {0, 1, 3, 1, 2, 3};
    ActorCoverage xy(wheel, quad, {}), xz(spinner, quad, {});
    auto check = [](const ActorCoverage &mesh, const Actor &a, Actor::Clip expected) {
        TerrainDamage actual, wanted;
        ActorCoverage::Projection projection;
        auto box = mesh.project(
            actual.tiles, {&a, 1}, [](const Actor &, bool) {}, [](unsigned) { return ActorCoverage::Cached{}; },
            &projection);
        CHECK(box == expected);
        wanted.add(expected.left, expected.top, expected.right, expected.bottom);
        CHECK(actual.tiles == wanted.tiles);
        CHECK(projection.ends.size() == 1 && projection[0].size() == 1 && projection[0][0] == expected);
    };
    Actor draw{0, 6, {128, 96, 1, .5f}};
    for (int c : {-4096, -2896, -1567, 0, 1567, 2896, 4096}) {
        for (int s : {-4096, -2896, -1567, 0, 1567, 2896, 4096}) {
            if (!c && !s) {
                continue;
            }
            draw.turn = {std::int16_t(c), std::int16_t(s)};
            int radius = (std::max(std::abs(c), std::abs(s)) + 127) / 128;
            auto l = std::int16_t(128 - radius), r = std::int16_t(128 + radius);
            auto t = std::int16_t(96 - radius), b = std::int16_t(96 + radius);
            draw.rotateZ = true;
            check(xy, draw, {l, t, r, b});
            draw.rotateZ = false;
            check(xz, draw, {l, 92, r, 100});
        }
    }

    // X+Z and X-Z give different limits. A negative cosine exchanges
    // the two endpoints. Mirror the result and clip the right side.
    const Vertex slope[] = {{{-16, -8, 0}}, {{0, 8, 16}}, {{8, 8, 0}}, {{0, -8, -8}}};
    ActorCoverage skew(slope, quad, {});
    draw.turn = {-2896, 2896};
    check(skew, draw, {122, 88, 140, 104});
    draw.anchor[2] = -1;
    draw.clip.right = 132;
    check(skew, draw, {116, 88, 132, 104});

    // Only the negative weights move. The unreferenced vertex between
    // the strip endpoints must never expand the bounds.
    const Vertex dune[] = {{{-8, 0, 0, 0}}, {{8, 0, 0, -1}}, {{0, 4000, 0, 32}}, {{-8, -16, 0, 0}}, {{8, -16, 0, -1}}};
    const Index sparse[] = {0, 1, 4, 0, 4, 3};
    ActorCoverage sand(dune, sparse, {});
    draw = {0, 6, {128, 96, 1, .5f}};
    draw.spring = true;
    draw.scaleY = 16;
    check(sand, draw, {120, 96, 136, 128});
    draw.scaleY = -16;
    check(sand, draw, {120, 80, 136, 112});
}

static void retainedProjections() {
    g3::Vertex mesh[] = {{{-80, -12}}, {{80, -12}}, {{-80, 12}}, {{80, 12}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    g3::Actor platform{0, 6, {128, 180, 1, .5f}};
    platform.rotateZ = platform.curved = true;
    platform.turn = {2896, 2896};
    platform.scaleY = 96;
    g3::Actor hidden{0, 6, {400, 64, 1, .5f}};
    g3::Actor sprite{0, 6, {64, 48, -.25f, .5f}};
    sprite.clip = {45, 40, 125, 100};
    std::array draws{platform, hidden, sprite};
    g3::ActorCoverage::Projection prior, next;
    for (unsigned frame = 0; frame < 16; ++frame) {
        draws[2].anchor[0] += 4;
        g3::TerrainDamage got, reference, rebuilt;
        unsigned visited = 0;
        auto visit = [&](const g3::Actor &, bool visible) {
            CHECK(visible == (visited != 1));
            ++visited;
        };
        auto reuse = [&](unsigned i) -> g3::ActorCoverage::Cached {
            if (frame && i < 2) {
                return prior[i];
            }
            return {};
        };
        auto region = bounds.project(got.tiles, draws, visit, reuse, &next);
        CHECK(region == bounds.mask(reference.tiles, draws));
        CHECK(visited == 3 && got.tiles == reference.tiles);
        CHECK(next[0].size() > 2 && next[1].empty() && next[2].size() == 1);
        for (unsigned i = 0; i < draws.size(); ++i) {
            for (auto box : next[i]) {
                rebuilt.add(box.left, box.top, box.right, box.bottom);
            }
        }
        CHECK(rebuilt.tiles == reference.tiles);
        std::swap(prior, next);
    }
}

static void overlayRuns() {
    using g3::ActorCoverage;
    auto check = [](const g3::TerrainDamage &mask) {
        std::array<std::uint32_t, ActorCoverage::maxOverlayRuns> runs;
        auto n = ActorCoverage::listRuns(mask.tiles, runs);
        g3::TerrainDamage decoded;
        for (unsigned i = 0; i < n; ++i) {
            auto word = runs[i];
            unsigned x = word & 31, y = (word >> 5) & 31, width = (word >> 10) + 1;
            CHECK(y < 24 && width <= 32 - x);
            auto bits = (~0u >> (32 - width)) << x;
            CHECK(!(decoded.tiles[y] & bits));
            decoded.tiles[y] |= bits;
        }
        CHECK(decoded.tiles == mask.tiles);
        return n;
    };
    CHECK(check({}) == 0);
    CHECK(check(g3::TerrainDamage::full()) == 24);
    g3::TerrainDamage mask;
    for (unsigned x = 0; x < 32; ++x) {
        for (unsigned end = x + 1; end <= 32; ++end) {
            mask.tiles[23] = (~0u << x) & (~0u >> (32 - end));
            CHECK(check(mask) == 1);
        }
    }
    mask.tiles.fill(0xaaaaaaaa);
    CHECK(check(mask) == ActorCoverage::maxOverlayRuns);
    mask.tiles.fill(0x55555555);
    CHECK(check(mask) == ActorCoverage::maxOverlayRuns);
}

static void clearRectangles() {
    auto check = [](const g3::TerrainDamage &coverage) {
        g3::ActorClearRects rects(coverage);
        CHECK(rects.count <= rects.capacity);
        g3::TerrainDamage decoded;
        unsigned area = 0;
        for (unsigned i = 0; i < rects.count; ++i) {
            auto packed = rects.bounds[i];
            unsigned l = packed & 255, t = (packed >> 8) & 255, r = (packed >> 16) & 255, b = packed >> 24;
            CHECK(l < r && r <= 32 && t < b && b <= 24);
            area += (r - l) * (b - t);
            auto mask = (~0u << l) & (~0u >> (32 - r));
            for (unsigned y = t; y < b; ++y) {
                CHECK(!(decoded.tiles[y] & mask));
                decoded.tiles[y] |= mask;
            }
        }
        CHECK(decoded.tiles == coverage.tiles && area == rects.tiles);
        return rects.count;
    };
    CHECK(check({}) == 0);
    CHECK(check(g3::TerrainDamage::full()) == 1);
    g3::TerrainDamage mask;
    mask.tiles.fill(0xc000003fu);
    CHECK(check(mask) == 2);
    mask.tiles[12] = 0;
    CHECK(check(mask) == 4);
    // Keep both edge columns continuous as a run appears, widens
    // and disappears between them. Neither neighbor can extend it.
    mask.tiles.fill(0x80000001u);
    mask.tiles[1] |= 0x1800;
    mask.tiles[2] |= 0x3c00;
    mask.tiles[3] |= 0x1800;
    CHECK(check(mask) == 5);
    // A wider previous run at either edge must start a new rectangle
    // when it narrows, including a run ending at column 32.
    mask.tiles.fill(0x80000001u);
    mask.tiles[0] = 0xc0000003u;
    CHECK(check(mask) == 4);
    for (unsigned y = 0; y < 24; ++y) {
        mask.tiles[y] = y % 2 ? 0x55555555u : 0xaaaaaaaau;
    }
    CHECK(check(mask) == 384);
    // Include every start and length, including a carry out of bit 31.
    for (unsigned l = 0; l < 32; ++l) {
        for (unsigned r = l + 1; r <= 32; ++r) {
            mask.tiles.fill((~0u << l) & (~0u >> (32 - r)));
            CHECK(check(mask) == 1);
        }
    }
}

static void actorHistory() {
    g3::Vertex mesh[] = {{{0, 0}}, {{8, 0}}, {{0, -8}}, {{8, -8}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    std::array<g3::Actor, 8> base{};
    for (unsigned i = 0; i < base.size(); ++i) {
        base[i] = {0, 6, {float(i * 16), 8, 1, .5f}};
    }
    g3::ActorEdits edits;
    g3::ActorRepaint plan, rectangles;
    g3::ActorRepaint::Mode rectangleMode{};
    g3::ActorCoverage::Projection projected;
    auto visit = [](const g3::Actor &, bool) {};
    auto check = [&](std::span<const g3::Actor> before, std::span<const g3::Actor> next,
                     const g3::TerrainDamage &expected, unsigned writes) {
        g3::ActorHistory old;
        old.draws.assign(before.begin(), before.end());
        bounds.project(
            old.covered.tiles, before, visit, [](unsigned) { return g3::ActorCoverage::Cached{}; }, &old.projection);
        bool equal = edits.compare(old.draws, next);
        CHECK(equal == std::ranges::equal(before, next));
        auto reuse = [&](unsigned i) { return edits.lookup(old.projection, i, unsigned(next.size())); };
        g3::TerrainDamage cover, reference, damage;
        auto region = bounds.project(cover.tiles, next, visit, reuse, &projected);
        CHECK(region == bounds.mask(reference.tiles, next));
        CHECK(cover.tiles == reference.tiles);
        edits.include(damage, old, next, projected, cover);
        CHECK(damage.tiles == expected.tiles);
        auto mode = plan.select(cover, damage, region, next, projected);
        rectangleMode = rectangles.selectRectangles(cover, damage, region, next, projected, edits);
        CHECK(old.replace(next, cover, projected, &edits) == writes);
        CHECK(std::ranges::equal(old.draws, next) && old.covered.tiles == reference.tiles);
        return mode;
    };

    // Every subset moves one tile right. Each edited actor damages
    // exactly two tiles. Stationary actors inside the box must replay.
    for (unsigned mask = 0; mask < 256; ++mask) {
        auto next = base;
        g3::TerrainDamage expected;
        for (unsigned i = 0; i < next.size(); ++i) {
            if (mask & (1u << i)) {
                next[i].anchor[0] += 8;
                expected.tiles[1] |= 3u << (2 * i);
            }
        }
        auto mode = check(base, next, expected, std::popcount(mask));
        CHECK(edits.matches == base.size() - std::popcount(mask));
        CHECK(!edits.repaintOnly());
        // Indirect rectangles preserve the stationary gaps even when
        // the two outermost draws move. Only new footprints need clears.
        if (mask == 255) {
            CHECK(rectangleMode == g3::ActorRepaint::Full);
        } else {
            CHECK(rectangleMode == (mask ? g3::ActorRepaint::Partial : g3::ActorRepaint::Reuse));
            CHECK(rectangles.retained == edits.matches);
            g3::TerrainDamage occupied;
            unsigned index = 0;
            for (unsigned i = 0; i < next.size(); ++i) {
                if (mask & (1u << i)) {
                    occupied.tiles[1] |= 2u << (2 * i);
                    CHECK(index < rectangles.draws.size() && rectangles.draws[index] == next[i]);
                    ++index;
                }
            }
            CHECK(index == rectangles.draws.size());
            CHECK(rectangles.clearMask.tiles == occupied.tiles);
        }
        if (!mask) {
            CHECK(mode == g3::ActorRepaint::Reuse && plan.retained == base.size());
        } else if ((mask & 129) == 129) {
            CHECK(mode == g3::ActorRepaint::Full);
        } else {
            unsigned first = std::countr_zero(mask), end = std::bit_width(mask);
            CHECK(mode == g3::ActorRepaint::Partial && plan.draws.size() == end - first);
            CHECK(plan.retained + plan.draws.size() == base.size());
            CHECK(plan.box.left == int(first * 16 + 8) && plan.box.right == int(end * 16));
            CHECK(plan.box.top == 8 && plan.box.bottom == 16);
            g3::TerrainDamage covered, clear;
            for (unsigned i = 0; i < next.size(); ++i) {
                auto tile = 1u << (2 * i + ((mask >> i) & 1));
                covered.tiles[1] |= tile;
                if (i >= first && i < end) {
                    clear.tiles[1] |= tile;
                    next[i].clip = plan.box;
                    CHECK(plan.draws[i - first] == next[i]);
                }
            }
            CHECK(plan.clearTiles(covered).tiles == clear.tiles);
        }
    }

    // Recolor two stationary sprites, then mix in a position change.
    auto recolored = base;
    recolored[1].paletteShift = 1;
    recolored[6].paletteShift = 2;
    g3::TerrainDamage colors;
    colors.tiles[1] = (1u << 2) | (1u << 12);
    CHECK(check(base, recolored, colors, 2) == g3::ActorRepaint::Partial);
    CHECK(edits.repaintOnly() && edits.repaints == 2);
    CHECK(rectangleMode == g3::ActorRepaint::Partial && rectangles.draws.size() == 2);
    CHECK(rectangles.clearMask.tiles == colors.tiles);
    recolored[2].anchor[0] += 8;
    colors.tiles[1] |= 3u << 4;
    CHECK(check(base, recolored, colors, 3) == g3::ActorRepaint::Partial);
    CHECK(!edits.repaintOnly() && edits.repaints == 2);

    // Shift every possible suffix by inserting and removing a disjoint actor.
    g3::TerrainDamage extra;
    extra.tiles[10] = 1u << 23;
    for (unsigned i = 0; i <= base.size(); ++i) {
        std::vector<g3::Actor> larger(base.begin(), base.end());
        larger.insert(larger.begin() + i, g3::Actor{0, 6, {184, 80, 1, .5f}});
        CHECK(check(base, larger, extra, larger.size()) == g3::ActorRepaint::Partial);
        CHECK(edits.matches == base.size() && plan.draws.size() == 1);
        CHECK(rectangleMode == g3::ActorRepaint::Partial && rectangles.draws.size() == 1);
        CHECK(rectangles.clearMask.tiles == extra.tiles);
        CHECK(check(larger, base, extra, base.size()) == g3::ActorRepaint::Reuse);
        CHECK(edits.matches == base.size() && plan.retained == base.size());
        CHECK(rectangleMode == g3::ActorRepaint::Reuse && rectangles.retained == base.size());
    }

    // A wave with a 24-pixel changing band and a uniform tint below.
    // Reuse the lower rows even when the last draw is the only draw.
    g3::Actor wave{0, 6, {0, 64, 32, .08f}};
    wave.scaleY = 16;
    wave.effect = g3::Actor::Effect::Water;
    wave.flatWaterRows = 13;
    auto ripple = wave;
    ripple.turn[0] = 512;
    g3::TerrainDamage band;
    band.add(0, 64, 256, 88);
    CHECK(check(std::span(&wave, 1), std::span(&ripple, 1), band, 1) == g3::ActorRepaint::Partial);
    CHECK(edits.canRetain() && !edits.matches && edits.repaintOnly() && plan.box.bottom == 88);
    CHECK(rectangleMode == g3::ActorRepaint::Partial && rectangles.clearMask.tiles == band.tiles);
    CHECK(rectangles.draws.size() == 1 && rectangles.draws.front().clip.bottom == 88);

    // The moving surface must restore the old edge in either direction.
    // Edits below the surface survive the water cut, including a change
    // in the length of the list and the removal of the last sprite.
    auto higher = ripple;
    higher.anchor[1] -= 8;
    higher.scaleY = 17;
    higher.flatWaterRows = 14;
    band.add(0, 56, 256, 64);
    g3::Actor swimmer{0, 6, {16, 136, 1, .5f}};
    g3::Actor withSwimmer[] = {swimmer, higher};
    band.add(16, 136, 24, 144);
    CHECK(check(std::span(&wave, 1), withSwimmer, band, 2) == g3::ActorRepaint::Partial);
    CHECK(!edits.matches && !edits.repaints && plan.box.bottom == 144);
    CHECK(check(withSwimmer, std::span(&wave, 1), band, 1) == g3::ActorRepaint::Partial);
    swimmer.anchor[0] += 16;
    g3::Actor shifted[] = {swimmer, wave};
    band.add(32, 136, 40, 144);
    CHECK(check(withSwimmer, shifted, band, 2) == g3::ActorRepaint::Partial);
    CHECK(!edits.matches && plan.draws.size() == 2);

    // Ordinary water, clipped draws and the first frame lack a proof
    // for both views. In each case the full strip must be restored.
    g3::TerrainDamage entire;
    entire.add(0, 64, 256, 192);
    CHECK(check({}, std::span(&wave, 1), entire, 1) == g3::ActorRepaint::Full);
    ripple.flatWaterRows = 0;
    CHECK(check(std::span(&ripple, 1), std::span(&wave, 1), entire, 1) == g3::ActorRepaint::Full);
    ripple.flatWaterRows = 13;
    ripple.clip.left = 16;
    CHECK(check(std::span(&wave, 1), std::span(&ripple, 1), entire, 1) == g3::ActorRepaint::Full);
    ripple.clip = {};
    ripple.anchor[3] = .9f;
    CHECK(check(std::span(&wave, 1), std::span(&ripple, 1), entire, 1) == g3::ActorRepaint::Full);
}

static void boardCoverage() {
    g3::Vertex mesh[] = {{{-128, -8}}, {{128, -8}}, {{-128, 8}}, {{128, 8}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    g3::Actor board{0, 6, {128, 96, 1, 0.5f}};
    board.rotateZ = true;
    for (int sign : {-1, 1}) {
        board.turn = {2896, std::int16_t(sign * 2896)};
        std::uint32_t rows[24]{};
        bounds.mask(rows, std::span(&board, 1));
        unsigned count = 0;
        for (auto row : rows) {
            count += std::popcount(row);
        }
        // A diagonal's full bounding box covers over 500 tiles.
        CHECK(count > 60 && count < 210);
        // Independently project a dense grid including all four edges.
        for (int x = -128; x <= 128; ++x) {
            for (int y = -8; y <= 8; ++y) {
                int u = 128 + ((x - sign * y) * 2896 >> 12);
                int v = 96 + ((-sign * x - y) * 2896 >> 12);
                if (v >= 0 && v < 192) {
                    CHECK(rows[v / 8] & (1u << (u / 8)));
                }
            }
        }
    }
}

static void curvedCoverage() {
    g3::Vertex mesh[] = {{{-80, -12}}, {{80, -12}}, {{-80, 12}}, {{80, 12}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    g3::Actor draw{0, 6, {128, 180, 1, 0.5f}};
    draw.rotateZ = draw.curved = true;
    for (int sign : {-1, 1}) {
        for (float h : {52.f, 81.75f, 132.f}) {
            draw.turn = {2896, std::int16_t(sign * 2896)};
            draw.scaleY = h;
            std::uint32_t rows[24]{};
            auto box = bounds.mask(rows, {&draw, 1});
            auto check = [&](float x, float y, float centerX, float centerY) {
                // Test each edge from the inside. At the pinned end the
                // right edge is exactly x=144, outside the half-open span.
                int u = int(std::nextafter(128 + x, 128 + centerX));
                int v = int(std::nextafter(180 - y, 180 - centerY));
                if (u >= 0 && u < 256 && v >= 0 && v < 192) {
                    CHECK(u >= box.left && u < box.right && v >= box.top && v < box.bottom);
                    CHECK(rows[v / 8] & (1u << (u / 8)));
                }
            };
            float c = draw.turn[0] / 4096.f, s = draw.turn[1] / 4096.f;
            float dx = -s * h / 2, dy = (1 + c) * h / 2;
            for (int i = -80; i <= 80; ++i) {
                for (int edge : {-12, 12}) {
                    check(dx + c * i - s * edge, dy + s * i + c * edge, dx, dy);
                }
            }
            // Sample both ribbon edges along the quadratic centreline.
            for (int i = 0; i <= 64; ++i) {
                float t = i / 64.f, a = 1 - t;
                float x = a * a * dx, y = a * a * dy + a * t * h - t * t;
                float vx = -a * dx, vy = a * (h / 2 - dy) - t * (h / 2 + 1);
                for (int side : {-16, 16}) {
                    float k = side / std::hypot(vx, vy);
                    check(x - k * vy, y + k * vx, x, y);
                }
            }
        }
    }
}

static void mushrooms() {
    constexpr int unit = Body::unit;
    RockingMushroom m({400, 912, 0x1203});
    CHECK(m.x == 400 * unit && m.base == 976 * unit && m.height == 52 * unit && m.halfWidth == 30 * unit);
    m.advance();
    m.advance();
    CHECK(m.angle == 151 && m.turn[0] == 4096 && m.turn[1] > 0);
    m.reset();
    CHECK(!m.active && !m.angle && !m.turn[1]);
    RockingMushroom reverse({400, 912, 0x123d});
    reverse.advance();
    reverse.advance();
    CHECK(reverse.angle == -151);
    RockingMushroom spring({256, 128, 0x2f7110});
    CHECK(spring.width == 7 && spring.height == 84 * unit && spring.base == 272 * unit);
    spring.advance();
    CHECK(!spring.angle);
    spring.advance(true);
    for (int i = 0; i < 16; ++i) {
        spring.advance();
    }
    CHECK(spring.angle == 2048 && spring.height == 132 * unit);
    spring.reset();
    spring.advance();
    CHECK(spring.height == 84 * unit && !spring.angle);
}

static void travelingCaps() {
    constexpr int u = Body::unit;
    RockingMushroom cap({2848, 400, 0x032d2207, true});
    CourseRandom random{0xd43bc79e};
    cap.advance();
    CHECK(!cap.moving() && cap.x == 2848 * u && cap.height == 84 * u);
    cap.advance(true);
    CHECK(cap.moving() && cap.x == 2848 * u && !cap.angle);
    cap.advanceTravel(random);
    CHECK(cap.x == 2848 * u + 512 && cap.angle == -33 && cap.height == 84 * u + 120);
    for (int t = 1; t < 74; ++t) {
        cap.advanceTravel(random);
    }
    CHECK(random.state == 0x538418d6 && !cap.angle && cap.x == 11954176);
    for (int t = 0; t < 74; ++t) {
        cap.advanceTravel(random);
    }
    CHECK(random.state == 0x88f7c36e && !cap.angle);
    cap.reverse();
    cap.advanceTravel(random);
    CHECK(cap.x == 12257280 - u && cap.angle > 0);
    cap.reset();
    CHECK(!cap.moving() && cap.x == 2848 * u && cap.height == 84 * u && !cap.angle);
}

static void risingStomps() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    Stage s(*room);
    // Keep the enemy on flat ground. Measure upward movement in
    // empty space so the probes use the same velocity as the contact.
    auto contact = [&](int overlap) {
        s.player = {80 * u, 144 * u, 0, -3 * u};
        s.step({});
        int rise = 144 * u - s.player.y;
        CHECK(rise > 0);
        s.player = {80 * u, 144 * u + overlap + rise, 0, -3 * u};
        s.enemies.push_back({80 * u, 160 * u});
        s.step({});
    };
    contact(u);
    CHECK(!s.dying() && s.stomps == 1 && s.enemies.empty());
    contact(3 * u);
    CHECK(!s.dying() && s.stomps == 2 && s.enemies.empty());
    contact(8 * u);
    CHECK(s.dying() && s.stomps == 2);
    s.restart();
    contact(2 * u);
    CHECK(s.dying() && !s.stomps);
}

static void pulleys() {
    // The parent observes the previous platform tick. A quick step
    // off during the four-tick delay must not pay out any rope.
    Pulley lift({100, 32, 96, 40, 88});
    int start = lift.offset;
    for (int i = 0; i < 4; ++i) {
        lift.advance(0, true);
    }
    CHECK(lift.platforms[0].angle && !lift.platforms[1].angle);
    lift.advance(-1, false);
    lift.advance(-1, false);
    CHECK(lift.phase == Pulley::Idle && lift.offset == start);
    for (int i = 0; i < 30; ++i) {
        lift.advance(1, false);
    }
    CHECK(lift.offset < start && lift.speed == -24 * 85 && lift.angle);
    for (int i = 0; i < 10; ++i) {
        lift.advance(-1, false);
    }
    CHECK(lift.phase == Pulley::Idle && !lift.speed);
    for (int i = 0; i < 200 && lift.phase != Pulley::Warning; ++i) {
        lift.advance(0, true);
        CHECK(lift.length(0) + lift.length(1) == 128 * Body::unit);
    }
    CHECK(lift.phase == Pulley::Warning && !lift.length(1));
    for (int i = 0; i < 16; ++i) {
        lift.advance(-1, false);
    }
    CHECK(lift.phase == Pulley::Falling && !lift.fall);
    lift.advance(-1, false);
    CHECK(lift.fall == 0x200);
}

static void walkerActivation() {
    auto room = std::make_unique<Course>();
    room->width = 1024;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->walkers = {{320, 64}, {327, 64}};
    room->koopas = {{328, 64, true}};
    Stage s(*room);
    CHECK(s.enemies.empty() && s.koopas.empty());
    // The two lists have different activation margins. Check each
    // boundary and the preceding column, including the first at x=0.
    for (unsigned x = 0; x <= 9; ++x) {
        s.player.x = (112 + x) * Body::unit;
        s.step({});
        CHECK(s.camera().x == x);
        CHECK(s.enemies.size() == unsigned(x >= 1) + unsigned(x >= 8));
        CHECK(s.koopas.size() == unsigned(x >= 4));
    }
    s.restart();
    CHECK(s.enemies.empty() && s.koopas.empty());
    s.player.x = 120 * Body::unit;
    s.step({});
    CHECK(s.enemies.size() == 2 && s.koopas.size() == 1);

    // An entrance can start to the right of a pending actor. Reversing
    // to the 208-pixel boundary must still activate it from behind.
    room->spawnX = 440;
    room->walkers = {{220, 64}};
    room->koopas.clear();
    Stage back(*room);
    CHECK(back.enemies.empty());
    back.player.x = 429 * Body::unit;
    back.step({});
    CHECK(back.enemies.empty());
    back.player.x = 428 * Body::unit;
    back.step({});
    CHECK(back.enemies.size() == 1);
}

static void underwaterContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->underwater = true;
    room->fish = {{136, 96, true}, {168, 96, false}, {352, 96, false}};
    Stage s(*room);
    CHECK(!room->water && s.fish.size() == 2);
    auto capacity = s.fish.capacity();
    s.step({});
    CHECK(s.swimming && !s.waterTicks && s.player.vy == 0xb0);
    for (unsigned i = 1; i < 8; ++i) {
        s.step({});
    }
    CHECK(s.fish[0].body.x == 132 * u && s.fish[0].body.y == 96 * u + 0x100 && s.fish[0].angle == 0x40);
    CHECK(s.fish[1].body.x == 164 * u && s.fish[1].body.y == 96 * u);
    s.step({1, false, true});
    CHECK(s.stroking() && s.player.vy < 0 && s.player.vx > 0);

    s.restart();
    CHECK(!s.swimming && s.fish.size() == 2 && s.fish.capacity() == capacity && s.fish[0].age == 0);
    // The corner of a large fish's bounding square is outside its
    // circular collider. Move level with the fish and the next step hits.
    s.player = {116 * u, 121 * u};
    s.step({});
    CHECK(!s.dying());
    s.player = {116 * u, 100 * u};
    s.step({});
    CHECK(s.dying());
}

static void sharkContacts() {
    using S = Stage::Shark;
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 768;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->underwater = true;
    room->sharkZones.push_back({0, 0, 96, 192, 0});
    Stage s(*room);
    CHECK(s.camera().x == 0);
    s.step({});
    CHECK(s.sharks.size() == 2 && s.sharkCreators[0].timer == 240);
    auto &first = s.sharks[0];
    auto &second = s.sharks[1];
    CHECK(first.body.column() == 303 && second.body.column() == 318);
    CHECK(std::abs(first.body.row() - second.body.row()) == 96);
    CHECK(second.motion == S::Straight && second.body.vx == -0x1f80);
    s.player.x = 120 * u;
    s.step({});
    CHECK(s.sharkCreators[0].timer == 240 && second.age == 2);
    for (unsigned i = 2; i < 64; ++i) {
        second.advance();
    }
    CHECK(!second.body.vx && second.body.x == 257 * u);
    for (unsigned i = 0; i < 16; ++i) {
        second.advance();
    }
    CHECK(second.body.vx == -3 * u && second.body.x == 257 * u);
    second.advance();
    CHECK(second.body.x == 254 * u && second.body.vx == -0x2f80);

    // Kind 3 enters on the opposite half of the screen from the player.
    room->sharkZones.clear();
    room->sharkAmbushes = {224};
    s.restart();
    s.player.y = 144 * u;
    s.step({});
    CHECK(s.sharks.size() == 1 && s.sharks.front().sign == 1 && s.sharks.front().body.row() == 48);
    s.restart();
    s.step({});
    CHECK(s.sharks.size() == 1 && s.sharks.front().body.row() == 176);
    // Hit the nose outside the main body rectangle.
    s.sharks.front().body = {s.player.x - 35 * u, s.player.y + 4 * u, 0x2800};
    s.step({});
    CHECK(s.dying());
    s.restart();
    s.step({});
    s.sharks.front().body = {s.player.x, s.player.y, 0x2800};
    s.star = 30;
    s.step({});
    CHECK(!s.dying() && s.sharks.empty());

    // An underwater P Switch toggles the affected cells once. The
    // same room also supports bumpers without a moray chase.
    room->sharkAmbushes.clear();
    room->bumpers.push_back({176, 96});
    room->sandSwitches.push_back({{64, 48, 0}, true, false, true, true});
    room->blueTiles.push_back({10, 8, 0x22, 0x50});
    auto &cell = room->terrain.cells[8][10];
    cell = 0x22;
    s.restart();
    s.dirty.clear();
    s.player = {72 * u, 81 * u, 0, -3 * u};
    for (int t = 0; t < 4; ++t) {
        s.step({});
    }
    CHECK(s.sandButtons[0].remaining == 540 && s.dirty.size() == 1 && cell == 0x50);
    s.player = {156 * u, 102 * u};
    s.step({});
    CHECK(s.pursuit.lock == 64 && s.pursuit.pushX < 0 && s.morays.empty());
    s.restart();
    CHECK(!s.pursuit.lock && cell == 0x22);
}

static void riverContacts() {
    constexpr int u = Body::unit;
    WheelLift lift{{80, 80, -0x80, true}};
    CHECK(lift.arms() == 3 && lift.offset(0)[0] == 40 * u && !lift.offset(0)[1]);
    CHECK(lift.offset(1)[1] < -34 * u && lift.offset(2)[1] > 34 * u);
    lift.angle = 0xc000;
    CHECK(!lift.offset(0)[0] && lift.offset(0)[1] == 40 * u);

    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->water = {160, 0, 0, 0, 20};
    room->striders.push_back({160, true});
    Stage s(*room);
    s.step({});
    auto &strider = s.striders.front();
    CHECK(strider.phase == Stage::Strider::Drop && !strider.age && !strider.bombAge);
    strider.age = 67;
    s.step({});
    CHECK(!strider.bombAge);
    s.step({});
    CHECK(strider.bombAge == 1 && strider.bomb.row() == 168);
    s.step({});
    CHECK(strider.bombAge == 2 && strider.bomb.row() == 171 && strider.bomb.vy == 0x3000);
    // Stomping the parent must leave an already released bomb active.
    s.player = {160 * u, 143 * u, 0, 2 * u};
    s.step({});
    CHECK(s.stomps == 1 && s.player.vy < 0 && strider.phase == Stage::Strider::Gone && strider.bombAge == 3);
    s.player = {160 * u, 182 * u};
    s.step({});
    CHECK(s.dying() && !strider.bombAge);

    // The 16-pixel line can hit two cells on the same update. Both
    // break, and the bomb continues into the row below. A solid cell
    // on one end does not cancel the other end's break.
    room->terrain.flags[25] = 0x80002;
    room->terrain.flags[26] = 0x80004;
    room->terrain.flags[27] = 0x10000;
    room->terrain.flags[28] = 0x20040034;
    auto &cells = room->terrain.cells;
    cells[10][9] = cells[10][10] = 25;
    cells[11][9] = 27;
    cells[11][10] = 26;
    s.restart();
    s.dirty.clear();
    auto &drop = s.striders.front();
    drop.phase = Stage::Strider::Gone;
    drop.bomb = {160 * u, 159 * u, 0, 2 * u};
    drop.bombAge = 1;
    s.step({});
    CHECK(drop.bombAge == 2 && !cells[10][9] && !cells[10][10] && s.dirty.size() == 2);
    drop.bomb = {160 * u, 175 * u, 0, 2 * u};
    s.step({});
    CHECK(drop.bombAge == 3 && cells[11][9] == 27 && cells[11][10] == 15 && s.dirty.size() == 3);
    s.step({});
    CHECK(!drop.bombAge && s.dirty.size() == 3);
    s.restart();
    CHECK(cells[10][9] == 25 && cells[10][10] == 25 && cells[11][10] == 26);
    // At a tile center both endpoints lie in one cell. Do not clear
    // the cell to the right or a protected block under the same probe.
    auto &center = s.striders.front();
    center.phase = Stage::Strider::Gone;
    center.bomb = {152 * u, 159 * u, 0, 2 * u};
    center.bombAge = 1;
    s.dirty.clear();
    s.step({});
    CHECK(center.bombAge == 2 && !cells[10][9] && cells[10][10] == 25 && s.dirty.size() == 1);
    s.restart();
    cells[10][9] = 28;
    auto &protectedBlock = s.striders.front();
    protectedBlock.phase = Stage::Strider::Gone;
    protectedBlock.bomb = {152 * u, 159 * u, 0, 2 * u};
    protectedBlock.bombAge = 1;
    s.dirty.clear();
    s.step({});
    CHECK(cells[10][9] == 28 && s.dirty.empty());

    room->striders.clear();
    room->redSwitch = {80, 112, true};
    room->redTiles = {{9, 5, 0x1d}};
    auto &cell = room->terrain.cells[5][9];
    cell = 0x1d;
    s.restart();
    s.dirty.clear();
    s.player = {88 * u, 145 * u, 0, -3 * u};
    s.step({});
    CHECK(s.switchContacts == 2 && s.dirty.empty());
    for (int i = 0; i < 3; ++i) {
        s.step({});
    }
    CHECK(s.redTicks == 540 && s.dirty.size() == 1 && cell == Course::redPanel);
    s.restart();
    CHECK(!s.redTicks && cell == 0x1d);
}

static void surfaceFishContacts() {
    using F = SurfaceFish;
    constexpr int unit = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->water = {160, 0, 0, 0, 31};
    room->surfaceJumpers = {{216, 144}};
    room->spinyFishZones = {{0, 0, 256, 192, 192}};
    Stage s(*room);
    CHECK(s.surfaceFish.size() == 2);
    s.step({});
    auto &jumper = s.surfaceFish[0];
    auto &spiny = s.surfaceFish[1];
    CHECK(jumper.phase == F::Swim && spiny.phase == F::Swim);
    CHECK(spiny.body.column() == 288 && spiny.body.vx == -0x2800);
    // A free jumper can be stomped during the arc.
    jumper.phase = F::Jump;
    jumper.body = {s.player.x, s.player.y + unit, -0x800, 0};
    s.player.vy = unit;
    s.step({});
    CHECK(!s.dying() && s.stomps == 1 && jumper.phase == F::Gone && s.player.vy < 0);
    // The much larger spiny fish hurts on the same contact.
    spiny.phase = F::Jump;
    spiny.body = {s.player.x, s.player.y + unit, 0x2000, 0};
    s.player.vy = unit;
    s.step({});
    CHECK(s.dying() && s.stomps == 1);
    s.restart();
    CHECK(s.surfaceFish.size() == 2 && !s.surfaceFish[0].visible() && !s.surfaceFish[1].visible());
}

static void underwaterUpdates() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->underwater = true;
    room->fish = {{40, 96, false}, {44, 96, false}, {128, 96, false}, {184, 96, false}, {216, 96, false}};
    room->angledCoins = {{313, 32, 1448, 1448}, {313, 48, 1892, 784}};
    Stage s(*room);
    auto capacity = s.fish.capacity();
    auto random = s.underwaterRandom;
    // The star removes the first two fish. The projectile still hits
    // a distant fish, even though the player is beyond contact range.
    s.star = 60;
    s.shots.push_back({184 * u, 98 * u});
    s.step({});
    CHECK(s.fish.size() == 2 && s.shots.empty() && s.fish.capacity() == capacity);
    CHECK(s.fish[0].age == 1 && s.fish[0].body.x == 128 * u - 0x800);
    CHECK(s.fish[1].age == 1 && s.fish[1].body.x == 216 * u - 0x800);
    // Spawn both coins on the first update with a qualifying camera
    // position, without consuming randomness or advancing them early.
    CHECK(s.camera().x == 0 && s.angledCoins.empty() && s.underwaterRandom.state == random.state);
    s.player.x = 168 * u;
    s.step({1});
    CHECK(s.camera().x > 0 && s.angledCoins.empty() && s.underwaterRandom.state == random.state);
    s.step({1});
    CHECK(s.angledCoins.size() == 2 && s.angledCoins[0].age == 0 && s.angledCoins[1].age == 0);
    for (const auto &c : s.angledCoins) {
        CHECK(c.horizontalFirst == bool(random.choose(2)));
    }
    s.step({1});
    CHECK(s.angledCoins[0].body.x == 313 * u - 1448 && s.angledCoins[1].body.x == 313 * u - 1892);
    CHECK(s.underwaterRandom.state == random.state);
}

static void booEncounters() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 64;
    room->spawnY = 96;
    room->boos = {{128, 96}, {448, 96}};
    Stage s(*room);
    CHECK(s.boos.size() == 2 && s.boos.front().state == Boo::Active && s.boos.back().state == Boo::Dormant);
    auto b = s.boos.front();
    Body player{64 * u, 96 * u};
    for (int i = 0; i < 16; ++i) {
        b.advance(player, 1, 8 * u);
    }
    CHECK(b.pose == 3 && b.stop == 16 && b.drawY() == 93 * u);
    for (int i = 1; i < 16; ++i) {
        b.advance(player, -1, 8 * u);
        CHECK(!b.body.vx && b.pose == 3);
    }
    for (int i = 1; i <= 82; ++i) {
        b.advance(player, -1, 8 * u);
        CHECK(b.body.vx == -0x20 * (i == 82 ? 80 : i) && !b.body.vy);
    }
    b.advance(player, 1, 8 * u);
    CHECK(!b.body.vx && b.stop == 16);

    // The circular contact includes the bob. An invincible hit removes
    // the placement until a restart, including on a stationary camera.
    s.boos.front().body = s.player;
    s.star = 10;
    s.step({});
    s.step({});
    CHECK(s.boos.front().state == Boo::Defeated && !s.dying());
    s.restart();
    CHECK(s.boos.front().state == Boo::Active && s.boos.front().targetOffset == 0);
    s.boos.front().body = s.player;
    s.step({});
    CHECK(s.dying());
}

static void bombBlastContacts() {
    constexpr int u = Body::unit;
    using Bomb = Stage::BobOmb;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    Stage s(*room);
    auto advance = [&] { s.advanceBobOmbs({0, 0}, 6 * u, 6 * u, false); };
    for (bool reverse : {false, true}) {
        int sign = reverse ? -1 : 1;
        Bomb source{{128 * u, 96 * u}, 1, 0, false, Bomb::Lit};
        source.fuse = 1;
        Bomb target{{(128 + 25 * sign) * u, 96 * u}, 2, 0, false, Bomb::Lit};
        target.fuse = 60;
        s.bobOmbs = {source, target};
        if (reverse) {
            std::ranges::reverse(s.bobOmbs);
        }
        auto &victim = s.bobOmbs[!reverse];
        advance();
        CHECK(s.bobOmbs[reverse].phase == Bomb::Blast && victim.phase == Bomb::Lit);
        advance();
        CHECK(victim.phase == Bomb::Flight && !victim.fuse && !victim.timer);
        CHECK(victim.body.vx == sign * u && victim.body.vy == -0x3000);
        int y = victim.body.y;
        advance();
        CHECK(victim.timer == 1 && victim.body.x == (128 + 26 * sign) * u);
        CHECK(victim.body.y == y - 0x2d00);
        target.body.x = (128 + 26 * sign) * u;
        s.bobOmbs = {source, target};
        advance();
        advance();
        CHECK(s.bobOmbs.back().phase == Bomb::Lit && s.bobOmbs.back().fuse == 58);
    }
}

static void reefActors() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 768;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 80;
    room->underwater = true;
    room->bloopers = {{136, 96}, {408, 112}};
    room->kelp = {{64, 176}, {408, 176}};
    Stage s(*room);
    CHECK(s.hasAquaticActors() && s.bloopers.size() == 1 && s.activeKelp().size() == 1);
    auto capacity = s.bloopers.capacity();
    for (int i = 0; i < 21; ++i) {
        s.step({});
    }
    auto &b = s.bloopers.front();
    CHECK(b.motion == Blooper::Sink && !b.sinkTimer && b.body.vy == 0x800 && b.frame() == 10);
    CHECK(s.activeKelp().front().frame(s.ticks) == 21);
    s.step({});
    CHECK(b.motion == Blooper::Rise && b.targetX == -0x2400 && !b.frame());
    s.step({});
    CHECK(b.body.vx == -0x200 && b.body.vy == 0x600);
    s.player = {b.body.x, b.body.y + 6 * u};
    s.step({});
    CHECK(s.dying());

    s.restart();
    CHECK(s.bloopers.size() == 1 && s.bloopers.capacity() == capacity && !s.bloopers.front().halfFrame);
    s.player = {136 * u, 102 * u};
    s.star = 60;
    s.step({});
    CHECK(s.bloopers.empty() && !s.dying());
    s.player.x = 416 * u;
    s.step({});
    s.step({});
    CHECK(s.bloopers.size() == 1 && s.bloopers.front().body.x == 408 * u);
    CHECK(s.activeKelp().size() == 1 && s.activeKelp().front().at.x == 408);
    s.shots.push_back({408 * u, 116 * u});
    s.step({});
    CHECK(s.bloopers.empty() && s.shots.empty());

    // The other single-Blooper variant copies the player's facing,
    // even when pointing away. It never consumes a random third turn.
    room->bloopers.front().followFacing = true;
    for (int direction : {1, -1}) {
        s.restart();
        s.facing = direction;
        auto &mirror = s.bloopers.front();
        mirror.rises = 2;
        auto random = s.underwaterRandom.state;
        for (int tick = 0; tick < 22; ++tick) {
            s.step({});
        }
        CHECK(mirror.motion == Blooper::Rise && mirror.targetX == direction * 0x2400);
        CHECK(s.underwaterRandom.state == random);
    }
}

static void deepWaterSpawns() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->address = {3, 3, 2};
    room->width = 512;
    room->height = 512;
    room->spawnX = 32;
    room->spawnY = 80;
    room->underwater = true;
    // Deep records precede shallow ones in the same horizontal window.
    room->bloopers = {{128, 488}, {208, 128}};
    room->angledCoins = {{136, 320, 1448, 1448}, {168, 80, 1448, 1448}};
    room->currents = {{160, 464, Course::Current::Up}, {192, 128, Course::Current::Up}};
    room->fish = {{120, 128, false, 0x400}, {200, 128, false}};
    Stage s(*room);
    CHECK(s.bloopers.size() == 1 && s.bloopers.front().body.x == 208 * u);
    CHECK(s.angledCoins.size() == 1 && s.angledCoins.front().body.x == 168 * u);
    s.step({-1});
    CHECK(s.player.vx == -0x40 && s.fish.size() == 2);
    CHECK(s.fish[0].body.x == 120 * u - 0x400 && s.fish[1].body.x == 200 * u - 0x800);
    CHECK(!s.currents[0].age && s.currents[1].age == 1);
    s.player.y = 440 * u;
    s.step({});
    CHECK(s.bloopers.size() == 1 && s.angledCoins.size() == 1);
    s.step({});
    CHECK(s.bloopers.size() == 2 && !s.bloopers.back().body.vy);
    CHECK(s.angledCoins.size() == 2 && !s.angledCoins.back().age && !s.currents[0].age);
    s.step({});
    CHECK(s.currents[0].age == 1 && s.angledCoins.size() == 2 && s.angledCoins.back().age == 1);
    s.restart();
    CHECK(s.bloopers.size() == 1 && s.angledCoins.size() == 1 && !s.currents[0].age);
}

static void movingCoinTrails() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 128;
    room->spawnY = 96;
    room->underwater = true;
    room->angledCoins = {{64, 64, 1448, 1448, true}, {216, 64, 1448, 1448, true}};
    Stage s(*room);
    auto capacity = s.angledCoins.capacity();
    CHECK(capacity >= 6 && s.angledCoins.size() == 2);
    s.step({});
    CHECK(s.angledCoins.size() == 4);
    auto child = [&](unsigned index, int x, int y, int vx, int vy) {
        const auto &c = s.angledCoins[index];
        CHECK(!c.age && !c.trail && c.body.x == x * u && c.body.y == y * u);
        CHECK(c.body.vx == vx && c.body.vy == vy);
    };
    child(2, 40, 48, 1892, 784);
    child(3, 240, 48, -1892, 784);
    s.step({});
    CHECK(s.angledCoins.size() == 6 && s.angledCoins[2].age == 1);
    child(4, 16, 64, 2048, 0);
    child(5, 264, 64, -2048, 0);
    s.step({});
    CHECK(s.angledCoins.size() == 6 && s.angledCoins.capacity() == capacity);
}

static void currentBubbles() {
    constexpr int u = Body::unit;
    CourseRandom random{41}, expected = random;
    WaterCurrent up{{30, 144, Course::Current::Up}}, down{{30, 48, Course::Current::Down}};
    using C = Course::Current;
    WaterCurrent right{{30, 96, C::Right}}, left{{190, 96, C::Left}};
    auto other = random, east = random, west = random;
    for (unsigned t = 1; t <= 80; ++t) {
        up.advance(random);
        down.advance(other);
        right.advance(east);
        left.advance(west);
        if (!(t & 15)) {
            int x = 30 - 12 + int(expected.choose(24));
            expected.choose(49);
            CHECK(up.particle(0, 0).x == x * u && up.particle(0, 4).x == (x + 1) * u);
            CHECK(up.particle(0, 0).y == 140 * u && down.particle(0, 0).y == 52 * u);
            CHECK(right.particle(0, 0).x == 34 * u && left.particle(0, 0).x == 186 * u);
            CHECK(right.particle(0, 0).y == (126 - x) * u && left.particle(0, 4).y == (125 - x) * u);
            CHECK(east.state == expected.state && west.state == expected.state);
        }
        CHECK(random.state == expected.state && other.state == expected.state);
        unsigned active = 0;
        for (unsigned spawn = 16; spawn <= t; spawn += 16) {
            active += t - spawn < 40;
        }
        CHECK(up.count() == active && down.count() == active);
        if (t == 17) {
            CHECK(up.particle(0, 0).y == 132 * u && down.particle(0, 0).y == 60 * u);
        }
    }
    // Check the closed form against the per-update DS particle loop.
    // Cover the drift pause on either side of phases 16 and 64.
    for (unsigned phase = 0; phase <= 48; ++phase) {
        int y = 140 * u, speed = 8 * u, drift = 0;
        bool drifting = false;
        unsigned timer = phase;
        for (unsigned t = 0; t < 40; ++t) {
            up.age = 16 + t;
            up.bubbles[t / 16].drift = std::uint8_t(phase);
            CHECK(up.particle(t / 16, 0).y == y);
            right.age = left.age = up.age;
            right.bubbles[t / 16].drift = left.bubbles[t / 16].drift = std::uint8_t(phase);
            // Horizontal particles reverse their drift at the end of
            // flight. Compare every drift phase to the iterative update.
            int travel = 140 * u - y - 2 * drift;
            CHECK(right.particle(t / 16, 0).x == 34 * u + travel);
            CHECK(left.particle(t / 16, 0).x == 186 * u - travel);
            if (drifting) {
                if (++timer & 0x30) {
                    y -= u;
                    drift += u;
                }
            } else {
                y -= speed;
                drifting = speed < 0;
                speed -= 0x700;
            }
        }
    }
}

static void waterlineDeath() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 384;
    room->spawnX = 80;
    room->spawnY = 98;
    room->water = Course::Water{64, 0, 0, 0, 21};
    for (int offset : {-1, 0}) {
        Stage s(*room);
        // The first swim update lifts the player by 0xb0, then
        // StartDeadPose lifts by two pixels before the depth test.
        s.player.y = 98 * u + 0xb0 + offset;
        s.enemies.push_back({s.player.x, s.player.y});
        s.step({});
        CHECK(s.dying() && s.player.y == 96 * u + offset);
        CHECK(s.swimDeathTick() == unsigned(offset == 0));
        for (unsigned i = 0; i < 31; ++i) {
            CHECK(!s.player.vy);
            s.step({});
        }
        CHECK(s.player.vy == (offset ? -0x3400 : -0x3000));
        s.restart();
        CHECK(!s.dying() && !s.swimDeathTick());
    }
}

static void currentContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 1024;
    room->height = 192;
    room->underwater = true;
    room->spawnX = 32;
    room->spawnY = 80;
    room->currents = {
        {64, 112, Course::Current::Up}, {160, 16, Course::Current::Down}, {832, 112, Course::Current::Up}};
    Stage s(*room);
    auto sample = [&](int x) {
        s.player = {x * u, 80 * u};
        s.step({});
        return s.player.vy;
    };
    // Both currents affect the next update's velocity, with the
    // strength determined by the distance from each pipe mouth.
    int still = sample(32);
    int y = s.player.y;
    CHECK(sample(64) == still - 0x100 && s.player.y == y);
    CHECK(sample(160) == still + 0x180 && s.player.y == y);
    for (int i = 3; i < 16; ++i) {
        sample(32);
    }
    CHECK(s.activeCurrents().size() == 2 && s.currents[0].count() == 1 && s.currents[1].count() == 1);
    // The old camera controls activation. Moving away and returning
    // must restart the emitter without reviving any old particles.
    sample(832);
    sample(832);
    CHECK(s.activeCurrents().size() == 1 && s.activeCurrents().front().origin.x == 832);
    CHECK(s.currents[0].count() == 0 && s.currents[1].count() == 0);
    CHECK(sample(832) == still - 0x100);
    sample(32);
    sample(32);
    CHECK(s.activeCurrents().size() == 2 && s.currents[0].age == 0 && s.currents[1].age == 0);
    CHECK(sample(64) == still - 0x100 && s.currents[0].count() == 0);
}

static void fishGenerators() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->underwater = true;
    room->spawnX = 32;
    room->spawnY = 80;
    room->fishZones.push_back({32, 0, 112, 192, 0});
    Stage s(*room);
    auto advance = [&](unsigned frames, int x = 32) {
        while (frames--) {
            s.player = {x * u, 80 * u};
            s.step({});
        }
    };
    const auto capacity = s.fish.capacity();
    CHECK(capacity >= 2 && s.fish.empty());
    advance(7);
    advance(12, 31);
    CHECK(s.fish.empty() && s.fishSchools.front().timer == 1);
    advance(1);
    CHECK(s.fish.size() == 1 && s.fish.front().school == 1 && s.fish.front().body.x == 264 * u);
    CHECK(s.fish.front().body.y == 48 * u && s.fish.front().body.vx == -0x800);
    s.fishSchools.front().previousRow = 0;
    advance(31);
    CHECK(s.fish.size() == 2 && s.fish.back().body.y == 64 * u && s.fish.back().body.vx == -0x400);
    const auto state = s.underwaterRandom.state;
    advance(31);
    CHECK(s.fish.size() == 2 && s.underwaterRandom.state == state);
    // A projectile frees a slot. The replacement still waits for
    // the next attempt, even after leaving and re-entering the zone.
    auto target = s.fish.front().body;
    s.shots.push_back({target.x, target.y + 2 * u});
    advance(30);
    CHECK(s.shots.empty() && s.fish.size() == 1);
    advance(2, 113);
    CHECK(s.fish.size() == 1);
    advance(1, 112);
    CHECK(s.fish.size() == 2 && !s.fish.back().age && s.fish.capacity() == capacity);
    s.restart();
    advance(7);
    s.player = {64 * u, 80 * u, -0x1000};
    s.step({-1});
    // A leftward approach skips the speed draw and consumes only a row.
    CourseRandom replay{0xdec48d95};
    unsigned row = replay.choose(8);
    CHECK(s.underwaterRandom.state == replay.state && s.fish.size() == 1);
    CHECK(s.fish.front().body.vx == -0x800 && s.fish.front().body.y == int(32 + row * 16) * u);
}

static void chuteContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 384;
    room->slideChute = true;
    room->spawnX = 80;
    room->spawnY = 88;
    room->manholes.push_back({88, 120});
    room->gates.push_back({192, 96, 3});
    Stage s(*room);
    // Walking onto the cover is safe. A dive removes it for this visit.
    s.player = {88 * u, 119 * u, 0, 2 * u};
    s.step({});
    CHECK(s.player.grounded && s.player.y == 120 * u && !s.openManholes[0]);
    s.player = {88 * u, 119 * u, 0, 6 * u};
    s.pound.phase = GroundPound::Phase::Dive;
    s.step({});
    CHECK(s.openManholes[0] && !s.player.grounded && s.pound.cover);
    s.step({});
    CHECK(s.player.y == 120 * u && !s.player.vy);
    s.step({});
    CHECK(s.player.y > 120 * u);
    s.restart();
    CHECK(!s.openManholes[0] && !s.pound.cover);
    // Contact from the left never opens this hinge.
    s.player = {175 * u, 120 * u, 2 * u, 0};
    s.step({1, true});
    CHECK(s.player.x == 176 * u && !s.player.vx && !s.gateAges[0]);
    s.player = {210 * u, 120 * u, -2 * u, 0};
    s.step({-1, true});
    CHECK(s.player.x == 209 * u && !s.player.vx && s.gateAges[0] == 1);
    s.restart();
    CHECK(!s.gateAges[0]);
    // The fully opened vertical flap has a floor on the exit side.
    s.gateAges[0] = Stage::gateOpen;
    s.player = {164 * u, 87 * u, 0, 2 * u};
    s.step({});
    CHECK(s.player.grounded && s.player.row() == 88);
    for (unsigned facing = 4; facing < 8; ++facing) {
        room->gates.front().facing = facing;
        int x = (192 + (facing < 6 ? 24 : -24)) * u;
        s.restart();
        s.player = {x, 87 * u, 0, 2 * u};
        s.step({});
        CHECK(s.player.grounded == !(facing & 1));
        CHECK(s.gateAges[0] == ((facing & 1) ? 2 : 0));
        s.restart();
        s.player = {x, 121 * u, 0, -6 * u};
        s.step({});
        CHECK(s.gateAges[0] == ((facing & 1) ? 0 : 2));
        CHECK((s.player.vy < 0) == !(facing & 1));
    }
    room->gates.clear();
    room->swoopers.push_back({144, 80});
    s.restart();
    s.player = {144 * u, 65 * u, 0, 2 * u};
    s.step({});
    CHECK(s.swoopers[0].phase == Swooper::Gone && s.stomps == 1 && s.player.vy < 0);
    s.restart();
    CHECK(s.swoopers[0].phase == Swooper::Waiting && !s.stomps);
    room->groundPlants.push_back({180, 144});
    room->plantHeads.assign(90, {0, 36 * u, 0});
    s.restart();
    s.player = {180 * u, 140 * u};
    s.step({});
    CHECK(s.dying()); // Stalk alone, well below the moving head.
    s.restart();
    s.player = {180 * u, 110 * u};
    s.star = 120;
    s.step({});
    CHECK(!s.dying() && s.groundPlants[0].defeated);

    room->groundPlants[0].giant = true;
    s.restart();
    for (unsigned hit = 1; hit <= 3; ++hit) {
        // Only the giant's moving jaw reaches this elevation.
        s.shots.push_back({180 * u, 76 * u});
        s.step({});
        CHECK(s.shots.empty() && s.groundPlants[0].hits == hit);
        CHECK(s.groundPlants[0].defeated == (hit == 3));
    }
    room->groundPlants.clear();
    room->swoopers.clear();
    room->manholes.clear();
    room->redSwitch = {80, 112};
    room->redTiles = {{9, 9, 0x1d}, {10, 9, 0x1e}};
    auto &cells = room->terrain.cells;
    cells[9][9] = 0x1d;
    cells[9][10] = 0x1e;
    room->terrain.flags[Course::redPanel] = 0x80000;
    for (int i = 0; i < 2; ++i) {
        s.restart();
        CHECK(cells[9][9] == 0x1d && cells[9][10] == 0x1e && !s.redTicks);
        s.dirty.clear();
        s.player = {88 * u, 112 * u, 0, 2 * u};
        for (int k = 0; k < 5; ++k) {
            s.step({});
        }
        CHECK(s.redTicks == 540 && s.dirty.size() == 2 && cells[9][9] == Course::redPanel);
        s.dirty.clear();
        s.player = {168 * u, 143 * u, 0, 2 * u};
        s.step({});
        CHECK(s.player.grounded && s.player.row() == 144 && s.dirty.empty());
    }
    for (unsigned i = 0; i < 539; ++i) {
        s.step({});
    }
    CHECK(!s.redTicks && s.dirty.size() == 2 && cells[9][9] == 0x1d && cells[9][10] == 0x1e);
    s.step({});
    CHECK(!s.player.grounded && s.player.row() > 144);
}

static void cloudContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 72;
    room->spawnY = 104;
    room->platforms.push_back({72, 120, 32});
    room->cloudZones.push_back({128, 0, 400, 192, 48});
    room->pipePlants.push_back({200, 160});
    Stage s(*room);
    s.player = {72 * u, 119 * u, 0, 2 * u};
    s.step({});
    CHECK(s.player.grounded && s.player.y == 120 * u);
    CHECK(s.clouds.front().phase == CloudRider::Absent);
    s.player = {128 * u, 128 * u};
    s.step({});
    CHECK(s.clouds.front().phase == CloudRider::Growing && s.clouds.front().body.y == 48 * u);
    // The entrance can be stomped, but a side contact is harmless.
    s.clouds.front().age = 150;
    s.player = {s.clouds.front().body.x, 46 * u};
    s.step({});
    CHECK(!s.dying() && !s.stomps);
    s.clouds.front().phase = CloudRider::Following;
    s.step({});
    CHECK(s.dying());
    s.restart();
    CHECK(s.clouds.front().phase == CloudRider::Absent && !s.plants.front().extension());
    s.player = {200 * u, 151 * u};
    s.plants.front().cycle = 32;
    s.step({});
    CHECK(s.dying());
    s.restart();
    s.player = {128 * u, 122 * u};
    auto &egg = s.clouds.front().shells.front();
    egg = {{128 * u, 125 * u}, CloudRider::Shell::Thrown};
    s.step({});
    CHECK(s.dying());
    s.restart();
    // Restart rebuilds the rider vector and invalidates the old shell reference.
    CHECK(s.clouds.front().shells.front().state == CloudRider::Shell::Inactive);

    auto &cloud = s.clouds.front();
    cloud.phase = CloudRider::Empty;
    cloud.body = {128 * u, 80 * u};
    cloud.age = 160;
    s.player = {128 * u, 85 * u, 0, -2 * u};
    s.step({});
    CHECK(s.riddenCloud < 0 && cloud.remaining == CloudRider::lifetime);
    s.player = {128 * u, 79 * u, 0, 2 * u};
    s.step({});
    CHECK(s.riddenCloud == 0 && cloud.phase == CloudRider::Carrying);
    s.step({1, false, false, -1});
    CHECK(cloud.remaining == CloudRider::lifetime - 0x5c && s.player.vx > 0);
    cloud.remaining = CloudRider::warning;
    s.step({});
    CHECK(cloud.blink == 1);
    s.step({0, false, true});
    CHECK(s.riddenCloud < 0 && cloud.phase == CloudRider::Empty && s.player.vy < 0 && cloud.blink == 2);
    cloud.remaining = 1;
    s.step({});
    CHECK(cloud.phase == CloudRider::Absent && cloud.delay > 0);
    cloud.phase = CloudRider::Carrying;
    cloud.remaining = 1;
    s.riddenCloud = 0;
    s.step({});
    CHECK(s.riddenCloud < 0 && cloud.phase == CloudRider::Absent && !s.player.grounded);
    s.restart();
    CHECK(s.riddenCloud < 0 && s.clouds.front().remaining == CloudRider::lifetime);
}

static void roomContactGroups() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 120;
    room->spawnY = 104;
    Stage s(*room);
    CHECK(!s.hasSkyActors() && !s.hasFunnelModels());

    // A tornado can be the only contact in a room. Its draw shares
    // the funnel pass, but the water physics must stay disabled.
    room->tornadoes.push_back({128, 160});
    s.restart();
    CHECK(s.hasFunnelModels() && !s.hasWhirlpools() && !s.hasSkyActors());
    s.step({});
    CHECK(s.spin.tornado == &room->tornadoes.front());

    // A dormant rider still needs its update even before entering view.
    s.restart();
    room->tornadoes.clear();
    room->cloudZones.push_back({64, 0, 400, 192, 48});
    s.restart();
    CHECK(!s.spin.active && s.hasSkyActors() && !s.hasFunnelModels());
    s.step({});
    CHECK(s.clouds.front().phase == CloudRider::Growing);

    room->cloudZones.clear();
    room->pipePlants.push_back({200, 160});
    s.restart();
    CHECK(s.clouds.empty() && s.hasSkyActors());
    room->pipePlants.clear();
    room->whirlpools.push_back({128, 160, false});
    s.restart();
    CHECK(!s.hasSkyActors() && s.hasWhirlpools() && s.hasFunnelModels());
    room->whirlpools.clear();
    s.restart();
    s.step({});
    CHECK(!s.hasSkyActors() && !s.hasWhirlpools() && !s.hasFunnelModels() && !s.spin.active);
}

static void blockContacts() {
    constexpr int u = Body::unit;
    // Both directions use the same arc. The return travels horizontally
    // after the second turn in vertical velocity.
    for (int sign : {-1, 1}) {
        BoomerangBro::Shot shot{{0, 0, sign * 2 * u, -0x1400}, sign};
        for (unsigned i = 1; i <= 160; ++i) {
            shot.advance();
            if (i == 40) {
                CHECK(shot.body.x == sign * 80 * u && shot.body.y == -25 * u);
            } else if (i == 60) {
                CHECK(shot.body.vx == sign * 0x1f00);
            }
        }
        CHECK(shot.body.vx == -sign * 2 * u && !shot.body.vy);
    }
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 72;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    room->hoppers.push_back({120, 160, 2});
    Stage s(*room);
    s.player = {120 * u, 111 * u, 0, 2 * u};
    s.step({});
    CHECK(s.onBoard() && s.player.y == 112 * u);
    s.player = {104 * u, 160 * u, 2 * u, 2 * u, true};
    s.step({1, true});
    CHECK(s.player.x == 105 * u && !s.player.vx);
    s.ticks = 515;
    s.step({});
    CHECK(s.hoppers.front().crouch);
    s.step({});
    CHECK(s.hoppers.front().body.vx < 0 && s.hoppers.front().body.vy == -0x6000);
    room->hoppers.clear();
    room->boomerangBro = {240, 160};
    s.restart();
    for (unsigned t = 0; t < 53; ++t) {
        s.step({});
    }
    CHECK(s.thrower.shots[0].direction == -1 && !s.thrower.shots[1].direction);
    for (unsigned t = 0; t < 16; ++t) {
        s.step({});
    }
    s.player = {s.thrower.body.x, 125 * u, 0, 2 * u};
    for (unsigned t = 0; t < 12 && !s.thrower.defeated; ++t) {
        s.step({});
    }
    CHECK(s.stomps == 1 && s.thrower.defeated && s.player.vy < 0);
    s.restart();
    CHECK(!s.thrower.age && !s.thrower.defeated && !s.thrower.shots[0].direction);
}

static void skyLiftMechanics() {
    constexpr int u = Body::unit;
    using L = Course::Lift;
    MovingLift carrier{{L::Rider, 64, 120, 160, 0, 1, u}};
    CHECK(!carrier.advance() && carrier.left() == 64 * u);
    carrier.started = true;
    CHECK(carrier.advance() == u && carrier.left() == 65 * u && carrier.top() == 120 * u);

    // No ROM needed to check acceleration, a diagonal bend and the
    // final clamp. The camera stops once it reaches the last point.
    auto room = std::make_unique<Course>();
    room->width = 288;
    room->height = 208;
    room->scrollPath = {{128, 96, u, u / 4}, {144, 96, u, u / 4}, {160, 112, 0, 0}};
    PathScroll scroll;
    scroll.select(room->scrollPath);
    scroll.advance(*room);
    CHECK(scroll.x.pos == u / 4 && !scroll.y.pos);
    for (int i = 0; i < 64; ++i) {
        scroll.advance(*room);
    }
    CHECK(scroll.segment == 2 && scroll.x.pos == 32 * u && scroll.y.pos == 16 * u);

    // The rider controls the lift start. The camera uses its own
    // rate and stops at the top even with a fractional step left.
    MovingLift climbing{{L::Climb, 48, 112, 160, 9, -1, u / 2}};
    CHECK(!climbing.advance() && climbing.top() == 112 * u);
    climbing.started = true;
    CHECK(!climbing.advance() && climbing.top() == 112 * u - u / 2);
    for (int i = 0; i < 20; ++i) {
        climbing.advance();
    }
    CHECK(climbing.top() == 103 * u && climbing.left() == 48 * u);
    room->address = {5, 9, 1};
    room->scrollPath = {{128, 112, u, u / 4}, {128, 104, u / 2, u / 8}, {128, 96, 0, 0}};
    scroll = {};
    scroll.y.pos = 16 * u;
    scroll.select(room->scrollPath);
    scroll.advance(*room);
    CHECK(scroll.y.pos == 16 * u - u / 4 && scroll.y.velocity == -u / 4 && !scroll.x.pos);
    for (int i = 0; i < 42; ++i) {
        scroll.advance(*room);
    }
    CHECK(scroll.segment == 2 && !scroll.x.pos && !scroll.y.pos);

    // Reverse horizontally while the vertical axis brakes. A zero
    // target must keep the last signed step until velocity reaches zero.
    room->address = {7, 7, 1};
    room->scrollPath = {{144, 112, u, u / 4}, {136, 104, u, u / 4}, {144, 104, u, u / 4}, {144, 96, 0, 0}};
    scroll = {};
    scroll.x.pos = scroll.y.pos = 16 * u;
    scroll.select(room->scrollPath);
    CHECK(scroll.x.target < 0 && scroll.x.target == scroll.y.target);
    for (int i = 0; i < 32 && !scroll.segment; ++i) {
        scroll.advance(*room);
    }
    CHECK(scroll.segment == 1 && scroll.x.velocity < 0 && scroll.x.target == u);
    int previous = scroll.y.velocity;
    scroll.advance(*room);
    CHECK(previous < scroll.y.velocity && scroll.y.velocity <= 0);
    for (int i = 0; i < 64; ++i) {
        scroll.advance(*room);
    }
    CHECK(scroll.segment == 3 && scroll.x.pos >= 16 * u && !scroll.y.pos);

    Course::LiftTrack rail{{{}, {{32 * u, 80 * u}, {32 * u, 79 * u}, {33 * u, 79 * u}, {34 * u, 79 * u}}}, true, false};
    MovingLift deck{{L::Track, 0, 72, 64, 0, 1, u}};
    deck.track = &rail;
    CHECK(!deck.advance() && deck.left() == 0 && deck.top() == 72 * u);
    deck.started = true;
    CHECK(deck.advance() == u && deck.left() == u && deck.top() == 71 * u);
    CHECK(deck.advance() == u && !deck.advance() && deck.left() == 2 * u);

    // The reverse loop crosses zero at one and a half pixels per tick.
    rail.loop = true;
    deck.origin.direction = -1;
    deck.origin.speed = 0x1800;
    deck.offset = 0;
    CHECK(!deck.advance() && deck.offset == 1);
    CHECK(deck.advance() == u && deck.offset == 2);
    rail.loop = false;
    rail.reverseAtEnd = true;
    CHECK(-deck.advance() == u && deck.offset == 1 && deck.returning);

    // The Wiggler shares a delayed wave across 29 circular segments.
    PathWiggler train;
    std::vector<Course::WavePoint> path{
        {0, u, u, 0, false}, {24 * u, 2 * u, u / 2, 3, false}, {256 * u, u, u, 0, false}};
    train.speed = u;
    CHECK(train.offset(0) == 0 && train.offset(1) == 50 && train.offset(5) == 236);
    CHECK(train.kind(4) == 2 && train.kind(28) == 4);
    for (int i = 0; i < 16; ++i) {
        train.advance(path);
    }
    CHECK(train.height(0) == 14 * u + u / 2);
    CHECK(train.height(1) == 10 * u + u / 2);
    for (int i = 16; i < 24; ++i) {
        train.advance(path);
    }
    CHECK(train.point == 1 && train.x == 24 * u && train.delay == 3);
    CHECK(train.height(1) == 14 * u + u / 2);
    for (int i = 0; i < 3; ++i) {
        train.advance(path);
        CHECK(!train.shift && train.x == 24 * u);
    }
    train.advance(path);
    CHECK(train.x == 24 * u + 3 * u / 2 && train.speed == 2 * u);
    for (int i = 0; i < 320; ++i) {
        train.advance(path);
    }
    CHECK(train.point == 2 && !train.shift && !train.wave);
    int floor = 192 * u;
    Body feet{train.x + 46 * u, floor - 3 * u, 0, u};
    CHECK(train.carry(feet, floor));
    CHECK(feet.grounded && feet.y == floor - 16 * u - train.height(0));
    feet.x = train.x + 65 * u;
    CHECK(!train.carry(feet, floor));

    // Steer across the room seam. A wall blocks the translation and tilt.
    ShiftingLift tilt;
    tilt.y = 200 * u;
    CHECK(tilt.pose() == 0);
    tilt.started = true;
    tilt.advance(-48 * u, false, false, false, 0);
    CHECK(tilt.x == 256 * u - 48 * 0x55 && tilt.y == 200 * u - u / 4);
    CHECK(tilt.angle == 0x100 && tilt.pose() == 1);
    tilt.advance(48 * u, false, true, false, 0);
    CHECK(tilt.x == 256 * u - 48 * 0x55 && tilt.angle == 0x100);
    // A ceiling reverses vertical travel and briefly locks out a ground pound.
    tilt.advance(48 * u, true, false, false, 0);
    CHECK(!tilt.x && tilt.downTicks == 119 && tilt.pose() == 6);
    for (int i = 0; i < 29; ++i) {
        tilt.advance(0, false, false, true, 0);
    }
    CHECK(tilt.downTicks == 90 && !tilt.diveCooldown && tilt.pose() == 5);
    tilt.advance(0, false, false, true, 0);
    CHECK(!tilt.downTicks && tilt.pose() == 2);
    int limit = tilt.y - u / 8;
    tilt.advance(0, false, false, false, limit);
    tilt.advance(48 * u, false, false, false, limit);
    CHECK(tilt.stopped && tilt.pose() == 0 && tilt.y == limit && !tilt.x);

    // A sustained landing generates only one pulse. A second
    // compression requires release and recovery of the bellows.
    Bellows pump;
    for (int i = 0; i < 50; ++i) {
        pump.advance(true, false);
    }
    CHECK(pump.height == 16 * u && pump.pressure == 20 * 0x200 && !pump.flight);
    for (int i = 0; i < 50; ++i) {
        pump.advance(false, false);
    }
    CHECK(pump.height == 32 * u && !pump.lowering && !pump.rising);
    for (int i = 0; i < 2; ++i) {
        pump.advance(true, true);
        for (int j = 0; j < 50; ++j) {
            pump.advance(false, false);
        }
    }
    CHECK(pump.flight && !pump.pressure && pump.corkRise > 192 * u);
}

static void desertContacts() {
    constexpr int u = Body::unit;
    using L = Course::Lift;
    MovingLift lift{{L::Horizontal, 64, 120, 48, 80, 1, u}};
    CHECK(lift.advance() == 0x200 && lift.left() == 64 * u + 0x200);
    while (!lift.returning) {
        int previous = lift.left();
        int carried = lift.advance();
        CHECK(lift.left() > previous && lift.left() <= 144 * u);
        CHECK(carried == (lift.returning ? 0 : lift.left() - previous));
    }
    CHECK(lift.left() == 144 * u && lift.advance() == -0x200);
    MovingLift stream{{L::Stream, 240, 176, 64, 128, -1, u}};
    CHECK(stream.top() == 192 * u && stream.top(1) == 64 * u);
    for (int i = 0; i < 128; ++i) {
        stream.advance();
    }
    CHECK(stream.top(1) == 64 * u);

    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 72;
    room->spawnY = 104;
    room->lifts = {lift.origin};
    Stage s(*room);
    s.step({});
    CHECK(s.onBoard() && s.player.y == 120 * u);
    s.step({});
    CHECK(s.player.x == 80 * u + 0x200 && s.onBoard());
    s.step({0, false, true});
    CHECK(s.player.vy < 0 && !s.onBoard());
    s.player = {80 * u, 122 * u, 0, -3 * u};
    s.step({});
    CHECK(s.player.y < 120 * u && !s.onBoard());

    // A horizontal line passes through the ledge under the third
    // Star Coin in World 2-1. The tile supports the player first.
    room->lifts.front().y = 128;
    room->terrain.flags[1] = 0x80000000;
    room->terrain.cells[8][5] = 1;
    s.restart();
    s.step({});
    s.player = {88 * u, 127 * u, 0, 3 * u};
    s.step({});
    CHECK(s.player.grounded && s.player.x == 88 * u && s.player.y == 128 * u && !s.onBoard());
    CHECK(s.lifts.front().carry != 0);

    // The sand preserves the depth of the first falling step. Its
    // surface drift is separate from the player's vertical velocity.
    room->lifts.clear();
    room->terrain.flags[1] = 0x80003000;
    room->terrain.cells[8][5] = 1;
    s.restart();
    s.player = {80 * u, 127 * u, 0, 3 * u};
    s.step({});
    int y = s.player.y;
    CHECK(y > 128 * u && s.player.grounded && !s.player.vy);
    s.step({});
    CHECK(s.player.y == y + 0x360 && !s.player.vy);
    s.step({0, false, true});
    CHECK(s.player.vy == -0x3800 && !s.player.grounded);

    // Check the separate head and body boxes and a full sway period.
    room->terrain.cells[8][5] = 0;
    room->terrain.flags[2] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 2);
    room->spiked = {{120, 160, 5}};
    s.restart();
    s.step({});
    CHECK(s.spiked[0].active && s.spiked[0].segmentY(0) == 88 * u);
    for (int i = 0; i < 32; ++i) {
        s.step({});
    }
    auto &enemy = s.spiked[0];
    CHECK(enemy.segmentX(0) == enemy.body.x && enemy.segmentX(4) == enemy.body.x && !s.dying());
    s.player = {enemy.body.x + 10 * u, enemy.segmentY(0)};
    s.step({});
    CHECK(!s.dying());
    s.player = {enemy.body.x + 10 * u, enemy.segmentY(2)};
    s.step({});
    CHECK(s.dying() && !s.stomps);
}

static void towerPlatforms() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 256;
    room->spawnX = 128;
    room->spawnY = 144;
    room->wheels = {{128, 152, 0x100}};
    Stage s(*room);
    // A landing uses the previous step's surface. The player should
    // move with the right-hand platform on the very first contact.
    s.wheels.front().active = true;
    s.player = {224 * u, 142 * u, 0, 3 * u};
    for (unsigned i = 1; i <= 32; ++i) {
        s.step({});
        auto &wheel = s.wheels.front();
        auto [dx, dy] = wheel.offset(0);
        CHECK(wheel.angle == i * 0x100 && s.player.grounded);
        CHECK(s.player.x == 128 * u + dx && s.player.y == 144 * u + dy);
    }
    s.step({0, false, true});
    CHECK(!s.player.grounded && s.player.vy < 0);

    // Check the half-open support interval of a stationary square
    // and make sure the switch-gated neighbor has no collision yet.
    room->wheels.clear();
    room->squares = {{128, 152, -0x100, 6, 0}, {208, 152, 0x100, 6, 1}};
    for (int x : {104, 151, 152, 208}) {
        s.restart();
        s.player = {x * u, 126 * u, 0, 3 * u};
        s.step({});
        CHECK(s.squares[1].pause < 0);
        CHECK(s.player.grounded == (x < 152));
        CHECK((s.player.y == 128 * u) == (x < 152));
    }

    room->squares.clear();
    room->jumpBoard = {128, 152};
    for (bool held : {false, true}) {
        for (bool change : {false, true}) {
            s.restart();
            s.player = {128 * u, 126 * u, 0, 3 * u};
            s.step({0, false, held});
            CHECK(s.jumpBoard.timer == 17);
            for (int i = 0; i < 17; ++i) {
                s.step({0, false, held != change});
            }
            CHECK(!s.jumpBoard.timer && s.jumpBoard.scale() == u);
            CHECK(s.player.vy == (change ? -0x4400 : -0x2d00));
        }
    }
}

static void boardPickup() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 192;
    room->spawnX = 96;
    room->spawnY = 144;
    room->jumpBoard = {104, 160};
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 16, 1);
    Stage s(*room);
    auto beside = [&] { s.player = {96 * u, 160 * u, 0, 0, true}; };
    for (auto form : {Form::Mini, Form::Mega, Form::Small}) {
        s.restart();
        beside();
        if (form != Form::Small) {
            s.items.push_back({s.player, form == Form::Mini ? Reward::Mini : Reward::Mega, 0});
            for (unsigned i = 0; i < 200 && (s.form != form || s.transform); ++i) {
                s.step({});
            }
            CHECK(s.form == form && !s.transform);
            beside();
        }
        s.step({0, true});
        CHECK(s.form == form && s.boardMotion.carried == (form == Form::Small));
    }
    CHECK(s.carryMotion().phase == CarryMotion::Pickup);
    s.step({});
    CHECK(!s.boardMotion.carried && s.boardMotion.landingsLeft == 4);
    CHECK(s.carryMotion().phase == CarryMotion::None);

    // Force continued overlap to check exactly when pickup is rearmed.
    s.restart();
    s.jumpBoard.catchTimer = 4;
    for (unsigned i = 1; i <= 4; ++i) {
        beside();
        s.step({0, true});
        CHECK(s.boardMotion.carried == (i == 4));
    }
    s.restart();
    CHECK(!s.boardMotion.carried && s.boardMotion.body.grounded);
    CHECK(s.carryMotion().phase == CarryMotion::None);
}

static void springWindowAndRing() {
    auto room = std::make_unique<Course>();
    room->width = 1024;
    room->height = 192;
    room->spawnX = 72;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 64, 1);
    room->springs = {{256, 128, 0}, {816, 128, 0}};
    auto &ring = room->ring.emplace();
    ring.center = {80, 152};
    ring.coins.fill({80, 160});
    ring.coins.back() = {144, 160};
    Stage s(*room);
    s.step({});
    CHECK(s.activeSprings().size() == 1 && s.activeSprings()[0].x == 256);
    CHECK(s.ring.active() && !s.coins);
    s.step({});
    s.step({});
    CHECK(s.coins == 7 && !s.ring.rewardDelay);
    s.player.x = 144 * Body::unit;
    s.step({});
    CHECK(s.coins == 8 && s.ring.rewardDelay == 36);
    for (int i = 0; i < 35; ++i) {
        s.step({});
    }
    CHECK(s.items.empty());
    s.step({});
    CHECK(s.items.size() == 1 && s.items[0].kind == Reward::Mushroom);

    // Move the camera across both boundaries and back. Only the near
    // cap should be active, and an offscreen bounce must be discarded.
    s.springs[0].amplitude = 0x4000;
    auto moveTo = [&](int x) {
        s.player.x = x * Body::unit;
        s.step({});
        s.step({});
    };
    moveTo(900);
    CHECK(s.activeSprings().size() == 1 && s.activeSprings()[0].x == 816);
    moveTo(80);
    CHECK(s.activeSprings().size() == 1 && s.activeSprings()[0].x == 256 && !s.springs[0].amplitude);

    s.restart();
    s.step({});
    s.step({});
    s.ring.age = Stage::Ring::duration;
    moveTo(144);
    CHECK(!s.ring.active() && s.coins == 7 && !s.ring.rewardDelay);
}

static void launchers() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 768;
    room->spawnX = 120;
    room->spawnY = 494;
    room->launchers.push_back({128, 512});
    room->springs.push_back({256, 512, 0});
    Stage stage(*room);
    auto &p = stage.player;
    auto wait = [&](int n) {
        for (int i = 0; i < n; ++i) {
            stage.step({});
        }
    };
    // Holding Jump before contact must not auto-launch the rider.
    for (int i = 0; i < 12; ++i) {
        stage.step({0, false, true});
    }
    CHECK(stage.spin.driven && !stage.spin.active && p.grounded && p.y == 512 * u + 0x6d36);
    wait(1);
    stage.step({0, false, true});
    CHECK(stage.spin.active && !p.grounded && p.vy == -0x5f00);
    wait(95);
    CHECK(!p.vy && !stage.launchers[0].depression);
    wait(8);
    CHECK(p.vy == 0xc00);
    stage.step({0, false, false, 1});
    CHECK(stage.spin.diving && p.vy == 0x1000 && stage.pound.phase == GroundPound::Phase::None);
    wait(12);
    CHECK(p.vy == 0x4000);
    p = {256 * u, 510 * u, 0, 4 * u};
    wait(1);
    CHECK(stage.spin.active && !stage.spin.diving && p.y == 512 * u && p.vy == -0x4000);
    auto reboundAngle = stage.spin.angle;
    wait(1);
    CHECK(stage.spin.speed == 0x1200 && stage.spin.angle == std::uint16_t(reboundAngle + 0x1200));
    wait(14);
    CHECK(p.y == 452 * u && p.vy == -0x4000);
    wait(1);
    CHECK(p.vy == -0x3f00);
    stage.restart();
    CHECK(!stage.spin.active && !stage.spin.driven && !stage.springs[0].amplitude);
    p = {256 * u, 525 * u, 0, -4 * u};
    wait(5);
    CHECK(p.y < 512 * u && !stage.springs[0].amplitude);
    p = {256 * u, 510 * u, 0, 4 * u};
    wait(1);
    CHECK(p.vy == -0x4000);
    stage.step({0, false, true});
    wait(3);
    CHECK(p.vy == -0x4c00 && !stage.spin.active);
    for (int i = 0; i < 16; ++i) {
        stage.step({0, false, true});
    }
    CHECK(p.vy == -0x4c00 + 0x580);
    wait(44);
    CHECK(!stage.springs[0].amplitude && !stage.springs[0].displacement);
}

static void movingStones() {
    constexpr int u = Body::unit;
    Course::Stone lift(320, 2448, 0x005bc257);
    CHECK(lift.width == 128 && lift.height == 96 && !lift.dx && lift.dy == 64 && lift.cycle == 448);
    // Integrate the velocity independently across both ramps, both
    // pauses and a second lap. A dropped tick would shift the next lap.
    MovingStone m;
    int y = 2448 * u, v = 0;
    for (int n = 0; n < 2 * lift.cycle; ++n) {
        int t = n % 448;
        int leg = t < 176 ? t : t - 176;
        int sign = t < 176 ? 1 : -1;
        v += (leg < 16 ? 256 : leg >= 64 && leg < 80 ? -256 : 0) * sign;
        y += v;
        m.advance(lift, n);
        CHECK(m.x == 320 * u && m.y == y);
    }
    Course::Stone wall(208, 100, 0x10173127);
    CHECK(wall.intersects(340, 100, 400, 200) && !wall.intersects(384, 100, 400, 200));
    MovingStone late;
    late.advance(wall, 10);
    CHECK(late.x == 208 * u + 64 * (50 + 11));
    // Integrate both axes at all four speeds. Also deactivate each
    // stone during a pause and bring it back partway through a ramp.
    for (unsigned speed = 0; speed < 4; ++speed) {
        for (unsigned direction : {0u, 0x8000u, 0x10000000u, 0x10008000u}) {
            Course::Stone moving(256, 320, direction | (speed << 8) | 0x00f03012);
            MovingStone state;
            int travel = 0, velocity = 0;
            for (int i = 0; i < 2 * moving.cycle; ++i) {
                int phase = i % moving.cycle;
                bool back = phase >= moving.reverse;
                int leg = back ? phase - moving.reverse : phase;
                int step = back ? -moving.step : moving.step;
                if (leg < moving.ramp) {
                    velocity += step;
                } else if (leg >= moving.duration - moving.ramp && leg < moving.duration) {
                    velocity -= step;
                }
                travel += velocity;
                state.advance(moving, i);
                CHECK(state.phase == (i + 1) % moving.cycle);
                CHECK(state.x == moving.x * u + (moving.dx ? (moving.dx < 0 ? -travel : travel) : 0));
                CHECK(state.y == moving.y * u + (moving.dy ? (moving.dy < 0 ? -travel : travel) : 0));
            }
            state.phase = -1;
            state.advance(moving, moving.duration + 1);
            state.phase = -1;
            MovingStone fresh;
            for (int i = moving.reverse + 3; i < moving.cycle + 5; ++i) {
                fresh.advance(moving, i);
                state.advance(moving, i);
                CHECK(state.x == fresh.x && state.y == fresh.y && state.phase == fresh.phase);
            }
        }
    }
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 320;
    room->spawnX = 88;
    room->spawnY = 192;
    room->stones.emplace_back(48, 208, 0x10001215);
    room->terrain.cells[10][6] = 1;
    room->terrain.flags[1] = 0x80000000u;
    Stage s(*room);
    CHECK(s.player.grounded && s.player.row() == 208);
    s.step({});
    CHECK(s.player.x == 96 * u + 512);
    s.step({0, true, true});
    for (int n = 0; n < 40; ++n) {
        s.step({0, true, n < 14});
    }
    CHECK(s.player.grounded && s.player.row() == 160);
    s.restart();
    CHECK(s.player.x == 96 * u && s.player.row() == 208 && s.stones[0].phase == 1);
    room->stones[0] = Course::Stone(48, 208, 0x01000015);
    s.restart();
    CHECK(s.dying() && s.deaths == 1);
    room->stones.clear();
    room->stones.emplace_back(0, 208, 0x0000000f);
    room->stones.emplace_back(0, 160, 0x0000a20f);
    s.restart();
    for (int n = 0; n < 60 && !s.dying(); ++n) {
        s.step({});
    }
    CHECK(s.dying() && s.deaths == 2);
    room->stones.pop_back();
    room->stones[0] = Course::Stone(48, 208, 0x20000015);
    s.restart();
    s.step({});
    CHECK(!s.player.grounded && s.player.y > 208 * u);
}

static void stoneKicks() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 320;
    room->spawnX = 24;
    room->spawnY = 176;
    room->stones.emplace_back(112, 96, 0x71);
    auto &wall = room->stones.front();
    Stage s(*room);
    for (int side : {1, -1}) {
        s.restart();
        int x = side > 0 ? wall.x - 7 : wall.x + wall.width + 7;
        s.player = {x * u, 165 * u, 0, 2 * u};
        s.step({side, true});
        CHECK(s.sliding() == side && !s.dying());
        s.step({-side, true, true});
        s.step({-side, true, true});
        CHECK(!s.sliding() && side * s.player.vx < 0 && s.player.vy < 0);
    }

    auto approach = [&](int direction, int feet, int vy) {
        s.restart();
        s.player = {(wall.x - 7) * u, feet * u, 0, vy};
        s.step({direction, true});
        CHECK(!s.sliding());
    };
    approach(0, 165, 2 * u);
    approach(1, 165, -2 * u);
    approach(1, 101, 2 * u);
    wall.scan = 2;
    approach(1, 165, 2 * u);
    CHECK(!s.dying());
    wall.scan = 0;
    wall.spikes = Course::Stone::Left;
    approach(1, 165, 2 * u);
    CHECK(s.dying());
}

static void shortDrop() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 320;
    room->spawnX = 24;
    room->spawnY = 176;
    room->terrain.flags[1] = 0x10000u;
    for (int y = 8; y < 12; ++y) {
        room->terrain.cells[y][10] = 1;
    }
    room->terrain.cells[12][9] = 1;
    Stage s(*room);
    // The extended sensor sees the wall in both cases. Only the
    // second step crosses the contact boundary at x = 153.
    for (int half : {-1, 1}) {
        s.restart();
        s.player = {150 * u + half * u / 2, 166 * u, 3 * u, 4 * u};
        s.step({1, true});
        CHECK(!s.player.vx && s.sliding() == (half > 0 ? 1 : 0));
        s.step({});
        CHECK(s.player.vy == 4 * u - (half > 0 ? 0x580 : 0));
        CHECK(!s.sliding());
    }
}

static void zeroPanelContact() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 320;
    room->spawnX = 104;
    room->spawnY = 176;
    for (int row = 0; row < 12; ++row) {
        std::fill_n(room->terrain.cells[row], 16, 1);
    }
    // The same zero panel can be solid or empty in different tilesets.
    for (bool solid : {true, false}) {
        room->terrain.flags[0] = solid ? 0x10000u : 0u;
        Stage s(*room);
        s.player = {104 * u, 191 * u, 0, 2 * u};
        s.step({});
        CHECK(s.player.grounded == solid);
        CHECK(solid ? s.player.y == 192 * u : s.player.y > 192 * u);
    }
}

static void runningTurn() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 320;
    room->spawnX = 24;
    room->spawnY = 176;
    room->terrain.flags[1] = 0x80000000u;
    for (int i = 0; i < 16; ++i) {
        room->terrain.cells[12][i] = 1;
    }
    Stage s(*room);
    s.player = {96 * u, 192 * u, 3 * u, 2 * u, true};
    for (int i = 1; i <= 32; ++i) {
        s.step({-1, true});
        CHECK(s.player.vx == 3 * u - i * 0x180);
    }
    for (int i = 0; i < 8; ++i) {
        s.step({-1, true});
        CHECK(s.player.vx == 0);
    }
    s.step({-1, true});
    CHECK(s.player.vx < 0);
    s.restart();
    s.player = {96 * u, 192 * u, 3 * u, 2 * u, true};
    s.step({-1, true});
    s.step({1, true});
    CHECK(s.player.vx > 3 * u - 0x180);
}

static void bridgeFight() {
    constexpr int u = Body::unit;
    using B = CastleBoss;
    auto room = std::make_unique<Course>();
    room->width = 1520;
    room->height = 192;
    room->top = 304;
    room->left = 16;
    room->spawnX = 96;
    room->spawnY = 448;
    room->bridge = Course::Bridge{{936, 288}, {1008, 432}, 448, 824};
    room->lava = 480;
    auto &terrain = room->terrain;
    terrain.flags[1] = 0x10000;
    for (int x = 46; x < 66; ++x) {
        terrain.cells[x < 61 ? 28 : 27][x] = 1;
    }
    Stage s(*room);
    CHECK(s.castle.phase == B::Approach);
    s.player = {830 * u, 410 * u};
    s.step({1, true});
    CHECK(s.player.column() <= 827 && s.castle.phase == B::Approach);
    for (int i = 0; i < 64 && s.castle.phase == B::Approach; ++i) {
        s.step({});
    }
    CHECK(s.castle.phase == B::Intro);
    const int time = s.remainingFixed();
    for (int i = 0; i < 516; ++i) {
        s.step({1, true});
    }
    CHECK(s.castle.phase == B::Ready && s.castle.body.row() == 448 && s.remainingFixed() == time);
    // Waiting produces a live projectile. Its hit box must cause a death
    // independently of the boss body.
    for (int i = 0; i < 224 && !s.castle.fire; ++i) {
        s.step({});
    }
    CHECK(s.castle.fire && s.castle.flame.vx < 0 && !s.dying());
    s.player = {s.castle.flame.x - 4 * u, s.castle.flame.y + 6 * u};
    s.step({});
    CHECK(s.dying());
    s.restart();
    CHECK(!s.castle.fire);
    s.castle.start(B::Walk);
    s.castle.body = {936 * u, 448 * u};
    s.player = {993 * u, 432 * u};
    s.step({1, true});
    CHECK(!s.castle.pressed() && s.player.column() == 992);
    s.player = {1008 * u, 415 * u, 0, 2 * u};
    s.step({});
    CHECK(s.castle.phase == B::Collapse && s.player.row() == 416);
    unsigned removed = 0;
    for (unsigned i = 1; !s.cleared() && i < 1100; ++i) {
        s.dirty.clear();
        s.step({-1, true, true});
        if (i >= 13 && i <= 78 && (i - 13) % 5 == 0) {
            int col = 60 - int(removed++);
            CHECK(s.dirty.size() == 1 && s.dirty[0].x == col && s.dirty[0].y == 28);
            CHECK(terrain.cells[28][col] == 0);
        } else {
            CHECK(s.dirty.empty());
        }
    }
    CHECK(removed == 14 && terrain.cells[28][46] == 1 && s.cleared());
    s.restart();
    CHECK(!s.cleared() && !s.castle.clearedTiles);
    for (int x = 46; x <= 60; ++x) {
        CHECK(terrain.cells[28][x] == 1);
    }
}

static void boards() {
    constexpr int unit = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 288;
    room->spawnX = 88;
    room->spawnY = 80;
    room->seesaws.push_back({160, 120});
    Stage stage(*room);
    for (int i = 0; i < 24 && !stage.onBoard(); ++i) {
        stage.step({});
    }
    CHECK(stage.onBoard() && stage.player.grounded && stage.seesaws[0].acceleration == 2);
    int y = stage.player.y;
    for (int i = 0; i < 40; ++i) {
        stage.step({});
    }
    CHECK(stage.onBoard() && stage.player.y > y && stage.seesaws[0].angle > 0);
    stage.step({1, true, true});
    CHECK(!stage.onBoard() && !stage.player.grounded && stage.player.vy < 0);
    stage.restart();
    CHECK(!stage.onBoard() && !stage.seesaws[0].angle);
    stage.player = {216 * unit, 128 * unit, 0, -5 * unit};
    for (int i = 0; i < 6; ++i) {
        stage.step({});
        CHECK(!stage.onBoard());
    }
    CHECK(stage.player.row() < 112);
    for (int i = 0; i < 40 && !stage.onBoard(); ++i) {
        stage.step({});
    }
    CHECK(stage.onBoard() && stage.seesaws[0].acceleration == -2);
    Seesaw board{{0, 0}};
    for (int i = 0; i < 1000; ++i) {
        board.advance(i < 500 ? 1 : -1);
        CHECK(std::abs(board.angle) <= 0x2000 && std::abs(board.speed) <= 127);
    }
}

// Validate the resources a graphics backend receives without creating a
// device. Keep only the data needed for visibility checks after upload.
struct Resources : g3::ActorUpload {
    g3::ActorCoverage coverage;
    unsigned vertexCount = 0, indexCount = 0;
    struct Range {
        size_t begin, end;
    };
    std::vector<Range> textures, palettes;
    size_t stoneBytes() const {
        for (auto range : textures) {
            if (range.begin == StoneTextures::base) {
                return range.end - range.begin;
            }
        }
        return 0;
    }
    // Linked rooms are all resident. A later upload must never overwrite
    // a color or compression selector still referenced in a different room.
    static void record(std::vector<Range> &bank, size_t offset, size_t length, size_t capacity) {
        CHECK(length && offset <= capacity && length <= capacity - offset);
        for (auto range : bank) {
            CHECK(offset + length <= range.begin || offset >= range.end);
        }
        bank.push_back({offset, offset + length});
    }
    void writeTexture(unsigned offset, std::span<const std::byte> bytes) override {
        record(textures, offset, bytes.size(), 0x80000);
    }
    void writePalette(unsigned offset, std::span<const std::byte> bytes) override {
        record(palettes, offset, bytes.size(), 0x18000);
    }
    void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                    std::span<const g3::ActorPose> poses) override {
        CHECK(!textures.empty() && !palettes.empty() && !indexCount && !poses.empty());
        coverage = g3::ActorCoverage(vertices, indices, poses);
        vertexCount = vertices.size();
        indexCount = indices.size();
    }
};

static void surfaceColors() {
    // Exercise all eight opacity codes and all 32 indices, including
    // opaque index zero and nonzero colors with zero opacity.
    std::array<std::uint8_t, 64> palette;
    for (unsigned i = 0; i < 32; ++i) {
        unsigned rgb = i | ((31 - i) << 5) | (((i + 1) & 31) << 10) | 0x8000;
        palette[2 * i] = std::uint8_t(rgb);
        palette[2 * i + 1] = std::uint8_t(rgb >> 8);
    }
    std::array<std::uint8_t, 2048> indices;
    for (unsigned i = 0; i < indices.size(); ++i) {
        indices[i] = std::uint8_t(i + i / 256);
    }
    WaveTexture wave(indices, palette);
    static constexpr unsigned alpha[] = {0, 33, 74, 107, 148, 181, 222, 255};
    auto expand = [](unsigned n) { return n ? 8 * n + 4 + n / 8 : 0u; };
    for (unsigned i = 0; i < indices.size(); ++i) {
        unsigned value = indices[i], c = value & 31;
        CHECK(wave.pixels[i] ==
              (expand(c) | (expand(31 - c) << 8) | (expand((c + 1) & 31) << 16) | (alpha[value >> 5] << 24)));
    }
    expectError<std::runtime_error>([&] { WaveTexture bad{std::span(indices).first(2047), palette}; });
    expectError<std::runtime_error>([&] { WaveTexture bad{indices, std::span(palette).first(63)}; });
    WaveTexture poison(indices, palette, 24);
    for (unsigned i = 0; i < indices.size(); ++i) {
        unsigned source = alpha[indices[i] >> 5] >> 3;
        unsigned a = ((source + 1) * 25 - 1) / 32;
        CHECK((poison.pixels[i] >> 24) == (8 * a + a / 4));
        CHECK((poison.pixels[i] & 0xffffff) == (wave.pixels[i] & 0xffffff));
    }
    auto small = std::span(palette).first(16);
    WaveTexture water(indices, small, 20);
    CHECK(!water.flatBottom());
    for (unsigned i = 0; i < indices.size(); ++i) {
        unsigned value = indices[i], c = value & 7;
        unsigned a = ((value / 8 + 1) * 21 - 1) / 32;
        CHECK(water.pixels[i] == (expand(c) | (expand(31 - c) << 8) | (expand(c + 1) << 16) | ((8 * a + a / 4) << 24)));
    }
    // Only the clamped row must match across all eight animation frames.
    for (unsigned f = 0; f < WaveTexture::frames; ++f) {
        std::fill_n(indices.begin() + f * WaveTexture::texels + 15 * 16, 16, 255);
    }
    CHECK(WaveTexture(indices, small, 20).flatBottom());
    indices[6 * WaveTexture::texels + 15 * 16] = 0;
    CHECK(!WaveTexture(indices, small, 20).flatBottom());
    expectError<std::runtime_error>([&] { WaveTexture bad(indices, small, 32); });
}

static void stoneColors() {
    // Offset each 4x4 selector past two unused colors. Alternate the
    // index order each row so both block and row strides are exercised.
    std::array<std::uint8_t, 12> palette = {1, 0, 2, 0, 31, 0, 0, 124, 224, 3, 255, 255};
    std::array<std::uint8_t, 64> blocks;
    std::array<std::uint8_t, 32> selectors;
    for (unsigned i = 0; i < 16; ++i) {
        selectors[2 * i] = 1;
        selectors[2 * i + 1] = ((i / 4 + i % 4) % 4) << 6;
        for (unsigned y = 0; y < 4; ++y) {
            blocks[4 * i + y] = y % 2 ? 0x1b : 0xe4;
        }
    }
    constexpr g3::Word red = 0xff0000ff, blue = 0xffff0000, green = 0xff00ff00;
    constexpr g3::Word colors[][4] = {{red, blue, green, 0},
                                      {red, blue, 0xff800080, 0},
                                      {red, blue, green, 0xffffffff},
                                      {red, blue, 0xff60009f, 0xff9f0060}};
    auto tile = StoneTextures::compressed(blocks, selectors, palette);
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 0; x < 16; ++x) {
            CHECK(tile[16 * y + x] == colors[(x / 4 + y / 4) % 4][y % 2 ? 3 - x % 4 : x % 4]);
        }
    }
    std::array<std::uint8_t, 128> spikes{};
    spikes.front() = 0x32;
    spikes.back() = 0x40;
    auto edge = StoneTextures::indexed(spikes, palette);
    CHECK(edge[0] == red && edge[1] == blue && edge[254] == 0 && edge[255] == green);
    expectError<std::runtime_error>([&] { StoneTextures::indexed(std::span(spikes).first(127), palette); });
    spikes[0] = 15;
    expectError<std::runtime_error>([&] { StoneTextures::indexed(spikes, palette); });
    expectError<std::runtime_error>(
        [&] { StoneTextures::compressed(blocks, std::span(selectors).first(31), palette); });
    expectError<std::runtime_error>(
        [&] { StoneTextures::compressed(std::span(blocks).first(63), selectors, palette); });
    expectError<std::runtime_error>(
        [&] { StoneTextures::compressed(blocks, selectors, std::span(palette).first(11)); });
}

static void overhang() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 192;
    room->spawnX = room->spawnY = 16;
    room->terrain.flags[1] = 0x10000;
    room->terrain.cells[6][2] = 1;
    Stage s(*room);
    // The head crosses x=32 as the jump turns downward. Only position
    // is corrected. The second step must retain the fall acceleration.
    s.player = {31 * u - 1136, 124 * u + 2432, 1152, -384};
    s.step({});
    CHECK(s.player.x == 31 * u + 16 && s.player.y == 127 * u && s.player.vy == 1024);
    s.step({});
    CHECK(s.player.y == 127 * u + 2048 && s.player.vy == 2048);
}

static void paratroopas() {
    using Phase = Koopa::Phase;
    constexpr int u = Body::unit;
    for (int sign : {-1, 1}) {
        Koopa horizontal{{}, true, sign, Phase::Horizontal};
        Koopa vertical{{}, false, -1, Phase::Vertical};
        horizontal.startFlight(sign, false);
        vertical.startFlight(sign, false);
        int position = 0;
        for (unsigned tick = 1; tick <= 728; ++tick) {
            // Check the initial half hold followed by two complete
            // back-and-forth cycles, independent of the sprite timer.
            int velocity = sign * u;
            if (tick > 24) {
                unsigned t = tick - 25;
                int initial = (t / 176) & 1 ? -sign : sign;
                velocity = initial * (u - int(std::min(t % 176 + 1, 128u)) * 0x40);
            }
            position += horizontal.body.vx;
            horizontal.age = vertical.age = tick;
            horizontal.advanceFlight();
            vertical.advanceFlight();
            CHECK(horizontal.body.x == position && vertical.body.y == position);
            CHECK(horizontal.body.vx == velocity && vertical.body.vy == velocity);
            CHECK(vertical.direction == -1 && !vertical.turnDirection && !vertical.body.x);
            CHECK(horizontal.body.vy == (tick & 32 ? -0x200 : 0x200));
            CHECK(horizontal.flightFrame < (horizontal.turnDirection ? 17 : 24));
            if (tick >= 80 && tick <= 96) {
                CHECK(horizontal.turnDirection == -sign && horizontal.flightFrame == tick - 80);
            } else if (tick == 79 || tick == 97) {
                CHECK(!horizontal.turnDirection);
            }
        }
        CHECK(position == sign * 24 * u);
        horizontal = {{}, true, sign, Phase::Horizontal};
        horizontal.startFlight(sign, true);
        CHECK(!horizontal.body.vx && horizontal.turnDirection == -sign && horizontal.flightFrame == 9);
        for (unsigned tick = 1; tick <= 64; ++tick) {
            horizontal.age = tick;
            horizontal.advanceFlight();
            CHECK(horizontal.body.vx == sign * int(tick) * 0x40);
            CHECK(horizontal.turnDirection == (tick < 8 ? -sign : 0));
        }
        CHECK(horizontal.flightHold == 48);
    }

    // A forced rightward start overrides a player on the left. Stomp
    // during the visual turn, before the velocity changes sign.
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    using Spawn = Course::KoopaSpawn;
    room->koopas.push_back({80, 96, true, true, false, true, Spawn::None, Spawn::RightOrUp});
    Stage stage(*room);
    for (int i = 0; i < 80; ++i) {
        stage.step({});
    }
    auto &k = stage.koopas.at(0);
    CHECK(k.turnDirection == -1 && k.body.vx == 0x200 && k.direction == 1);
    stage.player = {k.body.x, k.body.y - 17 * u, 0, 3 * u};
    stage.step({});
    CHECK(stage.stomps == 1 && stage.player.vy < 0);
    CHECK(stage.koopas.at(0).phase == Phase::Walk && stage.koopas.at(0).body.vx == 0x800);
}

static void attackChains() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 64;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    Stage s(*room);
    auto collectStar = [&] {
        s.items.push_back({s.player, Reward::Star, 0});
        s.step({});
        CHECK(s.star == 600 && s.items.empty());
    };
    auto hitWalker = [&] {
        s.enemies.emplace_back(s.player.x, 160 * u);
        s.step({});
        CHECK(s.enemies.empty() && !s.dying());
    };
    s.player = {64 * u, 160 * u, 0, 0, true};
    collectStar();
    for (unsigned i = 1; i <= 7; ++i) {
        hitWalker();
        CHECK(s.starChain() == i && !s.extraLives && !s.stomps);
    }
    // Refresh without clearing the chain. The Koopa and Goomba are
    // separate contacts in one tick, each worth a 1-Up.
    collectStar();
    CHECK(s.starChain() == 7);
    s.koopas.push_back({s.player, false, 1});
    hitWalker();
    CHECK(s.koopas.empty() && s.starChain() == 8 && s.extraLives == 2);
    for (unsigned i = s.star; i > 11; --i) {
        s.step({});
    }
    CHECK(s.star == 11 && s.starChain() == 8);
    s.step({});
    CHECK(s.star == 10 && !s.starChain());
    collectStar();
    hitWalker();
    CHECK(s.starChain() == 1 && s.extraLives == 2);
    s.restart();
    CHECK(!s.star && !s.starChain() && !s.extraLives);

    // Keep coasting across level ground. A slide can mix walkers
    // and Koopas, but the same contact must never pay both chains.
    s.player = {64 * u, 160 * u, 3 * u, 0, true};
    s.slipping = true;
    for (unsigned i = 1; i <= 7; ++i) {
        hitWalker();
        CHECK(s.slipping && s.slideChain() == i && s.slideHits == i && !s.extraLives);
    }
    s.koopas.push_back({{s.player.x, 160 * u}, false, 1});
    s.step({});
    CHECK(s.slideChain() == 8 && s.slideHits == 8 && s.extraLives == 1);
    CHECK(s.koopas.at(0).phase == Koopa::Phase::Flipped);
    s.step({});
    CHECK(s.extraLives == 1);
    collectStar();
    s.koopas.push_back({{s.player.x, 160 * u}, false, 1});
    hitWalker();
    CHECK(s.slipping && s.starChain() == 2 && s.slideChain() == 8);
    CHECK(s.slideHits == 8 && s.extraLives == 1 && !s.stompChain());
    s.step({0, false, true});
    CHECK(!s.slipping && !s.slideChain() && s.starChain() == 2);

    // High-value contacts use the same shorter table as stomps.
    room->brothers.push_back({{200, 160}, Course::BrotherSpawn::Sledge});
    s.restart();
    s.player = {64 * u, 160 * u, 0, 0, true};
    collectStar();
    for (int i = 0; i < 4; ++i) {
        hitWalker();
    }
    s.player.x = 200 * u;
    s.step({});
    CHECK(s.brothers.at(0).defeated && s.starChain() == 5 && s.extraLives == 1);
    hitWalker();
    CHECK(s.starChain() == 6 && s.extraLives == 1);
}

static void stompChains() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    Stage s(*room);
    // A fresh Goomba walks under each rebound. Leave the player's
    // trajectory alone between hits and let the last bounce land.
    s.player = {80 * u, 143 * u, 0, 3 * u};
    for (unsigned hit = 1; hit <= 9; ++hit) {
        s.enemies.emplace_back(80 * u, 160 * u);
        for (unsigned t = 0; !s.enemies.empty() && t < 120; ++t) {
            s.step({});
        }
        CHECK(s.enemies.empty() && s.player.vy < 0 && s.stomps == hit);
        CHECK(s.stompChain() == std::min(hit, 8u) && s.extraLives == (hit < 8 ? 0 : hit - 7));
    }
    for (unsigned t = 0; !s.player.grounded && t < 120; ++t) {
        s.step({});
    }
    CHECK(s.player.grounded && !s.stompChain() && s.stomps == 9 && s.extraLives == 2);

    // A Sledge Bro uses the shorter reward table for its own hit.
    // Kicking a shell counts toward the next hit without a stomp.
    room->brothers.push_back({{200, 160}, Course::BrotherSpawn::Sledge});
    s.restart();
    auto bounce = [&] {
        s.player = {80 * u, 143 * u, 0, 3 * u};
        s.enemies.emplace_back(80 * u, 160 * u);
        s.step({});
        CHECK(s.player.vy < 0 && s.enemies.empty());
    };
    for (int i = 0; i < 4; ++i) {
        bounce();
    }
    CHECK(!s.extraLives && s.stompChain() == 4);
    s.player = {200 * u, 119 * u, 0, 3 * u};
    s.step({});
    CHECK(s.brothers.at(0).defeated && s.extraLives == 1 && s.stompChain() == 5);
    bounce();
    CHECK(s.extraLives == 1 && s.stompChain() == 6);
    s.koopas.push_back({{92 * u, 160 * u}, false, 1, Koopa::Phase::Rest});
    s.player = {80 * u, 150 * u, 0, -u};
    s.step({});
    CHECK(s.koopas[0].playerKick && !s.koopas[0].chain && s.stompChain() == 7 && s.stomps == 6);
    // The moving shell takes the next Goomba first. Its hit belongs
    // to its own chain, so only the following rebound earns a life.
    s.enemies.emplace_back(100 * u, 160 * u);
    s.step({});
    CHECK(s.enemies.empty() && s.koopas[0].chain == 1 && s.stompChain() == 7 && s.extraLives == 1);
    bounce();
    CHECK(s.extraLives == 2 && s.stompChain() == 8 && s.stomps == 7);
    s.restart();
    CHECK(!s.stompChain() && !s.stomps && !s.extraLives);
    bounce();
    room->underwater = true;
    s.step({});
    CHECK(!s.stompChain() && s.stomps == 1);
}

static void carryShell() {
    using Phase = Koopa::Phase;
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 64;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    Stage s(*room);
    auto pickUp = [&](unsigned age, bool buzzy = false, Form form = Form::Small) {
        s.restart();
        if (form == Form::Super) {
            s.items.push_back({s.player, Reward::Mushroom, 0});
            s.step({});
            s.step({});
            CHECK(s.form == form);
            s.transform = 0;
        }
        s.player = {96 * u, 160 * u, 0, 0, true};
        s.koopas.push_back({{108 * u, 160 * u}, false, 1, Phase::Rest});
        auto &k = s.koopas[0];
        k.age = age;
        k.buzzy = buzzy;
        s.step({0, true});
        CHECK(s.hasShell() && s.koopas.size() == 1 && k.phase == Phase::Carried);
        CHECK(!k.playerKick && !k.chain && !s.stompChain() && k.age == age + 1);
        CHECK(s.carryMotion().phase == CarryMotion::Pickup && !s.carryMotion().tick);
    };

    // Synthetic joint keys isolate pose selection and size from the ROM.
    auto hands = std::make_shared<PlayerHands>();
    hands->clips.pickup[0] = {4 * u, 6 * u};
    hands->clips.pickup[1] = {5 * u, 7 * u};
    hands->clips.wait[0] = {6 * u, 8 * u};
    room->playerHands = hands;
    for (auto form : {Form::Small, Form::Super}) {
        pickUp(10, false, form);
        int scale = form == Form::Small ? 4147 : 7372;
        for (unsigned tick = 1; tick <= 10; ++tick) {
            s.step({0, true});
            if (tick == 1 || tick == 2 || tick == 10) {
                int reach = tick == 1 ? 4 : tick == 2 ? 5 : 6;
                const auto &held = s.koopas.at(0).body;
                CHECK(held.x == s.player.x + reach * scale);
                CHECK(held.y == s.player.y + u - (reach + 2) * scale);
            }
        }
    }
    room->playerHands.reset();

    // 97 ticks left at pickup pauses for 97 more. At 96, the
    // same shell continues counting down in the player's hands.
    for (bool buzzy : {false, true}) {
        for (unsigned left : {97u, 96u}) {
            pickUp(510 - left, buzzy);
            for (unsigned i = 1; i < (left > 96 ? 2 * left : left); ++i) {
                s.step({0, true});
                CHECK(s.hasShell() && s.koopas[0].phase == Phase::Carried);
                CHECK(s.carryMotion().phase == (i < 10 ? CarryMotion::Pickup : CarryMotion::Hold));
                CHECK(s.carryMotion().tick == (i < 10 ? i : (i - 10) % 150));
            }
            s.step({0, true});
            CHECK(!s.hasShell() && s.koopas[0].phase == Phase::Walk);
            CHECK(s.carryMotion().phase == CarryMotion::None);
        }
    }

    pickUp(10);
    s.step({0, false});
    CHECK(s.carryMotion().phase == CarryMotion::Throw && !s.carryMotion().tick);
    for (unsigned i = 1; i <= 5; ++i) {
        // Turning back and pressing Run cannot cancel or redirect a throw.
        s.step({-1, true});
        CHECK(s.hasShell() == (i < 5));
        CHECK(s.carryMotion().tick == i && s.carryMotion().facing == 1);
    }
    CHECK(s.koopas[0].phase == Phase::Slide && s.koopas[0].playerKick);
    CHECK(s.koopas[0].body.vx == 0x2800 && !s.stompChain());
    s.enemies.emplace_back(s.koopas[0].body.x + 9 * u, 160 * u);
    s.step({});
    CHECK(s.enemies.empty() && s.koopas[0].chain == 1);
    s.koopas.clear();
    for (unsigned i = 7; i < 30; ++i) {
        s.step({});
        CHECK(s.carryMotion().tick == i && s.carryMotion().phase == CarryMotion::Throw);
    }
    s.step({});
    CHECK(s.carryMotion().phase == CarryMotion::None && !s.carryMotion().facing);

    // Releasing while running adds half the same-direction velocity.
    pickUp(10, true);
    for (unsigned i = 0; i <= 5; ++i) {
        s.step({1});
    }
    CHECK(!s.hasShell() && s.player.vx > 0 && s.koopas[0].body.vx == 0x2800 + (s.player.vx >> 1));

    pickUp(10);
    room->underwater = true;
    s.player.grounded = false;
    s.player.y = 96 * u;
    s.step({0, true});
    CHECK(s.swimming && s.carryMotion().phase == CarryMotion::Paddle);
    s.step({});
    CHECK(s.swimming && s.carryMotion().phase == CarryMotion::SwimThrow && !s.carryMotion().tick);
    for (unsigned i = 1; i <= 12; ++i) {
        s.step({});
        CHECK(s.hasShell() == (i < 12));
        CHECK(s.carryMotion().tick == i && s.carryMotion().phase == CarryMotion::SwimThrow);
    }
    CHECK(s.koopas[0].phase == Phase::Slide);
    room->underwater = false;

    // A wall occupying the hand position defeats the shell on release.
    pickUp(10);
    s.player.x = 102 * u;
    room->terrain.cells[9][7] = 1;
    for (unsigned i = 0; i <= 5; ++i) {
        s.step({});
    }
    CHECK(!s.hasShell() && s.koopas[0].phase == Phase::Flipped);
    room->terrain.cells[9][7] = 0;

    // A shield hit consumes both actors without starting a slide chain.
    pickUp(10);
    s.enemies.emplace_back(119 * u, 160 * u);
    s.step({0, true});
    CHECK(s.carryMotion().phase == CarryMotion::None);
    CHECK(!s.hasShell() && s.enemies.empty() && s.koopas[0].phase == Phase::Flipped && !s.dying());
    pickUp(10, true);
    s.koopas.push_back({{119 * u, 160 * u}, true, -1});
    s.step({0, true});
    CHECK(!s.hasShell() && s.koopas.size() == 2);
    CHECK(s.koopas[0].phase == Phase::Flipped && s.koopas[1].phase == Phase::Flipped);

    pickUp(10);
    s.restart();
    CHECK(!s.hasShell() && s.koopas.empty() && s.carryMotion().phase == CarryMotion::None);
}

static void shellChains() {
    using Phase = Koopa::Phase;
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    Stage s(*room);
    auto slide = [](int x, int direction) {
        return Koopa{{x * u, 160 * u, direction * 0x2800}, false, direction, Phase::Slide};
    };

    // Kick the shell normally. Two overlapping walkers can only be
    // hit on successive ticks, even with a second player-contact pass.
    s.koopas.push_back({{80 * u, 160 * u}, false, 1, Phase::Rest});
    s.player = {68 * u, 160 * u, 0, 0, true};
    s.step({});
    CHECK(s.koopas[0].playerKick && s.koopas[0].phase == Phase::Slide);
    s.koopas.push_back({{180 * u, 80 * u}, true, -1, Phase::Hop});
    s.enemies.emplace_back(90 * u, 160 * u);
    s.enemies.emplace_back(91 * u, 160 * u);
    s.step({});
    CHECK(s.koopas[0].chain == 1 && s.enemies.size() == 1);
    s.step({});
    CHECK(s.koopas[0].chain == 2 && s.enemies.empty());
    for (unsigned hit = 3; hit <= 7; ++hit) {
        s.enemies.emplace_back(s.koopas[0].body.x + 9 * u, 160 * u);
        s.step({});
        CHECK(s.koopas[0].chain == hit && !s.extraLives && s.enemies.empty());
    }

    s.koopas.push_back({{s.koopas[0].body.x + 12 * u, 160 * u}, true, -1});
    s.step({});
    CHECK(s.extraLives == 1 && s.koopas[0].chain == 8 && s.koopas.back().phase == Phase::Flipped);

    // The first shell hits a Goomba. Its collider stays disabled for
    // the rest of the tick, even when a second shell reaches it.
    s.restart();
    s.koopas = {slide(80, 1), slide(100, -1)};
    s.enemies.emplace_back(78 * u, 160 * u);
    s.step({});
    CHECK(s.enemies.empty() && s.koopas[0].chain == 1 && !s.koopas[1].chain);
    CHECK(s.koopas[0].phase == Phase::Slide && s.koopas[1].phase == Phase::Slide);
    s.step({});
    CHECK(s.koopas[0].phase == Phase::Flipped && s.koopas[1].phase == Phase::Flipped);

    // Compact a culled entry before resolving a hit. Reverse the
    // storage order to check both directions through the active list.
    for (int sign : {-1, 1}) {
        s.restart();
        Koopa shell = slide(120, sign);
        shell.chain = 7;
        shell.playerKick = true;
        Koopa target{{(120 + 12 * sign) * u, 160 * u}, true, -sign};
        s.koopas = {slide(-120, 1), shell, target};
        if (sign < 0) {
            std::swap(s.koopas[1], s.koopas[2]);
        }
        s.step({});
        CHECK(s.koopas.size() == 2 && s.extraLives == 1);
        auto &moving = s.koopas[sign < 0];
        auto &flipped = s.koopas[sign > 0];
        CHECK(moving.phase == Phase::Slide && moving.chain == 8);
        CHECK(flipped.phase == Phase::Flipped && flipped.body.vx == sign * u && flipped.body.vy == -3 * u);
        s.step({});
        CHECK(s.extraLives == 1 && flipped.body.y < 160 * u);
        s.enemies.emplace_back(moving.body.x + sign * 8 * u, 160 * u);
        s.step({});
        CHECK(s.extraLives == 2 && moving.chain == 8 && s.enemies.empty());
    }

    // The stronger shell gets credit even when visited second. A
    // non-player slide can defeat enemies without awarding a life.
    for (bool kicked : {false, true}) {
        s.restart();
        s.koopas = {slide(80, 1), slide(100, -1)};
        s.koopas[1].playerKick = kicked;
        s.koopas[1].chain = 7;
        s.step({});
        CHECK(s.extraLives == unsigned(kicked));
        CHECK(s.koopas[0].phase == Phase::Flipped && s.koopas[0].body.vx == -u);
        CHECK(s.koopas[1].phase == Phase::Flipped && s.koopas[1].body.vx == u);
        CHECK(!s.koopas[0].chain && s.koopas[1].chain == 8);
    }
}

static void shells() {
    using Phase = Koopa::Phase;
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    room->terrain.cells[9][9] = 1;
    room->koopas.push_back({80, 160, false});
    Stage stage(*room);
    auto step = [&](int count) {
        for (int i = 0; i < count; ++i) {
            stage.step({});
        }
    };
    CHECK(stage.koopas.size() == 1);
    stage.player = {80 * u, 143 * u, 0, 3 * u};
    step(2);
    CHECK(stage.stomps == 1 && stage.player.vy < 0 && stage.koopas.at(0).phase == Phase::Rest);
    stage.player = {40 * u, 160 * u, 0, 0, true};
    step(6);
    stage.player.x = 68 * u;
    step(1);
    auto &shell = stage.koopas.at(0);
    CHECK(shell.phase == Phase::Slide && shell.body.vx == 0x2800);
    stage.enemies.push_back({109 * u, 160 * u});
    step(25);
    CHECK(stage.enemies.empty() && shell.body.vx == -0x2800 && shell.direction == -1);
    CHECK(shell.playerKick && shell.chain == 1); // A wall rebound keeps the chain.
    stage.player = {shell.body.x, 146 * u, 0, 3 * u};
    step(1);
    CHECK(shell.phase == Phase::Rest && !shell.body.vx && stage.stomps == 2);
    CHECK(!shell.playerKick && !shell.chain);
    stage.player = {40 * u, 160 * u, 0, 0, true};
    step(510);
    CHECK(shell.phase == Phase::Rest);
    step(1);
    CHECK(shell.phase == Phase::Walk && shell.body.vx == -u / 2);
    stage.restart();
    stage.shots.push_back({80 * u, 156 * u});
    step(1);
    CHECK(stage.koopas.empty() && stage.shots.empty());
    stage.restart();
    stage.star = 20;
    stage.player.x = 80 * u;
    step(1);
    CHECK(stage.koopas.empty() && !stage.deaths);
    stage.restart();
    stage.player.x = 80 * u;
    step(1);
    CHECK(stage.dying() && stage.deaths == 1);
    // At the same edge the green one walks off and the red one turns.
    room->terrain.cells[10][4] = 0;
    for (bool red : {false, true}) {
        room->koopas[0] = {81, 160, red};
        stage.restart();
        step(3);
        auto &k = stage.koopas.at(0);
        if (red) {
            CHECK(k.phase == Phase::Turn && k.body.x == 80 * u && !k.body.vx);
            step(9);
            CHECK(k.phase == Phase::Walk && k.body.vx == u / 2);
        } else {
            CHECK(!k.body.grounded && k.body.y > 160 * u && k.phase == Phase::Walk);
        }
    }
}

static void rememberedStarContacts() {
    auto room = std::make_unique<Course>();
    room->address = {7, 4, 1};
    room->width = 512;
    room->height = 192;
    room->starCoins = {{40, 96, 0, false}, {200, 96, 2, false}};
    Stage s(*room);
    auto touch = [&](int x) {
        s.player = {x * Body::unit, 96 * Body::unit};
        s.step({});
    };
    touch(40);
    CHECK(s.totalStars() == 1 && !s.completedStars && s.movingCoins == 1);
    s.replay();
    CHECK(!s.totalStars() && !s.rememberedStars());
    touch(40);
    s.goal.phase = Finish::Clear;
    s.replay();
    CHECK(s.rememberedStars() == 1 && s.completedStars == 1 && !s.starCoinMask);
    CHECK(s.starCoins.size() == 2 && s.starCoins[0].remembered && !s.starCoins[1].remembered);
    touch(40);
    CHECK(s.totalStars() == 1 && s.starCoinMask == 1 && s.starCoins.size() == 1 && !s.movingCoins);
    touch(200);
    CHECK(s.totalStars() == 2 && s.starCoinMask == 5 && s.movingCoins == 1);
    s.goal.phase = Finish::Clear;
    s.replay();
    CHECK(s.rememberedStars() == 5 && s.completedStars == 2 && s.totalStars() == 2);
    // A shell queues the same contact before the player update.
    s.starCoins[0].shellContact = true;
    ++s.movingCoins;
    touch(400);
    CHECK(s.starCoinMask == 1 && s.starCoins.size() == 1 && !s.movingCoins && s.totalStars() == 2);
}

static void hangingStarContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    // A synthetic track moves joint 5 across the x=128 pickup band
    // boundary. Small uses a scale of 0x1200, giving (+36, +18).
    auto tracks = std::make_shared<Course::HangTracks>();
    tracks->wait[0] = {32 * u, 16 * u};
    room->hangTracks = tracks;
    room->terrain.flags[25] = 0x9400;
    room->terrain.cells[6][7] = 25;
    room->starCoins = {{160, 128, 0, false}, {124, 80, 1, false}};
    for (bool hang : {false, true}) {
        Stage s(*room);
        s.player = {124 * u, 96 * u, 0, 0, true};
        s.ledge = {hang ? Stage::Ledge::Hang : Stage::Ledge::Walk};
        s.step({});
        CHECK(s.starCoinMask == (hang ? 1u : 2u));
    }
    room->starCoins.resize(1);
    Stage s(*room);
    s.player = {124 * u, 96 * u, 0, 0, true};
    CHECK(!(s.starCoinBands & Stage::pickupBand(s.player.column())));
    s.ledge = {Stage::Ledge::Hang};
    s.step({});
    CHECK(s.starCoinMask == 1);
}

static void starContacts() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->starCoins.push_back({40, 96, 0, false});
    Stage stage(*room);
    // The ordinary coin reaches Y=114. Small's body is 12 pixels
    // tall and four pixels either side of centre, even when jumping.
    auto touch = [&](int x, int y) {
        stage.player = {x * Body::unit, y * Body::unit};
        stage.step({});
        return stage.starCoinMask;
    };
    CHECK(!touch(40, 127));
    CHECK(!touch(57, 125));
    CHECK(touch(55, 125) == 1);

    // The broad phase spans the band boundary at x=128. Check the
    // inclusive edge of Small Mario's collider and a one-subpixel miss.
    constexpr int u = Body::unit;
    for (int side : {-1, 1}) {
        room->starCoins[0].x = 128 - side * 8;
        Stage edge(*room);
        int x = (128 + side * 8) * u;
        edge.player = {x + side, 96 * u};
        edge.step({});
        CHECK(!edge.starCoinMask);
        edge.player = {x, 96 * u};
        edge.step({});
        CHECK(edge.starCoinMask == 1 && edge.starCoins[0].phase == StarCoin::Phase::Rise);
        CHECK(edge.starCoins[0].turn == edge.spinningTurn);
        // A collected coin must finish rising, holding and falling even
        // if the player leaves every pickup band on the next update.
        for (int i = 0; i < 160 && !edge.starCoins.empty(); ++i) {
            edge.player = {400 * u, 96 * u};
            edge.step({});
        }
        CHECK(edge.starCoins.empty() && !edge.movingCoins && !edge.dying());
    }
}

static void groundPound() {
    using Phase = GroundPound::Phase;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 48;
    room->terrain.flags[1] = 0x100000;
    room->terrain.cells[8][2] = 1;
    room->starCoins.push_back({40, 96, 0, false});
    Stage stage(*room);
    for (int i = 0; i < 5; ++i) {
        stage.step({1, false, false, 1});
    }
    CHECK(stage.pound.phase == Phase::None && !stage.starCoinMask);
    auto dive = [&] {
        for (int i = 0; i < 4; ++i) {
            stage.step({0, false, false, 1});
            CHECK(stage.pound.phase == Phase::None);
        }
        stage.step({0, false, false, 1});
        CHECK(stage.pound.phase == Phase::Flip && stage.player.vx == 0);
        for (int i = 0; i < 16; ++i) {
            stage.step({});
        }
        CHECK(stage.pound.phase == Phase::Dive && stage.player.vy > 0);
    };
    dive();
    stage.step({0, false, false, -1});
    CHECK(stage.pound.phase == Phase::None);
    stage.restart();
    dive();
    for (int i = 0; i < 20 && !stage.player.grounded; ++i) {
        stage.step({});
    }
    CHECK(stage.pound.phase == Phase::Land && stage.player.row() == 128);
    CHECK(stage.starCoinMask == 1 && room->terrain.cells[8][2] == 1);
    stage.step({0, false, true});
    CHECK(stage.pound.phase == Phase::None && !stage.player.grounded && stage.player.vy < 0);
    stage.restart();
    CHECK(!stage.starCoinMask && stage.starCoins.size() == 1);
}

static void panelDamage() {
    auto terrain = std::make_unique<g3::Terrain>();
    // Each quadrant animates independently. Palette and flip flags
    // do not change the underlying character pair.
    terrain->cells[2][1] = 1;
    auto &panel = terrain->panels[1];
    panel[0] = 0xfc00 | 16; // coin
    panel[1] = 7;           // brick
    panel[2] = 4;           // question
    panel[3] = 37;          // brick
    FrameChanges changes(*terrain);
    CHECK(changes.updateScene({0, 0, 11}, {}, false));
    auto check = [&](unsigned options, unsigned upper, unsigned lower) {
        CHECK(changes.updateScene({0, 0, 12, options}, {}, false));
        g3::TerrainDamage expected;
        expected.tiles[4] = upper;
        expected.tiles[5] = lower;
        CHECK(changes.sceneryDamage().tiles == expected.tiles);
    };
    check(2, 4, 0);
    check(2 | 8, 8, 8);
    check(2 | 8 | 32, 0, 4);
    // A cell edit invalidates the visible mask but leaves the room's
    // panel definitions unchanged.
    terrain->cells[2][1] = 0;
    CHECK(changes.updateScene({0, 0, 13, 42}, {}, true));
    CHECK(!changes.updateScene({0, 0, 14, 0}, {}, false));
}

static void cameraOrigin() {
    auto room = std::make_unique<Course>();
    room->left = 48;
    room->top = 64;
    room->width = 768;
    room->height = 448;
    auto check = [&](int x, int y, int left, int top) {
        auto origin = room->viewOrigin(x, y);
        CHECK(origin.x == left && origin.y == top);
        auto view = room->camera(x, y, 4913, true);
        CHECK(view.x == unsigned(left) && view.y == unsigned(top));
        CHECK(view.frame == 4913 && view.options == (room->camera(x, y, 17).options | 1));
    };
    check(-256, -192, 48, 64);
    check(123, 234, 123, 234);
    check(8191, 4095, 560, 320);
    room->width = 128;
    room->height = 144;
    check(100, 200, 48, 64);
}

static void zeroCharacterPan() {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &t = *terrain;
    // A blank panel zero enables pan culling even if the tileset uses
    // character zero for artwork. An all-zero reference can still have ink.
    std::fill_n(t.panels[0], 4, 40);
    t.cells[1][1] = 1;
    t.characters[63] = 7;
    FrameChanges changes(t);
    CHECK(changes.updateScene({}, {}, false));
    CHECK(changes.updateScene({1, 0}, {}, false));
    CHECK(changes.sceneryDamage().tiles[2] == 0xeu);
    CHECK(changes.emptyForeground().tiles[2] == ~0xeu);

    t.characters[63] = 0;
    FrameChanges blank(t);
    CHECK(blank.updateScene({}, {}, false));
    blank.updateScene({1, 0}, {}, false);
    CHECK(!blank.sceneryDamage().tiles[2] && blank.emptyForeground().tiles[2] == ~0u);
}

static void opaquePan() {
    auto map = std::make_unique<g3::Terrain>();
    auto &t = *map;
    // Identical texels across a flipped seam. A different palette,
    // one transparent pixel or a future animation forbids reuse.
    for (unsigned c : {40, 41, 14}) {
        std::fill_n(t.characters + c * 64, 64, 48);
    }
    t.characters[41 * 64 + 63] = 0;
    for (unsigned id : {1, 2, 3, 4}) {
        std::fill_n(t.panels[id], 4, 0x2028);
        t.panels[id][3] |= 0xc00;
    }
    t.panels[2][0] = 0x3028;
    t.panels[3][0] = 0x2029;
    t.panels[4][0] = 0x200e;
    for (auto &row : t.cells) {
        std::fill_n(row, 512, 1);
    }
    t.counters.columns[0] = 0x8000;
    FrameChanges changes(t);
    changes.updateScene({8185, 4089}, {}, false);
    changes.updateScene({8193, 4097}, {}, false);
    auto none = g3::TerrainDamage{}.tiles;
    CHECK(changes.sceneryDamage().tiles == none && changes.emptyForeground().tiles == none);
    // Sweep across three characters on each axis, including the wrapping
    // cell at (0,0) in the middle. Rebuild the cached masks after edits.
    for (unsigned id : {2, 3, 4}) {
        t.cells[0][0] = id;
        CHECK(changes.updateScene({8193, 4097}, {}, true));
        changes.updateScene({8185, 4089}, {}, false);
        CHECK(changes.sceneryDamage().tiles[0] == 3 && changes.sceneryDamage().tiles[1] == 3);
        CHECK(changes.emptyForeground().tiles == none);
        t.cells[0][0] = 1;
        changes.updateScene({8193, 4097}, {}, true);
        CHECK(changes.sceneryDamage().tiles == none);
    }
    g3::Camera hud{8194, 4097};
    hud.setCounters(1, 400);
    changes.updateScene(hud, {}, false);
    CHECK(changes.sceneryDamage().tiles[0] == 1 && changes.sceneryDamage().tiles[1] == 1);
    CHECK(changes.emptyForeground().tiles == none);
    hud.setWipe(false, 5);
    ++hud.x;
    changes.updateScene(hud, {}, false);
    CHECK(changes.sceneryDamage().tiles == g3::TerrainDamage::full().tiles);
}

static void horizontalForeground() {
    auto t = std::make_unique<g3::Terrain>();
    // Each row repeats across two different characters. The two
    // halves of the panel deliberately use different colours.
    for (unsigned id : {40, 41, 42, 43, 44, 14}) {
        for (unsigned y = 0; y < 8; ++y) {
            std::fill_n(t->characters + id * 64 + y * 8, 8, 1 + y + (id == 42 || id == 43 ? 32 : 0));
        }
    }
    t->characters[44 * 64 + 63] = 0;
    for (unsigned id = 1; id <= 8; ++id) {
        auto &p = t->panels[id];
        p[0] = 0x2028;
        p[1] = 0x2429; // X flip
        p[2] = 0x282a;
        p[3] = 0x2c2b; // Both flipped vertically
    }
    t->panels[2][1] = 0x3029; // Palette mismatch
    t->panels[3][1] = 0x2829; // Y flip mismatch
    t->panels[4][1] = 0x202c; // One transparent pixel
    t->panels[5][1] = 0x200e; // A future animation
    t->panels[6][1] = 0x202a; // Different scanlines
    t->panels[7][0] = 0x2828;
    t->panels[7][1] = 0x2829; // Matching halves but reversed against the neighbour
    t->panels[8][0] = t->panels[8][1] = 45;
    std::fill_n(t->characters + 45 * 64, 64, 7);
    for (auto &row : t->cells) {
        std::fill_n(row, 512, 1);
    }
    FrameChanges changes(*t);
    auto none = g3::TerrainDamage{}.tiles;
    for (unsigned offset = 0; offset < 8; ++offset) {
        g3::Camera a{8184 + offset, 4088 + offset};
        changes.updateScene(a, {}, false);
        for (unsigned dx = 1; dx <= 8; ++dx) {
            auto b = a;
            b.x += dx;
            for (auto view : {b, a}) {
                changes.updateScene(view, {}, false);
                CHECK(changes.sceneryDamage().tiles == none && changes.emptyForeground().tiles == none);
            }
        }
    }
    changes.updateScene({8192, 4096}, {}, false);
    CHECK(changes.sceneryDamage().tiles == g3::TerrainDamage::full().tiles);
    changes.updateScene({8192, 4097}, {}, false);
    CHECK(changes.sceneryDamage().tiles == g3::TerrainDamage::full().tiles);
    // Cross the map seam in both directions. The first and last
    // columns of the span cross different character boundaries.
    for (unsigned id = 2; id <= 8; ++id) {
        t->cells[0][0] = id;
        changes.updateScene({8185, 4089}, {}, true);
        changes.updateScene({8193, 4089}, {}, false);
        const auto &rows = changes.sceneryDamage().tiles;
        CHECK((rows[0] & 5) == 5 && (rows[1] & 5) == 5 && rows[2] == 0);
        t->cells[0][0] = 1;
        changes.updateScene({8185, 4089}, {}, true);
        CHECK(changes.sceneryDamage().tiles == none);
    }
}

static void roomClassifications() {
    auto a = std::make_unique<g3::Terrain>();
    auto b = std::make_unique<g3::Terrain>();
    for (auto &layer : a->layers) {
        layer.verticalRate = 4096;
        for (auto &row : layer.rows) {
            row.horizontalRate = 4096;
        }
    }
    for (unsigned i = 0; i < 64; ++i) {
        a->characters[40 * 64 + i] = 3;
        a->characters[32768 + 64 + i] = 1 + (i & 1);
    }
    std::fill_n(a->panels[1], 4, 40);
    a->cells[0][0] = 1;
    a->near[1] = 1;
    std::fill_n(a->distant, 4096, 1);
    a->counters.columns[0] = 0x8000;
    std::optional<FrameChanges> active;
    // Compare a warm tracker against a fresh one after each resource
    // change. The former room stays resident while entering the next.
    auto visit = [&](const g3::Terrain &room, bool nearMask = true) {
        FrameChanges::enter(active, room, nearMask);
        FrameChanges fresh(room, nearMask);
        CHECK(active->changedRows() == 192 && active->sceneryRows() == 192);
        for (auto view : {g3::Camera{0, 0, 0}, g3::Camera{2, 0, 1}, g3::Camera{3, 2, 2}, g3::Camera{3, 2, 3, 2},
                          g3::Camera{9, 2, 4}}) {
            if (view.frame == 3) {
                view.setCounters(1, 400);
            }
            CHECK(active->updateScene(view, {}, false) == fresh.updateScene(view, {}, false));
            CHECK(active->sceneryDamage().tiles == fresh.sceneryDamage().tiles);
            CHECK(active->emptyForeground().tiles == fresh.emptyForeground().tiles);
            const auto &p = active->projection(), &q = fresh.projection();
            CHECK(p.rows == q.rows && p.top == q.top && p.emptyNear == q.emptyNear);
        }
    };
    visit(*a);
    *b = *a;
    b->cells[0][0] = 0;
    b->cells[1][1] = 1;
    b->layers[1].offset = 3;
    b->counters.columns[0] = 0;
    visit(*b);
    visit(*a, false);
    visit(*b, true);
    auto compare = [&](auto edit) {
        visit(*a);
        *b = *a;
        edit(*b);
        visit(*b);
    };
    compare([](auto &t) { t.panels[1][0] = 14; });
    compare([](auto &t) { t.characters[40 * 64 + 63] = 0; });
    compare([](auto &t) { t.characters[32768 + 64 + 1] = 0; });
    compare([](auto &t) { t.layers[1].rows[12].velocity = 4096; });
    compare([](auto &t) { t.near[1] = 0; });
    compare([](auto &t) { t.distant[2] = 0; });
    // A caller can repopulate the same room object in place.
    *b = *a;
    b->panels[1][0] = 0;
    visit(*b);
}

static void cameraSteps() {
    auto map = std::make_unique<g3::Terrain>();
    auto &t = *map;
    for (unsigned y = 0; y < 256; ++y) {
        for (unsigned x = 0; x < 512; ++x) {
            t.cells[y][x] = (x * 23 + y * 17) % 19 == 0;
        }
    }
    t.characters[64] = 1;
    t.panels[1][0] = 1;
    t.panels[1][3] = 14; // A currently blank animation can acquire ink.
    FrameChanges changes(t);
    // Use the corners of each 8x8 tile to independently check every
    // character it touches, including across the wrapping cell map.
    auto occupied = [&](g3::Camera view, unsigned x, unsigned y) {
        for (unsigned dy : {0, 7}) {
            for (unsigned dx : {0, 7}) {
                auto ty = ((view.y + 8 * y + dy) >> 3) & 511;
                auto tx = ((view.x + 8 * x + dx) >> 3) & 1023;
                auto cell = t.cells[ty / 2][tx / 2];
                if (t.panels[cell][(ty & 1) * 2 + (tx & 1)]) {
                    return true;
                }
            }
        }
        return false;
    };
    unsigned kept = 0;
    for (unsigned i = 0; i < 512; ++i) {
        g3::Camera a{(i * 113 + 8185) & 8191, (i * 47 + 4091) & 4095, i * 2};
        g3::Camera b{a.x + 1 + i % 8, a.y + i / 9 % 9, a.frame + 1};
        if (i & 1) {
            std::swap(a.x, b.x);
        }
        if (i & 2) {
            std::swap(a.y, b.y);
        }
        changes.updateScene(a, {}, false);
        CHECK(changes.updateScene(b, {}, false));
        for (unsigned y = 0; y < 24; ++y) {
            auto row = changes.sceneryDamage().tiles[y];
            auto empty = changes.emptyForeground().tiles[y];
            kept += 32 - std::popcount(row);
            for (unsigned x = 0; x < 32; ++x) {
                // The old footprint needs restoring even if the shader
                // can bypass the foreground in the new view.
                bool before = occupied(a, x, y), after = occupied(b, x, y);
                CHECK(bool(row & (1u << x)) == (before || after));
                CHECK(bool(empty & (1u << x)) == !after);
            }
        }
    }
    CHECK(kept > 250000);

    auto empty = std::make_unique<g3::Terrain>();
    auto &f = *empty;
    f.counters.columns[255] = 0x8000;
    f.characters[64] = 1;
    f.panels[1][1] = 0xfc01;
    FrameChanges track(f);
    auto full = g3::TerrainDamage::full().tiles;
    CHECK(track.updateScene({}, {}, false));
    CHECK(track.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    CHECK(track.updateScene({1, 0}, {}, false));
    CHECK(track.sceneryDamage().tiles == g3::TerrainDamage{}.tiles);
    CHECK(track.emptyForeground().tiles == full);
    CHECK(!track.updateScene({1, 0, 1}, {}, false));
    CHECK(track.emptyForeground().tiles == full);
    f.cells[0][0] = 1;
    CHECK(track.updateScene({1, 0}, {}, true));
    CHECK(track.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    CHECK(track.updateScene({2, 0}, {}, false));
    CHECK(track.sceneryDamage().tiles[0] == 3 && !track.sceneryDamage().tiles[1]);
    CHECK(track.emptyForeground().tiles[0] == ~3u);
    f.cells[0][0] = 0;
    CHECK(track.updateScene({3, 0}, {}, true));
    // The renderer marks both footprints of the edit separately.
    CHECK(track.sceneryDamage().tiles == g3::TerrainDamage{}.tiles);
    g3::Camera hud{4, 0};
    hud.setCounters(9, 400);
    CHECK(track.updateScene(hud, {}, false));
    CHECK(track.sceneryDamage().tiles[0] == (1u << 31));
    CHECK(track.emptyForeground().tiles == full);
    hud.setWipe(true, 1);
    ++hud.x;
    CHECK(track.updateScene(hud, {}, false));
    CHECK(track.sceneryDamage().tiles == full);
    CHECK(track.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    CHECK(track.updateScene({}, {}, false));
    CHECK(track.sceneryDamage().tiles == full);
    CHECK(track.updateScene({9, 0}, {}, false));
    CHECK(track.sceneryDamage().tiles == full);
    CHECK(track.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    CHECK(track.updateScene({10, 0, 0, 1}, {}, false));
    CHECK(track.sceneryDamage().tiles == full);
    CHECK(track.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    for (unsigned character : {1, 14}) {
        // Panel zero itself may contain ink or an animated coin.
        f.panels[0][3] = character;
        f.characters[64] = 1;
        FrameChanges solid(f);
        solid.updateScene({}, {}, false);
        CHECK(solid.updateScene({1, 0}, {}, false));
        CHECK(solid.sceneryDamage().tiles == full);
        CHECK(solid.emptyForeground().tiles == g3::TerrainDamage{}.tiles);
    }
}

static void hiddenBackground() {
    auto t = std::make_unique<g3::Terrain>();
    // Every distant tile moves. The near layer rests at a fractional
    // tile offset and wraps at both edges of the 512x512 map.
    std::fill_n(t->distant, 4096, 1);
    t->characters[32768 + 64] = 1;
    std::fill_n(t->near, 4096, 2);
    std::fill_n(t->characters + 32768 + 128, 128, 2);
    t->characters[32768 + 192] = 0;
    t->layers[1].offset = 511;
    for (unsigned j = 0; j < 512; ++j) {
        t->layers[0].rows[j].horizontalRate = 4096;
        t->layers[1].rows[j].horizontalRate = 2048;
    }
    auto check = [&](const g3::TerrainDamage &expected) {
        FrameChanges changes(*t);
        CHECK(changes.updateScene({1022, 0}, {}, false));
        for (unsigned x : {1023, 1022}) {
            CHECK(changes.updateScene({x, 0}, {}, false));
            CHECK(changes.sceneryDamage().tiles == expected.tiles);
            CHECK(changes.emptyForeground().tiles == g3::TerrainDamage::full().tiles);
        }
    };
    g3::TerrainDamage expected;
    check(expected);
    // A hole in column zero can expose both neighboring output tiles.
    for (unsigned y = 0; y < 64; ++y) {
        t->near[64 * y] = 0xfc03;
    }
    expected.tiles.fill(3u);
    check(expected);
    // A mid-tile rate change prevents a whole-row opacity proof.
    t->layers[1].rows[17].horizontalRate = 0;
    expected.tiles[2] = ~0u;
    check(expected);
    // A fully opaque layer can itself change. Its own updates must
    // survive even if all the distant updates were discarded.
    t->characters[32768 + 192] = 3;
    for (auto &rate : t->layers[1].rows) {
        rate.horizontalRate = 4096;
    }
    std::fill_n(t->near, 4096, 3);
    check(g3::TerrainDamage::full());
}

static void verticalSeams() {
    for (unsigned index : {0u, 1u}) {
        auto t = std::make_unique<g3::Terrain>();
        auto &layer = t->layers[index];
        layer.offset = 504;
        layer.verticalRate = 4096;
        auto map = index ? t->near : t->distant;
        auto last = map + 63 * 64;
        // Character 1 repeats a striped row. Character 2 changes with y.
        for (unsigned i = 0; i < 64; ++i) {
            t->characters[32768 + 64 + i] = 1 + i % 8;
            t->characters[32768 + 128 + i] = 1 + i / 8;
        }
        last[0] = 1;
        map[0] = 1 | 0x800;
        last[1] = 4 | 0x4000;
        map[1] = 3 | 0xc00;
        // A different palette, a horizontal flip, nonuniform rows and
        // a transition out of transparency must all redraw at the wrap.
        last[2] = last[3] = 1;
        map[2] = 1 | 0x1000;
        map[3] = 1 | 0x400;
        last[4] = map[4] = 2;
        last[5] = 3;
        map[5] = 1;
        FrameChanges track(*t);
        track.updateScene({}, {}, false);
        CHECK(track.updateScene({0, 1}, {}, false));
        CHECK(track.sceneryDamage().tiles[0] == 0x3c);
        CHECK(track.updateScene({}, {}, false));
        CHECK(track.sceneryDamage().tiles[0] == 0x3c);
    }
}

static void parallaxSteps() {
    auto t = std::make_unique<g3::Terrain>();
    auto &layer = t->layers[1];
    layer.offset = 511;
    layer.verticalRate = 2048;
    layer.rows[511].horizontalRate = 4096;
    layer.rows[7].velocity = -4096;
    layer.rows[189].horizontalRate = -4096;
    t->near[0] = t->near[64] = t->near[23 * 64] = 1;
    t->characters[32768 + 64] = 2;
    FrameChanges track(*t);
    track.updateScene({}, {}, false);
    CHECK(track.updateScene({1, 1, 1}, {}, false));
    // The wrapped rate shifts line one. On lines nine and 191 only
    // transparent columns cross into the second output tile.
    g3::TerrainDamage wanted;
    wanted.tiles[0] = wanted.tiles[1] = wanted.tiles[23] = 1;
    CHECK(track.sceneryDamage().tiles == wanted.tiles);
    CHECK(track.updateScene({2, 2, 2}, {}, false));
    // The vertical step wraps the top of the map. Both axes move and
    // the delayed rates now straddle different scanlines.
    wanted.tiles[1] = wanted.tiles[23] = 3;
    wanted.tiles[2] = 1;
    CHECK(track.sceneryDamage().tiles == wanted.tiles);

    // A nonempty character zero makes even all-zero map rows visible.
    t->characters[32768] = 3;
    layer.rows[15].horizontalRate = 4096;
    FrameChanges ink(*t);
    ink.updateScene({}, {}, false);
    CHECK(ink.updateScene({1, 0, 1}, {}, false));
    CHECK(ink.sceneryDamage().tiles[2] == ~0u);
}

static void verticalParallax() {
    auto t = std::make_unique<g3::Terrain>();
    auto &layer = t->layers[0];
    layer.verticalRate = 4096;
    auto pixels = t->characters + 32768 + 64;
    for (unsigned n = 0; n < 64; ++n) {
        pixels[n] = 1 + n % 8;
    }
    std::fill_n(t->distant, 4096, 1);
    auto check = [&](unsigned top, unsigned bottom, g3::TerrainDamage wanted) {
        FrameChanges track(*t);
        CHECK(track.updateScene({0, top}, {}, false));
        for (unsigned y : {bottom, top}) {
            CHECK(track.updateScene({0, y}, {}, false));
            CHECK(track.sceneryDamage().tiles == wanted.tiles);
        }
    };
    // The stripe pattern is constant along Y. A change of palette or
    // orientation at either end of the sample must break that match.
    check(6, 14, {});
    t->distant[0] |= 0x1000;
    t->distant[25 * 64 + 31] |= 0x400;
    g3::TerrainDamage wanted;
    wanted.tiles[0] = 1;
    check(7, 8, wanted);
    wanted.tiles[23] = 1u << 31;
    check(7, 9, wanted);
    wanted.tiles[23] = 0;
    wanted.tiles[1] = 1;
    check(511, 512, wanted);
    layer.verticalRate = 9 * 4096;
    check(24, 25, g3::TerrainDamage::full());
}

static void parallaxStrips() {
    auto t = std::make_unique<g3::Terrain>();
    auto &layer = t->layers[0];
    for (auto &rate : layer.rows) {
        rate.horizontalRate = 4096;
    }
    // A vertical gradient repeated across the map. Every horizontal
    // sample is identical until a palette, flip or pattern changes.
    auto pixels = t->characters + 32768 + 1023 * 64;
    for (unsigned y = 0; y < 8; ++y) {
        std::fill_n(pixels + 8 * y, 8, y + 1);
    }
    std::fill_n(t->distant, 4096, 1023);
    auto check = [&](unsigned left, unsigned right, g3::TerrainDamage wanted) {
        FrameChanges track(*t);
        CHECK(track.updateScene({left, 0}, {}, false));
        for (unsigned x : {right, left}) {
            CHECK(track.updateScene({x, 0}, {}, false));
            CHECK(track.sceneryDamage().tiles == wanted.tiles);
        }
    };
    check(6, 14, {});
    t->distant[0] |= 0x1000;
    t->distant[33] |= 0x0800;
    g3::TerrainDamage wanted;
    wanted.tiles[0] = 1;
    check(7, 8, wanted);
    // Two pixels from this phase reach a third tile at the far edge.
    wanted.tiles[0] |= 1u << 31;
    check(7, 9, wanted);
    wanted.tiles[0] = 3;
    check(511, 512, wanted);
    // The map wraps in both directions. Its first row now straddles
    // two LCD rows, including a scanline with a delayed scroll update.
    layer.offset = 511;
    wanted.tiles[1] = 3;
    check(511, 512, wanted);
    // Fast parallax must fall back even on a one-pixel camera step.
    layer.rows[511].horizontalRate = 9 * 4096;
    wanted.tiles[0] = ~0u;
    check(511, 512, wanted);
    // A single differing texel makes even identical entries unsafe.
    pixels[63] = 1;
    check(1, 2, g3::TerrainDamage::full());
}

static void parallaxOffsets() {
    auto t = std::make_unique<g3::Terrain>();
    for (auto &rate : t->layers[1].rows) {
        rate.horizontalRate = 4096;
    }
    // Two different characters meet at the map seam. Only the last
    // five columns of one and first six of the other form a flat strip.
    auto write = [&](unsigned tile, unsigned x, unsigned y, unsigned index) {
        x ^= (tile & 1024) ? 7 : 0;
        y ^= (tile & 2048) ? 7 : 0;
        t->characters[32768 + (tile & 1023) * 64 + y * 8 + x] = index;
    };
    for (unsigned flips = 0; flips < 16; ++flips) {
        auto &a = t->near[63];
        auto &b = t->near[0];
        a = 1 | ((flips & 3) << 10);
        b = 2 | ((flips >> 2) << 10);
        for (unsigned y = 0; y < 8; ++y) {
            for (unsigned x = 0; x < 8; ++x) {
                write(a, x, y, x < 3 ? 100 + x : y + 1);
                write(b, x, y, x < 6 ? y + 1 : 200 + x);
            }
        }
        FrameChanges track(*t);
        for (unsigned k = 0; k < 8; ++k) {
            for (unsigned dx = 1; dx <= 8; ++dx) {
                g3::Camera first{504 + k, 0}, last{504 + k + dx, 0};
                track.updateScene(first, {}, false);
                for (auto view : {last, first}) {
                    CHECK(track.updateScene(view, {}, false));
                    // The union of both eight-pixel samples must fit.
                    bool safe = k >= 3 && k + dx <= 6;
                    CHECK(bool(track.sceneryDamage().tiles[0] & 1) == !safe);
                }
            }
        }
        auto changed = [&] {
            FrameChanges probe(*t);
            probe.updateScene({507, 0}, {}, false);
            probe.updateScene({510, 0}, {}, false);
            return probe.sceneryDamage().tiles[0] & 1;
        };
        // A single mismatch in the middle of the span is enough.
        write(b, 2, 4, 77);
        CHECK(changed());
        write(b, 2, 4, 5);
        b ^= 2048;
        CHECK(changed());
        b ^= 2048;
        b |= 0x1000;
        CHECK(changed());
        for (unsigned y = 0; y < 8; ++y) {
            for (unsigned x = 0; x < 8; ++x) {
                if (x >= 3) {
                    write(a, x, y, 0);
                }
                if (x < 6) {
                    write(b, x, y, 0);
                }
            }
        }
        CHECK(!changed());
    }
}

// Directly sample the source characters in display order, independently
// of the run lengths and masks used by PanDamage. Comparing palette
// addresses also catches changes hidden by duplicate RGB values.
static unsigned backdrop(const g3::Terrain &t, g3::Camera view, unsigned x, unsigned y, bool nearOnly = false) {
    for (unsigned i : {1u, 0u}) {
        auto &layer = t.layers[i];
        int dy = (int(view.y) - layer.bottomCameraY) * layer.verticalRate;
        int origin = layer.offset + (dy >> 12);
        bool copied = layer.offset >= repeatUpperPage && origin < repeatUpperPage;
        unsigned line = (origin + y) & (copied ? 255 : 511);
        unsigned delay = y != 0;
        auto rate = layer.rows[copied ? 0 : (line - delay) & 511];
        unsigned dx = (view.x - layer.left) * rate.horizontalRate + (view.frame + delay) * rate.velocity;
        unsigned column = (x + (dx >> 12)) & 511;
        unsigned position = (line / 8) * 64 + column / 8;
        auto tile = i ? t.near[position] : t.distant[position];
        unsigned u = (column & 7) ^ ((tile & 1024) ? 7 : 0);
        unsigned v = (line & 7) ^ ((tile & 2048) ? 7 : 0);
        auto index = t.characters[32768 + (tile & 1023) * 64 + v * 8 + u];
        if (index) {
            return (tile >> 12) * 256 + index;
        }
        if (nearOnly) {
            return 0;
        }
    }
    return 0;
}

// Every published offset must match all eight scanlines. Use the
// cartridge's individual rate entries independently of the band cache.
static void checkProjection(const g3::Terrain &terrain, const g3::TerrainScroll &scroll, g3::Camera view) {
    for (unsigned i = 0; i < 2; ++i) {
        const auto &layer = terrain.layers[i];
        unsigned dy = (view.y - layer.bottomCameraY) * layer.verticalRate;
        unsigned top = (layer.offset + (dy >> 12)) & 511;
        auto origin = scroll.mapOrigin(i);
        const auto &offsets = scroll.rows[i];
        bool common = offsets[0] && std::ranges::all_of(offsets, [&](auto x) { return x == offsets[0]; });
        CHECK(bool(origin & g3::TerrainScroll::uniformOrigin) == common);
        if (!common) {
            CHECK(origin == (scroll.top[i] & 511u));
        }
        for (unsigned y = 0; y < 192; ++y) {
            unsigned encoded = scroll.rows[i][y / 8];
            if (encoded) {
                CHECK(scroll.top[i] == top);
                unsigned delay = y != 0;
                auto rate = layer.rows[(top + y - delay) & 511];
                unsigned dx = (view.x - layer.left) * rate.horizontalRate + (view.frame + delay) * rate.velocity;
                CHECK(encoded == 1 + ((dx >> 12) & 511));
                if (common) {
                    unsigned address = ((top + y) & 511u) * 512 + ((dx >> 12) & 511u);
                    CHECK(((origin + y * 512) & 0x3ffffu) == address);
                }
            }
        }
    }
    // Prove all samples skipped by the shader are actually transparent,
    // including when a band splits or the map wraps in either direction.
    for (unsigned row = 0; row < scroll.emptyNear.size(); ++row) {
        for (auto mask = scroll.emptyNear[row]; mask; mask &= mask - 1) {
            CHECK(scroll.rows[1][row]);
            unsigned left = std::countr_zero(mask) * 8;
            for (unsigned y = row * 8; y < row * 8 + 8; ++y) {
                for (unsigned x = left; x < left + 8; ++x) {
                    CHECK(!backdrop(terrain, view, x, y, true));
                }
            }
        }
    }
}

static void nearCoverage() {
    auto t = std::make_unique<g3::Terrain>();
    t->layers[1].verticalRate = 4096;
    for (auto &rate : t->layers[1].rows) {
        rate.horizontalRate = 4096;
    }
    // An otherwise transparent character with just the last texel set.
    // Flip both axes so the texel lands at the wrapped origin.
    t->characters[32768 + 64 + 63] = 255;
    t->near[0] = 1 | 1024 | 2048 | 4096;
    FrameChanges tracker(*t);
    FrameChanges direct(*t, false);
    auto update = [&](unsigned x, unsigned y) {
        g3::Camera view{x, y, 0};
        CHECK(tracker.updateScene(view, {}, false) == direct.updateScene(view, {}, false));
        CHECK(tracker.sceneryDamage().tiles == direct.sceneryDamage().tiles);
        CHECK(tracker.projection().rows == direct.projection().rows);
        CHECK(std::ranges::all_of(direct.projection().emptyNear, [](unsigned row) { return row == 0; }));
        checkProjection(*t, tracker.projection(), view);
        return tracker.projection().emptyNear;
    };
    auto expected = g3::TerrainDamage::full().tiles;
    expected[0] = ~1u;
    CHECK(update(0, 0) == expected);
    expected[0] = expected[1] = ~3u;
    CHECK(update(511, 511) == expected);
    expected[1] = ~0u;
    expected[0] = ~1u;
    CHECK(update(512, 512) == expected);
    expected[0] = ~0u;
    CHECK(update(256, 320) == expected);
    expected[23] = 0x7fffffffu;
    CHECK(update(257, 321) == expected);
}

static void wrappedPanColumns() {
    // At a seven-pixel offset the right edge samples a 33rd character.
    // Exercise both halves of the mask and both directions across X=512.
    for (unsigned x : {255u, 511u}) {
        auto t = std::make_unique<g3::Terrain>();
        auto &layer = t->layers[0];
        layer.verticalRate = 4096;
        for (auto &rate : layer.rows) {
            rate.horizontalRate = 4096;
        }
        std::fill_n(t->characters + 32768 + 64, 64, 1);
        t->distant[((x + 255) / 8) & 63] = 1;
        FrameChanges tracker(*t);
        auto step = [&](unsigned left, unsigned top) {
            CHECK(tracker.updateScene({left, top}, {}, false));
            return tracker.sceneryDamage().tiles[0];
        };
        step(x, 0);
        CHECK(step(x, 1) == 0x80000000u);
        CHECK(step(x, 0) == 0x80000000u);
        CHECK(step(x + 8, 0) == 0xc0000000u);
        CHECK(step(x, 0) == 0xc0000000u);
    }
}

static void foregroundPanWindow() {
    auto t = std::make_unique<g3::Terrain>();
    t->characters[20 * 64] = 1;
    for (unsigned id = 0; id < 16; ++id) {
        for (unsigned q = 0; q < 4; ++q) {
            t->panels[id][q] = (id >> q & 1) ? 20 : 0;
        }
    }
    for (unsigned r = 0; r < 256; ++r) {
        for (unsigned c = 0; c < 512; ++c) {
            t->cells[r][c] = (r * 7 + c * 3 + (c >> 2)) & 15;
        }
    }
    // Inspect the four corners in map coordinates, independently of
    // window placement. With no background, only old and new ink matter.
    auto ink = [&](unsigned left, unsigned top) {
        g3::TerrainDamage result;
        for (unsigned r = 0; r < 24; ++r) {
            for (unsigned c = 0; c < 32; ++c) {
                for (unsigned y : {top + 8 * r, top + 8 * r + 7}) {
                    for (unsigned x : {left + 8 * c, left + 8 * c + 7}) {
                        auto id = t->cells[(y / 16) & 255][(x / 16) & 511];
                        if (t->panels[id][(y / 8 & 1) * 2 + (x / 8 & 1)]) {
                            result.tiles[r] |= 1u << c;
                        }
                    }
                }
            }
        }
        return result;
    };
    for (unsigned start : {0u, 4032u}) {
        FrameChanges tracker(*t);
        unsigned x = 2 * start, y = start;
        tracker.updateScene({x, y}, {}, false);
        auto old = ink(x, y);
        auto step = [&](int dx, int dy) {
            x += dx;
            y += dy;
            CHECK(tracker.updateScene({x, y}, {}, false));
            auto now = ink(x, y);
            for (unsigned r = 0; r < 24; ++r) {
                CHECK(tracker.emptyForeground().tiles[r] == ~now.tiles[r]);
                CHECK(tracker.sceneryDamage().tiles[r] == (old.tiles[r] | now.tiles[r]));
            }
            old = now;
        };
        // Reach the last in-window column and row, cross each boundary
        // by one pixel and return through the map seams.
        for (unsigned i = 0; i < 31; ++i) {
            step(8, 2);
        }
        step(7, 1);
        step(1, 1);
        step(1, 0);
        step(0, 1);
        for (unsigned i = 0; i < 32; ++i) {
            step(-8, -2);
        }
        step(-1, -1);
    }
}

static void repeatedBackgroundRows() {
    for (unsigned layer : {0u, 1u}) {
        auto t = std::make_unique<g3::Terrain>();
        auto &map = layer ? t->near : t->distant;
        std::fill_n(t->characters + 32768 + 64, 64, 1);
        // The last row continues into row zero with a 16-column period.
        // The next row repeats after 32 columns. The last stripe on the
        // following row is missing, so a vertical pan must check all 64.
        for (unsigned x = 15; x < 64; x += 16) {
            map[63 * 64 + x] = map[x] = 1;
        }
        map[64 + 31] = map[64 + 63] = map[128 + 31] = 1;
        t->layers[layer].verticalRate = 4096;
        for (auto &rate : t->layers[layer].rows) {
            rate.horizontalRate = 4096;
        }
        FrameChanges changes(*t);
        auto step = [&](unsigned x, unsigned y) {
            g3::Camera view{x, y};
            CHECK(changes.updateScene(view, {}, false));
            checkProjection(*t, changes.projection(), view);
        };
        step(256, 504);
        step(257, 504);
        const auto &bits = changes.sceneryDamage().tiles;
        CHECK(bits[0] == 0xc000c000u && bits[1] == 0xc000c000u);
        CHECK(bits[2] == 0xc0000000u && !bits[3]);
        if (layer) {
            CHECK(changes.projection().emptyNear[0] == ~0xc000c000u);
            CHECK(changes.projection().emptyNear[3] == ~0u);
        }
        step(256, 504);
        step(256, 505);
        CHECK(!bits[0] && bits[1] == 0x8000u && bits[2] == 0x80000000u && !bits[3]);
    }
}

static void consecutivePans() {
    auto t = std::make_unique<g3::Terrain>();
    // Put one occupied 8x8 character at x=16 on both layers. The mask
    // shrinks to one bit at alignment and grows on the opposite side.
    t->characters[20 * 64] = 1;
    t->panels[1][0] = 20;
    t->cells[0][1] = 1;
    t->characters[32768 + 64] = 1;
    t->near[2] = 1;
    for (auto &rate : t->layers[1].rows) {
        rate.horizontalRate = 4096;
    }
    FrameChanges changes(*t);
    changes.updateScene({0, 0}, {}, false);
    auto pan = [&](unsigned x, unsigned bits) {
        CHECK(changes.updateScene({x, 0}, {}, false));
        CHECK(changes.emptyForeground().tiles[0] == ~bits);
        CHECK(changes.projection().emptyNear[0] == ~bits);
        CHECK(changes.projection().rows[1][0] == x + 1);
    };
    pan(1, 6);
    pan(7, 6);
    pan(8, 2);
    CHECK(changes.sceneryDamage().tiles[0] == 6);
    pan(9, 3);
    pan(13, 3);
    pan(8, 2);
    CHECK(changes.sceneryDamage().tiles[0] == 3);
    pan(7, 6);
    // Only the foreground moves to x=32. Neither view of the edit
    // may use the previous occupancy, even within the same column.
    t->cells[0][1] = 0;
    t->cells[0][2] = 1;
    CHECK(changes.updateScene({6, 0}, {}, true));
    CHECK(changes.emptyForeground().tiles[0] == ~24u);
    CHECK(changes.projection().emptyNear[0] == ~6u);
    CHECK(changes.updateScene({5, 0}, {}, false));
    CHECK(changes.emptyForeground().tiles[0] == ~24u);
}

static void verticalPanCoverage() {
    auto t = std::make_unique<g3::Terrain>();
    // The foreground cell starts at y=512, exactly where the near map wraps.
    t->characters[20 * 64] = 1;
    t->panels[1][0] = 20;
    t->cells[32][1] = 1;
    t->characters[32768 + 64] = 1;
    t->near[2] = 1;
    auto &layer = t->layers[1];
    layer.verticalRate = 4096;
    for (auto &rate : layer.rows) {
        rate.horizontalRate = 4096;
    }
    // Enter a different rate on the last scanline at y=513.
    layer.rows[191].horizontalRate = 8192;
    for (bool mask : {false, true}) {
        FrameChanges changes(*t, mask);
        changes.updateScene({0, 504}, {}, false);
        auto pan = [&](unsigned x, unsigned y, unsigned upper, unsigned lower) {
            g3::Camera view{x, y};
            CHECK(changes.updateScene(view, {}, false));
            const auto &scroll = changes.projection();
            checkProjection(*t, scroll, view);
            auto expected = g3::TerrainDamage::full();
            expected.tiles[0] = ~upper;
            expected.tiles[1] = ~lower;
            CHECK(changes.emptyForeground().tiles == expected.tiles);
            CHECK(scroll.emptyNear == (mask ? expected.tiles : g3::TerrainDamage{}.tiles));
            CHECK(scroll.rows[1].front() == 1 + x && scroll.rows[1].back() == 1 + x);
        };
        pan(0, 505, 4, 4);
        pan(0, 511, 4, 4);
        pan(1, 512, 6, 0);
        pan(2, 511, 6, 6);
        pan(7, 505, 6, 6);
        pan(8, 504, 0, 2);
        pan(8, 512, 2, 0);
        CHECK(changes.updateScene({8, 513}, {}, false));
        checkProjection(*t, changes.projection(), {8, 513});
        CHECK(!changes.projection().rows[1].back() && !changes.projection().emptyNear.back());
    }

    // Even a short camera step can move the projected layer by over
    // eight texels. Keep the new origin but discard all previous pixels.
    layer.verticalRate = 8192;
    FrameChanges fast(*t);
    fast.updateScene({8, 251}, {}, false);
    CHECK(fast.updateScene({8, 256}, {}, false));
    checkProjection(*t, fast.projection(), {8, 256});
    CHECK(fast.projection().mapOrigin(1) == (g3::TerrainScroll::uniformOrigin | 8u));
    CHECK(fast.sceneryDamage().tiles == g3::TerrainDamage::full().tiles);
}

static void uniformPanOcclusion() {
    auto t = std::make_unique<g3::Terrain>();
    // Every horizontal step changes the striped distant map. The only
    // near cover wraps across the top of the map at half the X rate.
    for (auto &rate : t->layers[0].rows) {
        rate.horizontalRate = 4096;
    }
    t->layers[1].offset = 511;
    for (auto &rate : t->layers[1].rows) {
        rate.horizontalRate = 2048;
    }
    for (unsigned i = 0; i < 64; ++i) {
        t->characters[32768 + 64 + i] = 1 + (i & 1);
        t->characters[32768 + 128 + i] = 3;
    }
    std::fill_n(t->distant, 4096, 1);
    t->near[63 * 64] = t->near[0] = 2;
    for (bool mask : {false, true}) {
        FrameChanges changes(*t, mask);
        auto check = [&](unsigned x, bool covered) {
            g3::Camera camera{x, 0};
            CHECK(changes.updateScene(camera, {}, false));
            checkProjection(*t, changes.projection(), camera);
            auto wanted = g3::TerrainDamage::full();
            if (covered) {
                wanted.tiles[0] &= ~1u;
            }
            CHECK(changes.sceneryDamage().tiles == wanted.tiles);
        };
        check(1023, false);
        check(1024, false); // Near movement puts new pixels over the distant map.
        check(1025, true);  // Only the distant layer moves.
        check(1026, false); // One uncovered column requires the whole tile.
        check(1025, false);
        check(1024, true);
    }
}

static void hiddenPanOffsets() {
    auto t = std::make_unique<g3::Terrain>();
    // The distant layer scrolls only outside the visible lines. A
    // stationary update retires its offsets while the near map hides it.
    for (auto &rate : t->layers[0].rows) {
        rate.horizontalRate = 2048;
    }
    t->layers[0].rows[300].velocity = 4096;
    std::fill_n(t->characters + 32768 + 64, 64, 1);
    std::fill_n(t->near, 4096, 1);
    FrameChanges changes(*t);
    changes.updateScene({2, 0, 0}, {}, false);
    CHECK(changes.projection().rows[0][0] == 2);
    changes.updateScene({2, 0, 1}, {}, false);
    CHECK(!changes.projection().rows[0][0]);
    // Rebuild on a half-pixel pan, then advance to the next texel.
    for (unsigned x : {3, 4, 5, 6}) {
        g3::Camera view{x, 0, x};
        CHECK(changes.updateScene(view, {}, false));
        CHECK(changes.projection().rows[0][0] == x / 2 + 1);
        checkProjection(*t, changes.projection(), view);
    }
}

static void nearFootprints() {
    auto room = ProjectionFixture::makeRoom();
    auto &t = room->terrain;
    FrameChanges masked(t), direct(t, false);
    // Sweep every starting column, including the last nonwrapping
    // 32-column view and the first one that needs the opposite edge.
    for (unsigned top = 504; top < 512; ++top) {
        for (unsigned left = 0; left < 512; ++left) {
            for (auto *changes : {&masked, &direct}) {
                changes->updateScene({2 * left, top}, {}, false);
                CHECK(changes->updateScene({2 * left + 1, top}, {}, false));
            }
            CHECK(masked.sceneryDamage().tiles == direct.sceneryDamage().tiles);
            for (unsigned row = 0; row < 24; ++row) {
                CHECK(!direct.projection().emptyNear[row]);
                for (unsigned col = 0; col < 32; ++col) {
                    // The four corners visit every character touched by
                    // an 8x8 tile, including across either map seam.
                    bool blank = true, opaque = true;
                    for (unsigned y : {0u, 7u}) {
                        for (unsigned x : {0u, 7u}) {
                            auto i = ((left + col * 8 + x) & 511) / 8;
                            auto j = ((top + row * 8 + y) & 511) / 8;
                            auto tile = t.near[j * 64 + i];
                            blank &= tile == 0;
                            opaque &= tile == 2;
                        }
                    }
                    auto bit = 1u << col;
                    CHECK(bool(masked.projection().emptyNear[row] & bit) == blank);
                    CHECK(bool(masked.sceneryDamage().tiles[row] & bit) == !opaque);
                }
            }
        }
    }
}

static void scrollOffsets() {
    auto t = std::make_unique<g3::Terrain>();
    auto &distant = t->layers[0];
    distant.offset = 511;
    distant.verticalRate = 4096;
    for (auto &rate : distant.rows) {
        rate.horizontalRate = 4096;
    }
    // The delayed velocity change splits the second tile row on line 11.
    auto &near = t->layers[1];
    for (unsigned y = 0; y < 512; ++y) {
        near.rows[y] = {0, y < 10 ? 4096 : -4096};
    }
    FrameChanges tracker(*t);
    auto update = [&](g3::Camera camera) -> const g3::TerrainScroll & {
        tracker.updateScene(camera, {}, false);
        checkProjection(*t, tracker.projection(), camera);
        return tracker.projection();
    };
    const auto &entry = update({510, 0, 0});
    CHECK(entry.rows[0].front() == 511 && entry.rows[0].back() == 511 && !entry.rows[1][0]);
    const auto &pan = update({511, 0, 1});
    CHECK(pan.rows[0].front() == 512 && pan.rows[0].back() == 512);
    CHECK(pan.rows[1][0] == 0 && pan.rows[1][1] == 0 && pan.rows[1][2] == 511);
    CHECK(update({512, 1, 2}).rows[0][0] == 1);
    // A stationary camera retains static projections while the near
    // layer advances, even across a wrapping 32-bit animation clock.
    CHECK(update({512, 1, ~0u}).rows[1][2] == 1);
    CHECK(update({512, 1, 0}).rows[1][2] == 512);
    CHECK(update({700, 1, 1}).rows[0].front() == 189);
    CHECK(update({701, 1, 2}).rows[0][0] != 0);
    CHECK(update({702, 1, 3, 1}).rows[0].back() == 191);
}

static void cachedScrollBands() {
    auto t = std::make_unique<g3::Terrain>();
    auto &near = t->layers[1];
    near.verticalRate = 4096;
    for (unsigned y = 0; y < 10; ++y) {
        near.rows[y].velocity = 2048;
    }
    // Only the top-left texel has ink. On odd frames line zero
    // samples a different column from the next seven scanlines.
    t->near[0] = 1;
    t->characters[32768 + 64] = 1;
    for (bool mask : {false, true}) {
        FrameChanges tracker(*t, mask);
        auto update = [&](g3::Camera camera, bool dirty = false) {
            tracker.update(camera, {}, dirty);
            checkProjection(*t, tracker.projection(), camera);
            return tracker.projection().rows[1];
        };
        update({0, 0, 0});
        CHECK(!update({1, 0, 1})[0]);
        // Both delayed offsets equal one. The old leading line still
        // needs a redraw, and the new first row is now uniform.
        CHECK(update({2, 0, 2})[0] == 2);
        CHECK(tracker.sceneryDamage().tiles[0] == 1);
        CHECK(tracker.projection().emptyNear[0] == (mask ? ~1u : 0u));
        CHECK(!update({2, 0, 3})[0]);
        CHECK(!tracker.projection().emptyNear[0]);
        CHECK(update({2, 0, 4})[0] == 3);

        // Moving down shifts the rate boundary from line 11 to 8.
        // The vertical comparison splits row one at the old boundary.
        // A stationary tick cannot fill in the missing static rows.
        CHECK(!update({2, 3, 5})[1]);
        CHECK(!update({2, 3, 6})[1]);
        CHECK(update({3, 3, 7})[1] == 1);
        CHECK(tracker.projection().emptyNear[1] == (mask ? ~0u : 0u));
        CHECK(update({4, 3, 8})[1] == 1);
        CHECK(!update({4, 3, 9}, true)[1]);
        CHECK(update({5, 3, 10})[1] == 1);
    }
}

static void fractionalScroll() {
    auto t = std::make_unique<g3::Terrain>();
    auto &far = t->layers[0];
    far.offset = 511;
    far.verticalRate = 2048;
    for (auto &rate : far.rows) {
        rate = {4096, 0};
    }
    auto &near = t->layers[1];
    near.verticalRate = 4096;
    for (unsigned y = 0; y < 512; ++y) {
        near.rows[y] = {0, y < 7 ? 2048 : -2048};
    }
    FrameChanges tracker(*t);
    auto update = [&](g3::Camera camera, bool dirty = false) -> const g3::TerrainScroll & {
        tracker.update(camera, {}, dirty);
        checkProjection(*t, tracker.projection(), camera);
        return tracker.projection();
    };
    // The first eight lines use rate entries 0 to 6. The half-texel
    // step changes the integer coordinate only on alternate ticks.
    CHECK(update({31, 0, 1}).rows[0][0] == 32);
    CHECK(update({32, 0, 2}).rows[1][0] == 2);
    CHECK(!update({32, 0, 3}).rows[1][0]);
    CHECK(update({32, 0, 4}).rows[1][0] == 3);
    // Only the near layer moved. Its first tile now straddles a rate
    // change. The far layer remains at the last line before the seam.
    const auto &pan = update({32, 1, 5});
    CHECK(!pan.rows[1][0] && pan.top[0] == 511 && pan.rows[0][23] == 33);
    CHECK(update({32, 2, 6}).top[0] == 0);
    CHECK(update({40, 3, 7}, true).rows[0][4] == 41);
    g3::Camera iris{41, 4, 8};
    iris.setIris(8);
    CHECK(update(iris).rows[0][0] == 42);
    CHECK(update({42, 5, 9}).rows[0][0] == 43);
}

static void retainedBackdrop(bool cliffs = false) {
    auto t = std::make_unique<g3::Terrain>();
    for (unsigned i = 1; i < 16; ++i) {
        for (unsigned j = 0; j < 64; ++j) {
            // Mixed opaque and transparent strips, some with a single
            // high-index pixel at one edge.
            auto &index = t->characters[32768 + i * 64 + j];
            index = i % 3 ? 1 + j / 8 : 0;
            if (j == i * 23 % 64) {
                index = 255;
            }
        }
    }
    for (unsigned i = 0; i < 2; ++i) {
        auto &layer = t->layers[i];
        layer.offset = 511 - 5 * i;
        layer.left = 13;
        layer.bottomCameraY = 517;
        layer.verticalRate = i ? 2048 : 4096;
        for (unsigned j = 0; j < 512; ++j) {
            int band = (j / 39 + 2 * i) % 5;
            layer.rows[j] = {(2 - band) * 2048, band == 4 ? -9 * 4096 : (band - 1) * 1024};
        }
        for (unsigned j = 0; j < 4096; ++j) {
            unsigned id = (j * 17 + j / 64 + i * 3) % 41;
            auto &tile = i ? t->near[j] : t->distant[j];
            tile = (id < 16 ? id : 0) | (((j / 9) % 64) << 10);
        }
    }
    if (cliffs) {
        auto &layer = t->layers[1];
        layer.offset = repeatUpperPage + 288;
        layer.verticalRate = 1024;
        layer.bottomCameraY = 1840;
        for (unsigned y = 0; y < 512; ++y) {
            layer.rows[y] = {1024, y <= 328 ? 1024 : 0};
        }
    }
    FrameChanges changes(*t);
    unsigned reused = 0;
    for (unsigned n = 0; n < 128; ++n) {
        g3::Camera a{(n * 83 + 508) & 1023, (n * 179 + 513) & 1023, n * 11};
        // Exercise both directions at the BG3 page seam, stationary
        // HBlank motion and the bottom half with its ordinary rates.
        if (cliffs) {
            a.y = n < 32 ? 680 + n % 16 : n < 96 ? 272 + n * 4 : 1460 + (n - 96) * 10;
        }
        g3::Camera b{a.x + n % 9, a.y + (n / 9) % 9, a.frame + 1};
        if (n & 1) {
            std::swap(a, b);
        }
        changes.updateScene(a, {}, false);
        checkProjection(*t, changes.projection(), a);
        changes.updateScene(b, {}, false);
        checkProjection(*t, changes.projection(), b);
        for (unsigned y = 0; y < 192; ++y) {
            auto dirty = changes.sceneryDamage().tiles[y / 8];
            for (unsigned x = 0; x < 256; ++x) {
                if (y >= changes.sceneryRows() || !(dirty & (1u << (x / 8)))) {
                    CHECK(backdrop(*t, a, x, y) == backdrop(*t, b, x, y));
                    ++reused;
                }
            }
        }
    }
    CHECK(reused > 100000);
}

static void stationaryParallax() {
    auto t = std::make_unique<g3::Terrain>();
    // The camera stays still while a patterned tile approaches from
    // the right. Animated panel zero prevents foreground pan reuse.
    t->panels[0][0] = 14;
    t->characters[32768 + 64] = 3;
    t->distant[35] = 1;
    t->layers[0].rows[0].velocity = 4096;
    FrameChanges still(*t);
    CHECK(still.updateScene({}, {}, false));
    for (unsigned tick = 1; tick < 24; ++tick) {
        CHECK(!still.updateScene({0, 0, tick}, {}, false));
        CHECK(!still.sceneryRows() && still.sceneryDamage().tiles == g3::TerrainDamage{}.tiles);
    }
    // The delayed scroll reaches the new tile on LCD line one first.
    CHECK(still.updateScene({0, 0, 24}, {}, false));
    g3::TerrainDamage wanted;
    wanted.tiles[0] = 1u << 31;
    CHECK(still.sceneryRows() == 2 && still.sceneryDamage().tiles == wanted.tiles);
    CHECK(still.updateScene({0, 0, 40}, {}, false));
    wanted.tiles[0] = ~0u;
    CHECK(still.sceneryDamage().tiles == wanted.tiles);

    // Two moving layers, opposite directions, wrapped Y, and a half
    // pixel carry. Only the two bands intersecting ink require work.
    t->distant[35] = 0;
    t->distant[0] = t->near[64] = 1;
    t->layers[0].rows[0] = {};
    t->layers[0].offset = 511;
    t->layers[0].rows[511].velocity = 2048;
    t->layers[1].rows[14].velocity = -4096;
    FrameChanges wrap(*t);
    CHECK(wrap.updateScene({}, {}, false));
    CHECK(wrap.updateScene({0, 0, 1}, {}, false));
    wanted.tiles[0] = wanted.tiles[1] = 1;
    CHECK(wrap.sceneryRows() == 16 && wrap.sceneryDamage().tiles == wanted.tiles);
    // Moving ink to the other edge of the same tile now exposes it in
    // the next output column as well.
    t->characters[32768 + 64 + 6] = 3;
    FrameChanges edge(*t);
    edge.updateScene({}, {}, false);
    CHECK(edge.updateScene({0, 0, 1}, {}, false));
    wanted.tiles[1] = 3;
    CHECK(edge.sceneryDamage().tiles == wanted.tiles);

    // Only line zero scrolls on the first step. Its source row ends
    // immediately above the ink, which moves one tick later.
    t->layers[0].rows[511] = {};
    t->layers[1].offset = 7;
    for (auto &rate : t->layers[1].rows) {
        rate.velocity = 2048;
    }
    FrameChanges split(*t);
    split.updateScene({0, 0, 1}, {}, false);
    CHECK(!split.updateScene({0, 0, 2}, {}, false));
    CHECK(split.sceneryRows() == 0);
    CHECK(split.updateScene({0, 0, 3}, {}, false));
    CHECK(split.sceneryDamage().tiles[0] == 1);
}

static void coveredScroll() {
    auto room = ProjectionFixture::makeDriftRoom();
    auto &t = room->terrain;
    for (bool mask : {false, true}) {
        FrameChanges changes(t, mask);
        auto check = [&](g3::Camera view, unsigned columns) {
            CHECK(changes.updateScene(view, {}, false) == bool(columns));
            CHECK(changes.sceneryRows() == (columns ? 192u : 0u));
            for (auto bits : changes.sceneryDamage().tiles) {
                CHECK(bits == columns);
            }
            checkProjection(t, changes.projection(), view);
        };
        check({}, ~0u);
        check({0, 0, 1}, 0);
        check({0, 0, 2}, 0);
        // A one-pixel pan reveals the right edge after two retained
        // frames. Both the wall and the animated layer must be current.
        check({1, 0, 3}, 1u << 31);
        check({1, 0, 4}, 1u << 31);
        check({1, 0, 5}, 1u << 31);
        check({0, 0, 6}, 1u << 31);
        check({0, 0, 7}, 0);
        check({64, 0, 8}, ~0u);
        check({64, 0, 9}, 0xff000000u);
        check({64, 0, ~0u}, 0xff000000u);
        check({64, 0, 0}, 0xff000000u);
    }

    // The lower 23 rows are hidden. Drop those rows, keeping the top
    // tile row where the first two lines can still change.
    std::fill_n(t.near, 32, 0);
    for (unsigned j = 1; j < 7; ++j) {
        t.layers[0].rows[j] = {};
    }
    FrameChanges band(t);
    CHECK(band.updateScene({}, {}, false));
    CHECK(band.updateScene({0, 0, 1}, {}, false));
    CHECK(band.sceneryDamage().tiles[0] == ~0u);
    CHECK(band.sceneryRows() == 8);
    // When the final moving band itself remains visible, its original
    // scanline bound survives the masking step.
    for (unsigned j = 7; j < 512; ++j) {
        t.layers[0].rows[j] = {};
    }
    FrameChanges partial(t);
    CHECK(partial.updateScene({}, {}, false));
    CHECK(partial.updateScene({0, 0, 1}, {}, false));
    CHECK(partial.sceneryRows() == 2);

    // A half-texel near scroll alternates between sharing the first
    // line's phase and sampling a different column after HBlank.
    std::fill_n(t.near, 32, 2);
    for (auto &rate : t.layers[0].rows) {
        rate = {0, 4096};
    }
    for (auto &rate : t.layers[1].rows) {
        rate = {0, 2048};
    }
    FrameChanges moving(t);
    CHECK(moving.updateScene({}, {}, false));
    for (unsigned tick = 1; tick < 40; ++tick) {
        CHECK(moving.updateScene({0, 0, tick}, {}, false));
        // Truncate to whole pixels before rounding up to tiles. At
        // tick 16 the delayed shift is 8.5 pixels, still one column.
        unsigned pixels = (tick + 1) / 2;
        unsigned columns = (pixels + 7) / 8;
        unsigned edge = ~0u << (32 - columns);
        CHECK(moving.sceneryDamage().tiles[0] == ((tick & 1) ? ~0u : edge));
        CHECK(moving.sceneryDamage().tiles[1] == edge);
        checkProjection(t, moving.projection(), {0, 0, tick});
    }
}

static void wipeDamage() {
    // Reference the terrain shader per pixel. Include abrupt seeks in
    // both directions as well as the cached eight-pixel advances.
    auto terrain = std::make_unique<g3::Terrain>();
    auto sample = [](const g3::Terrain &t, unsigned phase, bool bottom, int x, int y) -> int {
        if (!phase) {
            return 255;
        }
        int dy = (bottom ? 191 - y : y) - 8 * int(phase) + (bottom ? 38 : 37);
        if (dy < 0 || dy >= 31) {
            return dy < 0 ? 0 : 255;
        }
        int u = ((x * 4 + (x >= 128)) / 9 + 7) % 32;
        return t.wipe[(dy * 9 + 239) / 16][u < 16 ? u : 31 - u];
    };
    std::optional<FrameChanges> changes;
    auto check = [&](const g3::Terrain &t, bool bottom) {
        FrameChanges::enter(changes, t);
        g3::Camera view{};
        view.setWipe(bottom, 0);
        CHECK(changes->updateScene(view, {}, false));
        auto step = [&](unsigned phase) {
            unsigned before = view.wipePhase();
            view.setWipe(bottom, phase);
            changes->updateScene(view, {}, false);
            const auto &actual = changes->sceneryDamage().tiles;
            g3::TerrainDamage expected;
            for (int y = 0; y < 192; ++y) {
                for (int x = 0; x < 256; ++x) {
                    if (sample(t, before, bottom, x, y) != sample(t, phase, bottom, x, y)) {
                        expected.tiles[y / 8] |= 1u << (x / 8);
                    }
                }
                CHECK(!(expected.tiles[y / 8] & ~actual[y / 8]));
            }
            if (before && phase && (before + 1 == phase || phase + 1 == before)) {
                CHECK(actual == expected.tiles);
            }
        };
        for (unsigned i = 1; i <= g3::Camera::blackPhase; ++i) {
            step(i);
        }
        for (unsigned i = g3::Camera::blackPhase; i; --i) {
            step(i - 1);
        }
        step(12);
        step(27);
        step(4);
    };
    for (unsigned y = 0; y < 32; ++y) {
        for (unsigned x = 0; x < 16; ++x) {
            terrain->wipe[y][x] = x < 6 ? 0 : x < 12 ? 255 : (x * 5 + y * 3) % 256;
        }
    }
    check(*terrain, false);
    auto other = std::make_unique<g3::Terrain>(*terrain);
    check(*other, true);
    std::memset(other->wipe, 255, sizeof(other->wipe));
    check(*other, false);
    check(*terrain, true);
}

static void irisDamage() {
    auto terrain = std::make_unique<g3::Terrain>();
    // Test a lopsided aperture with translucent edges and a hole in
    // the center. Every changed sample must have its tile dispatched.
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 128; ++x) {
            int r = (x - 60) * (x - 60) + (y - 69) * (y - 69);
            terrain->iris[y][x] = r < 46 * 46 ? 255 : r < 52 * 52 ? 87 : 0;
        }
    }
    terrain->iris[65][62] = 0;
    terrain->iris[0][127] = 1;
    FrameChanges changes(*terrain);
    auto sample = [&](g3::Camera view, int x, int y) -> int {
        if (!view.wipePhase()) {
            return 255;
        }
        if (!view.irisRadius()) {
            return 0;
        }
        float scale = 64.f / view.irisRadius();
        float u = (x - 127.5f) * scale + 64, v = (y - 95.5f) * scale + 64;
        if (u < 0 || u >= 128 || v < 0 || v >= 128) {
            return 0;
        }
        return terrain->iris[int(v)][int(u)];
    };
    g3::Camera before{};
    before.setIris(0);
    CHECK(changes.updateScene(before, {}, false));
    auto step = [&](unsigned phase) {
        g3::Camera after{};
        after.setIris(phase);
        CHECK(changes.updateScene(after, {}, false));
        const auto &rows = changes.sceneryDamage().tiles;
        for (int y = 0; y < 192; ++y) {
            for (int x = 0; x < 256; ++x) {
                if (!(rows[y / 8] & (1u << (x / 8)))) {
                    CHECK(sample(before, x, y) == sample(after, x, y));
                }
            }
        }
        if (phase == 16) {
            CHECK(!(rows[12] & (1u << 20))); // open on both frames
            CHECK(!(rows[2] & (1u << 7)));   // black on both frames
        }
        before = after;
    };
    for (unsigned p = 1; p <= 29; ++p) {
        step(p);
    }
    for (unsigned p = 29; p; --p) {
        step(p - 1);
    }
    step(18);
    step(3);
    step(29);
    step(28);

    // Warm the transition, then switch rooms. Reversing a phase pair
    // must touch exactly the same tiles. A different mask, including
    // one loaded into the same room object, must discard those results.
    std::optional<FrameChanges> active;
    auto transition = [&](const g3::Terrain &room, unsigned from, unsigned to) {
        FrameChanges::enter(active, room);
        g3::Camera camera{};
        camera.setIris(from);
        CHECK(active->updateScene(camera, {}, false));
        camera.setIris(to);
        CHECK(active->updateScene(camera, {}, false));
        return active->sceneryDamage().tiles;
    };
    auto expected = transition(*terrain, 15, 16);
    CHECK(g3::TerrainDamage::countTiles(expected) > 0);
    auto second = std::make_unique<g3::Terrain>(*terrain);
    CHECK(transition(*second, 16, 15) == expected);
    std::memset(second->iris, 0, sizeof(second->iris));
    CHECK(g3::TerrainDamage::countTiles(transition(*second, 15, 16)) == 0);
    CHECK(transition(*terrain, 16, 15) == expected);

    // One continuous band covers the entire texture. At phase 28 its
    // 24x24 projection straddles four tile rows and four tile columns.
    std::memset(second->iris, 255, sizeof(second->iris));
    g3::TerrainDamage center;
    center.add(116, 84, 140, 108);
    CHECK(transition(*second, 28, 29) == center.tiles);
    // Reload in place with the maximum 128 bands. The final line must
    // survive both row compression and projection to the bottom edge.
    for (unsigned y = 0; y < 128; ++y) {
        std::memset(second->iris[y], y % 2 ? 255 : 0, 128);
    }
    CHECK(transition(*second, 29, 28) == center.tiles);
    std::memset(second->iris, 0, sizeof(second->iris));
    second->iris[127][64] = 255;
    g3::TerrainDamage lastLine;
    lastLine.add(128, 191, 129, 192);
    CHECK(transition(*second, 14, 15) == lastLine.tiles);

    // A cache hit can move the camera to a phase other than the last
    // projected endpoint. The next miss must start from the new phase.
    auto uncached = transition(*terrain, 14, 13);
    auto forward = transition(*terrain, 14, 15);
    g3::Camera view{};
    view.setIris(14);
    CHECK(active->updateScene(view, {}, false));
    CHECK(active->sceneryDamage().tiles == forward);
    view.setIris(13);
    CHECK(active->updateScene(view, {}, false));
    CHECK(active->sceneryDamage().tiles == uncached);
}

// A one-pixel pan seeds the foreground window. Compare the first
// stationary animation at every alignment against a fresh cell scan.
static void stationaryAfterPan() {
    auto t = std::make_unique<g3::Terrain>();
    t->panels[1][0] = 14; // coin
    t->panels[1][1] = 6;  // brick
    t->panels[1][2] = 2;  // question
    t->panels[1][3] = 16;
    for (unsigned y : {255u, 0u, 10u, 11u}) {
        for (unsigned x : {495u, 496u, 497u, 511u, 0u, 1u, 15u}) {
            t->cells[y][x] = 1;
        }
    }
    FrameChanges moving(*t), scan(*t);
    auto compare = [&](g3::Camera view) {
        scan.updateScene(view, {}, true);
        for (unsigned option : {2u, 10u, 42u}) {
            view.options = option;
            bool changed = moving.updateScene(view, {}, false);
            CHECK(scan.updateScene(view, {}, false) == changed);
            CHECK(scan.sceneryRows() == moving.sceneryRows());
            CHECK(scan.sceneryDamage().tiles == moving.sceneryDamage().tiles);
        }
    };
    // Start near both map seams and reach the last cell of a window.
    for (unsigned x : {495u, 496u, 511u}) {
        for (unsigned offset = 0; offset < 16; ++offset) {
            g3::Camera view{x * 16 + offset, 255 * 16 + offset, 12, 0};
            moving.updateScene({view.x - 1, view.y - 1, 12, 0}, {}, true);
            moving.updateScene(view, {}, false);
            compare(view);
        }
    }
    // Change one former blank and one former animated cell under the camera.
    t->cells[0][0] = 0;
    t->cells[0][3] = 1;
    g3::Camera view{511 * 16 + 15, 255 * 16 + 15, 12, 0};
    moving.updateScene(view, {}, true);
    compare(view);
    --view.x;
    moving.updateScene(view, {}, false);
    compare(view);
    view.x = 224;
    moving.updateScene(view, {}, false);
    compare(view);
}

static void animationEdges() {
    auto t = std::make_unique<g3::Terrain>();
    // Exercise both axes at the wrap, including the partial 17th
    // column. A zero panel index can also select an animated tile.
    for (unsigned animated : {0u, 1u}) {
        t->panels[0][0] = t->panels[1][0] = 0;
        t->panels[animated][0] = 14;
        t->cells[255][511] = t->cells[0][0] = t->cells[10][7] = 1;
        FrameChanges changes(*t);
        for (unsigned col : {0u, 496u, 497u, 511u}) {
            for (unsigned offset = 0; offset < 16; ++offset) {
                g3::Camera view{col * 16 + offset, 255 * 16 + offset};
                changes.updateScene(view, {}, true);
                view.options = 2;
                changes.updateScene(view, {}, false);
                g3::TerrainDamage expected;
                for (int y = -int(offset); y < 192; y += 16) {
                    for (int x = -int(offset); x < 256; x += 16) {
                        if (t->cells[((view.y + y) >> 4) & 255][((view.x + x) >> 4) & 511] == animated) {
                            expected.add(x, y, x + 8, y + 8);
                        }
                    }
                }
                CHECK(changes.sceneryDamage().tiles == expected.tiles);
            }
        }
    }
}

static void counterDamage() {
    auto terrain = std::make_unique<g3::Terrain>();
    auto &columns = terrain->counters.columns;
    columns[0] = 0x80a0; // fixed icon
    columns[8] = 0x8010;
    for (unsigned i = 0; i < 8; ++i) {
        columns[20 + i] = 0x8300 | i; // coin units straddle two tiles
    }
    columns[232] = 0x8040;
    columns[240] = 0x8030;
    columns[255] = 0x8027;
    FrameChanges changes(*terrain);
    CHECK(changes.updateScene({}, {}, false));
    auto expect = [&](g3::Camera camera, std::uint32_t mask) {
        CHECK(changes.updateScene(camera, {}, false) == bool(mask));
        CHECK(changes.sceneryRows() == (mask ? 16u : 0u));
        const auto &rows = changes.sceneryDamage().tiles;
        CHECK(rows[0] == mask && rows[1] == mask);
        CHECK(std::all_of(rows.begin() + 2, rows.end(), [](auto value) { return !value; }));
    };
    g3::Camera hud{};
    hud.setCounters(8, 101);
    expect(hud, 0xe000000fu); // includes the icon
    expect(hud, 0);
    hud.setCounters(9, 101);
    expect(hud, 0xc);
    hud.setCounters(9, 100);
    expect(hud, 0x80000000u);
    hud.setCounters(10, 99);
    expect(hud, 0xe000000eu);
    expect({}, 0xe000000fu);

    // An absent digit cannot change a pixel. A simultaneous scroll
    // still needs its own tiles, including in the HUD band.
    columns[255] = 0;
    terrain->distant[5] = 1;
    terrain->characters[32768 + 64] = 3;
    terrain->layers[0].rows[0].velocity = 4096;
    FrameChanges partial(*terrain);
    CHECK(partial.updateScene(hud, {}, false));
    hud.setCounters(10, 98);
    CHECK(!partial.updateScene(hud, {}, false));
    hud.setCounters(11, 98);
    ++hud.frame;
    CHECK(partial.updateScene(hud, {}, false));
    CHECK(partial.sceneryDamage().tiles[0] == 0x3c && partial.sceneryDamage().tiles[1] == 0xc);
}

static void counters() {
    g3::Camera view{0, 0, 0, 127};
    view.setCounters(78, 901);
    CHECK(view.options == 0x8901787fu);
    view.setCounters(0, 9);
    CHECK(view.options == 0x8009007fu);
    auto checkDigits = [&](unsigned coins, unsigned seconds) {
        view.options = 0xffffffffu;
        view.setCounters(coins, seconds);
        // Reference the shader's five decimal nibbles independently of
        // the lookup table. Preserve layer flags and remove both wipes.
        unsigned expected = 0xc00000ffu;
        for (unsigned i = 0; i < 5; ++i) {
            auto &value = i < 2 ? coins : seconds;
            expected |= (value % 10) << (8 + 4 * i);
            value /= 10;
        }
        CHECK(view.options == expected);
    };
    for (unsigned seconds = 0; seconds < 1000; ++seconds) {
        for (unsigned coins = 0; coins < 100; ++coins) {
            checkDigits(coins, seconds);
        }
    }
    checkDigits(100, 1000);
    checkDigits(~0u, ~0u);

    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->startTime = 2;
    room->terrain.flags[1] = 0x10000;
    room->terrain.flags[2] = 0x20000;
    room->terrain.cells[10][2] = 1;
    room->terrain.cells[9][2] = 2;
    Stage stage(*room);
    stage.coins = 99;
    stage.step({});
    CHECK(!stage.coins && stage.extraLives == 1 && !room->terrain.cells[9][2]);
    for (int i = 1; i < 44; ++i) {
        stage.step({});
    }
    CHECK(stage.seconds() == 2);
    stage.coins = 13;
    stage.transform = 50;
    stage.step({});
    CHECK(stage.seconds() == 1 && stage.transform == 49 && stage.ticks == 44);
    for (int i = 45; i < 89; ++i) {
        stage.step({});
    }
    CHECK(!stage.dying() && stage.seconds() == 1);
    stage.step({});
    CHECK(stage.dying() && !stage.transform && !stage.seconds() && stage.deaths == 1);
    for (int i = 0; i < 200 && stage.dying(); ++i) {
        stage.step({});
    }
    CHECK(!stage.dying() && stage.seconds() == 2 && stage.deaths == 1 && !stage.ticks);
    CHECK(room->terrain.cells[9][2] == 2 && stage.coins == 13 && stage.extraLives == 1);
    room->startTime = 0;
    stage.restart();
    CHECK(!stage.coins && !stage.extraLives);
    for (int i = 0; i < 200; ++i) {
        stage.step({});
    }
    CHECK(!stage.seconds() && !stage.dying() && stage.deaths == 1);
}

static void floorProbes() {
    constexpr int unit = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 128;
    room->spawnY = 128;
    auto &t = room->terrain;
    // Cover every step across a seam including the last subpixel, with
    // support only under the left foot, the centre or the right foot.
    for (unsigned flags : {0x10000u, 0x80000000u}) {
        t.flags[1] = flags;
        for (int column : {7, 8, 9}) {
            t.cells[10][column] = 1;
            for (int pixel = 128; pixel < 144; ++pixel) {
                for (int fraction : {0, unit - 1}) {
                    Stage stage(*room);
                    int x = pixel * unit + fraction;
                    stage.player = {x, 160 * unit, 0, unit};
                    stage.step({});
                    bool left = (x - 5 * unit) >> 16 == column;
                    bool right = (x + 4 * unit) >> 16 == column;
                    CHECK(stage.player.grounded == (left || right));
                    CHECK((stage.player.y == 160 * unit) == stage.player.grounded);
                }
            }
            t.cells[10][column] = 0;
        }
    }
}

static void pickupAreas() {
    auto room = std::make_unique<Course>();
    auto &areas = room->pickups;
    CHECK(areas.possible(12, 12));
    room->terrain.flags[1] = 0x20004;
    for (int x : {0, 7, 8, 9, 511}) {
        for (int y : {0, 1, 2, 3, 4, 255}) {
            areas.beginDecode();
            room->storeTile(x, y, 0x600);
            CHECK(!areas.possible(x, y));
            room->storeTile(x, y, 1);
            for (int footX = x - 1; footX <= x + 1; ++footX) {
                for (int footY = y; footY <= y + 3; ++footY) {
                    CHECK(areas.possible(footX, footY));
                }
            }
            CHECK(!areas.possible(x + 16, y));
            CHECK(!areas.possible(x, y - 1));
            CHECK(!areas.possible(x, y + 4));
            room->storeTile(x, y, 0);
        }
    }
    // Sprite coins share the tile filter. A newly added outline
    // schedules its conversion even if the player never changes cells.
    areas.beginDecode();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->terrain.flags[2] = 0x10000;
    room->terrain.flags[0x22] = 0x20000;
    room->storeTile(2, 10, 2);
    room->placeCoin(2, 9, 0);
    room->placeCoin(2, 9, 64, true);
    Stage stage(*room);
    stage.step({});
    CHECK(stage.coins == 1 && stage.placedCoinMask == 1 && areas.possible(2, 10));
    Stage farSide(*room);
    farSide.net.behind = true;
    farSide.step({});
    CHECK(farSide.coins == 1 && farSide.placedCoinMask.count() == 1 && farSide.placedCoinMask[64]);
    room->placedCoins.clear();
    areas.beginDecode();
    room->storeTile(2, 9, 0x20);
    CHECK(areas.possible(2, 10));
    for (int i = 0; i < 30; ++i) {
        stage.step({});
    }
    CHECK(stage.coins == 1 && room->terrain.cells[9][2] == 0x20);
    stage.step({});
    CHECK(stage.coins == 2 && !room->terrain.cells[9][2]);
    stage.restart();
    CHECK(room->terrain.cells[9][2] == 0x20 && areas.possible(2, 10));
}

static void coinContacts() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 143;
    auto &t = room->terrain;
    t.flags[1] = 0x20000;
    t.cells[9][1] = t.cells[9][3] = 1;
    Stage stage(*room);
    stage.step({});
    CHECK(stage.coins == 2 && !t.cells[9][1] && !t.cells[9][3]);
    stage.restart();
    t.cells[9][1] = t.cells[9][3] = 0;
    // At exactly 160 pixels the feet can collect on the next row.
    stage.player.y = 160 * Body::unit;
    t.cells[10][2] = 1;
    stage.step({});
    CHECK(stage.coins == 1 && !t.cells[10][2]);
}

static void coinProbeOrder() {
    constexpr int unit = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 8192;
    room->height = 4096;
    room->spawnX = room->spawnY = 128;
    room->terrain.flags[1] = 0x20000;
    for (auto &row : room->terrain.cells) {
        std::ranges::fill(row, 1);
    }
    Stage stage(*room);
    auto check = [&](Form form, int x, int y) {
        stage.restart();
        if (form != Form::Small) {
            // Collect a power-up away from the cells under test. The next
            // tick applies the requested form before input resumes.
            stage.player = {512 * unit, 512 * unit};
            stage.items.push_back({stage.player, form == Form::Super ? Reward::Mushroom : Reward::Flower, 0});
            stage.step({});
            stage.step({});
            CHECK(stage.form == form);
            stage.transform = 0;
        }
        stage.coins = 99;
        stage.player = {x, y};
        stage.dirty.clear();
        stage.step({});
        // Sample all eight original positions independently. A tile
        // touched again has already been collected by the first probe.
        std::vector<Course::Spawn> expected;
        auto probe = [&](int dx, int dy) {
            int column = (stage.player.x + dx * unit) >> 16;
            int row = (stage.player.y - dy * unit) >> 16;
            if (unsigned(column) < 512 && unsigned(row) < 256 &&
                std::ranges::none_of(expected, [&](auto p) { return p.x == column && p.y == row; })) {
                expected.push_back({column, row});
            }
        };
        probe(-5, 0);
        probe(4, 0);
        probe(-2, form == Form::Small ? 16 : 27);
        probe(1, form == Form::Small ? 16 : 27);
        for (int dx : {8, -9}) {
            probe(dx, 4);
            probe(dx, form == Form::Small ? 11 : 19);
        }
        CHECK(stage.dirty.size() == expected.size());
        CHECK(stage.coins == (99 + expected.size()) % 100 && stage.extraLives == unsigned(!expected.empty()));
        for (size_t i = 0; i < expected.size(); ++i) {
            auto cell = expected[i];
            CHECK(stage.dirty[i].x == cell.x && stage.dirty[i].y == cell.y);
            CHECK(!room->terrain.cells[cell.y][cell.x]);
        }
    };
    for (auto form : {Form::Small, Form::Super, Form::Fire}) {
        for (int fraction : {0, unit - 1}) {
            std::array<bool, 256> covered{};
            for (int i = 0; i < 256; ++i) {
                check(form, (128 + i % 16) * unit + fraction, (128 + i / 16) * unit + fraction);
                covered[(stage.player.row() & 15) * 16 + (stage.player.column() & 15)] = true;
            }
            CHECK(std::ranges::all_of(covered, [](bool hit) { return hit; }));
        }
        check(form, 7 * unit, 0);
        check(form, 8185 * unit - 1, 4096 * unit);
    }
}

static void goals() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->goal = Course::Goal{112, 144, false};
    room->startTime = 7;
    room->terrain.flags[1] = 0x10000;
    for (int x = 0; x < 32; ++x) {
        room->terrain.cells[10][x] = 1;
    }
    Stage stage(*room);
    constexpr unsigned points[] = {8000, 4000, 2000, 1000, 800, 400, 200, 100};
    for (unsigned i = 0; i < std::size(points); ++i) {
        stage.restart();
        CHECK(!stage.cleared() && !stage.goal.points && !stage.goal.drop);
        stage.player = {112 * Body::unit, int(16 + 18 * i + 3) * Body::unit};
        stage.step({});
        CHECK(stage.goal.phase == Finish::Grab && stage.goal.points == points[i]);
        for (unsigned t = 0; t < 700 && !stage.cleared(); ++t) {
            stage.step({-1, true, true});
        }
        CHECK(stage.cleared() && stage.goal.points == points[i] && !stage.extraLives);
        CHECK(stage.goal.timeBonus == 350 && !stage.seconds());
        CHECK(stage.goal.drop == 106 * Body::unit && stage.player.grounded);
        auto ticks = stage.ticks;
        stage.step({1, true, true});
        CHECK(stage.ticks == ticks);
    }
    // A dismount over an unsupported gap must not fall indefinitely.
    stage.restart();
    for (int x = 0; x < 32; ++x) {
        room->terrain.cells[10][x] = 0;
    }
    stage.player = {112 * Body::unit, 18 * Body::unit};
    stage.step({});
    CHECK(stage.goal.phase == Finish::Grab);
    for (int t = 0; t < 300 && !stage.deaths; ++t) {
        stage.step({});
    }
    CHECK(stage.deaths == 1 && stage.goal.phase == Finish::Playing && !stage.ticks);
}

static void fireThrows() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 192;
    room->spawnX = 96;
    room->spawnY = 144;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 16, 1);
    auto hands = std::make_shared<PlayerHands>();
    hands->fire = {8 * u, 7 * u};
    room->playerHands = hands;
    Stage s(*room);
    auto start = [&] {
        s.restart();
        s.items.push_back({s.player, Reward::Flower, 0});
        s.step({});
        s.step({});
        CHECK(s.form == Form::Fire);
        s.transform = 0;
        CHECK(s.player.grounded && !s.fireAttack().facing && s.shots.empty());
    };
    start();
    auto capacity = s.shots.capacity();
    for (unsigned t = 0; t < 20; ++t) {
        // Holding Run fires once. The projectile leaves the hand on
        // the update starting at frame four, before player movement.
        s.step({0, true});
        CHECK(s.fireAttack().frame == (t + 1) % 20);
        CHECK(s.shots.size() == unsigned(t >= 4));
        if (t == 4) {
            const auto &b = s.shots.front();
            CHECK(b.x == s.player.x + 8 * 7372 && b.y == s.player.y + 5 * u - 7 * 7372);
            CHECK(b.vx == 0x3a00 && b.vy == 0x3000);
        }
    }
    CHECK(!s.fireAttack().facing);

    start();
    for (unsigned t = 0; t <= 14; ++t) {
        s.step({0, t == 0 || t == 2 || t == 5 || t == 10});
        CHECK(s.shots.size() == unsigned(t >= 4) + unsigned(t >= 9));
    }
    CHECK(s.shots.capacity() == capacity && s.fireAttack().frame == 10);

    start();
    for (unsigned t = 0; t < 11; ++t) {
        // Direction changes on the attack tick do not retarget a shot.
        s.step({-1, t == 0, true});
        CHECK(s.fireAttack().facing == (t < 10 ? 1 : 0));
        if (t == 4) {
            CHECK(s.facing == -1 && s.shots.size() == 1 && s.shots[0].vx > 0);
        }
    }

    start();
    room->terrain.cells[9][7] = 1;
    s.player.x = 99 * u;
    for (unsigned t = 0; t < 5; ++t) {
        s.step({0, true});
    }
    CHECK(s.fireAttack().frame == 5 && s.shots.empty());
    room->terrain.cells[9][7] = 0;

    room->wrapMask = 256 * u - 1;
    start();
    s.player.x = 250 * u;
    for (unsigned t = 0; t < 5; ++t) {
        s.step({0, true});
    }
    CHECK(s.shots.size() == 1 && s.shots[0].x == 8 * 7372 - 6 * u);
}

static void reserveItems() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 320;
    room->spawnX = 96;
    room->spawnY = 144;
    auto &t = room->terrain;
    t.flags[1] = 0x10000;
    std::fill_n(t.cells[10], 32, 1);
    Stage s(*room);
    auto wait = [&](unsigned count) {
        while (count--) {
            s.step({});
        }
    };
    auto collect = [&](Reward power) {
        s.items.push_back({s.player, power, 0});
        s.step({});
        CHECK(s.items.empty());
    };
    CHECK(!s.useReserve());
    collect(Reward::Flower);
    wait(45);
    CHECK(s.form == Form::Fire && s.storedPower() == Reward::None);
    collect(Reward::Mushroom);
    CHECK(s.storedPower() == Reward::Mushroom && !s.useReserve());
    collect(Reward::Flower);
    CHECK(s.storedPower() == Reward::Flower);
    wait(20);
    collect(Reward::Mushroom);
    CHECK(s.storedPower() == Reward::Flower && !s.useReserve());
    s.step({});
    CHECK(s.useReserve() && !s.useReserve());
    wait(35);
    CHECK(s.items.empty() && !s.useReserve());
    s.step({});
    CHECK(s.items.size() == 1 && s.storedPower() == Reward::None && !s.useReserve());
    auto &item = s.items[0];
    CHECK(item.kind == Reward::Flower && item.motion == Item::Motion::Hover);
    s.player.x += 24 * Body::unit;
    wait(8);
    CHECK(item.body.x == s.player.x && item.scale()[0] == 1.5f && item.scale()[1] == 1.5f);
    wait(57);
    CHECK(item.motion == Item::Motion::FindAir);
    // Follow the player through the intro, then fall through the initial
    // obstruction. Leave the flower on the floor after the player moves.
    int x = item.body.column();
    t.cells[item.body.row() / 16][x / 16] = 1;
    s.player.x += 48 * Body::unit;
    wait(60);
    CHECK(s.items.size() == 1 && item.body.column() == x && item.body.row() == 160 && item.body.grounded);
    CHECK(s.storedPower() == Reward::None);
    s.restart();
    CHECK(s.items.empty() && !s.useReserve());
    collect(Reward::Mushroom);
    wait(45);
    collect(Reward::Mushroom);
    wait(22);
    CHECK(s.storedPower() == Reward::Mushroom && s.useReserve());
    s.restart();
    wait(40);
    CHECK(s.storedPower() == Reward::None && s.items.empty());
}

static void musicClock() {
    Stage::CueClock clock;
    const MusicCues silent{};
    clock.start(silent);
    CHECK(!clock.advance(silent));
    // One pickup then a two-beat loop. Rounding each beat to 30
    // frames instead of scheduling absolute pulses would miss tick 70.
    const MusicCues song{{24, 72, 120}, 120, 1, 96};
    clock.start(song);
    for (unsigned t = 0; t <= 160; ++t) {
        bool due = t == 11 || t == 41 || t == 70 || t == 100 || t == 130 || t == 160;
        CHECK(clock.advance(song) == due);
    }
    clock.start(song, 20);
    for (unsigned t = 0; t <= 36; ++t) {
        CHECK(clock.advance(song) == (t == 36));
    }
    clock.start(silent);
    CHECK(!clock.advance(silent));
}

static void fireRoute(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned pose = 0;
    for (unsigned t = 0; t < Controls::fireTicks; ++t) {
        s.step(Controls::fireRoute(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::fireTicks));
        if (t == 1113) {
            CHECK(s.form == Form::Fire && s.transform == 40 && s.player.row() == 384);
        }
        if (t >= 1215 && t < 1250) {
            unsigned frame = (t - 1215) % 25 + 1;
            CHECK(s.shots.size() == unsigned(t >= 1219) + unsigned(t >= 1244));
            if (frame < 20) {
                CHECK(s.fireAttack().facing == 1 && s.fireAttack().frame == frame);
                auto actors = models.draw(s, s.camera());
                auto player = std::ranges::find_if(actors, [](const auto &a) { return a.anchor[3] == 0.25f; });
                CHECK(player != actors.end() && player->paletteShift == 32 && gpu.coverage.valid(*player));
                if (frame > 1) {
                    CHECK((player->pose != pose) == (frame % 4 == 0));
                }
                pose = player->pose;
            } else {
                CHECK(!s.fireAttack().facing);
            }
            if (frame == 5) {
                const auto &shot = s.shots.back();
                CHECK(shot.x == 7979984 && shot.y == 1535511 && shot.vx == 0x3a00 && shot.vy == 0x3000);
            }
        }
    }
    CHECK(s.form == Form::Fire && s.transfers == 2 && s.goal.oneUp && s.coins == 29 && s.stomps == 2);
}

static void reserveRoute(const Cartridge &cart) {
    auto room = std::make_unique<Course>();
    cart.load({1, 1, 1}, *room);
    Stage s(*room);
    // USA boot, starting at frame 4200. Include scroll registers, scalar
    // speed (which can differ from the wall-clipped step) and both powers.
    std::uint32_t reference = 2166136261u;
    std::uint32_t walker = 2166136261u, cues = 2166136261u;
    for (unsigned i = 0; i < ReserveRoute::ticks; ++i) {
        if (ReserveRoute::release(i)) {
            CHECK(s.useReserve());
        }
        s.step(ReserveRoute::input(i));
        if (s.musicCue) {
            cues = (cues ^ i) * 16777619u;
        }
        // Hash the actor lifetime as well as all four fixed-point
        // components, including pauses on both power changes.
        for (const auto &e : s.enemies) {
            for (int v : {int(i), e.x, e.y, e.vx, e.vy}) {
                walker = (walker ^ std::uint32_t(v)) * 16777619u;
            }
        }
        bool stored = (i >= 917 && i < 1056) || (i >= 1162 && i < 1366);
        auto view = s.camera();
        for (int value : {int(view.x), int(view.y), s.player.x, s.player.y, s.player.vx, -s.player.vy, int(s.coins),
                          int(s.storedPower()), int(s.form)}) {
            reference = (reference ^ std::uint32_t(value)) * 16777619u;
        }
        if (i == 69 || i == 899) {
            CHECK(s.enemies.empty());
        } else if (i == 70 || i == 900) {
            CHECK(s.enemies.size() == 1 && s.enemies[0].x == (i == 70 ? 392 : 1000) * Body::unit);
        } else if (i == 950 || i == 1213) {
            // First projected step on each side of the hill.
            CHECK(s.enemies.size() == 1);
            CHECK(s.enemies[0].x == (i == 950 ? 3993818 : 3470670));
            CHECK(s.enemies[0].y == (i == 950 ? 1964141 : 1901913));
            CHECK(s.enemies[0].vx == -Body::unit / 2);
        }
        bool small = i < 291 || (i >= 1263 && i < 1474);
        CHECK(s.form == (small ? Form::Small : Form::Super));
        CHECK(s.storedPower() == (stored ? Reward::Mushroom : Reward::None));
        if (i == 871 || i == 916 || (i >= 1056 && i <= 1161)) {
            CHECK(s.items.size() == 1 && s.items[0].kind == Reward::Mushroom);
            const auto &item = s.items[0];
            if (i == 871) {
                CHECK(item.body.column() == 744 && item.body.row() == 352 && !item.rise);
            } else if (i == 916) {
                CHECK(item.body.column() == 789 && item.body.y == 1897728 && item.scale()[0] == 4672 / 4096.f);
            } else {
                CHECK(item.body.x == s.player.x);
                unsigned fall = i > 1121 ? i - 1121 : 0;
                CHECK(item.body.y == int(336 * Body::unit + fall * (fall + 1) / 2 * 0x280));
            }
        }
    }
    CHECK(reference == 0x913f456au);
    CHECK(walker == 0x9fb57299u && cues == 0x9ff03f4eu);
    CHECK(!s.deaths && s.form == Form::Super && s.items.empty() && s.coins == 16);
    CHECK(s.player.x == 3328575 && s.player.row() == 480);
    s.restart();
    CHECK(!s.useReserve() && s.storedPower() == Reward::None);
    // Original gSeqVariables[2], through the first loop and its
    // fractional sound-alarm remainder, after restarting the course.
    cues = 2166136261u;
    for (unsigned i = 0; i < 8000; ++i) {
        s.step(Controls::mushroom(i));
        if (s.musicCue) {
            cues = (cues ^ i) * 16777619u;
        }
    }
    CHECK(cues == 0x9a4a2995u);
}

static void coinBrickTimers() {
    // Adjacent bricks have independent countdowns, including across
    // a paused transformation. Only an actual strike consumes the last coin.
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 320;
    room->spawnX = 128;
    room->spawnY = 144;
    auto &t = room->terrain;
    t.flags[1] = t.flags[8] = 0x10000;
    t.flags[0x18] = 0x80000;
    t.flags[0x55] = 0x100005;
    std::fill_n(t.cells[9], 32, 1);
    t.cells[6][7] = t.cells[6][8] = 0x55;
    Stage s(*room);
    auto hit = [&](int column, unsigned delay, unsigned result) {
        for (unsigned i = 1; i < delay; ++i) {
            s.step({});
        }
        s.player = {(column * 16 + 8) * u, 129 * u, 0, -4 * u, false};
        s.step({});
        CHECK(s.bumps.size() == 1 && s.bumps[0].reward == Reward::Coin && s.bumps[0].result == result);
    };
    hit(7, 1, 0x55);
    unsigned started = s.ticks;
    hit(8, 40, 0x55);
    s.transform = 30;
    hit(7, 189, 0x55); // Still live at age 199.
    CHECK(s.ticks - started == 199);
    hit(7, 20, 0x18);
    hit(8, 20, 0x55);
    hit(8, 20, 0x18);
    for (int i = 0; i < 30; ++i) {
        s.step({});
    }
    CHECK(s.coins == 6 && s.items.empty() && t.cells[6][7] == 0x18 && t.cells[6][8] == 0x18);
    s.restart();
    hit(7, 40, 0x55);
    s.restart();
    hit(7, 1, 0x55);
    hit(7, 200, 0x18);
}

static void coinBrickRoute(const Cartridge &cart) {
    auto room = std::make_unique<Course>();
    cart.load({1, 1, 1}, *room);
    Stage s(*room);
    auto &tile = room->terrain.cells[22][46];
    for (unsigned hits : {9u, 10u, 11u}) {
        // Get the mushroom and coast onto the three bricks below the
        // World 1-1 coin brick. Drive every strike with normal jump inputs.
        s.restart();
        for (unsigned i = 0; i < 600; ++i) {
            s.step(i < 469 ? Controls::pipeRoute(i) : Controls{0, false, i >= 487 && i < 509});
        }
        CHECK(s.form == Form::Super && s.coins == 6 && tile == 0x55);
        auto jump = [&](unsigned interval, Reward reward, unsigned result) {
            for (unsigned i = 0; i < interval; ++i) {
                s.step({0, false, i < 10});
                if (i == 6) {
                    CHECK(s.player.y == 395 * Body::unit && s.player.vy == 0);
                    CHECK(tile == 8 && s.bumps.size() == 1);
                    CHECK(s.bumps[0].reward == reward && s.bumps[0].result == result);
                }
            }
        };
        // Nine or ten prior hits at expiry. Also squeeze in an eleventh
        // coin one tick before expiry and close the brick on the next jump.
        for (unsigned i = 0; i < hits; ++i) {
            unsigned gap = 20;
            if (hits == 9 && i == 8) {
                gap = 40;
            } else if (hits == 11 && i == 9) {
                gap = 19;
            }
            jump(gap, Reward::Coin, 0x55);
        }
        bool bonus = hits >= 10;
        jump(20, bonus ? Reward::Mushroom : Reward::Coin, 0x18);
        // The same jump into the spent cell reaches one pixel higher,
        // takes one update longer to land and releases no more items.
        for (unsigned i = 0; i < 20; ++i) {
            s.step({0, false, i < 10});
            if (i == 6) {
                CHECK(s.player.y == 394 * Body::unit && s.player.vy == 0 && s.bumps.empty());
            }
            CHECK(s.player.grounded == (i == 19));
        }
        CHECK(tile == 0x18 && s.bumps.empty() && s.items.size() == unsigned(bonus));
        CHECK(!bonus || s.items[0].kind == Reward::Mushroom);
        CHECK(s.coins == 6 + hits + !bonus && s.deaths == 0);
    }
}

static void contactSeams() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 320;
    room->spawnX = 128;
    room->spawnY = 144;
    auto &t = room->terrain;
    t.flags[1] = 0x10000;
    t.flags[2] = 0x20040000;
    t.flags[0x18] = 0x10000;
    Stage s(*room);
    auto &p = s.player;
    // Test each outer head probe on both sides of
    // the seam, separated by one fixed-point unit. A hidden block
    // must take exactly one hit even when two probes share its cell.
    auto rise = [&](int column, int offset, bool hit) {
        s.restart();
        s.dirty.clear();
        t.cells[6][7] = t.cells[6][8] = 0;
        t.cells[6][column] = 2;
        p = {128 * u + offset, 129 * u, 0, -4 * u, false};
        s.step({});
        CHECK(s.bumps.size() == unsigned(hit) && s.dirty.size() == unsigned(hit));
        if (hit) {
            CHECK(p.y == 128 * u && !p.vy && s.dirty[0].x == column && s.dirty[0].y == 6);
        } else {
            CHECK(p.y < 128 * u && p.vy < 0);
        }
    };
    rise(7, 2 * u, false);
    rise(7, 2 * u - 1, true);
    rise(8, -u - 1, false);
    rise(8, -u, true);
    rise(8, 4 * u, true);

    s.restart();
    t.cells[6][7] = t.cells[6][8] = 0;
    std::fill_n(t.cells[9], 32, 1);
    // The final wall probe reaches one pixel farther than the first.
    // It can cancel speed even though the position needed no correction.
    for (int direction : {-1, 1}) {
        t.cells[8][7] = direction < 0;
        t.cells[8][8] = direction > 0;
        for (int delta : {-1, 0}) {
            s.restart();
            int x = (direction > 0 ? 117 : 140) * u + delta;
            p = {x, 144 * u, direction * 3 * u, 2 * u, true};
            s.step({direction, true});
            bool stopped = direction > 0 ? delta == 0 : delta < 0;
            CHECK(p.x == x + direction * 3 * u && p.vx == (stopped ? 0 : direction * 3 * u));
            CHECK(p.grounded && p.y == 144 * u);
        }
    }
}

static void slope() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    auto &t = room->terrain;
    t.flags[1] = 0x10000;
    t.flags[2] = 0x200002;
    t.flags[3] = 0x200003;
    t.flags[4] = 0x200004;
    t.flags[5] = 0x200005;
    t.flags[10] = 0x20000a;
    for (auto &cell : t.cells[10]) {
        cell = 1;
    }
    for (int i = 0; i < 2; ++i) {
        t.cells[9][4 + i] = 2 + i;
        t.cells[9][6 + i] = 10;
        t.cells[9][8 + i] = 4 + i;
    }
    t.cells[10][4] = t.cells[10][9] = 10;
    constexpr int u = Body::unit;
    Stage stage(*room);
    auto &p = stage.player;
    p = {62 * u, 160 * u, 3 * u, 2 * u, true};
    stage.step({1, true});
    CHECK(p.x == 65 * u && p.y == 160 * u - u / 2 && p.grounded);
    stage.step({1, true});
    CHECK(p.vx == 11880 && p.x == 65 * u + 10627 && p.y == 160 * u - 7361);
    while (p.column() < 128) {
        int x = p.x;
        stage.step({1, true});
        CHECK(p.grounded && p.x > x);
        if (p.column() >= 96 && p.column() < 128) {
            CHECK(p.y == 144 * u);
        }
    }
    int vx = p.vx;
    stage.step({1, true});
    CHECK(p.grounded && p.vx > vx && p.y > 144 * u);
    stage.restart();
    p = {162 * u, 160 * u, -3 * u, 2 * u, true};
    stage.step({-1, true});
    stage.step({-1, true});
    CHECK(p.vx == -11880 && p.x == 159 * u - 10618 && p.grounded);
    stage.step({-1, true, true});
    CHECK(!p.grounded && p.vy < 0);
}

static std::uint32_t playerHash(std::uint32_t hash, const Stage &stage) {
    for (int v : {stage.player.x, stage.player.y, int(stage.form), int(stage.coins)}) {
        hash = (hash ^ std::uint32_t(v)) * 16777619u;
    }
    return hash;
}

static void slopeRoutes(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    Stage stage(level);
    // Alternative controls at the same hill. Compare position, form and
    // regular coins against independent runs in the original USA game.
    enum Action { Walk, Brake, Hop, Run };
    struct Probe {
        Action action;
        unsigned length;
        std::uint32_t expected;
    };
    constexpr Probe cases[] = {
        {Walk, 620, 0x368994eau}, {Brake, 690, 0x5d5e695cu}, {Hop, 840, 0xac3a42f6u}, {Run, 597, 0xb0252a56u}};
    for (auto [action, length, expected] : cases) {
        stage.restart();
        std::uint32_t hash = 2166136261u;
        for (unsigned i = 0; i < length; ++i) {
            auto input = Controls::starRoute(i);
            if (i >= 542 && i < 700) {
                input = {1, action != Walk || i < 546, action == Hop && i >= 548 && i < 575};
                if (action == Brake && i >= 546) {
                    input = {};
                }
            }
            stage.step(input);
            hash = playerHash(hash, stage);
            stage.dirty.clear();
        }
        CHECK(hash == expected);
    }
}

static void damageRoute(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    Stage s(level);
    std::uint32_t hash = 2166136261u;
    for (unsigned t = 0; t < Controls::contactTicks; ++t) {
        s.step(Controls::damageRoute(t));
        hash = (playerHash(hash, s) ^ s.starCoinMask) * 16777619u;
        if (t + 1 == Controls::hillTicks) {
            CHECK(hash == 0x0f4bc63au);
        }
        if (t == 1017) {
            CHECK(s.koopas.size() == 2 && s.form == Form::Small && s.transform == 40 && s.protection == 127);
            CHECK(s.koopas[0].body.x == 2059 * Body::unit && s.koopas[1].body.x == 2227 * Body::unit);
        }
        if (t >= 1017 && t < 1060) {
            CHECK(s.player.x == 8388431 && s.player.y == 480 * Body::unit);
        }
        if (t >= 1066 && t < 1075) {
            auto &red = s.koopas.at(1);
            CHECK(red.red && red.body.x == 2224 * Body::unit && red.phase == Koopa::Phase::Turn);
        }
        if (t == 1076) {
            CHECK(s.koopas.at(1).body.x == 2224 * Body::unit + Body::unit / 2);
        }
        if (t == 1097) {
            CHECK(s.stomps == 2 && s.player.vy == -16128);
        }
        if (t == 1104) {
            CHECK(!s.bumps.empty() && s.bumps[0].reward == Reward::Coin);
        }
        if (t >= 1104 && t <= 1133) {
            CHECK(s.coins == (t < 1133 ? 16u : 17u));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x15870318u && s.pipe() == Pipe::Up && !s.transfers && !s.deaths);
}

static void starCoinVisibility(Stage &stage, Models &models) {
    // Draw around all four clipping limits without advancing gameplay.
    // The vertical position keeps the full fractional part of the rise.
    constexpr int unit = Body::unit;
    g3::Camera view{512, 256};
    std::vector<StarCoin> saved;
    stage.starCoins.swap(saved);
    auto savedBands = stage.starCoinBands;
    stage.starCoinBands = 0;
    auto leftBase = models.draw(stage, {0, 256}).size();
    auto base = models.draw(stage, view).size();
    auto &coin = stage.starCoins.emplace_back();
    auto check = [&](int x, int y, bool visible) {
        coin.spawn.x = int(view.x) + x;
        stage.starCoinBands = Stage::pickupBand(coin.spawn.x);
        coin.y = int(view.y) * unit + y;
        auto actors = models.draw(stage, view);
        CHECK(actors.size() == base + unsigned(visible));
        if (visible) {
            CHECK(std::ranges::any_of(actors, [&](const auto &actor) {
                return actor.anchor[0] == float(x) && actor.anchor[1] == float(y) / unit && actor.anchor[3] == 0.55f;
            }));
        }
    };
    check(-21, 0, false);
    check(-20, 0, true);
    check(276, unit / 2, true);
    check(277, unit / 2, false);
    check(128, -16 * unit - 1, false);
    check(128, -16 * unit, true);
    check(128, 240 * unit, true);
    check(128, 240 * unit + 1, false);
    // A left margin below zero wraps through band 63. The far
    // right edge of the same view still reaches band two.
    view.x = 0;
    base = leftBase;
    check(0, 0, true);
    check(276, 0, true);
    stage.starCoins.swap(saved);
    stage.starCoinBands = savedBands;
}

static void plantAndLiftVisibility() {
    // Keep the default actors outside this view and move one prop at a time.
    constexpr int x = 512, y = 256, unit = Body::unit;
    auto room = ProjectionFixture::makeRoom();
    room->lifts.push_back({Course::Lift::Stream, x - 48, y - 8, 48, 128, 1, 0});
    room->pipePlants.push_back({x + 288, y + 40, Pipe::Left});
    room->groundPlants.push_back({x + 320, y + 288, true});
    ProjectionFixture scene(std::move(room));
    auto &stage = scene.stage;
    auto draw = [&] { return scene.models.draw(stage, {x, y}); };
    CHECK(draw().empty());

    auto &lift = stage.lifts.front();
    lift.active = true;
    // The three stream members share X but straddle both inclusive Y limits.
    auto platforms = draw();
    CHECK(platforms.size() == 3);
    for (unsigned i = 0; i < platforms.size(); ++i) {
        CHECK((platforms[i].anchor == g3::Vec{-24, -16.f + i * 128, 1, 0.45f}));
    }
    lift.offset = 1;
    CHECK(draw().size() == 2);
    lift.origin.x--;
    CHECK(draw().empty());
    lift.origin = {Course::Lift::Horizontal, x + 256, y, 48, 128, 1, 0};
    CHECK(draw().empty());
    lift.offset = 0;
    CHECK(draw().size() == 1);
    lift.active = false;

    auto &pipe = stage.plants.front();
    pipe.cycle = 12;
    CHECK(draw().empty());
    pipe.rim.x--;
    auto emerging = draw();
    CHECK(emerging.size() == 1 && emerging[0].swapAxes && emerging[0].clip.right == 256);
    CHECK((emerging[0].anchor == g3::Vec{307, 40, -1, 0.44f}));
    pipe.rim.x = x + 80;
    auto clipped = draw();
    CHECK(clipped.size() == 1 && clipped[0].clip.right == 80);
    pipe.cycle = 0;
    CHECK(draw().empty());

    auto &plant = stage.groundPlants.front();
    plant.age = 0;
    auto giant = draw();
    CHECK(giant.size() == 1 && giant[0].scaleY == 2);
    CHECK((giant[0].anchor == g3::Vec{320, 288, 2, 0.43f}));
    ++plant.base.x;
    CHECK(draw().empty());
    plant.giant = false;
    plant.base = {(x - 32) * unit, (y - 16) * unit};
    CHECK(draw().size() == 1);
    --plant.base.x;
    CHECK(draw().empty());
}

static void roomSpriteSources() {
    ProjectionFixture scene;
    auto &stage = scene.stage;
    auto &room = *scene.room;
    g3::Camera view{1024, 512};
    auto draw = [&] { return scene.models.draw(stage, view); };
    constexpr int u = Body::unit;
    CHECK(!stage.hasCourseSprites() && !stage.hasShotSourcesOrSigns());
    auto count = draw().size();
    // The player can shoot even when the room has no other shot sources.
    stage.shots.push_back({1104 * u, 576 * u, -u});
    auto actors = draw();
    CHECK(actors.size() == count + 1 && (actors.back().anchor == g3::Vec{80, 64, -1, 0.2f}));

    room.shootingPipes = true;
    stage.restart();
    CHECK(stage.hasShotSourcesOrSigns() && stage.shots.empty());
    stage.plantShots.push_back({1120 * u, 576 * u, u});
    CHECK((draw().back().anchor == g3::Vec{96, 72, 1, 0.2f}));

    room.shootingPipes = false;
    room.rightSigns.push_back({1152, 608, true});
    stage.restart();
    CHECK(stage.hasShotSourcesOrSigns() && stage.plantShots.empty());
    CHECK((draw().back().anchor == g3::Vec{128, 96, 0.5f, 0.72f}));

    // A pool can be empty before the first drop and still retain its
    // capacity after a restart. Only the current sources matter.
    room.rightSigns.clear();
    room.posts.push_back({1152, 608});
    stage.restart();
    CHECK(!stage.hasShotSourcesOrSigns() && stage.hasCourseSprites() && stage.scatterCoins.empty());
    room.posts.clear();
    stage.restart();
    CHECK(!stage.hasCourseSprites() && stage.scatterCoins.capacity() >= 3);
}

static void trackedActors() {
    ProjectionFixture scene;
    auto &stage = scene.stage;
    g3::Camera view{1024, 512};
    std::optional<FrameChanges> changes;
    FrameChanges::enter(changes, scene.room->terrain);
    auto draw = [&](bool dirty = false) { return changes->prepare(scene.models, stage, view, dirty); };
    auto first = draw();
    CHECK(first.changed && first.actors.size() == 4);
    auto a = first.actors.data();
    auto still = draw();
    CHECK(!still.changed && still.actors.data() != a);
    auto b = still.actors.data();
    // An unchanged list stays in the scratch buffer, even on a tile edit.
    CHECK(draw(true).changed);
    stage.player.x += Body::unit;
    auto moved = draw();
    CHECK(moved.changed && moved.actors.data() == b);
    stage.player.x += Body::unit;
    CHECK(draw().actors.data() == a);

    view.setWipe(false, g3::Camera::blackPhase);
    auto black = draw();
    CHECK(black.changed && black.actors.empty());
    CHECK(!draw().changed);
    view.options = 0;
    CHECK(draw().changed && !draw().changed);
    FrameChanges::enter(changes, scene.room->terrain, false);
    CHECK(draw().changed && changes->sceneryRows() == 192);
    CHECK(!draw().changed);

    stage.form = Form::Fire;
    for (unsigned t = 0; t <= 36; ++t) {
        stage.transform = t;
        for (unsigned star : {0u, 4u, 8u}) {
            stage.star = star;
            auto frame = draw();
            CHECK(frame.actors.size() == 4);
            auto &pose = frame.actors.front();
            CHECK(pose.scaleY == stage.verticalScale());
            CHECK(pose.paletteShift == ((star ? star == 4 : stage.firePalette()) ? 32u : 0u));
        }
    }
    stage.protection = 4;
    stage.transform = 0;
    CHECK(draw().actors.size() == 3);
    stage.protection = 0;
    for (int edge : {-20, 276}) {
        stage.player.x = (int(view.x) + edge) * Body::unit;
        CHECK(draw().actors.size() == 4);
        stage.player.x += edge < 0 ? -1 : 1;
        CHECK(draw().actors.size() == 3);
    }

    // Callers using a borrowed list still get a private snapshot.
    std::array<g3::Actor, 1> borrowed{g3::Actor{0, 3, {}}};
    CHECK(changes->updateScene(view, borrowed, false));
    ++borrowed.front().paletteShift;
    CHECK(changes->updateScene(view, borrowed, false));
    CHECK(!changes->updateScene(view, borrowed, false));
}

static void actorProjection() {
    ProjectionFixture scene;
    auto &stage = scene.stage;
    auto &models = scene.models;
    starCoinVisibility(stage, models);

    g3::Camera view{1024, 512};
    CHECK(stage.activeStones.size() == 1);
    auto &stone = stage.stones[0];
    auto &shape = scene.room->stones[0];
    auto check = [&](int x, int y, bool visible) {
        stone.x = int(view.x) * Body::unit + x;
        stone.y = int(view.y) * Body::unit + y;
        auto actors = models.draw(stage, view);
        CHECK(actors.size() == 3 + unsigned(visible));
        if (visible) {
            CHECK(actors[1].anchor[0] == float((x + 2048) >> 12));
            CHECK(actors[1].anchor[1] == float((y + 2047) >> 12));
        }
    };
    // X rounds an exact half up and Y rounds it down.
    int left = -shape.width * Body::unit + 2048, right = 256 * Body::unit - 2048;
    int top = -shape.height * Body::unit + 2048, bottom = 192 * Body::unit - 2048;
    check(left - 1, 0, false);
    check(left, 0, true);
    check(right - 1, 0, true);
    check(right, 0, false);
    check(0, top, false);
    check(0, top + 1, true);
    check(0, bottom, true);
    check(0, bottom + 1, false);

    // The sprite uses a local palette shift as well as the room bank.
    // Drawing repeatedly must leave the source pose unchanged.
    // Four 256-entry RGBA8 palettes, addressed in 16-byte units.
    constexpr unsigned bankUnits = 4 * 256 * 4 / 16;
    for (unsigned bank : {0u, 1u, 1u, 0u}) {
        scene.room->paletteIndex = bank;
        auto actors = models.draw(stage, view);
        CHECK(actors.size() == 3);
        CHECK(actors[0].paletteShift == 0 && actors[1].paletteShift == 0);
        CHECK(actors[2].paletteShift == 1 + bank * bankUnits);
    }
}

static void route(const Cartridge &cart, bool stars) {
    Level level(cart, {1, 1, 1});
    Stage stage(level);
    CHECK(stage.seconds() == 400);
    Resources resources;
    Models models(cart, resources, level);
    std::uint32_t hash = 2166136261u, reference = 2166136261u;
    unsigned tiles = 0, phases = 0;
    std::uint32_t castle = 2166136261u;
    std::uint32_t cues = 2166136261u;
    auto length = stars ? Controls::starTicks : Controls::finishTicks;
    std::uint32_t scroll = 2166136261u;
    unsigned poundPhases = 0, coinPhases = 0;
    for (unsigned tick = 0; tick < length; ++tick) {
        CHECK(!stage.cleared());
        stage.step(stars ? Controls::starRoute(tick) : Controls::finishRoute(tick));
        if (stage.musicCue) {
            cues = (cues ^ tick) * 16777619u;
        }
        // The two routes share the approach to the underground pipe.
        if (tick == 1012) {
            CHECK(stage.player.vy == -16691);
        }
        if (tick < Controls::contactTicks) {
            reference = (playerHash(reference, stage) ^ stage.starCoinMask) * 16777619u;
        }
        // Clean USA boot from frame 4200. The DS has no player
        // object on the two room-load ticks, one per transfer.
        if (tick != 1369 && tick != (stars ? 1831u : 1782u)) {
            castle = playerHash(castle, stage);
            for (int v :
                 {std::popcount(stage.starCoinMask), stage.player.vx, stage.player.vy, stage.remainingFixed()}) {
                castle = (castle ^ std::uint32_t(v)) * 16777619u;
            }
        }
        poundPhases |= 1u << unsigned(stage.pound.phase);
        for (auto &coin : stage.starCoins) {
            coinPhases |= 1u << unsigned(coin.phase);
        }
        if (stars && tick == 1680) {
            CHECK(stage.starCoinMask == 1);
        }
        if (stars && tick == 1681) {
            CHECK(stage.starCoinMask == 3);
        }
        if (stars && tick == 1950) {
            CHECK(stage.starCoinMask == 3 && stage.starCoins.size() == 1 && stage.starCoins[0].spawn.index == 2);
        }
        if (stars && tick == 2149) {
            CHECK(stage.starCoinMask == 7 && stage.pound.phase == GroundPound::Phase::Break);
        }
        if (stars && tick == 2241) {
            CHECK(stage.stomps == 5 && stage.player.vy == -0x3f00);
        }
        phases |= 1u << unsigned(stage.goal.phase);
        auto camera = stage.camera();
        auto actors = models.draw(stage, camera);
        for (auto &a : actors) {
            CHECK(resources.coverage.valid(a));
        }
        std::uint32_t rows[24]{};
        resources.coverage.mask(rows, actors);
        for (auto row : rows) {
            tiles += std::popcount(row);
        }
        for (auto value : {stage.player.x, stage.player.y, int(stage.form), int(stage.coins),
                           int(stage.room().address.area), int(camera.x), int(camera.y)}) {
            hash = (hash ^ std::uint32_t(value)) * 16777619u;
        }
        // Compare the original scroll registers, including black room
        // swaps. The native view stays full size during the victory zoom.
        if (tick < length - 256 || tick >= length - 72) {
            scroll = ((scroll ^ camera.x) * 16777619u ^ camera.y) * 16777619u;
        }
        if (!stars && tick + 1 == Controls::pipeTicks) {
            CHECK(stage.seconds() == 368 && castle == 0x0cfdba7eu);
            CHECK(hash == 0xef766fc2u && stage.coins == 26 && stage.transfers == 2);
        }
        stage.dirty.clear();
    }
    CHECK(reference == 0x68d5fc6cu);
    CHECK(castle == (stars ? 0x34f9e115u : 0xeb764437u));
    CHECK(cues == (stars ? 0x4e2f28b3u : 0x7e6dfcc8u));
    CHECK(phases == (2u << unsigned(Finish::Clear)) - 1);
    CHECK(scroll == (stars ? 0x691fbf6du : 0xe36062efu));
    CHECK(hash == (stars ? 0x168583d3u : 0xef180e94u));
    CHECK(coinPhases == (2u << unsigned(StarCoin::Phase::Fall)) - 1);
    CHECK(poundPhases == (stars ? (2u << unsigned(GroundPound::Phase::Land)) - 1 : 1));
    CHECK(!stage.seconds() && stage.goal.timeBonus == (stars ? 17600u : 18050u));
    CHECK(stage.starCoinMask == (stars ? 7u : 1u));
    CHECK(stage.cleared() && stage.goal.oneUp && !stage.goal.points && stage.extraLives == 1);
    CHECK(stage.transfers == 2 && stage.coins == (stars ? 32u : 29u) && stage.deaths == 0);
    CHECK(stage.stomps == (stars ? 5u : 2u) && stage.form == Form::Super);
    CHECK(stage.player.column() == 4248 && stage.player.row() == 480);
    if (stars) {
        auto &cells = stage.room().terrain.cells;
        CHECK(!cells[27][183] && !cells[27][184]);
        stage.restart();
        CHECK(!stage.starCoinMask && stage.starCoins.size() == 2);
        CHECK(cells[27][183] == 0x50 && cells[27][184] == 0x50);
        starCoinVisibility(stage, models);
    }
    std::cout << "frames=" << length << " state_hash=" << std::hex << hash << std::dec << " actor_tiles=" << tiles
              << " vertices=" << resources.vertexCount << " indices=" << resources.indexCount << '\n';
}

static void relaySecretRoute(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart);
    const auto &cave = level.nextCourse()->start();
    auto *outside = level.nextCourse()->destination(2, 1);
    CHECK(outside && outside->viewId == 1 && outside->goal && outside->goal->secret);
    Stage stage(level);
    for (unsigned i = 0; i < Controls::starTicks; ++i) {
        stage.step(relaySecret(i));
        stage.dirty.clear();
    }
    CHECK(stage.starCoinMask == 7 && stage.advance());
    CHECK(stage.form == Form::Super && stage.coins == 32 && stage.completedStars == 3);
    std::uint32_t hash = 2166136261u;
    for (unsigned i = Controls::starTicks; i < relaySecretTicks; ++i) {
        auto t = i - Controls::starTicks;
        stage.step(relaySecret(i));
        stage.dirty.clear();
        CHECK(!stage.dying() && !stage.deaths && stage.cleared() == (i + 1 == relaySecretTicks));
        CHECK(&stage.room() == (t < 2836 ? &cave : outside));
        CHECK(stage.starCoinMask == (t < 498 ? 0u : t < 2479 ? 1u : 5u));
        if (t == 1907) {
            CHECK(stage.onBoard() && stage.player.vx == 0x2e80);
        } else if (t == 2142) {
            CHECK(stage.player.grounded && stage.player.row() == 304 && stage.player.column() == 3957);
        } else if (t == 2910) {
            CHECK(stage.pipe() == Pipe::Up && stage.player.y == 226 * Body::unit - 0xc00);
        }
        // A fresh boot has no DS player on the pipe transfer frame.
        if (t == 2836) {
            continue;
        }
        hash = playerHash(hash, stage);
        for (int v : {std::popcount(stage.starCoinMask), stage.player.vx, stage.player.vy, stage.remainingFixed()}) {
            hash = (hash ^ std::uint32_t(v)) * 16777619u;
        }
    }
    // USA A2DE frames 8306..11874, with 3,568 live player samples.
    CHECK(hash == 0x62d1bd2fu);
    CHECK(stage.alternateExit() && stage.transfers == 1 && stage.totalStars() == 5 && stage.coins == 49);
    CHECK(stage.goal.points == 200 && stage.goal.timeBonus == 16800 && stage.extraLives == 1);
    auto next = stage.nextAddress();
    CHECK(next && next->world == 1 && next->course == 7 && next->area == 1);
}

static void relay(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    CHECK(!level.nextCourse());
    level.preloadNext(cart);
    CHECK(level.nextCourse() && level.nextCourse()->size() == 4);
    auto &cave = level.nextCourse()->start();
    CHECK(cave.seesaws.size() == 2 && cave.seesaws[0].x == 2272 && cave.seesaws[1].x == 3792);
    Stage stage(level);
    Resources gpu;
    Models models(cart, gpu, level);
    CHECK(!stage.canAdvance() && !stage.advance());
    for (unsigned i = 0; i < Controls::starTicks; ++i) {
        stage.step(Controls::relay(i));
        stage.dirty.clear();
    }
    CHECK(stage.canAdvance() && stage.starCoinMask == 7);
    CHECK(stage.advance());
    CHECK(!stage.canAdvance() && !stage.cleared() && !stage.advance());
    CHECK(&stage.room() == &cave && stage.form == Form::Super && stage.coins == 32 && stage.extraLives == 1);
    CHECK(!stage.starCoinMask && stage.completedStars == 3 && stage.seconds() == 400 && !stage.transfers);
    CHECK(!stage.ticks && !stage.deaths && !stage.stomps && stage.dirty.empty());
    CHECK(level.start().terrain.cells[27][183] == 0x50);
    unsigned riding = 0;
    std::uint32_t hash = 2166136261u;
    for (unsigned i = Controls::starTicks; i < Controls::relayTicks; ++i) {
        CHECK(!stage.cleared());
        stage.step(Controls::relay(i));
        auto actors = models.draw(stage, stage.camera());
        if (stage.onBoard()) {
            ++riding;
            CHECK(std::ranges::any_of(actors, [](auto &a) { return a.rotateZ && a.count; }));
        }
        if (i == Controls::starTicks + 79) {
            CHECK(stage.coins == 41 && stage.player.row() == 480 && !cave.terrain.cells[26][2]);
        }
        // Clean A2DE replay at frames 8306..11261, including the room
        // load and dismount. Compare the same fields as the first castle.
        hash = playerHash(hash, stage);
        for (int v : {std::popcount(stage.starCoinMask), stage.player.vx, stage.player.vy, stage.remainingFixed()}) {
            hash = (hash ^ std::uint32_t(v)) * 16777619u;
        }
        stage.dirty.clear();
    }
    CHECK(hash == 0xaec66196u && riding == 185 && stage.transfers == 1);
    CHECK(stage.cleared() && !stage.canAdvance() && !stage.advance());
    CHECK(stage.room().address.area == 2 && !stage.room().goal->secret && !stage.deaths);
    CHECK(stage.coins == 54 && stage.starCoinMask == 1 && stage.extraLives == 1);
    CHECK(stage.goal.timeBonus == 17450 && stage.goal.points == 200 && !stage.goal.oneUp);
    stage.restart();
    CHECK(&stage.room() == &cave && stage.coins == 32 && stage.extraLives == 1 && stage.form == Form::Super);
    CHECK(cave.terrain.cells[26][2] && !stage.starCoinMask && !stage.cleared() && stage.completedStars == 3);
    std::cout << "relay_frames=" << Controls::relayTicks << " second_course_hash=" << std::hex << hash << std::dec
              << " riding=" << riding << '\n';
}

static void thirdCourse(const Cartridge &cart, bool summit) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 2);
    auto third = level.nextCourse()->nextCourse();
    CHECK(third && !third->nextCourse() && third->start().mushrooms.size() == 17);
    CHECK(third->start().launchers.size() == 2 && third->start().springs.size() == 1);
    Stage stage(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned riding = 0;
    unsigned spinning = 0, diving = 0, driven = 0, bouncing = 0;
    std::uint32_t hash = 2166136261u;
    unsigned ticks = summit ? Controls::summitTicks : Controls::canopyTicks;
    for (unsigned i = 0; i < ticks; ++i) {
        if (i == Controls::starTicks || i == Controls::relayTicks) {
            CHECK(stage.advance());
        }
        CHECK(!stage.cleared());
        stage.step(summit ? Controls::summit(i) : Controls::canopy(i));
        stage.dirty.clear();
        if (i < Controls::relayTicks) {
            continue;
        }
        auto actors = models.draw(stage, stage.camera());
        if (stage.onBoard()) {
            ++riding;
            CHECK(
                std::ranges::any_of(actors, [](auto &a) { return a.curved && a.rotateZ && a.count && a.scaleY > 0; }));
        }
        if (stage.spin.active) {
            ++spinning;
            diving += stage.spin.diving;
            CHECK(!actors.empty() && actors.front().yaw && actors.front().turn == fixedTurn(stage.spin.angle));
            CHECK(stage.pound.phase == GroundPound::Phase::None);
        }
        if (stage.spin.driven) {
            ++driven;
            CHECK(std::ranges::count_if(actors, [](auto &a) { return a.yaw && a.spring; }) == 1);
        }
        if (stage.springs.front().amplitude) {
            ++bouncing;
            if (bouncing == 2) {
                CHECK(std::ranges::any_of(actors, [](auto &a) { return a.spring && !a.yaw && a.scaleY < 0; }));
            }
        }
        // A2DE, fresh save, frames 12251..14051 or 12251..14623. Every tick contributes
        // fixed-point position, form, coins, star count, velocity and timer.
        hash = playerHash(hash, stage);
        for (int v : {std::popcount(stage.starCoinMask), stage.player.vx, stage.player.vy, stage.remainingFixed()}) {
            hash = (hash ^ std::uint32_t(v)) * 16777619u;
        }
    }
    CHECK(stage.cleared() && !stage.canAdvance() && !stage.deaths && stage.completedStars == 4 &&
          stage.extraLives == 1);
    if (summit) {
        CHECK(hash == 0x56062ab5u && riding == 84 && spinning == 890 && diving == 88 && driven == 8 && bouncing == 64);
        CHECK(stage.coins == 78 && stage.starCoinMask == 7 && !stage.stomps);
        CHECK(stage.goal.points == 4000 && stage.goal.timeBonus == 17900);
    } else {
        CHECK(hash == 0xcb8b7e12u && riding == 99 && !spinning && !driven && !bouncing);
        CHECK(stage.coins == 64 && stage.stomps == 1 && !stage.starCoinMask);
        CHECK(stage.goal.points == 400 && stage.goal.timeBonus == 18500);
    }
    stage.restart();
    CHECK(&stage.room() == &third->start() && stage.coins == 54 && stage.form == Form::Small);
    CHECK(stage.room().terrain.cells[54][44] == 0x22 && !stage.onBoard());
    std::cout << (summit ? "summit_frames=" : "canopy_frames=") << ticks << " third_course_hash=" << std::hex << hash
              << std::dec << " riding=" << riding << " vertices=" << gpu.vertexCount << " indices=" << gpu.indexCount
              << '\n';
}

// Two alternate jumps from the tower replay, compared to A2DE.
static void stairContacts(const Cartridge &cart) {
    Level level(cart, {1, 7, 1});
    Stage s(level);
    auto reach = [&](unsigned tick) {
        s.restart();
        s.coins = 78;
        for (unsigned i = 0; i < tick; ++i) {
            s.step(Controls::ascent(Controls::summitTicks + i));
            s.dirty.clear();
        }
    };
    reach(2016);
    for (int t = 0; t < 16; ++t) {
        s.step({int(t < 13), true, t >= 13});
    }
    CHECK(s.player.x == 352 * Body::unit && s.player.y == 6179456 && !s.player.vx && s.player.vy == -15232);
    reach(2594);
    for (int t = 0; t < 43; ++t) {
        s.step({t < 24 ? -1 : 0, true, t < 32});
    }
    CHECK(!s.player.grounded && s.player.x == 1933968 && s.player.y == 4855296);
    s.step({0, true});
    CHECK(s.player.grounded && s.player.x == 1927424 && s.player.row() == 1184);
    s.step({0, true});
    CHECK(s.player.grounded && s.player.x == 1923328 && !s.player.vx);
}

static std::uint32_t towerSample(std::uint32_t hash, const Stage &stage) {
    hash = playerHash(hash, stage);
    for (int v : {std::popcount(stage.starCoinMask), stage.player.vx, stage.player.vy, stage.remainingFixed()}) {
        hash = (hash ^ std::uint32_t(v)) * 16777619u;
    }
    return hash;
}

// Isolate both side contacts in each room with a preplaced board.
// The ice cave is reached through its normal pipe before positioning.
static void boardContacts(const Cartridge &cart) {
    constexpr int u = Body::unit;
    for (auto start : {Address{2, 8, 1}, Address{5, 2, 1}, Address{5, 10, 1}, Address{6, 9, 1}, Address{8, 9, 1}}) {
        Level level(cart, start);
        Stage s(level);
        if (start.world == 5 && start.course == 2) {
            for (unsigned i = 0; i < 2246; ++i) {
                s.step(frostSecret(i));
            }
            CHECK(s.room().iceCave());
        }
        const auto &m = s.boardMotion;
        CHECK(m.active && m.body.grounded && !m.carried);
        for (int side : {-1, 1}) {
            Stage contact = s;
            contact.player = {m.body.x + side * 10 * u, m.body.y, 0, 0, true};
            contact.step({0, true});
            CHECK(contact.boardMotion.carried && contact.carryMotion().phase == CarryMotion::Pickup);
        }
    }
}

static void boardThrowRoute(const Cartridge &cart) {
    Level level(cart, {2, 8, 1});
    Stage s(level);
    const auto &m = s.boardMotion;
    const auto &b = m.body;
    CHECK(m.active && b.grounded && b.column() == 1224 && b.row() == 640);
    for (unsigned i = 0; i < boardThrowTicks; ++i) {
        s.step(boardThrow(i));
        CHECK(!s.deaths && !s.dying() && m.active && s.room().wheelRoom());
        CHECK(m.carried == (i >= 2129 && i < 2163));
        if (i == 2129) {
            CHECK(s.carryMotion().phase == CarryMotion::Hold && !b.grounded);
        } else if (i == 2158) {
            CHECK(s.carryMotion().phase == CarryMotion::Throw);
        } else if (i == 2163) {
            CHECK(b.vx == -14064 && !b.vy && m.landingsLeft == 4);
        } else if (i == 2184) {
            CHECK(b.vx == -7032 && b.vy == -8064 && m.landingsLeft == 3);
        } else if (i == 2217) {
            CHECK(b.grounded && !m.landingsLeft && b.column() == 1170 && b.row() == 672);
        } else if (i == 2270) {
            CHECK(s.jumpBoard.timer == 17);
        } else if (i >= 2287) {
            CHECK(!s.jumpBoard.timer && s.jumpBoard.catchTimer == 2291 - i);
            CHECK(s.player.vy == -0x4400 + int(i - 2287) * 0x100);
        }
    }
    s.restart();
    CHECK(!m.carried && b.grounded && b.column() == 1224 && b.row() == 640);
    CHECK(s.carryMotion().phase == CarryMotion::None && !s.jumpBoard.catchTimer);
}

static void wheelBonusRoute(const Cartridge &cart) {
    Level level(cart, {2, 8, 1});
    auto *room = level.destination(2, 3, true);
    auto *upper = level.destination(1, 8, true);
    CHECK(level.size() == 5 && room && room->wheelBonus() && upper && upper->squareRoom());
    CHECK(room->lifts.size() == 2 && room->liftTracks.size() == 2);
    const auto &lower = room->liftTracks[0];
    CHECK(lower.path.size() == 1217 && lower.returnIndex == 768);
    CHECK(room->liftTracks[1].path.size() == 577 && room->liftTracks[1].returnIndex == -1);
    CHECK(room->starCoins.size() == 1 && room->starCoins.front().index == 1);
    Stage s(level);
    for (unsigned i = 0; i < wheelBonusTicks; ++i) {
        s.step(wheelBonus(i));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == wheelBonusTicks));
        CHECK(s.room().address.area == (i < 2246 ? 1u : i < 3639 ? 2u : i < 4360 ? 1u : 3u));
        CHECK(s.starCoinMask == (i < 3136 ? 0u : 2u));
        if (i == 2009 || i == 2051) {
            // On both jumps the repeat timer expires while falling. The
            // first slide step uses full gravity, even at this low speed.
            CHECK(s.player.vy == 0xd80);
            CHECK(s.player.y == (i == 2009 ? 2169344 : 1884672));
        } else if (i == 2246) {
            CHECK(s.door.paired && s.door.exitWait == 163 && s.player.column() == 320 && s.player.row() == 1472);
        } else if (i == 2409) {
            // Holding Up must wait through the post-door lockout. Returning
            // takes the reciprocal door, without starting either frame.
            auto back = s;
            for (int t = 0; t < 14; ++t) {
                back.step({0, false, false, -1});
                CHECK(!back.door.entering);
            }
            back.step({0, false, false, -1});
            CHECK(back.door.entering && !back.lifts[0].started && !back.lifts[1].started);
            for (int t = 0; t < 240; ++t) {
                back.step({});
            }
            CHECK(back.doors == 2 && back.room().wheelRoom() && back.lifts.empty());
            CHECK(back.player.column() == 288 && back.player.row() == 432 && back.player.grounded);
        } else if (i == 2462) {
            // First side contact in the USA replay. The player is
            // rising and still moving away from the left upright.
            CHECK(s.lifts[0].started && s.player.x == 377 * Body::unit && s.player.vx == 5152);
        } else if (i == 2474) {
            CHECK(s.lifts[0].left() == 363 * Body::unit && s.player.x == 388 * Body::unit);
        } else if (i == 2475) {
            // No carry on the next step, despite the frame moving right.
            CHECK(s.player.x == 388 * Body::unit + 1408);
        } else if (i == 2535) {
            CHECK(s.lifts[0].started && !s.lifts[1].started && s.lifts[0].top() == 1288 * Body::unit);
        } else if (i == 2547) {
            CHECK(s.player.x == 448 * Body::unit && s.player.vy == 4224);
        } else if (i == 2580) {
            CHECK(s.player.y == 1275 * Body::unit && !s.player.vy);
        } else if (i == 2694) {
            // The old replay steers away for five ticks and jumps
            // from a remembered contact after losing the wall slide.
            auto away = s;
            for (int t = 0; t < 5; ++t) {
                away.step({1, true});
            }
            CHECK(away.player.x == 1852832 && away.player.vy == 9984);
            away.step({-1, true, true});
            CHECK(away.player.x == 1862048 && away.player.y == 4914176);
            CHECK(away.player.vx == 9216 && away.player.vy == -14080);
        } else if (i == 2701) {
            CHECK(s.player.vy == 0x2800 && s.player.y == 4950144);
        } else if (i == 3016 || i == 3038) {
            // The open end launches downward at one pixel per tick.
            const int n = int(i) - 3015;
            CHECK(s.lifts[0].left() == 552 * Body::unit);
            CHECK(s.lifts[0].top() == (1096 + n) * Body::unit + n * (n + 1) * 0x80);
        } else if (i == 3047 || i == 3048 || i == 3105) {
            CHECK(s.lifts[0].top() == 1160 * Body::unit);
            CHECK(s.lifts[0].left() == (552 - int(i - 3047)) * Body::unit);
        } else if (i == 3338) {
            CHECK(s.lifts[1].started && s.player.column() == 432 && s.player.row() == 865);
        } else if (i == 3431 || i == 3439 || i == 3440) {
            // The lower stopper still holds for eight updates.
            CHECK(s.lifts[0].left() == (i == 3440 ? 329 : 328) * Body::unit);
            CHECK(s.lifts[0].top() == 1320 * Body::unit);
        } else if (i == 3639) {
            CHECK(&s.room() == upper && !s.door.paired && s.doors == 2 && s.lifts.empty());
            CHECK(s.player.column() == 2280 && s.player.row() == 336);
            CHECK(s.door.exitWait == 76 && s.player.vy == 1);
        } else if (i == 3715) {
            CHECK(!s.door.exitWait && s.ticks == 3134);
            CHECK(s.player.x == 9338592 && s.player.y == 1377664);
            CHECK(s.player.vx == -288 && s.player.vy == 1408);
        } else if (i == 3746) {
            // Steering left for twelve more updates hits the right
            // edge of the switch instead of slipping underneath.
            auto side = s;
            for (int t = 0; t < 12; ++t) {
                side.step({-1, true});
            }
            CHECK(side.player.x == 2233 * Body::unit && !side.player.vx);
        } else if (i == 3936) {
            CHECK(s.stomps == 1 && s.player.vy == -16128);
        } else if (i == 3972) {
            // The moving edge carries the player, but the jump uses
            // the contact angle sampled before the platform rotated.
            CHECK(s.player.x == 8442168 && s.player.y == 1914138);
            CHECK(s.player.vx == -9390 && s.player.vy == -15744);
        } else if (i == 4047) {
            CHECK(s.room().viewId == 2 && s.player.column() == 2656 && s.player.row() == 738);
        }
    }
    CHECK(!s.atCheckpoint() && s.transfers == 1 && s.doors == 3 && s.coins == 20 && s.totalStars() == 1);
    CHECK(s.stomps == 3 && s.boss.phase == TowerBoss::Gone && s.goal.timeBonus == 10650);
    auto next = s.nextAddress();
    CHECK(next && next->world == 2 && next->course == 5);
}

static void towerPassageRoute(const Cartridge &cart) {
    Level level(cart, {1, 7, 1});
    auto *blocks = level.destination(1, 4, true);
    auto *passage = level.destination(1, 7, true);
    auto *outside = level.destination(3, 10);
    CHECK(level.size() == 5 && blocks && passage && outside);
    CHECK(blocks->viewId == 1 && blocks->sideExits.size() == 1 && blocks->sideExits[0].height == 48);
    CHECK(passage->viewId == 2 && passage->passages.size() == 2 && level.destination(1, 9) == &level.start());
    CHECK(outside->goal && outside->goal->secret && outside->find(10)->pipe() == Pipe::Down);
    Stage s(level);
    std::uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < towerPassageTicks; ++i) {
        s.step(towerPassage(i));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == towerPassageTicks));
        CHECK(s.room().viewId == (i < 2774 ? 0u : i < 3025 ? 1u : i < 3253 ? 2u : 0u));
        CHECK(s.sideExits == unsigned(i >= 3025) && s.transfers == unsigned(i >= 3253));
        if (i == 2981) {
            // The last 16 pixels of the three-tile opening are required.
            CHECK(s.player.column() == 1022 && s.player.row() == 2448 && s.starCoinMask == 3);
        } else if (i == 3190) {
            CHECK(s.pipe() == Pipe::Down);
        } else if (i == 3252 || i == 3253) {
            CHECK(s.camera().iris());
        } else if (i == 3320) {
            CHECK(s.pipe() == Pipe::None && s.player.column() == 472 && s.player.vy == 1408);
        }
        if (i >= 2924 && i < 4065) {
            hash = towerSample(hash, s);
        }
    }
    CHECK(hash == 0xd1b0259fu && s.atCheckpoint() && s.coins == 29 && s.starCoinMask == 3);
    CHECK(s.doors == 2 && s.boss.phase == TowerBoss::Gone && s.stomps == 4 && s.goal.timeBonus == 20200);
    auto next = s.nextAddress();
    CHECK(!s.alternateExit() && next && next->world == 1 && next->course == 4);
}

static void bossContacts(Course &room) {
    using B = TowerBoss;
    Stage stage(room);
    auto &b = stage.boss;
    auto &p = stage.player;
    auto shot = [&] {
        stage.shots.push_back({b.body.x, b.body.y - 8 * Body::unit});
        stage.step({});
        CHECK(stage.shots.empty());
    };
    for (int i = 0; i < 122; ++i) {
        stage.step({1, true, true});
    }
    CHECK(b.phase == B::Ready && !stage.dying() && p.column() == 312 && p.grounded);
    for (int i = 1; i <= 9; ++i) {
        shot();
        CHECK(b.damage == unsigned(i * 16) && (b.phase == B::Defeat) == (i == 9));
    }
    CHECK(!stage.stomps && !stage.cleared());
    stage.restart();
    CHECK(b.phase == B::Intro && !b.damage);
    b.start(B::Guard);
    b.guardTicks = 2;
    p = {b.body.x, b.body.y - 60 * Body::unit};
    shot();
    CHECK(!b.damage);
    stage.step({});
    CHECK(b.phase == B::Rise);
    stage.step({});
    CHECK(b.phase == B::Guard && b.guardTicks == 128);
    p = {b.body.x, b.body.y - 15 * Body::unit, 0, 2 * Body::unit};
    stage.step({});
    CHECK(stage.dying() && !b.damage);
}

static void bossRoom(Stage &s, Models &models, const Resources &gpu, std::uint32_t hash) {
    using B = TowerBoss;
    auto deaths = s.deaths;
    std::uint32_t fight = 2166136261u, positions = fight;
    unsigned held = 0;
    for (unsigned i = Controls::spireTicks; i < Controls::duelTicks; ++i) {
        unsigned t = i - Controls::summitTicks;
        s.step(Controls::duel(i));
        s.dirty.clear();
        hash = towerSample(hash, s);
        // The cartridge has no readable player while changing areas.
        if (t != 4705) {
            fight = towerSample(fight, s);
        }
        CHECK(s.room().address.area == (t < 4706 ? 1u : 2u));
        CHECK(s.atCheckpoint() && s.deaths == deaths && !s.dying());
        CHECK(s.cleared() == (i + 1 == Controls::duelTicks));
        auto &b = s.boss;
        if (t >= 4707) {
            for (auto value : {b.body.x, b.body.y}) {
                positions = (positions ^ std::uint32_t(value)) * 16777619u;
            }
        }
        if (t == 4783 || t == 4833 || t == 4905) {
            CHECK(s.player.x == 312 * Body::unit && b.damage == 0);
            CHECK(s.player.grounded == (t >= 4833) && s.player.vy == (t == 4783 ? 1408 : t == 4833 ? 8192 : 9600));
        }
        if (t == 5053 || t == 5264 || t == 5470) {
            CHECK(b.damage == (t == 5053 ? 48u : t == 5264 ? 96u : 144u));
            CHECK(s.player.vy == -0x4000 && b.phase == (t == 5470 ? B::Defeat : B::Hurt));
        }
        auto view = s.camera();
        auto actors = models.draw(s, view);
        if (view.wipePhase() == g3::Camera::blackPhase) {
            CHECK(actors.empty());
            ++held;
        }
        for (auto &actor : actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (t == 4905 || t == 5150 || t == 5690) {
            CHECK(actors.size() == 2 && actors.front().anchor[3] == 0.46f);
        }
    }
    CHECK(fight == 0x45d93894u && positions == 0x83d3bcedu && hash == 0xfe7fd3b1u);
    CHECK(held && s.boss.phase == B::Gone && s.canAdvance() && s.stomps == 4 && s.goal.timeBonus == 19600);
    CHECK(s.starCoinMask == 7 && s.doors == 3 && s.ticks == 5517 && !s.seconds());
    bossContacts(s.room());
    std::cout << "duel_frames=" << Controls::duelTicks << " duel_hash=" << std::hex << hash
              << " boss_positions=" << positions << std::dec << '\n';
}

static void sideRoom(Stage &s, Models &models, const Resources &gpu) {
    auto *main = &s.room();
    auto deaths = s.deaths;
    CHECK(!main->cannons.empty() && main->terrain.cells[56][17] == 0x20);
    CHECK(main->walking.upper == 96 && main->walking.lower == 136);
    CHECK(main->launching.upper == 64 && main->launching.lower == 128);
    std::uint32_t towerScroll = 2166136261u;
    auto track = [&] {
        auto view = s.camera();
        towerScroll = ((towerScroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        return view;
    };
    constexpr auto length = Controls::vaultTicks - Controls::summitTicks;
    std::uint32_t hash = 2166136261u;
    for (unsigned t = 0; t < length; ++t) {
        s.step(Controls::vault(Controls::summitTicks + t));
        s.dirty.clear();
        CHECK(s.deaths == deaths && !s.dying() && !s.cleared() && !s.transfers);
        CHECK(s.atCheckpoint() == (t >= 2486));
        CHECK(s.room().viewId == unsigned(t >= 2774 && t < 3047));
        CHECK(s.doors == unsigned(t >= 2774) + unsigned(t >= 3047));
        hash = towerSample(hash, s);
        auto view = track();
        if (t < 2194) {
            continue;
        }
        auto actors = models.draw(s, view);
        for (auto &actor : actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (view.wipePhase() == g3::Camera::blackPhase) {
            CHECK(view.iris() && actors.empty());
        }
        if (t == 2420) {
            CHECK(view.y == 1180);
        } else if (t == 2437) {
            CHECK(view.y == 1202);
        } else if (t == 2475) {
            CHECK(view.y == 1210);
            CHECK(s.cannon.phase == Stage::Cannon::Launch && s.player.vy == -8 * Body::unit);
        } else if (t == 2555) {
            CHECK(view.y == 773);
        } else if (t == 2577) {
            CHECK(s.sliding() == -1 && s.coins == 96 && main->terrain.cells[56][17] == 0x22);
        } else if (t == 2578) {
            CHECK(s.coins == 97 && !main->terrain.cells[56][17]);
        } else if (t == 2650) {
            CHECK(s.door.entering && s.coins == 7 && s.extraLives == 2);
        } else if (t == 2765) {
            CHECK(view.iris() && view.irisRadius() == 60);
        } else if (t == 2898) {
            CHECK(s.starCoinMask == 3 && s.room().viewId == 1);
        }
    }
    // A2DE replay from tower entry, including the two frozen transitions.
    CHECK(hash == 0x52a50deeu && s.player.column() == 472 && s.player.row() == 1344);
    CHECK(&s.room() == main && s.seconds() == 437 && s.starCoinMask == 3 && s.stomps == 1);
    CHECK(towerScroll == 0x36dcee02u && s.camera().y == 1248);
    std::cout << "vault_frames=" << Controls::vaultTicks << " vault_hash=" << std::hex << hash << std::dec << '\n';

    // Continue from the return door to the high Star Coin on the
    // moving staircase. Check all three coins in the same attempt.
    for (unsigned t = 0; t < 322; ++t) {
        s.step(Controls::spire(Controls::vaultTicks + t));
        hash = towerSample(hash, s);
        track();
        s.dirty.clear();
    }
    CHECK(hash == 0x9748d9b8u && s.starCoinMask == 7 && s.coins == 11 && s.deaths == deaths);

    // The upper shaft closes one pair of stones at a time. The
    // second launch starts with horizontal speed still on the rim.
    constexpr auto climb = Controls::spireTicks - Controls::summitTicks;
    for (unsigned t = length + 322; t < climb; ++t) {
        s.step(Controls::spire(Controls::summitTicks + t));
        hash = towerSample(hash, s);
        auto view = track();
        CHECK(s.pound.phase == GroundPound::Phase::None && !s.dying() && s.deaths == deaths);
        if (t == 4192) {
            CHECK(s.sliding() == -1 && s.player.vy == 13568);
        } else if (t == 4241) {
            CHECK(s.cannon.phase == Stage::Cannon::Align && s.player.x == 1588000);
        } else if (t == 4368) {
            CHECK(s.cannon.phase == Stage::Cannon::Launch && s.player.vy == -8 * Body::unit);
            CHECK(view.y == 554);
        } else if (t == 4446) {
            CHECK(view.y == 118);
        }
        for (const auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xc69d9ed0u && s.player.column() == 327 && s.player.row() == 224);
    // Native camera over the complete climb, including the frozen room changes.
    CHECK(towerScroll == 0x7cf497cdu && s.camera().y == 117);
    CHECK(s.player.grounded && !s.player.vx && s.coins == 17 && s.starCoinMask == 7 && s.seconds() == 406);
    CHECK(&s.room() == main && s.doors == 2 && s.atCheckpoint() && !s.cleared());
    std::cout << "spire_frames=" << Controls::spireTicks << " spire_hash=" << std::hex << hash << std::dec << '\n';
    bossRoom(s, models, gpu, hash);

    // Let the boss reach the player. A death in the arena restores
    // the tower checkpoint, even though the view IDs are identical.
    s.restart();
    for (unsigned i = Controls::summitTicks; i < Controls::summitTicks + 5100 && !s.dying(); ++i) {
        s.step(i < Controls::spireTicks + 12 ? Controls::duel(i) : Controls{});
        s.dirty.clear();
    }
    CHECK(s.dying() && s.room().towerBoss && !s.cleared() && !s.boss.damage);
    for (int i = 0; i < 256 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(&s.room() == main && s.starCoinMask == 1 && s.atCheckpoint() && s.boss.phase == TowerBoss::Absent);
    ++deaths;
    CHECK(s.player.column() == 344 && s.player.row() == 1344 && s.deaths == deaths);

    // Hold Down through the apex and landing instead of releasing it
    // mid-shot. The player can turn out of the crouch without diving.
    s.restart();
    hash = 2166136261u;
    for (unsigned t = 0; t < 4551; ++t) {
        auto input = t < 4436   ? Controls::spire(Controls::summitTicks + t)
                     : t < 4486 ? Controls{0, true, false, 1}
                                : Controls{-1, true};
        s.step(input);
        hash = towerSample(hash, s);
        s.dirty.clear();
    }
    CHECK(hash == 0x707d2c60u && s.player.grounded && !s.dying() && s.deaths == deaths);

    // A fall from the side room returns to the checkpoint in the main
    // view. Both a collected coin and its original outline are undone.
    s.restart();
    for (unsigned t = 0; t <= 2898; ++t) {
        s.step(Controls::vault(Controls::summitTicks + t));
        s.dirty.clear();
    }
    CHECK(s.room().viewId == 1 && s.starCoinMask == 3);
    s.player.y = (s.room().top + s.room().height + 100) * Body::unit;
    s.step({});
    CHECK(s.atCheckpoint() && &s.room() == main && s.deaths == deaths + 1 && !s.doors && s.starCoinMask == 1);
    CHECK(main->terrain.cells[56][17] == 0x20 && s.coins == 7 && s.extraLives == 2);

    // A second controller trace jumps away from the wall instead.
    s.restart();
    hash = 2166136261u;
    for (unsigned t = 0; t < 2635; ++t) {
        s.step(t < 2580 ? Controls::vault(Controls::summitTicks + t) : Controls{1, true, t < 2615});
        if (t >= 2580) {
            hash = towerSample(hash, s);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xd6ecbee7u && s.player.grounded && s.coins == 97);
    s.restart();
    for (unsigned i = Controls::summitTicks; i < Controls::duelTicks; ++i) {
        s.step(Controls::duel(i));
        s.dirty.clear();
    }
    CHECK(s.advance());
    CHECK(s.room().address.course == 4 && s.room().address.area == 1 && s.completedStars == 10 && !s.atCheckpoint() &&
          s.boss.phase == TowerBoss::Absent && !s.starCoinMask && s.coins == 17 && s.form == Form::Small &&
          s.extraLives == 2 && !s.doors && s.seconds() == s.room().startTime);
    // A2DE World 1-4. The fourth jump crosses the gap on the last
    // grounded tick (287). One tick later the fall timer still holds
    // vertical velocity at zero, but the jump button has no effect.
    auto ledge = [&](unsigned fourth, unsigned ticks) {
        std::uint32_t sample = 2166136261u;
        for (unsigned i = 0; i < ticks; ++i) {
            bool jump = (i >= 38 && i < 70) || (i >= 165 && i < 197) || (i >= 233 && i < 265) ||
                        (i >= fourth && i < fourth + 32);
            s.step({1, true, jump});
            s.dirty.clear();
            sample = towerSample(sample, s);
            CHECK(!s.dying());
            if (i == fourth) {
                CHECK(!s.player.grounded && s.player.vy == (fourth == 288 ? 0 : -15872));
            }
            for (auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
        }
        return sample;
    };
    CHECK(ledge(285, 522) == 0x2b8f64f4u);
    CHECK(s.player.x == 1273 * Body::unit - 1 && s.player.y == 480 * Body::unit && s.coins == 22);
    s.restart();
    CHECK(ledge(287, 320) == 0x6f375649u);
    s.restart();
    CHECK(ledge(288, 320) == 0x5f4ecc9au);

    // A2DE World 1-4. Taking the fifth jump one tick early changes
    // the same contact from a stomp to a fatal side hit.
    s.restart();
    hash = 2166136261u;
    for (unsigned t = 0; t <= 493; ++t) {
        auto keys = Controls::ridge(Controls::duelTicks + t);
        keys.jump = t == 443 || (keys.jump && t != 475);
        s.step(keys);
        hash = towerSample(hash, s);
        s.dirty.clear();
        CHECK(s.dying() == (t == 493));
    }
    CHECK(!s.stomps && hash == 0xabc9a434u);

    s.restart();
    hash = 2166136261u;
    std::uint32_t koopa = 2166136261u;
    for (unsigned i = Controls::duelTicks; i < Controls::ridgeTicks; ++i) {
        s.step(Controls::ridge(i));
        hash = towerSample(hash, s);
        s.dirty.clear();
        unsigned t = i - Controls::duelTicks;
        if (t >= 440 && t <= 494) {
            CHECK(s.koopas.size() == 1 && s.koopas[0].winged() == (t < 493));
            const auto &b = s.koopas[0].body;
            for (int value : {b.x, b.y, b.vx, b.vy}) {
                koopa = (koopa ^ std::uint32_t(value)) * 16777619u;
            }
        }
        if (t == 493) {
            CHECK(s.stomps == 1 && s.player.vy == -0x3f00 && s.koopas[0].phase == Koopa::Phase::Walk);
        }
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        CHECK(!s.dying() && s.cleared() == (i + 1 == Controls::ridgeTicks));
    }
    CHECK(koopa == 0x9426d275u && hash == 0xa84a8017u);
    CHECK(s.atCheckpoint() && s.coins == 27 && s.stomps == 2 && s.extraLives == 2 && s.completedStars == 10 &&
          !s.starCoinMask && s.goal.timeBonus == 18250 && s.goal.points == 8000 && !s.goal.oneUp);
    std::cout << "ridge_frames=" << Controls::ridgeTicks << " ridge_hash=" << std::hex << hash
              << " koopa_hash=" << koopa << std::dec << '\n';
    CHECK(s.advance());
    auto &room = s.room();
    CHECK(room.address.course == 5 && room.springs.size() == 51 && room.pulleys.size() == 3 && room.ring);
    CHECK(room.koopas.size() == 14 && std::ranges::count_if(room.koopas, &Course::KoopaSpawn::vertical) == 3);
    CHECK(s.springs[0].x == 256 && s.springs[0].right == s.springs[1].left && s.springs[0].left == 204 * Body::unit);
    hash = 2166136261u;
    unsigned ridden = 0;
    for (unsigned i = Controls::ridgeTicks; i < Controls::skyTicks; ++i) {
        s.step(Controls::sky(i));
        hash = towerSample(hash, s);
        s.dirty.clear();
        CHECK(!s.dying() && s.cleared() == (i + 1 == Controls::skyTicks));
        CHECK(s.activeSprings().size() <= 10);
        if (s.onBoard()) {
            ++ridden;
        }
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(ridden && hash == 0x31ceb056u);
    CHECK(s.atCheckpoint() && s.coins == 41 && s.stomps == 4 && s.extraLives == 2 && s.completedStars == 10 &&
          s.starCoinMask == 3 && s.goal.timeBonus == 17600 && s.goal.points == 1000 && s.canAdvance());
    CHECK(!s.ring.active() && std::popcount(s.ring.collected) == 2);
    std::cout << "sky_frames=" << Controls::skyTicks << " sky_hash=" << std::hex << hash << std::dec << '\n';
    auto retry = s;
    retry.restart();
    CHECK(!retry.ring.age && !retry.ring.collected && !retry.atCheckpoint() && retry.coins == 27 &&
          !retry.starCoinMask);

    CHECK(s.advance());
    const auto &hall = s.room();
    CHECK(hall.address.course == 8 && hall.lava == 480 && hall.ropes.size() == 8 && hall.bubbles.size() == 8);
    CHECK(hall.stones.size() == 16 && hall.dryBones.size() == 3 && hall.checkpoint && hall.starCoins.size() == 2);
    CHECK(s.player.column() == 40 && s.player.row() == 464 && s.completedStars == 12 && s.coins == 41);
    CHECK(s.ropes[0].origin.rise == 16 && s.ropes[2].origin.rise == -16 && s.ropes[5].origin.length == 192);
    hash = 2166136261u;
    unsigned waves = 0, loaded = 0, animated = 0;
    std::uint32_t scroll = 2166136261u;
    for (unsigned i = Controls::skyTicks; i < Controls::castleTicks; ++i) {
        s.step(Controls::castle(i));
        hash = towerSample(hash, s);
        CHECK(!s.dying() && !s.cleared());
        auto view = s.camera();
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        for (auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
            if (actor.effect == g3::Actor::Effect::Lava) {
                CHECK(actor.count == 136 * 6);
                ++waves;
            }
            loaded += actor.effect == g3::Actor::Effect::Rope && actor.turn[0] != 0;
        }
        for (auto &bubble : s.bubbles) {
            animated += bubble.active && bubble.y < *hall.lava * Body::unit;
        }
        s.dirty.clear();
    }
    std::cout << "castle_frames=" << Controls::castleTicks << " castle_hash=" << std::hex << hash
              << " scroll_hash=" << scroll << std::dec << '\n';
    // 1,988 samples of the player, counters, clock and camera in the USA replay.
    CHECK(hash == 0xadacbbefu && scroll == 0x8f371c9au);
    CHECK(waves == Controls::castleTicks - Controls::skyTicks && loaded && animated);
    CHECK(s.atCheckpoint() && s.coins == 57 && s.stomps == 2 && s.starCoinMask == 2 && s.extraLives == 2 &&
          s.seconds() == 456 && !s.canAdvance() && !s.player.vx && s.player.column() == 4280 && s.player.row() == 432);
    // Falling into lava after the flag loses the unbanked Star Coin.
    s.player = {410 * Body::unit, 484 * Body::unit};
    s.step({});
    CHECK(s.dying());
    for (unsigned i = 0; s.dying() && i < 256; ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && !s.starCoinMask && s.coins == 57 && s.player.column() == 2760);
    s.restart();
    CHECK(!s.atCheckpoint() && s.coins == 41 && s.player.column() == 40 && !s.starCoinMask);

    // Replay from the same hall entrance with the counters carried from 1-5.
    // The USA reference starts on a clean save and traverses all six earlier
    // sections before this segment. Only sample the camera while visible.
    hash = scroll = 2166136261u;
    unsigned black = 0;
    for (unsigned i = 0; i < Controls::castleStarTicks; ++i) {
        s.step(Controls::castleStars(i));
        CHECK(!s.dying() && !s.cleared());
        hash = towerSample(hash, s);
        auto view = s.camera();
        if (view.wipePhase() == g3::Camera::blackPhase) {
            ++black;
        } else {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        if (i == 1407) {
            CHECK(s.sliding() == 1);
        }
        CHECK(s.transfers == (i < 2316 ? 0u : i < 2821 ? 1u : 2u));
        CHECK(s.room().address.area == (s.transfers == 1 ? 2u : 1u));
        CHECK(s.starCoinMask == (i < 1426 ? 0u : i < 2070 ? 1u : i < 2520 ? 3u : 7u));
    }
    std::cout << "castle_star_frames=" << Controls::castleStarTicks << " castle_star_hash=" << std::hex << hash
              << " visible_scroll_hash=" << scroll << std::dec << " black_ticks=" << black << '\n';
    CHECK(hash == 0x246c73cau && scroll == 0xd062abbbu && black == 86);
    CHECK(s.atCheckpoint() && s.coins == 61 && s.stomps == 2 && s.extraLives == 2 && s.seconds() == 438 &&
          s.player.column() == 4278 && s.player.row() == 432 && !s.player.vx && !s.canAdvance());
    // A round trip through another area must preserve the first coin
    // banked at the checkpoint, but drop the two collected afterwards.
    s.player = {410 * Body::unit, 484 * Body::unit};
    s.step({});
    CHECK(s.dying());
    for (unsigned i = 0; s.dying() && i < 256; ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.starCoinMask == 1 && s.coins == 61 && s.player.column() == 2760);

    // Enter from the first castle's hall with the actual carried counters.
    // Miss the jump once to exercise the cross-room checkpoint retry.
    s.restart();
    for (unsigned i = 0; i < Controls::hallTicks + 1060; ++i) {
        s.step(Controls::bridge(i));
    }
    CHECK(s.room().address.area == 3 && s.castle.phase == CastleBoss::Ready && s.atCheckpoint());
    for (unsigned i = 0; !s.dying() && i < 128; ++i) {
        s.step({1, true});
    }
    CHECK(s.dying());
    for (unsigned i = 0; s.dying() && i < 256; ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.room().address.area == 1 && s.player.column() == 2760 && s.atCheckpoint());
    CHECK(s.castle.phase == CastleBoss::Absent && !s.starCoinMask);

    s.restart();
    const auto previousDeaths = s.deaths;
    std::uint32_t bossPath = 2166136261u;
    hash = 2166136261u;
    for (unsigned i = 0; i < Controls::bridgeTicks; ++i) {
        s.step(Controls::bridge(i));
        CHECK(!s.dying());
        if (i < Controls::hallTicks) {
            continue;
        }
        auto t = i - Controls::hallTicks;
        if (t == 188) {
            // On the clean-save USA replay this is the one black tick
            // between destruction and creation of the player objects.
            CHECK(s.camera().wipePhase() == g3::Camera::blackPhase);
        } else {
            hash = towerSample(hash, s);
        }
        if (t >= 539 && t <= 1617) {
            const auto &body = s.castle.body;
            bossPath = ((bossPath ^ body.x) * 16777619u ^ body.y) * 16777619u;
        }
        if (t == 539) {
            CHECK(s.castle.phase == CastleBoss::Intro && !s.castle.frame);
        }
        if (t == 1178) {
            CHECK(s.castle.phase == CastleBoss::Collapse && !s.castle.frame && s.player.row() == 416);
        }
        CHECK(s.cleared() == (t >= 2233));
    }
    std::cout << "bridge_frames=" << Controls::bridgeTicks << " bridge_exit_hash=" << std::hex << hash
              << " bridge_boss_hash=" << bossPath << std::dec << '\n';
    CHECK(bossPath == 0xb7773035u);
    CHECK(hash == 0xd6cf4db2u && s.ticks == 3919);
    CHECK(s.starCoinMask == 2 && s.coins == 57 && s.atCheckpoint() && s.stomps == 2 && s.deaths == previousDeaths);
    CHECK(s.doors == 1 && !s.transfers && s.room().address.area == 3 && s.castle.clearedTiles == 14);
    CHECK(!s.seconds() && s.goal.timeBonus == 22350 && s.player.column() == 1288 && s.player.row() == 464);
    CHECK(s.cleared() && !s.canAdvance());
    auto &arena = s.room();
    s.restart();
    CHECK(s.room().address.area == 1 && !s.goal.timeBonus && !s.cleared() && !s.atCheckpoint());
    for (int x = 47; x <= 60; ++x) {
        CHECK(arena.terrain.cells[28][x] != 0);
    }
}

static void doorDetours(const Cartridge &cart) {
    {
        Level level(cart, {4, 8, 1});
        Stage s(level);
        for (unsigned t = 0; t < ghostReturnTicks; ++t) {
            s.step(ghostReturn(t));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == ghostReturnTicks));
            if (t >= 471 && t < 858) {
                CHECK(s.room().address.area == 2 && s.room().viewId == 1 && s.doors == 1);
                if (t == 678) {
                    CHECK(s.player.column() == 1193 && s.player.row() == 1008);
                }
            } else if (t == 858) {
                CHECK(s.room().address.area == 1 && !s.room().viewId && s.doors == 2);
                CHECK(s.player.column() == 928 && s.player.row() == 752);
            }
            s.dirty.clear();
        }
        CHECK(!s.alternateExit() && s.doors == 4 && s.transfers == 2 && s.starCoinMask == 2);
        CHECK(s.ticks == 4781 && s.goal.timeBonus == 15150);

        s.restart();
        bool caughtStar = false;
        for (unsigned t = 0; t < ghostSwitchTicks; ++t) {
            s.step(ghostSwitch(t));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == ghostSwitchTicks));
            if (t == 471) {
                auto &room = s.room();
                CHECK(room.viewId == 1 && room.stripBlocks.size() == 4 && room.sandSwitches.size() == 1);
                CHECK(room.sandSwitches[0].event == 11 && room.sandSwitches[0].x == 1296);
                CHECK(room.stripBlocks[0].x == 1224 && room.stripBlocks[0].y == 792);
                CHECK(room.stripBlocks[1].x == 1272 && room.stripBlocks[1].y == 808);
                for (unsigned i = 0; i < 4; ++i) {
                    CHECK(room.stripBlocks[i].star == (i == 1));
                }
            }
            if (t < 724 || t >= 1310) {
                CHECK(s.strips.empty());
            } else if (t <= 1264) {
                CHECK(s.strips.size() == 4 && s.sandButtons[0].remaining == 1264 - t);
                CHECK(s.strips[1].used == (t >= 873));
                CHECK(!s.strips[0].used && !s.strips[2].used && !s.strips[3].used);
                if (t == 754 || t == 755) {
                    CHECK(s.strips[0].spacing == (t == 754 ? 0x4800 : 0x4550));
                } else if (t == 873) {
                    CHECK(s.items.size() == 1 && s.items[0].kind == Reward::Star && !s.items[0].downward);
                } else if (t == 1264) {
                    CHECK(s.sandButtons[0].spent);
                }
            }
            caughtStar |= s.star == 600;
            if (t == 1619) {
                CHECK(s.doors == 2 && s.room().address.area == 1 && caughtStar && s.star);
            }
            s.dirty.clear();
        }
        CHECK(!s.alternateExit() && s.doors == 4 && s.transfers == 2 && s.starCoinMask == 2);
        CHECK(!s.star && s.goal.timeBonus == 14350 && s.coins == 15);

        // Restart restores the switch. Run six more steps to the left
        // and strike the first block instead, then chase the Mushroom.
        s.restart();
        for (unsigned t = 0; t < ghostMushroomTicks; ++t) {
            s.step(ghostMushroom(t));
            s.dirty.clear();
        }
        CHECK(s.strips.size() == 4 && s.strips[0].used && !s.strips[1].used);
        CHECK(s.form == Form::Super && !s.star && s.items.empty() && !s.deaths);

        // Exercise the other contact directions and forms at a known
        // strip pose. Supply a power-up here to isolate the collision.
        constexpr int u = Body::unit;
        for (auto form : {Form::Small, Form::Super, Form::Mega}) {
            s.restart();
            for (unsigned t = 0; t < 922; ++t) {
                s.step(t < 864 ? ghostSwitch(t) : Controls{0, true});
                s.dirty.clear();
            }
            if (form != Form::Small) {
                s.player = {1170 * u, 1008 * u};
                s.items.push_back({s.player, form == Form::Super ? Reward::Mushroom : Reward::Mega, 0, 26});
                for (unsigned i = 0; i < 185; ++i) {
                    s.step({});
                }
            }
            CHECK(s.form == form && s.strips.size() == 4 && s.items.empty());
            const auto &strip = s.strips.front();
            auto at = s.room().stripBlocks.front();
            int top = at.y * u + strip.length();
            if (form == Form::Small) {
                s.player = {at.x * u, top - u, 0, 6 * u};
                s.pound.phase = GroundPound::Phase::Dive;
            } else if (form == Form::Super) {
                s.player = {at.x * u, top + 44 * u, 0, -6 * u};
            } else {
                s.player = {at.x * u, top + 22 * u, 0, 2 * u};
            }
            unsigned timer = s.sandButtons.front().remaining;
            for (unsigned i = 0; i < 6; ++i) {
                s.step({});
            }
            CHECK(s.sandButtons.front().remaining + 6 == timer);
            if (form == Form::Mega) {
                CHECK(strip.broken && !strip.used && s.items.empty());
            } else {
                CHECK(strip.used && !strip.broken && s.items.size() == 1);
                CHECK(s.items.front().kind == (form == Form::Small ? Reward::Mushroom : Reward::Flower));
                CHECK(s.items.front().downward == (form == Form::Small));
            }
        }
    }
    {
        Level level(cart, {8, 12, 1});
        Stage s(level);
        for (unsigned t = 0; t < castleStairsTicks; ++t) {
            s.step(castleStairs(t));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == castleStairsTicks));
            if (t >= 5900 && t < 6300) {
                CHECK(s.room().address.area == 1 && s.room().viewId == 7 && s.doors == 7);
                if (t == 5900) {
                    CHECK(s.player.column() == 2104 && s.player.row() == 1264);
                } else if (t == 6188) {
                    CHECK(s.player.column() == 2493 && s.player.row() == 1168);
                }
            } else if (t == 6300) {
                CHECK(s.room().address.area == 2 && !s.room().viewId && s.doors == 8);
            }
            s.dirty.clear();
        }
        CHECK(s.room().finalArena() && s.atCheckpoint() && s.starCoinMask == 5 && s.doors == 9);
        CHECK(s.ticks == 8119 && s.goal.timeBonus == 33050 && s.castle.clearedTiles == 20);
    }
}

static void skywayStarRoute(const Cartridge &cart) {
    Level level(cart, {3, 2, 1});
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    for (unsigned t = 0; t < skywayStarsTicks; ++t) {
        s.step(skywayStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == skywayStarsTicks));
        CHECK(s.room().viewId == (t >= 909 && t < 1326 ? 1 : 0));
        CHECK(s.starCoinMask == (t < 1166 ? 0u : t < 1646 ? 1u : t < 2710 ? 3u : 7u));
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.form == Form::Small && s.coins == 10 && s.stomps == 2 && s.transfers == 2);
    CHECK(s.room().goal && !s.room().goal->secret);
}

static void skywaySecretRoute(const Cartridge &cart) {
    Level level(cart, {3, 2, 1});
    CHECK(level.size() == 4);
    const auto &main = level.start();
    const auto *ceiling = main.find(6);
    CHECK(ceiling && ceiling->view == 2 && main.viewId == 0);
    CHECK(std::ranges::any_of(main.passages, [&](auto i) { return &main.entrances[i] == ceiling; }));
    auto *bonus = level.destination(2, 0);
    auto *outside = level.destination(1, 7);
    CHECK(bonus && bonus->treetopBonus() && bonus->cloudSpans.size() == 1 && bonus->launchers.size() == 1);
    CHECK(bonus->sandSwitches.size() == 1 && bonus->blueTiles.size() == 104);
    CHECK(outside && outside->viewId == 2 && outside->goal && outside->goal->secret && outside->passages.empty());

    Stage s(level);
    for (unsigned t = 0; t < skywaySecretTicks; ++t) {
        s.step(skywaySecret(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == skywaySecretTicks));
        CHECK(&s.room() == (t < 1276 ? &main : t < 1730 ? bonus : outside));
        CHECK(s.blueActive == (t >= 1522 && t < 1730));
        if (t == 1522 || t == 1730) {
            for (const auto &tile : bonus->blueTiles) {
                CHECK(bonus->terrain.cells[tile.row][tile.column] == (s.blueActive ? tile.active : tile.normal));
            }
        }
        if (t == 1162) {
            CHECK(s.pipe() == Pipe::Down && s.starCoinMask == 2);
        } else if (t == 1275) {
            CHECK(s.camera().x == 256 && s.camera().y == 576);
        } else if (t == 1729) {
            CHECK(s.camera().x == 3808 && s.camera().y == 1072);
        } else if (t == 1460) {
            CHECK(s.player.grounded && s.player.row() > 736 && s.camera().y == 576);
        } else if (t == 1596) {
            CHECK(s.pipe() == Pipe::Up && s.coins == 7);
        }
    }
    CHECK(s.atCheckpoint() && s.alternateExit() && s.transfers == 2 && s.starCoinMask == 2);
    CHECK(s.coins == 7 && s.stomps == 2 && s.goal.points == 400 && s.goal.timeBonus == 17950);
    auto next = s.nextAddress();
    CHECK(next && next->world == 3 && next->course == 5 && next->area == 1);
}

static void drainSecretRoute(const Cartridge &cart) {
    Level level(cart, {2, 3, 1});
    Stage s(level);
    // USA reference, DS frames 42142..46476 inclusive. The flood
    // and secret traces agree for 370 overlapping updates. Subtract
    // the 87 carried coins modulo 100 to compare with a fresh start.
    std::uint32_t state = 2166136261u, water = state, camera = state;
    for (unsigned t = 1; t <= drainSecretTicks; ++t) {
        s.step(drainSecret(t - 1));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == drainSecretTicks));
        state = (towerSample(state, s) ^ s.ticks) * 16777619u;
        if (t >= 2711 && t <= 3728) {
            water = (water ^ s.waterLevel()) * 16777619u;
        }
        // Only the DS zooms for the victory pose. Compare the camera
        // through the flagpole grab and again after the zoom finishes.
        if (t < 4079 || t > 4262) {
            auto view = s.camera();
            camera = ((camera ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        if (t == 2739) {
            CHECK(s.room().upperWaterSwitch && !s.upperSwitchVisible());
            CHECK(s.switchContacts == 2 && s.waterLevel() == 672);
        } else if (t == 3277) {
            CHECK(s.upperSwitchVisible() && s.upperSwitchContacts == 3 && s.waterLevel() == 448);
            CHECK(s.player.row() == 335 && s.player.vy == 2 * Body::unit && s.camera().x == 2271);
        } else if (t == 3280) {
            CHECK(s.raisedWaterFlags == 3 && s.waterLevel() == 447);
        } else if (t == 3294 || t == 3295 || t == 3438) {
            // The delayed outlines are collectible on the return pass.
            CHECK(s.coins == (t == 3294 ? 15u : t == 3295 ? 16u : 22u));
        } else if (t == 3503) {
            // The first timer has expired, but the second stroke finishes.
            CHECK(!s.upperSwitchVisible() && s.upperSwitchContacts == 5 && s.waterLevel() == 224);
            CHECK(s.camera().x >= 2271 && s.camera().y == 192);
        } else if (t == 3505) {
            CHECK(s.raisedWaterFlags == 2 && s.waterLevel() == 225);
        } else if (t == 3316 || t == 3523) {
            CHECK(s.player.vy == Body::unit);
        } else if (t == 3532 || t == 3533) {
            CHECK(s.swimming == (t == 3532));
        } else if (t == 3729) {
            CHECK(s.room().address.area == 2 && s.camera().x == 1280 && s.camera().y == 64);
        } else if (t == 3730) {
            CHECK(s.room().address.area == 1 && s.room().viewId == 2 && s.camera().y == 64);
            CHECK(!s.upperWaterTimer && !s.raisedWaterFlags && !s.upperSwitchContacts && !s.sewerRiseStep);
        }
    }
    CHECK(state == 0x66ec0216u && water == 0xb3abe7edu && camera == 0x74b842fbu);
    CHECK(s.alternateExit() && s.atCheckpoint() && s.transfers == 1 && s.sideExits == 2);
    CHECK(s.coins == 22 && !s.stomps && !s.starCoinMask && s.goal.points == 800 && s.goal.timeBonus == 21200);
    auto next = s.nextAddress();
    CHECK(next && next->world == 2 && next->course == 7 && next->area == 1);

    // Miss the ceiling switch and wait for the floor switch to rearm.
    s.restart();
    for (unsigned t = 0; t < 3750; ++t) {
        s.step(t < 2800 ? drainSecret(t) : Controls{0, true});
        s.dirty.clear();
        CHECK(!s.upperSwitchContacts && !s.upperWaterTimer);
        if (t == 3100) {
            CHECK(s.upperSwitchVisible() && s.waterLevel() == 448);
        }
    }
    CHECK(s.room().upperWaterSwitch && s.waterLevel() == 672 && !s.upperSwitchVisible());
    CHECK(!s.waterTimer && !s.switchContacts && !s.raisedWaterFlags && !s.deaths);
}

// Clean USA boot, frames 42142..47446 inclusive. Continue the same stage
// and hashes after the flood so the coin rollover also checks life carry.
static void drainExit(Stage &s, Models &models, const Resources &gpu, std::uint32_t hash, std::uint32_t scroll) {
    auto &maze = s.room();
    CHECK(maze.redSwitch && maze.redTiles.size() == 5 && maze.groundPlants.size() == 3);
    CHECK(std::ranges::count(maze.groundPlants, true, &Course::PlantSpawn::giant) == 1);
    unsigned lives = s.extraLives, deaths = s.deaths;
    for (unsigned t = Controls::floodTicks; t < Controls::drainTicks; ++t) {
        s.step(Controls::drainRun(Controls::cloudRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(s.deaths == deaths && s.cleared() == (t + 1 == Controls::drainTicks));
        auto draws = models.draw(s, view);
        for (auto &actor : draws) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (t == 3555) {
            CHECK(std::ranges::any_of(draws, [](auto &a) { return a.yaw && a.scaleY == 2.f && a.anchor[2] == 2.f; }));
        } else if (t == 4122 || t == 4123) {
            CHECK(s.switchContacts == t - 4121 && s.player.row() == 1249 && s.player.grounded);
        } else if (t == 4126 || t == 4510 || t == 4686) {
            CHECK(bool(s.redTicks) == (t < 4686));
            CHECK(s.dirty.size() == (t == 4126 ? 5u : 0u));
            for (auto cell : maze.redTiles) {
                CHECK(maze.terrain.cells[cell.row][cell.column] == (s.redTicks ? Course::redPanel : cell.outline));
            }
        } else if (t == 4213) {
            CHECK(s.coins == 6 && s.extraLives == lives + 1 && s.placedCoinMask.count() == 5);
        } else if (t == 4596 || t == 4685 || t == 4791) {
            CHECK(s.remainingFixed() == 1659852 && s.ticks == (t == 4596 ? 4222u : 4223u));
            CHECK(s.sideExits == (t == 4791 ? 3u : 2u));
        } else if (t == 5047) {
            // After this point the DS zooms for the pose. The native
            // presentation retains the full field of view.
            CHECK(hash == 0xf098c299u && scroll == 0xedb472fbu);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x7b276923u && scroll == 0xd5a3f9a7u);
    CHECK(s.goal.points == 800 && s.goal.timeBonus == 20200 && s.ticks == 4736 && s.coins == 6);
    CHECK(s.transfers == 1 && s.sideExits == 3 && s.room().address.area == 1 && s.atCheckpoint());
    std::cout << "drain_run_frames=" << Controls::drainRunTicks << " drain_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << '\n';

    // Walking straight into the giant's bite must fail. Replaying the
    // jump and staying upstairs instead should let the timer expire.
    for (bool jump : {false, true}) {
        s.restart();
        for (unsigned t = 0; t <= (jump ? 4666u : 3551u); ++t) {
            s.step((!jump && t >= Controls::floodTicks) || t >= 4124 ? Controls{1, true} : Controls::drain(t));
            if (jump && t == 4665) {
                CHECK(s.redTicks == 1 && s.dirty.empty());
            }
            if (jump && t == 4666) {
                CHECK(!s.redTicks && s.dirty.size() == maze.redTiles.size());
                for (auto cell : maze.redTiles) {
                    CHECK(maze.terrain.cells[cell.row][cell.column] == cell.outline);
                }
            }
            s.dirty.clear();
        }
        CHECK(s.dying() == !jump);
    }
}

static void blocksRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 12);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned i = 0; i < Controls::wheelsRunTicks; ++i) {
        if (Controls::startsNextCourse(i)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::blocksRun(i));
        s.dirty.clear();
    }
    CHECK(Controls::startsNextCourse(Controls::wheelsRunTicks) && s.advance());
    CHECK(s.room().blockCourse() && s.hoppers.size() == 10 && s.room().boomerangBro && s.lifts.size() == 1);
    CHECK(s.completedStars == 14 && s.coins == 31 && s.extraLives == 3);
    auto textures = gpu.textures.size(), palettes = gpu.palettes.size();
    std::uint32_t hash = 2166136261u, scroll = hash;
    for (unsigned t = 0; t < Controls::blocksTicks; ++t) {
        s.step(Controls::blocksRun(Controls::wheelsRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && s.cleared() == (t + 1 == Controls::blocksTicks));
        CHECK(s.atCheckpoint() == (t >= 756));
        if (t == 756) {
            CHECK(s.player.y == 384 * Body::unit && s.coins == 40);
        } else if (t == 1192 || t == 1272) {
            auto &shot = s.thrower.shots[t == 1272];
            CHECK(shot.direction == -1 && shot.age == 0);
            CHECK(t != 1192 || s.onBoard());
        } else if (t == 1506 || t == 1507) {
            CHECK(view.x == 512 && view.y == 256);
            CHECK(s.room().address.area == (t == 1506 ? 1u : 2u));
        } else if (t == 1612) {
            CHECK(s.ticks == 1422 && !s.thrower.age && s.hoppers.size() == 2);
        }
        for (auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x7061ab65u && scroll == 0x8b37c365u);
    CHECK(s.ticks == 2056 && s.goal.points == 100 && s.goal.timeBonus == 18200);
    CHECK(s.coins == 48 && s.transfers == 1 && s.completedStars == 14 && s.extraLives == 3);
    CHECK(!s.canAdvance() && gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "blocks_run_frames=" << Controls::blocksRunTicks << " blocks_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << '\n';

    // Running straight across the lift instead of braking reaches
    // the patrol on the wrong side of its first throw.
    s.restart();
    for (unsigned t = 0; t <= 1188; ++t) {
        auto input = t < 1097 ? Controls::blocks(t)
                              : Controls{1, true, t < 1108 || t == 1151 || (t >= 1153 && t < 1169) || t == 1188};
        s.step(input);
        CHECK(s.deaths == unsigned(t == 1188));
        s.dirty.clear();
    }
    CHECK(s.atCheckpoint() && s.dying() && s.player.x == 14487376 && s.player.y == 1613517);

    // Jump early at the patrol, then try to swim through the sand
    // below the pipe. The first returning boomerang catches the player.
    s.restart();
    auto deaths = s.deaths;
    for (unsigned t = 0; t <= 1621; ++t) {
        bool leap = (t >= 1308 && t < 1343) || (t >= 1520 && t < 1620 && t % 10 < 6);
        s.step(t < 1308 ? Controls::blocks(t) : Controls{1, true, leap});
        CHECK(s.deaths == deaths + unsigned(t == 1621));
        if (t == 1584) {
            CHECK(s.player.x == 3672 * Body::unit && s.player.vx == 0x400);
        }
        s.dirty.clear();
    }
    CHECK(s.dying() && s.player.x == 15116128 && s.player.y == 1585600 && s.remainingFixed() == 1489360);
}

static std::vector<Address> driftRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 13);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    // A clear belongs to a course slot, even when the exit is in
    // another area. Record it before the transition replaces the room.
    std::vector<Address> clears;
    auto recordClear = [&] {
        CHECK(s.cleared());
        clears.push_back(s.room().address);
    };
    for (unsigned t = 0; t < Controls::blocksRunTicks; ++t) {
        if (Controls::startsNextCourse(t)) {
            recordClear();
            CHECK(s.advance());
        }
        s.step(Controls::driftRun(t));
        s.dirty.clear();
    }
    recordClear();
    CHECK(Controls::startsNextCourse(Controls::blocksRunTicks) && s.advance());
    CHECK(s.room().skyLiftCourse() && s.completedStars == 14 && s.extraLives == 3 && s.coins == 48);
    auto textures = gpu.textures.size(), palettes = gpu.palettes.size();
    std::uint32_t hash = 2166136261u, scroll = hash;
    std::size_t peak = 0;
    for (unsigned t = 0; t < Controls::driftTicks; ++t) {
        s.step(Controls::driftRun(Controls::blocksRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && !s.atCheckpoint() && s.cleared() == (t + 1 == Controls::driftTicks));
        if (!s.room().scrollPath.empty()) {
            peak = std::max(peak, s.lifts.size());
        }
        if (t == 379) {
            CHECK(s.onBoard() && s.transfers == 1 && s.room().scrollPath.size() == 11);
            CHECK(s.room().lifts.size() == 23 && s.lifts.size() == 1 && s.lifts.front().started);
        } else if (t == 5806 || t == 6030) {
            CHECK(s.plantShots.size() == 1 && s.plantShots.front().vx == (t == 5806 ? -0xb00 : 0xb00));
        } else if (t == 7543) {
            CHECK(s.pump().flight == 1 && s.pump().pressure == 0xca00 && s.lifts.empty());
        } else if (t == 7544) {
            CHECK(s.pump().dropping);
        } else if (t == 8027) {
            CHECK(s.transfers == 1 && s.player.column() == 6212 && view.x == 1024 && view.y == 320);
        } else if (t == 8028) {
            CHECK(s.transfers == 2 && s.player.column() == 1120 && s.player.row() == 414);
        } else if (t == 8132) {
            CHECK(s.transfers == 2 && s.room().goal && !s.pump().flight && s.plantShots.empty());
        }
        for (auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
        }
        s.dirty.clear();
    }
    recordClear();
    CHECK(peak == 6 && hash == 0x0d7465d8u && scroll == 0xec45c5bfu);
    CHECK(s.ticks == 8301 && s.goal.points == 200 && s.goal.timeBonus == 6200);
    CHECK(s.coins == 61 && s.completedStars == 14 && !s.starCoinMask && s.extraLives == 3);
    CHECK(!s.canAdvance() && gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "drift_run_frames=" << Controls::driftRunTicks << " drift_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << '\n';

    // Leaving the descending lift early crosses the second fireball.
    s.restart();
    CHECK(s.coins == 48 && !s.transfers && !s.pump().flight && s.plantShots.empty());
    for (unsigned t = 0; t <= 6138; ++t) {
        s.step(t < 6122 ? Controls::drift(t) : Controls{1, true, t >= 6132});
        CHECK(s.dying() == (t == 6138));
    }
    CHECK(s.deaths == 1 && s.player.x == 23070016 && s.player.y == 1812201);
    return clears;
}

// Replay the linked prefix once. Each milestone ends at a different
// point in the castle and only the walk out of the arena counts as a clear.
static void shoreOpening(Stage &s, Models &models, const Resources &gpu) {
    auto deaths = s.deaths;
    CHECK(Controls::startsNextCourse(Controls::mummyRunTicks) && s.advance());
    CHECK(s.room().coastCourse() && s.room().viewId == 0 && !s.room().underwater);
    CHECK(s.room().water && s.waterLevel() == 208 && s.room().water->alpha == 21);
    CHECK(s.form == Form::Small && s.coins == 78 && s.completedStars == 14 && s.extraLives == 3);
    CHECK(!s.atCheckpoint() && !s.transfers && !s.doors && s.seconds() == 300);
    std::uint32_t hash = 2166136261u, scroll = hash, school = hash;
    // Samples from a continuous clean-save USA replay. Include the
    // frozen pipe ticks to catch both early and late transfers.
    for (unsigned t = 0; t < Controls::shoreTicks; ++t) {
        s.step(Controls::shoreRun(Controls::mummyRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(s.deaths == deaths && !s.cleared() && !s.canAdvance());
        CHECK(s.room().underwater == (t >= 219) && s.transfers == unsigned(t >= 219));
        if (t == 219) {
            CHECK(!s.room().water && s.room().address.area == 2 && !s.room().viewId);
            CHECK(s.room().fish.size() == 21 && s.fish.size() == 2);
        }
        if (t >= 322) {
            for (const auto &f : s.fish) {
                for (int v : {f.body.x, f.body.y, f.body.vx, f.body.vy}) {
                    school = (school ^ std::uint32_t(v)) * 16777619u;
                }
            }
        }
        bool water = false;
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
            if (draw.effect == g3::Actor::Effect::Water) {
                water = true;
                CHECK(draw.paletteShift >= WaveTexture::coastShift);
                CHECK(draw.count == 137 * 6);
            }
        }
        CHECK(!water || t < 219);
        if (!t) {
            CHECK(water);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x42064e95u && scroll == 0x4ecf9eb9u && school == 0x94bd4185u);
    CHECK(s.fish.size() == 5 && s.swimming && s.ticks == 356 && s.seconds() == 293);
    std::cout << "shore_run_frames=" << Controls::shoreRunTicks << " shore_hash=" << std::hex << hash
              << " scroll=" << scroll << " fish=" << school << std::dec << '\n';

    // Generated Cheep Cheeps on the clean USA replay. The third child
    // reuses a slot after the first leaves the active camera bounds.
    struct Spawn {
        unsigned tick;
        int x, y, vx;
    };
    constexpr Spawn expected[] = {{613, 511, 364, -2048},
                                  {644, 546, 348, -1024},
                                  {861, 759, 396, -1024},
                                  {1586, 1247, 460, -2048},
                                  {1617, 1282, 444, -1024}};
    unsigned created = 0;
    CHECK(s.room().fishZones.size() == 2 && s.fish.capacity() >= s.room().fishCapacity());
    CHECK(s.room().chomps.size() == 3 && s.room().bitePath.size() == 160);
    for (unsigned t = Controls::shoreTicks; t < Controls::shoalTicks; ++t) {
        s.step(Controls::shoalRun(Controls::mummyRunTicks + t));
        hash = towerSample(hash, s);
        auto view = s.camera();
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(s.deaths == deaths && s.atCheckpoint() == (t >= 1792));
        for (auto &f : s.fish) {
            if (f.school && !f.age) {
                CHECK(created < std::size(expected));
                auto child = expected[created++];
                CHECK(t == child.tick && f.body.x == child.x * Body::unit && f.body.y == child.y * Body::unit);
                CHECK(!f.large && f.body.vx == child.vx && !f.body.vy);
            }
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
        if (t == 909) {
            CHECK(hash == 0x24fc5e09u && scroll == 0xacfe84bdu && s.coins == 79 && s.player.grounded);
        }
    }
    CHECK(created == std::size(expected) && hash == 0x4ce19a05u && scroll == 0x55f667c1u);
    CHECK(s.swimming && s.ticks == 1556 && s.fish.size() == 3 && s.seconds() == 266);
    std::cout << "shoal_run_frames=" << Controls::shoalRunTicks << " shoal_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << " generated=" << created << '\n';

    // Two angled coins are already moving at the checkpoint. Continue
    // holding Right to collect one, then take a higher line to miss both.
    CHECK(s.angledCoins.size() == 2 && s.angledCoins.capacity() >= s.room().angledCoins.size());
    auto &first = s.angledCoins[0];
    auto &second = s.angledCoins[1];
    CHECK(first.age == 120 && first.body.x == 5560640 && first.body.y == 1615552 && !first.horizontalFirst);
    CHECK(second.age == 63 && second.body.x == 5905320 && second.body.y == 1664088 && second.horizontalFirst);
    auto checkpointDraws = models.draw(s, s.camera());
    CHECK(std::ranges::any_of(checkpointDraws, [](auto &draw) {
        return draw.anchor[0] == 5905320.f / Body::unit - 1224 && draw.anchor[1] == 1664088.f / Body::unit - 324 &&
               draw.scaleY == 4192.f / Body::unit;
    }));
    for (bool high : {false, true}) {
        if (high) {
            s.restart();
            hash = scroll = 2166136261u;
        }
        for (unsigned t = high ? 0 : Controls::shoalTicks; t < 2040; ++t) {
            auto keys = Controls::shoal(t);
            keys.jump |= high && ((1790 <= t && t < 1803) || (1811 <= t && t < 1823));
            s.step(keys);
            auto view = s.camera();
            hash = towerSample(hash, s);
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
            if (t >= 1790) {
                CHECK(s.coins == 79u + unsigned(!high && t >= 1814));
            }
            if (t == 1814) {
                CHECK(s.angledCoins.size() == (high ? 2u : 1u));
            }
            s.dirty.clear();
        }
        CHECK(s.deaths == deaths && s.atCheckpoint());
        CHECK(hash == (high ? 0x2d281e65u : 0x996038fau));
        CHECK(scroll == (high ? 0x1fc87325u : 0x4fa17f93u));
    }

    // Compare against the original pipe currents. The earlier contact
    // test stays on the bottom while this route starts swimming at 1960.
    s.restart();
    hash = scroll = 2166136261u;
    unsigned bubbles = 2166136261u, random = 2166136261u, shown = 0;
    for (unsigned t = 0; t < Controls::jetsTicks; ++t) {
        s.step(Controls::jets(t));
        hash = towerSample(hash, s);
        auto view = s.camera();
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        if (t >= Controls::shoalTicks) {
            CHECK(s.room().currents.size() == 7 && s.atCheckpoint());
            random = (random ^ s.underwaterRandom.state) * 16777619u;
            // Hash the draw anchors to catch errors in both the physics
            // and culling of the centred 8x8 sprites.
            for (const auto &draw : models.draw(s, view)) {
                CHECK(gpu.coverage.valid(draw));
                if (draw.anchor[3] == 0.72f) {
                    for (unsigned v : {t, unsigned((draw.anchor[0] + view.x) * Body::unit),
                                       unsigned((draw.anchor[1] + view.y) * Body::unit)}) {
                        bubbles = (bubbles ^ v) * 16777619u;
                    }
                    ++shown;
                }
            }
        }
        s.dirty.clear();
    }
    CHECK(s.deaths == deaths && s.swimming && s.ticks == 2756);
    CHECK(s.seconds() == 239 && s.coins == 80);
    CHECK(hash == 0x4d4b7ce5u && scroll == 0xec4c4afbu && random == 0x14b35434u);
    CHECK(shown == 4155 && bubbles == 0x7579019eu);
    std::cout << "jets_run_frames=" << Controls::jetsRunTicks << " jets_hash=" << std::hex << hash
              << " scroll=" << scroll << " bubbles=" << bubbles << std::dec << " visible=" << shown << '\n';

    // The USA trace continues into a fish on update 3032. Compare
    // through the life deduction, before the DS returns to the map.
    hash = scroll = 2166136261u;
    unsigned hitPose = 0, risePose = 0;
    for (unsigned t = Controls::jetsTicks; t < Controls::swimHitTicks - 1; ++t) {
        s.step(Controls::swimHit(t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(s.swimDeathTick() == (t < 3032 ? 0 : t - 3031));
        if (s.dying()) {
            auto draw = models.draw(s, view);
            CHECK(!draw.empty() && gpu.coverage.valid(draw.front()));
            auto &player = draw.front();
            CHECK(player.anchor[3] == 0.25f && player.anchor[2] == 1);
            if (t == 3032) {
                hitPose = player.pose;
                CHECK(s.player.y == 2007552 && !s.player.vy);
            } else if (t == 3063) {
                risePose = player.pose;
                CHECK(s.player.y == 2007552 && s.player.vy == -0x3000 && risePose != hitPose);
            } else if (t < 3067 && t > 3063) {
                CHECK(player.pose == risePose);
            } else if (t == 3067 || t == 3140) {
                CHECK(player.pose != risePose);
            }
            if (t == 3140) {
                CHECK(s.player.vy == Body::unit);
            }
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x2a20b085u && scroll == 0x009e5698u);
    CHECK(s.ticks == 2790 && s.player.x == 10936192 && s.player.y == 2019776);
    CHECK(s.atCheckpoint() && s.deaths == deaths + 1 && s.coins == 80);
    ++deaths;
    s.step({});
    CHECK(s.atCheckpoint() && !s.dying() && !s.swimDeathTick() && !s.ticks);
    CHECK(s.room().address.area == 2 && s.player.x == 5341184 && s.player.y == 2031616);
    CHECK(s.coins == 80 && s.seconds() == 300 && s.completedStars == 14);

    // Hold against the ceiling. The swimming side probe releases one
    // pixel earlier than the standing probe when falling past a corner.
    s.restart();
    hash = scroll = 2166136261u;
    for (unsigned t = 0; t < 900; ++t) {
        bool stroke = t >= 350 && t < 358;
        for (unsigned start :
             {366u, 380u, 395u, 408u, 423u, 438u, 455u, 471u, 488u, 505u, 521u, 539u, 557u, 575u, 593u, 610u}) {
            stroke |= t >= start && t < start + 10;
        }
        s.step(t < 323 ? Controls::shore(t) : Controls{1, false, stroke});
        hash = towerSample(hash, s);
        auto view = s.camera();
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        s.dirty.clear();
    }
    CHECK(hash == 0xde2bfefau && scroll == 0x1003f3aeu && s.deaths == deaths);

    // A high line instead of the dive hits the first large fish.
    s.restart();
    CHECK(s.fish.empty() && !s.swimming && !s.transfers && !s.ticks);
    for (unsigned t = 0; t <= 444; ++t) {
        bool stroke = (337 <= t && t < 377) || (389 <= t && t < 395) || (417 <= t && t < 427) || t >= 444;
        s.step(t < 323 ? Controls::shore(t) : Controls{1, false, stroke});
        CHECK(s.dying() == (t == 444));
        s.dirty.clear();
    }
    CHECK(s.deaths == deaths + 1 && s.player.x == 731824 && s.player.y == 1625392 && s.remainingFixed() == 1210400);

    // Resurface too early into the replacement child, or stay low
    // and collide with the next large fish while walking underwater.
    for (unsigned hit : {990u, 1664u}) {
        s.restart();
        CHECK(s.fishSchools.empty() && !s.atCheckpoint());
        for (unsigned t = 0; t <= hit; ++t) {
            auto keys = Controls::shoal(t);
            if (t >= 910) {
                keys.jump = hit == 990 &&
                            ((918 <= t && t < 929) || (940 <= t && t < 955) || (961 <= t && t < 975) || (980 <= t));
            }
            s.step(keys);
            CHECK(s.dying() == (t == hit));
            s.dirty.clear();
        }
        if (hit == 990) {
            CHECK(s.player.x == 2951200 && s.player.y == 1669136 && s.remainingFixed() == 1160168);
        } else {
            CHECK(s.player.x == 4358464 && s.player.y == 2023424 && s.remainingFixed() == 1098160);
        }
    }

    // USA traces for two captures and a successful escape. Include
    // pitch, yaw and the animation half frame as well as position.
    std::uint32_t chase;
    auto sampleChomp = [&] {
        auto &f = s.chomp;
        CHECK(f.phase != CheepChomp::Waiting);
        for (int value : {f.body.x, f.body.y, f.pitch, f.yaw, int(f.frame)}) {
            chase = (chase ^ std::uint32_t(value)) * 16777619u;
        }
    };
    for (bool land : {false, true}) {
        s.restart();
        deaths = s.deaths;
        hash = scroll = chase = 2166136261u;
        unsigned grab = land ? 4210 : 3302;
        unsigned swallowed = land ? 4229 : 3315;
        unsigned lost = land ? 4294 : 3380;
        unsigned retry = land ? 4414 : Controls::chompTicks - 1;
        for (unsigned t = 0; t < retry; ++t) {
            auto keys = land ? Controls::coast(t) : Controls::chomp(t);
            if (land && t >= 3900) {
                keys = t < 4045 ? Controls{1, false, (t - 3040) % 37 < 10, t >= 4000 ? -1 : 0} : Controls{};
            }
            s.step(keys);
            hash = towerSample(hash, s);
            auto view = s.camera();
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
            if (t >= 2040 && t < lost) {
                sampleChomp();
            }
            CHECK(s.chomp.caught == (t >= grab) && s.chomp.hidden == (t >= grab + 2));
            CHECK((s.chomp.phase == CheepChomp::Swallow) == (t >= swallowed && t < lost));
            CHECK(s.dying() == (t >= lost) && s.deaths == deaths + unsigned(t >= lost));
            if (!land && t == 3054) {
                CHECK(s.swimming && s.player.y == 1703936 && !s.player.vy);
            } else if (!land && t == 3055) {
                CHECK(s.player.y == 1711232 && s.player.vy == 7296);
            } else if (land && t == 3928) {
                CHECK(s.player.grounded && !s.swimming && s.player.vx == 4544);
            } else if (land && t == 3965) {
                CHECK(s.swimming && !s.player.grounded && s.player.vy == -4944);
            }
            if (t + 1 == grab) {
                CHECK(hash == (land ? 0x7bc95036u : 0x25105da9u));
                CHECK(scroll == (land ? 0xd519b46du : 0xca551b0cu));
            }
            s.dirty.clear();
        }
        CHECK(chase == (land ? 0xa8134bc7u : 0x63376bd5u));
        CHECK(hash == (land ? 0x7be95beau : 0xd5836b5bu));
        CHECK(scroll == (land ? 0x22017aadu : 0x67dd163eu));
        s.step({});
        CHECK(s.atCheckpoint() && !s.dying() && !s.ticks && s.seconds() == 300);
        CHECK(s.coins == (land ? 82u : 80u) && s.player.x == 5341184 && s.player.y == 2031616);
        CHECK(s.chomp.phase == CheepChomp::Waiting && !s.chomp.caught && !s.chomp.hidden);
    }

    chase = 2166136261u;
    s.restart();
    deaths = s.deaths;
    hash = scroll = 2166136261u;
    for (unsigned t = 0; t < Controls::coastTicks; ++t) {
        s.step(Controls::coast(t));
        hash = towerSample(hash, s);
        auto view = s.camera();
        if (t >= 2040 && t < 4148) {
            sampleChomp();
        } else {
            CHECK(s.chomp.phase == CheepChomp::Waiting);
        }
        // During the victory zoom the native camera keeps the entire playfield.
        if (t < 4571 || t >= 4755) {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        CHECK(s.cleared() == (t + 1 == Controls::coastTicks));
        CHECK(s.transfers == unsigned(t >= 219) + unsigned(t >= 4148));
        if (t >= 3434 && t <= 3436) {
            // The parent and two children are born on successive updates.
            int offset = int(t) - 3434;
            CHECK(std::ranges::any_of(s.angledCoins, [&](const auto &c) {
                return !c.age && c.body.x == (3336 + 24 * offset) * Body::unit &&
                       c.body.y == (offset == 1 ? 416 : 432) * Body::unit;
            }));
        }
        if (t >= 3000) {
            CHECK(s.coins == 80u + unsigned(t >= 3571) + unsigned(t >= 3824));
        }
        if (t == 4147 || t == 4148) {
            CHECK(view.x == 0 && view.y == 64 && s.room().underwater == (t == 4147));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xc54bb826u && scroll == 0xe1d66811u && chase == 0x0d5e30b4u);
    CHECK(s.deaths == deaths);
    CHECK(s.room().address.area == 1 && s.room().viewId == 1 && s.atCheckpoint());
    CHECK(s.ticks == 4351 && !s.seconds() && s.goal.points == 400 && !s.goal.oneUp);
    CHECK(s.goal.timeBonus == 10650 && s.completedStars == 14 && s.extraLives == 3);
    std::cout << "coast_run_frames=" << Controls::coastRunTicks << " coins=" << s.coins << '\n';
}

static std::uint32_t reefHash(std::uint32_t hash, std::uint32_t value) {
    return (hash ^ value) * 16777619u;
}

// Sample every live bubble independently of the renderer. The visible
// positions must survive plume culling, including the last emissions
// after the switch turns off its jets.
struct CurrentSamples {
    unsigned projected = 0, shown = 0;
    std::uint32_t positions = 2166136261u, random = 2166136261u;
    void sample(const Stage &stage, unsigned t) {
        // Stop at the start of the pipe fade. The DS continues to use
        // its global random stream outside the simulation of this room.
        if (t < 4052) {
            random = reefHash(random, stage.underwaterRandom.state);
        }
        if (t >= 3967) {
            return;
        }
        auto view = stage.camera();
        for (const auto &jet : stage.activeCurrents()) {
            bool visible = jet.visible(jet.origin.x - int(view.x), jet.origin.y - int(view.y));
            for (unsigned i = 0; i < jet.count(); ++i) {
                projected += visible;
                auto p = jet.particle(i, stage.ticks);
                int x = p.column() - int(view.x), y = p.row() - int(view.y);
                if (x > -4 && x < 260 && y > -4 && y < 196) {
                    CHECK(visible);
                    positions = reefHash(reefHash(reefHash(positions, t), x), y);
                    ++shown;
                }
            }
        }
    }
    void check(unsigned count, std::uint32_t expected, unsigned budget) {
        CHECK(shown == count && positions == expected && projected <= budget);
        projected = shown = 0;
        positions = 2166136261u;
    }
};

// Follow the switch detour to the ceiling pipe and clear 3-3 on the beach.
// One route returns to the landing under the staircase. The alternate
// stays on the cap through two launches. Both use the same live handoff.
static void foyerSwitch(Stage &s, Models &models, const Resources &gpu, bool wait) {
    CHECK(s.room().ghostHouse() && !s.canAdvance() && !s.atCheckpoint() && !s.transfers);
    CHECK(s.room().cameraFence && s.room().cameraFence->x == 688 && s.room().cameraFence->y == 1088);
    CHECK(s.sandButtons.size() == 3 && s.dunes.empty() && s.room().sandSwitches.front().event == 2);
    CHECK(s.completedStars == 16 && !s.starCoinMask && s.coins == 9 && s.extraLives == 4);
    unsigned length = wait ? 1430 : Controls::foyerTicks;
    auto deaths = s.deaths;
    std::uint32_t motion = 2166136261u, scroll = motion;
    for (unsigned t = 0; t < length; ++t) {
        s.step(wait && t >= 240 ? Controls{} : Controls::foyer(t));
        auto view = s.camera();
        motion = reefHash(towerSample(motion, s), s.ticks);
        scroll = reefHash(reefHash(scroll, view.x), view.y);
        CHECK(!s.dying() && s.deaths == deaths && s.ticks == t && !s.cleared());
        auto button = s.sandButtons.front();
        CHECK(!s.sandButtons[1].contacts && !s.sandButtons[1].remaining);
        CHECK(!s.sandButtons.back().revealed && !s.timedDoors);
        // Contact starts on the tall cap. Two contacts retract it and
        // the fifth update starts the event. A rider can trigger it again.
        unsigned press = t >= 1349 ? 1383 : t >= 771 ? 805 : 227;
        CHECK(button.contacts == (t < press ? 0u : std::min(5u, t - press + 1)));
        CHECK(button.remaining == (t < press + 4 ? 0u : press + 544 - t));
        if (t == 771 || t == 1349) {
            CHECK(!s.player.grounded && s.player.vy == -6 * Body::unit && s.player.y == 1213 * Body::unit);
        }
        for (auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == (wait ? 0x6ee3f608u : 0xf50b7b9du));
    CHECK(scroll == (wait ? 0xe87a2ce1u : 0x5f81820fu));
}

// Vary jump length and cadence independently of the published replay.
// One leading foot clips the outer corner. Another lands a quarter
// pixel below the step and settles on the following update.
static void stairLandings(Stage &s) {
    auto climb = [&](unsigned ticks, unsigned period, unsigned hold, unsigned count, unsigned motionHash,
                     unsigned scrollHash) {
        s.restart();
        std::uint32_t motion = 2166136261u, scroll = motion;
        for (unsigned t = 0; t < ticks; ++t) {
            auto input = Controls::stairs(t);
            if (t >= 451) {
                input.jump = (t - 451) / period < count && (t - 451) % period < hold;
            }
            s.step(input);
            auto view = s.camera();
            motion = reefHash(towerSample(motion, s), s.ticks);
            scroll = reefHash(reefHash(scroll, view.x), view.y);
            s.dirty.clear();
        }
        CHECK(motion == motionHash && scroll == scrollHash);
    };
    climb(800, 35, 13, 10, 0x9a9ce545u, 0x112fafd9u);
    climb(720, 43, 28, 6, 0x7649c0d5u, 0x7d279f84u);
}

static void climbStairs(Stage &s, Models &models, const Resources &gpu, bool jumpDuringSlide) {
    const auto &room = s.room();
    const auto &t = room.terrain;
    CHECK(room.stairs.event == 2 && room.stairs.cells.size() == 98 && room.stairs.doorSwitch);
    CHECK(*room.stairs.doorSwitch == room.sandSwitches.size() - 1);
    CHECK(room.sandSwitches.back().hidden && room.sandSwitches.back().event == 1);
    // Restart also has to undo the switch while its timer is live.
    s.restart();
    for (auto cell : room.stairs.cells) {
        CHECK(t.cells[cell.row][cell.column] == cell.original);
    }
    s.dirty.clear();
    std::uint32_t motion = 2166136261u, scroll = motion;
    unsigned length = jumpDuringSlide ? 978 : Controls::stairsTicks;
    for (unsigned i = 0; i < length; ++i) {
        auto input = Controls::stairs(i);
        if (jumpDuringSlide && i >= 795) {
            input.jump = i < 819;
        }
        s.step(input);
        auto view = s.camera();
        motion = reefHash(towerSample(motion, s), s.ticks);
        scroll = reefHash(reefHash(scroll, view.x), view.y);
        CHECK(!s.dying() && !s.transfers && !s.cleared() && s.ticks == i);
        CHECK(s.stairs.raised == (i >= 231 && i < 771));
        unsigned phase = i < 247 ? 3 : i < 251 ? 2 : i < 255 ? 1 : i < 787 ? 0 : i < 791 ? 1 : i < 795 ? 2 : 3;
        CHECK(s.stairs.step == phase);
        bool changed = i == 231 || i == 247 || i == 251 || i == 255 || i == 771 || i == 787 || i == 791 || i == 795;
        CHECK((s.dirty.size() >= room.stairs.cells.size()) == changed);
        if (changed) {
            // Hash both 3-character rows in the original BG2 order.
            // The lower and upper panel overlap by one character.
            unsigned first = 0, second = 0;
            for (auto cell : room.stairs.cells) {
                auto id = t.cells[cell.row][cell.column];
                if (cell.original == 0x1b4) {
                    first = id;
                    CHECK(t.flags[id] == (s.stairs.raised ? 0x800000au : 0u));
                } else if (cell.original == 0x1a5) {
                    second = id;
                    CHECK(t.flags[id] == (s.stairs.raised ? 0x10000u : 0x207007u));
                }
            }
            CHECK(first && second);
            std::uint32_t image = 2166136261u;
            for (unsigned q : {0u, 2u}) {
                for (auto tile : {t.panels[first][q], t.panels[first][q + 1], t.panels[second][q + 1]}) {
                    for (unsigned j = 0; j < 64; ++j) {
                        image = reefHash(image, t.characters[(tile & 1023) * 64 + j]);
                    }
                }
            }
            constexpr unsigned images[]{0x543854d9, 0xc3c509ec, 0x67b9dce2, 0x0460ee39};
            CHECK(image == images[phase]);
        }
        if (i == 445 || i == 677) {
            CHECK(s.player.grounded && s.player.y == (i == 445 ? 1152 : 928) * Body::unit);
        }
        if (i == 795 || i == 860) {
            CHECK(s.slipping && s.player.grounded && s.player.vx == 4 * Body::unit);
        }
        for (auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == (jumpDuringSlide ? 0xa553fc2eu : 0x258a78c6u));
    CHECK(scroll == (jumpDuringSlide ? 0xcabb8ff9u : 0x5f14615du));
    CHECK(s.coins == (jumpDuringSlide ? 17u : 19u) && s.completedStars == 16 && !s.starCoinMask);
}

// Sample each active image actor in placement order, including the
// door freeze. Reference values come from the USA cartridge in melonDS.
struct BooSamples {
    std::uint32_t hash = 2166136261u;
    unsigned count = 0;
    void record(const Stage &s, unsigned tick) {
        for (const auto &b : s.boos) {
            if (b.state == Boo::Active) {
                ++count;
                hash = reefHash(hash, tick);
                for (int v :
                     {b.body.x, b.body.y, b.body.vy, b.bob, int(b.phase), int(b.pose), int(b.stop), int(b.turn)}) {
                    hash = reefHash(hash, v);
                }
            }
        }
    }
};

// Run right in the side room. The second block releases a Boo.
// Turn before jumping to draw it away, or jump toward it for a hit.
static void ghostBlock(Stage &s, Models &models, const Resources &gpu) {
    for (bool hit : {false, true}) {
        s.restart();
        BooSamples samples;
        for (unsigned t = 0; t < (hit ? 1521u : 1650u); ++t) {
            auto input = Controls::parlor(t);
            if (t >= 1061 && t < 1420) {
                input = t < 1394 ? Controls{1, true} : Controls{};
            } else if (t >= 1445) {
                bool left = t >= 1508 && t < 1524;
                input = {-int(left), false, hit ? left : t >= 1524 && t < 1550};
            }
            s.step(input);
            if (t >= 1347) {
                CHECK(s.room().ghostSideRoom() && s.hasCourseSprites());
                samples.record(s, t);
                CHECK(s.boos.size() == (t >= 1443 ? 1u : 0u));
                CHECK(s.dying() == (hit && t == 1520));
                for (auto &draw : models.draw(s, s.camera())) {
                    CHECK(gpu.coverage.valid(draw));
                }
            }
            s.dirty.clear();
        }
        CHECK(samples.count == (hit ? 78u : 207u));
        CHECK(samples.hash == (hit ? 0xb9634768u : 0xc8bc1d16u));
    }
}

static Controls secondSwitch(unsigned tick) {
    bool right = tick < 2095 || tick >= 2245;
    return {int(right), right, tick >= 2086 && tick < 2095};
}

// Enter the second side room from the left, near the center and
// from the right. The camera changes under black one tick before
// the room, player and inventory transfer together.
static void secondHouseDoor(Stage &s) {
    struct Entry {
        unsigned press, hold, length, transfer;
        std::uint32_t hash;
    };
    constexpr Entry entries[]{
        {2300, 32, 2640, 2450, 0x66ed30c9u},
        {2305, 85, 2660, 2445, 0xb92b1ec3u},
        {2308, 32, 2648, 2451, 0x65868c9cu},
    };
    for (auto entry : entries) {
        s.restart();
        std::uint32_t hash = 2166136261u;
        for (unsigned i = 0; i < entry.length; ++i) {
            auto input = i < Controls::parlorTicks ? Controls::parlor(i) : secondSwitch(i);
            if (i >= entry.press) {
                input = {0, false, false, -int(i < entry.press + entry.hold)};
            }
            s.step(input);
            if (i >= Controls::parlorTicks) {
                auto view = s.camera();
                hash = reefHash(reefHash(reefHash(towerSample(hash, s), s.ticks), view.x), view.y);
                if (i + 1 == entry.transfer) {
                    CHECK(s.room().ghostHouse() && s.doors == 2 && view.iris() && !view.irisRadius());
                    CHECK(view.x == 1792 && view.y == 512);
                }
                if (i >= entry.transfer) {
                    CHECK(s.room().ghostSideRoom() && s.room().viewId == 2 && s.doors == 3);
                }
            }
            s.dirty.clear();
        }
        CHECK(hash == entry.hash && !s.dying() && s.form == Form::Super && s.coins == 19);
    }
}

// Same hall, three run holds. A one-tick change decides whether
// the player catches the mushroom before turning back to the door.
static void visitParlor(Stage &s, Models &models, const Resources &gpu) {
    struct Visit {
        unsigned hold, length, enterHall;
        std::uint32_t motion, scroll;
    };
    constexpr Visit visits[]{
        {72, 2074, 1754, 0x20b054eeu, 0x73e1bb52u},
        {73, 2074, 1756, 0xe09c7174u, 0x1bc10589u},
        {74, Controls::parlorTicks, 1759, 0xaac9fcfau, 0xa3dd14bcu},
    };
    for (auto v : visits) {
        s.restart();
        s.dirty.clear();
        BooSamples ghosts;
        std::uint32_t motion = 2166136261u, scroll = motion, mushroom = motion;
        for (unsigned i = 0; i < v.length; ++i) {
            auto input = Controls::parlor(i);
            if (i >= 1447 + v.hold && i < 1521) {
                input = {};
            }
            s.step(input);
            auto view = s.camera();
            motion = reefHash(towerSample(motion, s), s.ticks);
            scroll = reefHash(reefHash(scroll, view.x), view.y);
            CHECK(!s.dying() && !s.transfers && !s.cleared());
            CHECK(s.doors == (i < 1187 ? 0u : i < v.enterHall ? 1u : 2u));
            if (s.doors == 1) {
                CHECK(s.room().ghostSideRoom() && s.room().viewId == 1 && view.x == 1792 && !view.y);
            } else {
                CHECK(s.room().ghostHouse());
            }
            if (i == 1187 || i == v.enterHall) {
                CHECK(view.iris() && !view.irisRadius() && s.dirty.empty());
            }
            if (i >= 1435 && i <= 1527) {
                CHECK(s.items.size() == 1 && s.items.front().flung);
                const auto &b = s.items.front().body;
                for (int component : {b.x, b.y, b.vx, b.vy}) {
                    mushroom = reefHash(mushroom, component);
                }
            }
            if (v.hold == 74) {
                ghosts.record(s, i);
            }
            if (i >= Controls::stairsTicks) {
                for (auto &draw : models.draw(s, view)) {
                    CHECK(gpu.coverage.valid(draw));
                }
            }
            s.dirty.clear();
        }
        CHECK(motion == v.motion && scroll == v.scroll && mushroom == 0xe05c4305u);
        if (v.hold == 74) {
            CHECK(ghosts.count == 1542 && ghosts.hash == 0xdf464f01u);
        }
        CHECK(s.form == (v.hold == 72 ? Form::Small : Form::Super));
        CHECK(s.coins == 19 && s.completedStars == 16 && s.extraLives == 4 && !s.starCoinMask);
    }
    // Continue from the benchmark endpoint. The second raised switch
    // blocks a grounded run, then activates on landing from above.
    std::uint32_t cap = 2166136261u;
    BooSamples returning;
    for (unsigned i = Controls::parlorTicks; i < 2330; ++i) {
        s.step(secondSwitch(i));
        auto view = s.camera();
        returning.record(s, i);
        cap = reefHash(reefHash(reefHash(towerSample(cap, s), s.ticks), view.x), view.y);
        if (i < 2086) {
            CHECK(s.player.x == 1816 * Body::unit && !s.player.vx && s.player.grounded);
        }
        if (i == 2121) {
            CHECK(s.sandButtons[1].remaining == 540 && s.stairs.raised);
        }
        s.dirty.clear();
    }
    CHECK(cap == 0x26cdb042u && s.sandButtons[1].remaining == 332);
    CHECK(returning.count == 250 && returning.hash == 0x4e069d64u);
}

// The first and last pumpkin each take two hits. Hash active actors
// left-to-right so placement order and allocation order are irrelevant.
static void visitPumpkins(Stage &s, Models &models, const Resources &gpu) {
    enum class Route { Idle, LateJump, Collect };
    for (Route route : {Route::Idle, Route::LateJump, Route::Collect}) {
        s.restart();
        s.dirty.clear();
        std::uint32_t motion = 2166136261u, patrol = motion;
        BooSamples approach;
        const unsigned end = route == Route::Idle ? 3061u : route == Route::LateJump ? 2970u : Controls::pumpkinTicks;
        for (unsigned t = 0; t < end; ++t) {
            auto input = Controls::pumpkin(t);
            if (route == Route::Idle && t >= 2609) {
                input = {};
            } else if (route == Route::LateJump && t >= 2770) {
                input = {-1, true, t >= 2851 && t < 2941};
            }
            s.step(input);
            if (route == Route::LateJump && t == 2896) {
                // After shrinking against the pumpkin, keep rising without a third stomp.
                CHECK(s.form == Form::Small && s.stomps == 2 && s.player.vy == -15232);
            }
            auto view = s.camera();
            if (t >= 2609) {
                motion = reefHash(reefHash(reefHash(towerSample(motion, s), s.ticks), view.x), view.y);
                for (const auto &draw : models.draw(s, view)) {
                    CHECK(gpu.coverage.valid(draw));
                }
            }
            if (route == Route::Collect && t >= 3097) {
                CHECK(s.facing == 1);
                if (t >= 3260) {
                    approach.record(s, t);
                }
            }
            if (route == Route::Collect && t >= 2609 && t <= 2951) {
                CHECK(s.room().viewId == 2 && s.pumpkins.size() == 4);
                std::array<std::array<int, 9>, 4> active{};
                unsigned count = 0;
                for (auto &p : s.pumpkins) {
                    if (p.active()) {
                        auto &b = p.body;
                        active[count++] = {
                            b.x, b.y, b.vx, b.vy, p.cracked, p.yaw, (p.scale * 0x1200 + 2048) >> 12, p.frame, p.pulse};
                    }
                }
                CHECK(count == (t < 2857 ? 4u : t < 2921 ? 3u : 2u));
                std::sort(active.begin(), active.end());
                for (unsigned i = 4 - count; i < 4; ++i) {
                    for (int v : active[i]) {
                        patrol = reefHash(patrol, v);
                    }
                }
                CHECK(s.starCoinMask == unsigned(t >= 2688));
            }
            s.dirty.clear();
        }
        if (route == Route::Idle) {
            CHECK(s.dying() && s.form == Form::Small && motion == 0xb92b6406u);
        } else if (route == Route::LateJump) {
            CHECK(!s.dying() && motion == 0xa5b2690cu);
        } else {
            CHECK(!s.dying() && s.room().ghostHouse() && s.doors == 4);
            CHECK(s.coins == 27 && s.form == Form::Super && s.stomps == 4 && s.starCoinMask == 1);
            CHECK(motion == 0xcf80215cu);
            CHECK(patrol == 0x77ed93bcu);
            CHECK(approach.count == 40 && approach.hash == 0xd1396a03u);
        }
    }

    // Keep the benchmark endpoint intact. Standing still lets the Boo
    // catch the player, then move once more before the shrink pause.
    Stage idle = s;
    BooSamples encounter;
    std::uint32_t motion = 2166136261u;
    for (unsigned t = Controls::pumpkinTicks; t < 3400; ++t) {
        idle.step({});
        auto view = idle.camera();
        motion = reefHash(reefHash(reefHash(towerSample(motion, idle), idle.ticks), view.x), view.y);
        encounter.record(idle, t);
        CHECK(idle.form == (t < 3359 ? Form::Super : Form::Small));
        idle.dirty.clear();
    }
    CHECK(!idle.dying() && motion == 0x16cbb56eu);
    CHECK(encounter.count == 100 && encounter.hash == 0xc3e0ce8fu);
}

// Leave immediately instead of waiting for the lift. This misses the
// climb, runs into a half-width step, then slides off as the switch expires.
static void missGallery(Stage run) {
    std::uint32_t motion = 2166136261u;
    for (unsigned t = 0; t < 716; ++t) {
        bool left = t < 70 || (t >= 115 && t < 208);
        bool right = (t >= 208 && t < 325) || t >= 517;
        bool jump = (t >= 62 && t < 68) || (t >= 251 && t < 290) || (t >= 292 && t < 384) || (t >= 537 && t < 582);
        run.step({int(right) - int(left), left || right, jump});
        auto view = run.camera();
        motion = reefHash(reefHash(reefHash(towerSample(motion, run), run.ticks), view.x), view.y);
        if (t == 594) {
            CHECK(!run.player.vx && run.player.x > 1840 * Body::unit && run.player.x < 1841 * Body::unit);
        }
        run.dirty.clear();
    }
    CHECK(!run.dying() && run.player.grounded && run.starCoinMask == 1);
    CHECK(motion == 0x8c92f4f5u);
}

// Continue from the fourth door. The lift runs while the player is on
// the floor. Check its phase separately from the rider and camera.
static void visitGallery(Stage &s, Models &models, const Resources &gpu) {
    std::uint32_t motion = 2166136261u, lift = motion;
    for (unsigned t = Controls::pumpkinTicks; t < Controls::galleryTicks; ++t) {
        s.step(Controls::gallery(t));
        auto view = s.camera();
        motion = reefHash(reefHash(reefHash(towerSample(motion, s), s.ticks), view.x), view.y);
        CHECK(s.lifts.size() == 1 && s.lifts[0].active);
        lift = reefHash(lift, s.lifts[0].top());
        CHECK(s.onBoard() == (t >= 3794 && t < 3829));
        CHECK(s.starCoinMask == (t >= 4252 ? 3u : 1u));
        CHECK(!s.dying() && s.doors == 4 && s.form == Form::Super);
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == 0x456cb444u && lift == 0x51565645u);
    CHECK(s.player.grounded && s.camera().x == 1567 && s.camera().y == 832);
}

static void checkTimedDoors(const Course &room, bool visible) {
    unsigned doors = 0;
    for (auto index : room.passages) {
        const auto &entry = room.entrances[index];
        if (entry.timed) {
            ++doors;
            for (unsigned i = 0; i < 6; ++i) {
                auto tile = room.terrain.cells[entry.y / 16 - 2 + i / 2][entry.x / 16 + i % 2];
                CHECK(tile == (visible ? 0x3au + i : 0u));
            }
        }
    }
    CHECK(doors == 2);
}

// Keep leaning against the left wall on the lowered cap. The launch
// hits the ceiling, then lands on the same switch and reopens both
// doors. End with the shared terrain back in its original raised state.
static void waitOnSwitch(Stage run) {
    std::uint32_t motion = 2166136261u;
    for (unsigned t = 746; t < 1360; ++t) {
        run.step({-1, true});
        auto view = run.camera();
        motion = reefHash(reefHash(reefHash(towerSample(motion, run), run.ticks), view.x), view.y);
        bool visible = t < 1247 || t >= 1272;
        CHECK(run.timedDoors == visible);
        CHECK(run.stairs.raised == (t < 1246 || t >= 1271));
        checkTimedDoors(run.room(), visible);
        run.dirty.clear();
    }
    CHECK(motion == 0x979d02e6u && run.stairs.step == 0 && run.player.grounded);
}

// The reference holds Up with ten ticks left on the switch. The door
// freezes its timer, then the camera leads the transfer by one update.
static void visitStairwell(Stage &s, Models &models, const Resources &gpu) {
    const auto &hall = s.room();
    std::uint32_t motion = 2166136261u;
    for (unsigned t = Controls::galleryTicks; t < Controls::stairwellTicks; ++t) {
        unsigned elapsed = t - Controls::galleryTicks;
        if (elapsed == 746) {
            CHECK(s.stairs.step == 0);
            waitOnSwitch(s);
        }
        s.step(Controls::stairwell(t));
        auto view = s.camera();
        motion = reefHash(reefHash(reefHash(towerSample(motion, s), s.ticks), view.x), view.y);
        CHECK(s.timedDoors == (elapsed >= 707 && elapsed < 1385));
        checkTimedDoors(hall, s.timedDoors);
        CHECK(!s.dying() && s.doors == (elapsed < 1385 ? 4u : 5u));
        if (elapsed == 706) {
            CHECK(s.sandButtons.back().remaining == 540 && s.stairs.raised);
        }
        if (elapsed >= 1237 && elapsed < 1385) {
            CHECK(s.sandButtons.back().remaining == 10);
        }
        if (elapsed == 1384) {
            CHECK(s.room().ghostHouse() && view.x == 88 && view.y == 832);
        }
        if (elapsed >= 1385) {
            CHECK(s.room().ghostStairwell() && !s.transfers && !s.stairs.raised);
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == 0xeb020c84u && s.player.grounded);
    CHECK(s.player.x == 216 * Body::unit && s.player.y == 960 * Body::unit);
    CHECK(s.form == Form::Super && s.stomps == 4 && s.starCoinMask == 3 && s.coins == 27);
}

static void castlePlatforms() {
    // Both axes use the same ramp and clamp exactly at the far end.
    // A positive DS Y velocity travels up in course coordinates.
    constexpr int unit = Body::unit;
    for (bool vertical : {false, true}) {
        for (bool reverse : {false, true}) {
            for (bool slow : {false, true}) {
                unsigned settings = 0x1103u | (unsigned(reverse) << 16) | (unsigned(slow) << 24);
                Course::Stone block(96, 112, settings, vertical);
                CHECK(block.width == 64 && block.height == 32 && block.maxSpeed == (slow ? 0x800 : unit));
                int sign = reverse == vertical ? 1 : -1;
                CHECK(block.dx == (vertical ? 0 : sign * 16) && block.dy == (vertical ? sign * 16 : 0));
                MovingStone motion;
                motion.advance(block, 97);
                CHECK(motion.x == 96 * unit && motion.y == 112 * unit);
                int old = 0;
                unsigned turns = 0;
                for (unsigned t = 1; t < 256 && turns < 2; ++t) {
                    motion.advance(block, t + 97);
                    CHECK(vertical ? motion.x == 96 * unit : motion.y == 112 * unit);
                    int offset = sign * (vertical ? motion.y - 112 * unit : motion.x - 96 * unit);
                    int step = std::min(
                        {0x200 + (std::min(old, 16 * unit - old) >> 4), block.maxSpeed, turns ? old : 16 * unit - old});
                    CHECK(offset == old + (turns ? -step : step));
                    old = offset;
                    if (offset == 0 || offset == 16 * unit) {
                        ++turns;
                    }
                }
                CHECK(turns == 2 && !old);
                motion.advance(block, 500);
                motion.phase = -1;
                motion.advance(block, 600);
                CHECK(motion.x == 96 * unit && motion.y == 112 * unit);
            }
        }
    }
}

static void chainChompMotion() {
    constexpr int u = Body::unit;
    for (int side : {-1, 1}) {
        Body player{(128 + side * 76) * u, 160 * u};
        ChainChomp h{{128, 160}};
        CourseRandom random{1};
        CHECK(!h.visible());
        bool taut = false;
        for (int t = 0; t < 512 && h.phase != ChainChomp::Recover; ++t) {
            h.advance(player, random);
            if (h.phase != ChainChomp::Lunge || !h.taut) {
                continue;
            }
            auto [x, y] = h.centre();
            CHECK((x - h.pivot.x) * side > 0);
            int dx = h.pivot.x - 128 * u, dy = h.pivot.y - 158 * u;
            CHECK(std::int64_t(dx) * dx + std::int64_t(dy) * dy <= std::int64_t(60 * u) * (60 * u) + u);
            taut = true;
        }
        CHECK(taut && h.phase == ChainChomp::Recover);
    }
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 384;
    room->spawnX = 128;
    room->spawnY = 88;
    room->posts.push_back({128, 160});
    Stage s(*room);
    s.star = 100;
    for (unsigned strike = 0; strike < 3; ++strike) {
        auto &h = s.chainChomps.front();
        CHECK(h.postHeight() == 49 - int(strike) * 16);
        s.player = {128 * u, h.postTop() - u, 0, 6 * u};
        s.pound = {GroundPound::Phase::Dive};
        for (unsigned i = 1; i <= 8; ++i) {
            s.step({});
            CHECK(h.sink == strike * 8 + i);
        }
    }
    CHECK(s.chainChomps.front().phase == ChainChomp::Released && s.scatterCoins.size() == 3);
    s.restart();
    CHECK(!s.chainChomps.front().sink && s.scatterCoins.empty());
}

static void whirlpoolMotion() {
    for (bool hides : {false, true}) {
        Whirlpool w{{300, 176, hides}};
        w.advance({27, 0});
        CHECK(w.phase == Whirlpool::Waiting);
        w.advance({28, 0});
        CHECK(w.phase == Whirlpool::Pulling && w.timer == 210);
        auto force = [&](int x, int h) { return w.pull(Body{(300 + x) * Body::unit, (176 - h) * Body::unit}); };
        CHECK(force(-24, 0)[0] == 0xe00 && force(24, 0)[0] == -0xe00 && force(25, 0)[1] == 0);
        CHECK(force(29, 16)[1] == 0x1b00 && force(30, 16)[1] == 0 && force(0, 15)[1] == 0x3000);
        for (unsigned i = 0; i < 210; ++i) {
            w.advance({28, 0});
        }
        CHECK(w.phase == Whirlpool::Shrinking && !force(0, 0)[1]);
        for (unsigned i = 0; i < 100 && w.phase == Whirlpool::Shrinking; ++i) {
            w.advance({28, 0});
        }
        CHECK(w.phase == Whirlpool::Resting && w.scale == (hides ? 0 : 0x200) && w.timer == 240);
        for (unsigned i = 0; i < 240; ++i) {
            w.advance({28, 0});
        }
        CHECK(w.phase == Whirlpool::Growing && !force(0, 0)[1]);
        for (unsigned i = 0; i < 100 && !w.active(); ++i) {
            w.advance({28, 0});
        }
        CHECK(w.phase == Whirlpool::Waiting && w.scale == Whirlpool::full);
    }
    for (bool large : {false, true}) {
        Fish fish{};
        fish.phase = Fish::Cruise;
        fish.large = large;
        Body target{80 * Body::unit, 20 * Body::unit};
        fish.pursue(1, target);
        CHECK(fish.phase == Fish::Homing);
        fish.pursue(2, target);
        CHECK(fish.body.vx > 0 && fish.body.vy > 0);
        target.x = fish.body.x + 100 * Body::unit;
        fish.pursue(3, target);
        CHECK(fish.phase == (large ? Fish::Turning : Fish::Homing));
        target.x = -Body::unit;
        fish.pursue(4, target);
        CHECK(fish.phase != Fish::Homing);
    }
}
static void firebarMotion() {
    constexpr int unit = Body::unit;
    Course::Firebar bar{128, 96, 256, 3, false};
    FirebarMotion spin{};
    auto hit = [&](int dx, int dy) {
        return spin.touches(bar, (128 + dx) * unit, (96 + dy) * unit, 4 * unit, 6 * unit);
    };
    CHECK(!hit(0, 0));
    spin.advance(bar, {0, 0});
    CHECK(spin.active && !spin.age && bar.flames() == 4);
    CHECK(hit(0, 13) && !hit(0, 14));
    CHECK(hit(43, 0) && !hit(44, 0) && !hit(-36, 0));
    for (unsigned t = 0; t < 64; ++t) {
        spin.advance(bar, {0, 0});
    }
    CHECK(hit(0, -36) && !hit(0, 36) && !hit(36, 0));
    bar.step = -256;
    CHECK(!hit(0, -36) && hit(0, 36));
    bar.opposite = true;
    CHECK(bar.flames() == 7 && hit(0, -36));
    spin.advance(bar, {377, 0});
    CHECK(!spin.active && !spin.age && !hit(0, 0));
    spin.advance(bar, {376, 0});
    CHECK(hit(-36, 0) && !spin.age);
    spin.age = 65535;
    spin.advance(bar, {0, 0});
    CHECK(!spin.age && hit(36, 0));
}

static void swimmerMotion() {
    // Lower the head, then reverse the animation before it finishes.
    constexpr int u = Body::unit;
    Course::SwampPath path{};
    path.points = {{0, 0, u, 0, 0}, {u, 0, u, 0, 1}, {9 * u, 0, u, 0, 2}, {18 * u, 0, 0, 0, 0}};
    Stage::Dossy d;
    d.advance(path, true, false);
    for (int i = 0; i < 8; ++i) {
        d.advance(path, true, false);
    }
    CHECK(d.lowered && d.clip == 2 && d.frame == 8);
    d.advance(path, true, false);
    CHECK(!d.lowered && d.reverse && d.clip == 2 && d.frame == 7);
    for (int i = 0; i < 7; ++i) {
        d.advance(path, true, false);
    }
    CHECK(!d.reverse && !d.clip && !d.frame);
    // An active boost overrides the raise cue. A second pound during
    // the boost must not restart its timer.
    d = {};
    d.advance(path, true, false);
    for (int i = 0; i < 10; ++i) {
        d.advance(path, true, true);
    }
    CHECK(!d.lowered && d.clip == 2 && d.boost == 291);
}

static void logMotion() {
    // WMaruta accelerates faster after crossing speed 0x80. Stepping
    // off restores the line but preserves the roll and its momentum.
    RollingLog log;
    CHECK(log.advance(true) && log.sum == 2 && log.speed == 2);
    CHECK(log.advance(false) && !log.sum && log.speed == 126 && log.angle == 128);
    CHECK(log.advance(true) && log.speed == 130 && log.sum == 130);
    log = {};
    for (int i = 0; i < 115; ++i) {
        CHECK(log.advance(true));
    }
    CHECK(log.sum < 0x4000 && log.height() > 0);
    CHECK(!log.advance(true) && log.sum >= 0x4000);
    CHECK(log.advance(false) && log.height() == 32 * Body::unit);
}

static void skewerMotion() {
    // Group 1 reverses 27 entries, skipping the table's padding word.
    // The two short pillars in the shaft travel 7/16 of a full stroke.
    Course::Skewer side{128, 96, 30, 30, false, false, true, true, 7};
    constexpr int scale = Body::unit;
    CHECK(side.extension(0) == 7 * scale / 2 && side.extension(26) == 112 * scale);
    CHECK(side.extension(56) == 112 * scale && side.extension(57) == 217 * scale / 2);
    CHECK(!side.extension(83) && !side.extension(113) && side.extension(114) == side.extension(0));
    for (bool left : {false, true}) {
        side.negative = left;
        auto contact = [&](int depth, int dy) {
            int x = 96 + (left ? 1 : -1) * (depth - 4);
            return side.touches(96 * scale, x * scale, (134 + dy) * scale, 4 * scale, 12 * scale);
        };
        CHECK(!contact(0, 0) && contact(1, 0));
        CHECK(contact(12, 13) && !contact(12, 14));
        CHECK(contact(17, -34) && !contact(17, -35));
        CHECK(contact(439, 0) && !contact(440, 0));
    }
    TiltPlatform deck;
    deck.advance(true, 72);
    CHECK(!deck.angle && !deck.offset && deck.acceleration == 54 && deck.force == -0x155);
    deck.advance(false, 0);
    CHECK(deck.angle == 53 && deck.offset == -0x155 && deck.velocity == -330);

    constexpr int u = Body::unit;
    Course::Skewer spike{128, 352, 128, 128, false, false};
    CHECK(spike.extension(0) == u && spike.extension(47) == 256 * u);
    CHECK(spike.extension(176) == 256 * u && spike.extension(177) == 256 * u - 9532);
    CHECK(spike.extension(285) == 256 * u - 109 * 9532);
    CHECK(!spike.extension(286) && !spike.extension(413) && spike.extension(414) == u);
    spike.startRetracted = true;
    CHECK(!spike.extension(127) && spike.extension(128) == u);
    for (bool up : {false, true}) {
        spike.negative = up;
        auto hit = [&](int dx, int depth) {
            int tip = 416 * u;
            int feet = tip + (up ? depth : 12 - depth) * u;
            return spike.touches(tip, (128 + dx) * u, feet, 4 * u, 12 * u);
        };
        CHECK(!hit(0, 0) && hit(0, 1));
        CHECK(hit(12, 8) && !hit(13, 8) && !hit(-13, 8));
        CHECK(hit(32, 17) && !hit(33, 17));
        CHECK(hit(0, 443) && !hit(0, 444));
    }
}

static void patrolMotion() {
    constexpr int u = Body::unit;
    WhompPatrol guard;
    guard.start(300 * u, 0);
    CHECK(guard.left && guard.velocity() == -0x400 && guard.yaw == -0x2000);
    guard.advance(0, true);
    CHECK(guard.x == 300 * u && guard.state == WhompPatrol::Turn && !guard.velocity());
    for (int i = 0; i < 16; ++i) {
        guard.advance(0, false);
    }
    CHECK(!guard.left && guard.yaw == 0x2000 && guard.state == WhompPatrol::Walk);
    // The player approaches from behind. Turn before charging.
    guard.advance(200 * u, false);
    CHECK(guard.state == WhompPatrol::Turn && guard.chaseAfterTurn);
    for (int i = 0; i < 16; ++i) {
        guard.advance(200 * u, false);
    }
    CHECK(guard.state == WhompPatrol::Chase && guard.velocity() == -u);
    guard.advance(guard.x - 65 * u, false);
    CHECK(guard.state == WhompPatrol::Chase);
    guard.advance(guard.x - 64 * u, false);
    CHECK(guard.state == WhompPatrol::Attack && guard.motion.phase == Whomp::Jump);
    int stationary = guard.x;
    for (unsigned i = 0; i < 397; ++i) {
        guard.advance(0, false);
    }
    CHECK(guard.state == WhompPatrol::Walk && guard.x == stationary && !guard.walk);
}

static void whompMotion() {
    Whomp w;
    w.advance(72 * Body::unit);
    CHECK(w.phase == Whomp::Waiting && !w.solid());
    std::array<bool, Whomp::poseCount> seen{};
    for (int t = 0; t <= 398; ++t) {
        w.advance(t ? 100 * Body::unit : 72 * Body::unit - 1);
        CHECK(w.pose() >= 0 && w.pose() < Whomp::poseCount);
        seen[w.pose()] = true;
        CHECK(w.solid() == (t >= 41 && t < 302));
        if (t == 28) {
            CHECK(w.phase == Whomp::Jump && w.vy == 0 && w.offset == -0x16500);
        } else if (t == 45) {
            CHECK(w.phase == Whomp::Down && !w.offset && w.drawOffset() == -0x6800);
        } else if (t == 302) {
            CHECK(w.phase == Whomp::Rise && !w.tick);
        }
    }
    CHECK(std::ranges::all_of(seen, [](bool visited) { return visited; }));
    CHECK(w.phase == Whomp::Waiting && !w.drawOffset());
}

static Address skipperPass(Stage &s, Models &models, const Resources &gpu, bool linked) {
    auto deaths = s.deaths;
    auto stomps = s.stomps;
    unsigned hash = 2166136261u, actions = 0;
    auto mix = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned t = Controls::castleGateTicks; t < Controls::skipperTicks; ++t) {
        s.step(Controls::skipper(t));
        CHECK(!s.dying() && !s.transform);
        const auto &k = s.skipper;
        if (t < 2262) {
            CHECK(s.room().skewerHall() && k.phase == Skipper::Absent);
        } else {
            CHECK(s.room().skipperRoom() && s.waterLevel() == 352);
            if (t == 2262) {
                auto &arena = *s.room().skipperArena;
                CHECK(arena.home.x == 848 && arena.home.y == 384 && arena.left == 512);
                CHECK(arena.marker.x == 744 && arena.marker.y == 304 && arena.trigger == 625);
                CHECK(s.player.column() == 184 && s.player.row() == 336);
            }
        }
        CHECK(k.damage == (t < 3001 ? 0u : t < 3974 ? 30u : t < 4543 ? 60u : 90u));
        if (k.phase == Skipper::Fight) {
            CHECK(s.camera().x == 512);
            if (t == 2957) {
                auto miss = s;
                for (unsigned j = 0; j < 60 && !miss.dying() && !miss.transform; ++j) {
                    miss.step({});
                }
                CHECK(linked ? bool(miss.transform) : miss.dying());
            }
        }
        if (t == 4702) {
            CHECK(k.phase == Skipper::Key && !k.frame);
        }
        if (t == 4767) {
            CHECK(k.phase == Skipper::Victory && !k.frame);
        }
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(k.phase);
        mix(k.frame);
        mix(k.damage);
        mix(k.active);
        mix(k.order);
        mix(k.index);
        mix(k.timer);
        mix(k.key.x);
        mix(k.key.y);
        for (auto &f : k.fish) {
            mix(f.body.x);
            mix(f.body.y);
            mix(f.state);
            mix(f.yaw);
        }
        if (k.active < Skipper::none) {
            actions |= 1u << k.active;
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xbf0e5806u && actions == 15 && s.skipper.created == 3);
    CHECK(s.cleared() && !s.seconds() && s.goal.timeBonus && s.stomps == stomps + 3);
    CHECK(s.player.column() == 1029 && s.player.row() == 336 && s.deaths == deaths);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 41u : 13u));
    CHECK(s.completedStars == (linked ? 18u : 0u) && !s.starCoinMask);
    return s.room().address;
}

static Address castleGatePass(Stage &s, Models &models, const Resources &gpu, bool linked) {
    const auto &room = s.room();
    CHECK(room.pendulum && room.pendulum->x == 2288 && room.pendulum->y == 336 && room.pendulum->units == 5);
    CHECK(room.whompPatrol && room.whompPatrol->x == 2424 && room.whompPatrol->y == 464);
    CHECK(s.guard.state == WhompPatrol::Hidden);
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned t = Controls::whompsTicks; t < Controls::castleGateTicks; ++t) {
        s.step(Controls::castleGate(t));
        CHECK(!s.dying() && !s.transform && s.atCheckpoint());
        auto &line = s.pendulum;
        auto &guard = s.guard;
        CHECK(bool(line.grip) == (t >= 1248 && t < 1280));
        if (t == 1230) {
            CHECK(guard.state == WhompPatrol::Walk);
            auto hit = s;
            hit.player = {guard.x, 464 * Body::unit, 0, 0, true};
            hit.step({});
            CHECK(hit.dying() == !linked && hit.form == Form::Small);
            CHECK(!linked || (hit.transform && hit.protection));
            auto invincible = s;
            invincible.player = {guard.x, 464 * Body::unit, 0, 0, true};
            invincible.star = 100;
            for (int i = 0; i < 4; ++i) {
                invincible.step({});
            }
            CHECK(invincible.guard.motion.phase == Whomp::Broken && invincible.scatterCoins.size() == 4);
            CHECK(invincible.scatterCoins.front().body.x < guard.x);
        } else if (t == 1280) {
            CHECK(line.heldTicks == 32 && line.dx == 3252);
        } else if (t == 1300) {
            CHECK(guard.state == WhompPatrol::Attack && guard.motion.phase == Whomp::Jump);
        } else if (t == 1345) {
            CHECK(guard.motion.phase == Whomp::Down && guard.motion.solid());
            auto rider = s;
            rider.player = {guard.x, 443 * Body::unit, 0, 2 * Body::unit};
            rider.step({});
            CHECK(rider.player.grounded && rider.player.y == 444 * Body::unit);
        }
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(line.grip);
        mix(line.dx);
        mix(line.phase);
        mix(guard.x);
        mix(guard.yaw);
        mix(guard.walk);
        mix(guard.state);
        mix(guard.motion.pose());
        mix(guard.motion.offset);
        for (unsigned j = 0; j < s.skewers.count; ++j) {
            mix(s.skewers.tips[j]);
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(hash == (linked ? 0x03845569u : 0x98dc574au));
    CHECK(s.player.column() == 3608 && s.player.row() == 480 && !s.player.vx && s.player.grounded);
    CHECK(!s.cleared() && s.seconds() == 454 && s.coins == (linked ? 41u : 13u));
    CHECK(s.form == (linked ? Form::Super : Form::Small) && !s.starCoinMask);
    CHECK(s.completedStars == (linked ? 18u : 0u) && !s.pendulum.active && s.guard.state == WhompPatrol::Hidden);
    auto exit = skipperPass(s, models, gpu, linked);
    // The caller also runs the hall checkpoint retry on a copy of
    // this stage. Undo both rooms' tile writes before that replay.
    s.restart();
    CHECK(s.room().skewerHall() && s.skipper.phase == Skipper::Absent);
    return exit;
}

static Address whompPass(Stage s, Models &models, const Resources &gpu, bool linked) {
    constexpr int u = Body::unit;
    CHECK(s.whomps.size() == 3 && s.room().whomps[0].x == 1528 && s.room().whomps[2].y == 480);
    auto contact = s;
    contact.player = {1528 * u, 464 * u, 0, 0, true};
    for (int t = 0; t < 42; ++t) {
        contact.step({});
        CHECK(!contact.dying() && !contact.transform);
    }
    contact.step({});
    CHECK(contact.dying() == !linked && contact.form == Form::Small);
    CHECK(!linked || (contact.transform && contact.protection));

    // A flat back supports ordinary landings. A dive destroys the
    // enemy and emits four individually simulated coins.
    auto landing = s;
    landing.whomps[0].phase = Whomp::Down;
    landing.player = {1528 * u, 448 * u, 0, 2 * u};
    landing.step({});
    CHECK(landing.player.grounded && landing.player.y == 464 * u - 9 * 0x1a00);
    landing.player = {1528 * u, 425 * u};
    landing.step({});
    for (int i = 0; i < 100; ++i) {
        landing.step({0, false, false, 1});
        if (i >= 25 && i <= 28) {
            CHECK(landing.whomps[0].phase == Whomp::Broken && landing.scatterCoins.size() == unsigned(i - 24));
        }
        for (const auto &actor : models.draw(landing, landing.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(landing.coins > s.coins && landing.scatterCoins.size() + landing.coins == s.coins + 4);
    landing.restart();
    CHECK(landing.scatterCoins.empty() && landing.whomps[0].phase == Whomp::Waiting);

    unsigned hash = 2166136261u;
    auto mix = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned t = Controls::skewerTicks; t < Controls::whompsTicks; ++t) {
        s.step(Controls::whomps(t));
        CHECK(!s.dying() && !s.transform && s.atCheckpoint());
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        for (auto &w : s.whomps) {
            mix(w.pose());
            mix(w.drawOffset());
            mix(w.solid());
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x1f8b4c7du && !s.cleared() && s.seconds() == 475);
    CHECK(s.player.column() == 1919 && s.player.row() == 384 && s.player.grounded);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 33u : 6u));
    return castleGatePass(s, models, gpu, linked);
}

static Address skewerPass(Stage &s, Models &models, const Resources &gpu, bool linked) {
    auto deaths = s.deaths;
    const auto &room = s.room();
    CHECK(room.skewerHall() && room.skewers.size() == 16 && room.dryBones.size() == 1);
    CHECK(std::ranges::count(room.skewers, true, &Course::Skewer::negative) == 5);
    CHECK(room.water && room.water->level == 496 && room.checkpoint && room.checkpoint->line == 1376);
    CHECK(s.skewers.count == 1 && !s.skewers.age[0] && s.skewers.tips[0] == 352 * Body::unit);
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned t = 0; t < Controls::skewerTicks; ++t) {
        s.step(Controls::skewers(t));
        CHECK(!s.dying() && s.deaths == deaths && s.atCheckpoint() == (t >= 947));
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(s.skewers.count);
        for (unsigned j = 0; j < s.skewers.count; ++j) {
            mix(s.skewers.tips[j]);
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(hash == (linked ? 0x2145d15cu : 0x6031eb72u));
    CHECK(!s.cleared() && s.player.x == 5787471 && s.player.row() == 448 && s.seconds() == 479);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 33u : 6u));
    CHECK(s.completedStars == (linked ? 18u : 0u) && !s.starCoinMask);
    return whompPass(s, models, gpu, linked);
}

static void skewerRetry(const Cartridge &cart) {
    Level level(cart, {3, 9, 1});
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    skewerPass(s, models, gpu, false);
    // Turn back under the last ceiling skewer before the checkpoint.
    for (unsigned t = 0; t <= 110; ++t) {
        s.step({-1, true, t >= 43 && t < 58});
        CHECK(s.dying() == (t == 110));
    }
    for (int i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.deaths == 1 && s.atCheckpoint() && s.player.column() == 1352 && s.coins == 6);
    CHECK(!s.skewers.age[0] && s.skewers.first == 5 && s.skewers.count == 2);
    s.restart();
    CHECK(!s.skewers.first && !s.skewers.age[0] && !s.atCheckpoint() && !s.coins);
    for (unsigned t = 0; t <= 84; ++t) {
        s.step({1, true, t >= 27 && t < 35});
        CHECK(s.dying() == (t == 84));
    }
}

// Continue the stairwell replay to the normal Ghost House exit. The
// reference is the USA cartridge after the preceding 19 normal clears.
static Address hauntClear(Stage &s, Models &models, const Resources &gpu) {
    const auto &room = s.room();
    CHECK(room.ghostStairwell() && room.walking.upper == 104 && room.walking.lower == 128);
    CHECK(room.stairs.event == 14 && !room.stairs.doorSwitch && !room.stairs.cells.empty());
    CHECK(room.sandSwitches.size() == 1 && room.sandSwitches.front().event == room.stairs.event);
    CHECK(room.sandSwitches.front().x == 528 && room.sandSwitches.front().y == 944);
    std::uint32_t motion = 2166136261u, scroll = motion;
    for (unsigned t = Controls::stairwellTicks; t < Controls::hauntTicks; ++t) {
        unsigned elapsed = t - Controls::stairwellTicks;
        s.step(Controls::haunt(t));
        auto view = s.camera();
        motion = reefHash(towerSample(motion, s), s.ticks);
        // The DS zooms in during the pose. Native retains the complete 4:3 view.
        if (elapsed < 1270 || elapsed >= 1454) {
            scroll = reefHash(reefHash(scroll, view.x), view.y);
        }
        CHECK(!s.timedDoors && !s.dying() && s.doors == (elapsed < 679 ? 5u : 6u));
        CHECK(s.stairs.raised == (elapsed >= 164 && elapsed < 679));
        if (elapsed == 160) {
            CHECK(s.player.y == 944 * Body::unit && s.sandButtons.front().contacts == 1);
        }
        if (elapsed == 164) {
            CHECK(s.sandButtons.front().remaining == 540 && s.stairs.step == 3);
        }
        if (elapsed == 540) {
            CHECK(s.player.grounded && s.stairs.step == 0 && s.player.y == 496 * Body::unit);
        }
        if (elapsed == 679) {
            CHECK(s.room().ghostExit() && s.room().goal && !s.room().goal->secret);
            CHECK(s.room().viewId == 0 && s.room().goal->x == 1456 && s.room().goal->y == 176);
            CHECK(s.door.exitWait == 162 && s.sandButtons.empty() && view.x == 1024 && view.y == 32);
            for (auto cell : room.stairs.cells) {
                CHECK(room.terrain.cells[cell.row][cell.column] == cell.original);
            }
        }
        CHECK(s.cleared() == (t + 1 == Controls::hauntTicks));
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == 0x7b436caeu && scroll == 0x4ab13728u);
    CHECK(s.ticks == 5642 && !s.remainingFixed() && !s.transfers && !s.atCheckpoint());
    CHECK(s.form == Form::Super && s.coins == 27 && s.stomps == 4 && s.extraLives == 5);
    CHECK(s.goal.oneUp && !s.goal.points && s.goal.timeBonus == 14200);
    CHECK(s.completedStars == 16 && s.starCoinMask == 3 && s.camera().x == 1430 && s.camera().y == 32);
    std::cout << "haunt_run_frames=" << Controls::hauntRunTicks << " doors=" << s.doors << " coins=" << s.coins
              << " time_bonus=" << s.goal.timeBonus << '\n';
    return s.room().address;
}

// Use the original approach to each landing, then keep holding Right
// through the door. The reference hashes include the clock, inventory,
// camera and the first steps after the reveal, or the fall on a miss.
static void runningDoors(Stage &stage) {
    auto check = [&](bool lower, unsigned up, Controls input, unsigned contact, unsigned transfer, unsigned end,
                     std::uint32_t expected) {
        stage.restart();
        auto route = lower ? Controls::shortcut : Controls::stairwell;
        for (unsigned t = 0; t < Controls::galleryTicks + 1220; ++t) {
            stage.step(route(t));
            stage.dirty.clear();
        }
        CHECK(stage.room().ghostHouse() && stage.timedDoors);
        std::uint32_t motion = 2166136261u;
        for (unsigned t = 1220; t < end; ++t) {
            stage.step(t < up ? Controls{1, true} : input);
            auto view = stage.camera();
            motion = reefHash(reefHash(reefHash(towerSample(motion, stage), stage.ticks), view.x), view.y);
            CHECK(stage.door.entering == (t >= contact && t < transfer));
            CHECK(stage.doors == (transfer && t >= transfer ? 5u : 4u));
            stage.dirty.clear();
        }
        CHECK(motion == expected);
        CHECK(!stage.timedDoors && !stage.dying());
        if (transfer) {
            CHECK(lower ? stage.room().ghostExit() && stage.room().viewId == 1 : stage.room().ghostStairwell());
        } else {
            CHECK(stage.room().ghostHouse());
        }
    };
    constexpr Controls runUp{1, true, false, -1};
    check(false, 1232, runUp, 1235, 1387, 1545, 0xe209652fu);
    check(true, 1220, runUp, 1228, 1378, 1570, 0xc34a5895u);
    // The last contact succeeds. One update later the art is still
    // visible but neither a running nor a stationary input can enter.
    check(false, 1244, runUp, 1244, 1384, 1545, 0x4922521eu);
    check(false, 1245, runUp, 0, 0, 1545, 0x6eefc86du);
    check(false, 1245, {0, false, false, -1}, 0, 0, 1477, 0x76a579ffu);
    check(false, 1233, {1, true, true, -1}, 0, 0, 1438, 0xf3118dbcu);
}

// Play the other exit from the same course entrance. Both flagpoles
// clear the same course slot and share an area but use different views.
static void shortcutClear(Stage &stage, Models &models, const Resources &gpu) {
    auto deaths = stage.deaths;
    stage.restart();
    stage.dirty.clear();
    std::uint32_t motion = 2166136261u, scroll = motion;
    for (unsigned t = 0; t < Controls::shortcutTicks; ++t) {
        stage.step(Controls::shortcut(t));
        auto view = stage.camera();
        if (t >= Controls::galleryTicks + 746) {
            motion = reefHash(towerSample(motion, stage), stage.ticks);
            // Skip only the reference victory zoom, as at the normal exit.
            if (t < 6255 || t >= 6439) {
                scroll = reefHash(reefHash(scroll, view.x), view.y);
            }
        }
        CHECK(stage.cleared() == (t + 1 == Controls::shortcutTicks));
        for (const auto &draw : models.draw(stage, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        stage.dirty.clear();
    }
    CHECK(motion == 0x425d1423u && scroll == 0xaddfc4beu);
    CHECK(stage.room().ghostExit() && stage.cleared() && !stage.transfers && stage.doors == 5);
    CHECK(stage.room().viewId == 1 && stage.room().goal && stage.room().goal->secret);
    CHECK(stage.goal.points == 200 && !stage.goal.oneUp && stage.goal.timeBonus == 14950);
    CHECK(stage.player.x == 744 * Body::unit && stage.player.y == 224 * Body::unit);
    CHECK(stage.form == Form::Super && stage.ticks == 4950 && !stage.remainingFixed());
    CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.starCoinMask == 3);
    CHECK(stage.stomps == 4 && stage.extraLives == 4 && stage.deaths == deaths && !stage.atCheckpoint());
    std::cout << "shortcut_frames=" << Controls::shortcutTicks << " doors=" << stage.doors
              << " time_bonus=" << stage.goal.timeBonus << '\n';
}

static std::array<Address, 3> lagoonClear(Stage &run, Models &models, const Resources &gpu, CurrentSamples &jets) {
    auto deaths = run.deaths;
    std::uint32_t motion = 2166136261u, scroll = motion;
    CHECK(run.room().waterSwitch && run.room().waterSwitch->event);
    for (unsigned t = Controls::surgeTicks; t < Controls::lagoonTicks; ++t) {
        run.step(Controls::lagoon(t));
        auto view = run.camera();
        // The DS unloads its player for one update on the room change.
        if (t != 4076) {
            motion = reefHash(towerSample(motion, run), run.ticks);
        } else {
            CHECK(run.player.x == 272 * Body::unit && run.player.y == 242 * Body::unit);
        }
        // As in 3-1, native keeps the full view during the victory zoom.
        if (t < 4510 || t >= 4694) {
            scroll = reefHash(reefHash(scroll, view.x), view.y);
        }
        jets.sample(run, t);
        CHECK(run.currentPause == (t >= 2692 && t < 3232 ? 3232 - t : 0));
        CHECK(run.switchContacts == (t >= 2689 && t < 3232 ? std::min(5u, t - 2688) : 0));
        if (t >= 2732 && t < 3232) {
            for (const auto &jet : run.activeCurrents()) {
                CHECK(jet.origin.event != run.room().waterSwitch->event || !jet.count());
            }
        }
        CHECK(run.deaths == deaths && !run.dying() && run.atCheckpoint() && run.starCoinMask == 1);
        CHECK(run.transfers == 1u + (t >= 4076) && run.room().address.area == (t < 4076 ? 2u : 1u));
        CHECK(run.cleared() == (t + 1 == Controls::lagoonTicks));
        for (auto &draw : models.draw(run, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        run.dirty.clear();
    }
    jets.check(4388, 0xac30adb6u, 5558);
    CHECK(motion == 0xe10917c3u && scroll == 0x73102d59u && jets.random == 0xad52408eu);
    CHECK(run.room().reefCourse() && run.room().viewId == 1 && run.coins == 9 && run.extraLives == 4);
    CHECK(run.ticks == 4299 && !run.remainingFixed() && run.completedStars == 15);
    CHECK(run.goal.timeBonus == 20700 && run.goal.points == 200 && !run.goal.oneUp);
    std::cout << "lagoon_run_frames=" << Controls::lagoonRunTicks << " coins=" << run.coins << '\n';
    auto exit = run.room().address;
    CHECK(Controls::startsNextCourse(Controls::lagoonRunTicks) && run.advance());
    foyerSwitch(run, models, gpu, true);
    run.restart();
    run.dirty.clear();
    foyerSwitch(run, models, gpu, false);
    std::cout << "foyer_run_frames=" << Controls::foyerRunTicks << " coins=" << run.coins << '\n';
    stairLandings(run);
    climbStairs(run, models, gpu, true);
    climbStairs(run, models, gpu, false);
    std::cout << "stairs_run_frames=" << Controls::stairsRunTicks << " coins=" << run.coins << '\n';
    CHECK(run.room().boos.size() == 6);
    ghostBlock(run, models, gpu);
    secondHouseDoor(run);
    visitParlor(run, models, gpu);
    std::cout << "parlor_run_frames=" << Controls::parlorRunTicks << " doors=" << run.doors << " coins=" << run.coins
              << '\n';
    visitPumpkins(run, models, gpu);
    std::cout << "pumpkin_run_frames=" << Controls::pumpkinRunTicks << " doors=" << run.doors << " coins=" << run.coins
              << '\n';
    missGallery(run);
    visitGallery(run, models, gpu);
    std::cout << "gallery_run_frames=" << Controls::galleryRunTicks << " doors=" << run.doors << " coins=" << run.coins
              << '\n';
    visitStairwell(run, models, gpu);
    std::cout << "stairwell_run_frames=" << Controls::stairwellRunTicks << " doors=" << run.doors
              << " coins=" << run.coins << '\n';
    auto normal = hauntClear(run, models, gpu);
    Stage corridor = run;
    CHECK(corridor.canAdvance() && corridor.advance());
    auto waterExit = skewerPass(corridor, models, gpu, true);
    runningDoors(run);
    shortcutClear(run, models, gpu);
    CHECK(!run.canAdvance() && !run.advance());
    return {exit, normal, waterExit};
}

// Continue from the clear without disturbing the alternate Tower inputs.
// Hash fixed12 movement, camera and unscaled animation against melonDS.
static std::array<Address, 3> swimReef(Stage s, Models &models, const Resources &gpu) {
    CHECK(Controls::startsNextCourse(Controls::tower3RunTicks) && s.advance());
    CHECK(s.room().reefCourse() && s.room().address.area == 1 && !s.canAdvance());
    CHECK(s.room().water && s.waterLevel() == 192 && s.room().water->alpha == 21);
    CHECK(!s.room().underwater && !s.atCheckpoint() && s.bloopers.empty());
    CHECK(s.coins == 93 && s.extraLives == 3 && s.completedStars == 15);
    unsigned deaths = s.deaths;
    std::uint32_t motion = 2166136261u, scroll = motion, patrol = motion;
    for (unsigned t = 0; t < Controls::reefTicks; ++t) {
        s.step(Controls::reef(t));
        auto view = s.camera();
        motion = reefHash(towerSample(motion, s), s.ticks);
        scroll = reefHash(reefHash(scroll, view.x), view.y);
        CHECK(s.deaths == deaths && !s.dying() && !s.cleared());
        CHECK(s.coins == 93u + (t >= 479) && s.transfers == unsigned(t >= 268));
        if (t == 267) {
            CHECK(view.x == 1024 && view.y == 64 && !s.room().underwater);
        }
        if (t == 268) {
            CHECK(!view.x && !view.y && s.player.x == 96 * Body::unit && s.player.y == 62 * Body::unit);
            CHECK(s.room().underwater && s.room().address.area == 2 && !s.room().water);
            CHECK(s.room().bloopers.size() == 5 && s.room().angledCoins.size() == 11);
            CHECK(s.room().rightSigns.size() == 2 && s.room().rightSigns[0].x == 280);
            CHECK(s.room().rightSigns[1].x == 824 && s.room().rightSigns[1].small && !s.room().rightSigns[0].small);
            CHECK(s.room().scrollLimits.size() == 1 && s.room().currents.size() == 21);
            CHECK(std::ranges::count(s.room().fish, 0x400, &Course::FishSpawn::speed) == 6);
        }
        if (t >= 373) {
            CHECK(s.activeKelp().size() == 1 && s.activeKelp()[0].frame(s.ticks) == (t - 372) % 100);
            CHECK(s.bloopers.size() == 1 && s.bloopers.capacity() >= s.room().bloopers.size());
            auto &b = s.bloopers.front();
            for (int v : {b.body.x, b.body.y, b.body.vx, b.body.vy, b.scaleY, int(b.motion), int(b.halfFrame),
                          int(b.sinkTimer), int(b.rises)}) {
                patrol = reefHash(patrol, v);
            }
            if (t == 394 || t == 456) {
                CHECK(b.motion == Blooper::Rise && b.targetX == -0x2400 && !b.frame());
            }
        }
        for (auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(motion == 0x6f5a7fbbu && scroll == 0x70b36519u && patrol == 0x8812bb73u);
    CHECK(s.swimming && s.ticks == 359 && s.remainingFixed() == 2015064 && !s.atCheckpoint());
    CHECK(s.player.x == 1222320 && s.player.y == 700256 && !s.starCoinMask);
    std::cout << "reef_run_frames=" << Controls::reefRunTicks << " coins=" << s.coins << '\n';

    // Continue the same simulation. Keep the original checkpoint
    // hashes independent of the longer swim and the dive back left.
    motion = scroll = 2166136261u;
    std::uint32_t fish = motion;
    patrol = motion;
    unsigned samples = 0, squids = 0;
    CurrentSamples jets;
    for (unsigned t = Controls::reefTicks; t < Controls::coralTicks; ++t) {
        s.step(Controls::coral(t));
        jets.sample(s, t);
        auto view = s.camera();
        motion = reefHash(towerSample(motion, s), s.ticks);
        scroll = reefHash(reefHash(scroll, view.x), view.y);
        CHECK(s.deaths == deaths && !s.dying() && !s.cleared() && s.transfers == 1);
        CHECK(s.coins == 94u + (t >= 769) + (t >= 866) + (t >= 1536));
        CHECK(s.starCoinMask == unsigned(t >= 1700));
        for (const auto &f : s.fish) {
            const auto &b = f.body;
            if (std::abs(b.x - (int(view.x) + 128) * Body::unit) <= 144 * Body::unit &&
                std::abs(b.y - (int(view.y) + 96) * Body::unit) <= 112 * Body::unit) {
                for (int v : {int(t), b.x, b.y, b.vx}) {
                    fish = reefHash(fish, v);
                }
                ++samples;
            }
        }
        for (const auto &b : s.bloopers) {
            const auto &p = b.body;
            if (std::abs(p.x - (int(view.x) + 128) * Body::unit) <= 152 * Body::unit &&
                std::abs(p.y - (int(view.y) + 96) * Body::unit) <= 120 * Body::unit) {
                for (int v : {int(t), p.x, p.y, p.vx, p.vy, b.scaleY, int(b.motion), int(b.halfFrame), int(b.sinkTimer),
                              int(b.rises)}) {
                    patrol = reefHash(patrol, v);
                }
                ++squids;
            }
        }
        for (auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        if (t == 1515 || t == 1623) {
            CHECK(!s.activeCurrents().empty() && s.activeCurrents().front().origin.x == 1376);
            CHECK(s.activeCurrents().front().age == (t == 1515 ? 0u : 64u));
            if (t == 1515) {
                CHECK(!s.angledCoins.empty() && s.angledCoins.back().body.x == 1464 * Body::unit);
            } else {
                CHECK(!s.bloopers.empty() && s.bloopers.back().body.y == 488 * Body::unit);
                CHECK(!s.bloopers.back().body.vy);
            }
        }
        s.dirty.clear();
    }
    jets.check(287, 0x522eaec7u, 525);
    CHECK(motion == 0x19719970u && scroll == 0xf8876d5eu);
    CHECK(samples == 1610 && fish == 0xd453b225u);
    CHECK(squids == 444 && patrol == 0x1de19770u);
    CHECK(s.player.grounded && s.ticks == 1519 && s.remainingFixed() == 1908344);
    std::cout << "coral_run_frames=" << Controls::coralRunTicks << " coins=" << s.coins << '\n';

    std::array<Address, 3> exits{};
    // Keep the pre-checkpoint restart below independent of this branch.
    // Compare player, camera and projected bubbles across all four flows.
    {
        Stage run = s;
        motion = scroll = 2166136261u;
        for (unsigned t = Controls::coralTicks; t < Controls::surgeTicks; ++t) {
            run.step(Controls::surge(t));
            auto view = run.camera();
            motion = reefHash(towerSample(motion, run), run.ticks);
            scroll = reefHash(reefHash(scroll, view.x), view.y);
            CHECK(run.deaths == deaths && !run.dying() && !run.cleared() && run.starCoinMask == 1);
            CHECK(run.atCheckpoint() == (t >= 2132));
            CHECK(run.coins == (97u + (t >= 1903) + (t >= 2224) + (t >= 2232)) % 100);
            CHECK(run.extraLives == 3u + (t >= 2232));
            jets.sample(run, t);
            for (auto &draw : models.draw(run, view)) {
                CHECK(gpu.coverage.valid(draw));
            }
            run.dirty.clear();
        }
        CHECK(motion == 0x9fb35422u && scroll == 0x903f52b1u);
        CHECK(run.player.vx == -2608 && run.ticks == 2063 && run.remainingFixed() == 1858296);
        std::cout << "surge_run_frames=" << Controls::surgeRunTicks << " coins=" << run.coins
                  << " bubbles=" << jets.shown << '\n';
        jets.check(4140, 0x6dc73504u, 5137);
        exits = lagoonClear(run, models, gpu, jets);
    }

    // Stay on the seafloor. The second ascent now goes right. The
    // Blooper lands on the column and holds the last resting frame.
    s.restart();
    CHECK(s.coins == 93 && s.bloopers.empty() && s.room().water);
    for (unsigned t = 0; t < 850; ++t) {
        s.step(t < 400 ? Controls::reef(t) : Controls{1});
        CHECK(s.coins == 93u + unsigned(t >= 720) + unsigned(t >= 813));
        if (t == 634) {
            auto &b = s.bloopers.at(0);
            CHECK(b.motion == Blooper::Rise && b.targetX == 0x2400 && !b.halfFrame);
        }
        s.dirty.clear();
    }
    auto &b = s.bloopers.at(0);
    CHECK(b.body.grounded && b.body.x == 280 * Body::unit && b.body.y == 184 * Body::unit);
    CHECK(b.motion == Blooper::Rest && b.frame() == 13 && s.coins == 95);
    CHECK(!s.dying() && s.deaths == deaths);
    return exits;
}

// Branch from the cleared course, keeping the original stage for the
// alternate 3-2 inputs below. Hash each step against the USA cartridge.
static std::array<Address, 4> fenceClimb(Stage s, Models &models, const Resources &gpu) {
    CHECK(Controls::startsNextCourse(Controls::skywayRunTicks) && s.advance());
    CHECK(s.room().netTower() && s.room().cannons.size() == 3);
    CHECK(s.room().sparks.size() == 8 && s.room().netPanels.size() == 2);
    const auto &patrols = s.room().netKoopas;
    CHECK(patrols.size() == 7 && s.netKoopas.size() == 7);
    CHECK(patrols[0].low == 1054 && patrols[0].high == 1139 && !patrols[0].red);
    CHECK(patrols[4].low == 1310 && patrols[4].high == 1395 && patrols[4].red);
    CHECK(s.coins == 93 && s.extraLives == 3 && s.completedStars == 15 && !s.starCoinMask);
    auto deaths = s.deaths;
    std::uint32_t hash = 2166136261u;
    unsigned turns = 0;
    // Check each onscreen patrol against a USA cartridge replay. The
    // hardware's 12-bit fractional animation phase is exact in eighths.
    std::uint32_t patrolHash = 2166136261u;
    auto samplePatrols = [&](int tick) {
        auto view = s.camera();
        const auto &active = s.room().netKoopas;
        CHECK(active.size() == s.netKoopas.size());
        for (size_t i = 0; i < active.size(); ++i) {
            const auto &k = s.netKoopas[i];
            int y = k.y - int(view.y) * Body::unit;
            int x = k.x - int(view.x) * Body::unit;
            if (!k.facing || k.defeated || y < -16 * Body::unit || y > 224 * Body::unit || x < -20 * Body::unit ||
                x > 276 * Body::unit) {
                continue;
            }
            for (int value : {tick, k.y, k.x, k.farSide() ? -256 : 128, int(k.behind), int(k.angle), k.frame * 512,
                              int(k.facing)}) {
                patrolHash = (patrolHash ^ std::uint32_t(value)) * 16777619u;
            }
        }
    };
    for (unsigned t = 0; t < Controls::fenceTicks; ++t) {
        s.step(Controls::fence(t));
        CHECK(s.ticks == t && !s.dying() && !s.cleared());
        hash = towerSample(hash, s);
        samplePatrols(t);
        turns += s.net.turning != 0;
        if (t >= 89 && t <= 91) {
            CHECK(s.camera().y == 2850 + t - 89);
        } else if (t == 491) {
            CHECK(s.net.active && s.net.turning && !s.net.behind);
            CHECK(s.player.x == 1296 * Body::unit && !s.player.vx && !s.player.vy);
        }
        for (const auto &draw : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xd2085255u && turns == 64 && patrolHash == 0xf2501565u);
    CHECK(s.net.active && s.net.behind && s.net.flipped && !s.net.turning && !s.net.shock);
    CHECK(s.player.x == 1360 * Body::unit && s.player.y == 2248 * Body::unit);
    CHECK(!s.atCheckpoint() && !s.canAdvance() && deaths == s.deaths);
    std::cout << "fence_run_frames=" << Controls::fenceRunTicks << " coins=" << s.coins << '\n';

    // Straight up hits the red climber on the far side of the net.
    // The same jump must remain safe through the preceding update.
    auto straight = s;
    auto hit = hash;
    for (unsigned tick = 0; tick <= 46; ++tick) {
        straight.step({0, true, tick < 40, -1});
        hit = towerSample(hit, straight);
        CHECK(straight.dying() == (tick == 46));
    }
    CHECK(hit == 0x0f60b452u && straight.deaths == deaths + 1 && !straight.net.active);

    for (unsigned t = Controls::fenceTicks; t < Controls::dodgeTicks; ++t) {
        s.step(Controls::dodge(t));
        CHECK(s.ticks == t && !s.dying() && !s.cleared());
        hash = towerSample(hash, s);
        samplePatrols(t);
        for (const auto &draw : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x7b0bc3d5u && patrolHash == 0x7b2f149cu);
    CHECK(s.player.x == 1382 * Body::unit + Body::unit / 2 && s.player.y == 2088 * Body::unit);
    CHECK(s.net.active && s.net.behind && !s.net.turning && s.deaths == deaths && s.seconds() == 485);
    std::cout << "dodge_run_frames=" << Controls::dodgeRunTicks << " coins=" << s.coins << '\n';

    CHECK(s.room().placedCoins.size() == 13);
    CHECK(std::count_if(s.room().placedCoins.begin(), s.room().placedCoins.end(), [](auto c) { return c.behind; }) ==
          5);
    for (unsigned t = Controls::dodgeTicks; t < Controls::doorwayTicks; ++t) {
        s.step(Controls::doorway(t));
        CHECK(!s.dying() && !s.cleared() && s.net.behind);
        hash = towerSample(hash, s);
        samplePatrols(t);
        if (t == 843) {
            // Trailing shoulder nudges the player right. The opposite
            // wall then stops the climb one fixed-point unit shy of 1257.
            CHECK(s.player.x == 1257 * Body::unit - 1 && !s.player.vx);
        } else if (t == 989 || t == 1056) {
            CHECK(s.player.vx == (t == 989 ? 5024 : -4944));
        } else if (t == 1248) {
            CHECK(s.door.entering && !s.doors && s.ticks == t);
        } else if (t == 1365) {
            CHECK(s.door.paired && s.door.exitWait == 122 && s.room().viewId == 2 && s.doors == 1);
            CHECK(std::none_of(s.netKoopas.begin(), s.netKoopas.end(), [](auto &k) { return k.facing; }));
            CHECK(s.player.x == 16 * Body::unit && s.player.y == 2016 * Body::unit);
        } else if (t == 1487) {
            CHECK(!s.door.exitWait && s.ticks == 1249 && s.player.grounded);
            auto back = s;
            for (unsigned i = 1488; i <= 1759; ++i) {
                back.step({0, false, false, i == 1525 ? -1 : 0});
                back.dirty.clear();
            }
            CHECK(back.doors == 2 && back.room().viewId == 0 && !back.door.exitWait && back.player.grounded);
            CHECK(back.player.x == 1056 * Body::unit && back.player.y == 1600 * Body::unit && back.net.behind);
        }
        for (const auto &draw : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x93233f2du && patrolHash == 0x097b1b06u);
    CHECK(s.net.active && !s.net.turning && !s.net.flipped && s.player.x == 202640 && s.player.y == 1864 * Body::unit);
    CHECK(s.ticks == 1361 && s.seconds() == 470 && !s.starCoinMask && s.placedCoinMask.none() && deaths == s.deaths);
    std::cout << "doorway_run_frames=" << Controls::doorwayRunTicks << " coins=" << s.coins << '\n';

    // The second room has four vertical patrols. Climbing straight
    // through the lower green one hits its far-side collider.
    CHECK(s.netKoopas.size() == 11);
    CHECK(std::count_if(s.room().netKoopas.begin(), s.room().netKoopas.end(), [](auto &k) { return k.vertical; }) == 4);
    auto direct = s;
    for (unsigned t = Controls::doorwayTicks; t <= 1750; ++t) {
        auto input = Controls::loft(t);
        input.direction = 0;
        direct.step(input);
        CHECK(direct.dying() == (t == 1750));
    }
    CHECK(direct.deaths == deaths + 1 && direct.player.x == 202640 && direct.player.y == 6480768);
    CHECK(direct.camera().y == 1472);
    // This red climber follows the lethal green one in the spawn list.
    // Its final step and animation still appear on the contact frame.
    CHECK(std::any_of(direct.netKoopas.begin(), direct.netKoopas.end(), [](const auto &k) {
        return k.x == 72 * Body::unit && k.y == 2927 * (Body::unit / 2) && k.frame == 120;
    }));
    for (unsigned t = Controls::doorwayTicks; t < Controls::loftTicks; ++t) {
        s.step(Controls::loft(t));
        CHECK(!s.dying() && !s.cleared());
        hash = towerSample(hash, s);
        samplePatrols(t);
        if (t == 1797) {
            // Hold position for two turns. Both speeds change depth,
            // jump over the edge and resume their descent.
            auto resume = s;
            auto before = patrolHash;
            for (unsigned wait = t + 1; wait < 2288; ++wait) {
                s.step({});
                samplePatrols(wait);
                s.dirty.clear();
            }
            CHECK(patrolHash == 0x95e3b081u && !s.dying() && s.net.active);
            s = std::move(resume);
            patrolHash = before;
        } else if (t == 2133) {
            CHECK(s.room().viewId == 3 && s.doors == 2 && !s.door.paired && !s.net.behind);
            CHECK(s.netKoopas.size() == 3 && !s.netKoopas.front().facing);
        } else if (t == 2134 || t == 2166) {
            CHECK(s.netKoopas.front().facing && !s.netKoopas.front().frame && !s.player.vy);
        } else if (t == 2167) {
            CHECK(!s.door.exitWait && s.netKoopas.front().frame == 12 && s.ticks == 1784);
            // A fresh jump bypasses the grounded turn immediately.
            auto jump = s;
            jump.step({1, true, true});
            CHECK(jump.player.vx == 288 && jump.player.vy == -14720 && !jump.player.grounded);
            auto moving = s;
            for (unsigned i = 1; i <= 72; ++i) {
                moving.step({1, true});
                if (i <= 4) {
                    CHECK(moving.player.vx == (i == 4 ? 288 : 0));
                }
                moving.dirty.clear();
            }
            CHECK(moving.player.x == 4800592 && moving.player.y == 4653056 && moving.camera().x == 1052);
        }
        for (const auto &draw : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x46ec4039u && patrolHash == 0xc3eaf8d3u);
    CHECK(s.ticks == 1856 && s.seconds() == 459 && s.deaths == deaths && s.coins == 93);
    CHECK(s.player.x == 1064 * Body::unit && s.player.y == 1120 * Body::unit && s.player.grounded);
    std::cout << "loft_run_frames=" << Controls::loftRunTicks << " coins=" << s.coins << '\n';

    // Keep the original orientation after the standing exit. Run up
    // the left ledge to a door whose arrival view is not its source.
    CHECK(s.room().passages.size() == 1 && s.room().entrances[s.room().passages[0]].view == 0);
    for (unsigned t = Controls::loftTicks; t < Controls::tower3Ticks; ++t) {
        s.step(Controls::tower3(t));
        CHECK(!s.dying() && s.cleared() == (t + 1 == Controls::tower3Ticks));
        hash = towerSample(hash, s);
        samplePatrols(t);
        auto view = s.camera();
        if (t <= Controls::loftTicks + 3) {
            CHECK(s.player.vx == (t == Controls::loftTicks + 3 ? 288 : 0));
        } else if (t == 2587) {
            CHECK(s.room().viewId == 3 && s.door.entering && s.door.arena && s.doors == 2);
        } else if (t == 2752) {
            CHECK(view.x == 256 && view.y == 320 && s.room().viewId == 3);
        } else if (t == 2753) {
            CHECK(s.doors == 3 && s.room().netArena() && s.door.exitWait == 77);
            CHECK(s.room().water && s.waterLevel() == 480 && s.room().water->alpha == 18);
            CHECK(s.room().towerBoss && s.room().towerBoss->runSpeed == 2 && s.boss.body.x == 488 * Body::unit);
            CHECK(s.netKoopas.empty() && !s.net.active && !s.net.behind);
        } else if (t == 3092) {
            // Jump three steps earlier to rebound into the left pool.
            auto miss = s;
            for (unsigned i = 3093; i <= 3182; ++i) {
                miss.step({0, true, i < 3108});
                miss.dirty.clear();
            }
            CHECK(miss.player.x == 1211360 && miss.player.y == 2005904);
            CHECK(miss.player.vx == -3936 && miss.player.vy == 3984 && !miss.dying());
        } else if (t == 3133) {
            CHECK(s.stomps == 1 && s.boss.damage == 0x30 && s.boss.phase == TowerBoss::Hurt);
        } else if (t == 3340) {
            CHECK(s.boss.phase == TowerBoss::Run && s.boss.body.vx == 2 * Body::unit);
        } else if (t == 3350) {
            CHECK(s.stomps == 2 && s.boss.damage == 0x90 && s.boss.phase == TowerBoss::Defeat);
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
            if (draw.effect == g3::Actor::Effect::Water) {
                CHECK(s.room().netArena() && draw.paletteShift >= WaveTexture::towerShift &&
                      draw.paletteShift < WaveTexture::coastShift);
            }
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x8c130213u && patrolHash == 0x9c317d96u);
    CHECK(s.boss.phase == TowerBoss::Gone && s.cleared() && s.canAdvance() && !s.atCheckpoint());
    CHECK(s.ticks == 3328 && s.deaths == deaths && s.coins == 93 && s.extraLives == 3 && s.completedStars == 15);
    CHECK(!s.seconds() && s.goal.timeBonus == 22050 && s.camera().x == 258 && s.camera().y == 320);
    CHECK(s.player.x == 1579936 && s.player.y == 448 * Body::unit && s.player.grounded);
    auto exit = s.room().address;
    std::cout << "tower3_run_frames=" << Controls::tower3RunTicks << " coins=" << s.coins << '\n';

    auto [lagoonExit, hauntExit, waterExit] = swimReef(s, models, gpu);

    // The alternate captures waited one neutral step at the entrance.
    auto alternate = [&](unsigned ticks, auto input) {
        s.restart();
        CHECK(!s.net.active && !s.net.flipped && !s.net.behind);
        std::uint32_t result = 2166136261u;
        for (unsigned t = 0; t < ticks; ++t) {
            s.step(t ? input(t) : Controls{});
            result = towerSample(result, s);
            s.dirty.clear();
        }
        return result;
    };
    // Climb sideways into a wall and let go at the lower edge.
    CHECK(alternate(636, [](unsigned t) {
              if (t < 357) {
                  return Controls::fence(t - 1);
              }
              return Controls{int(t >= 412 && t < 537), false, false, t < 537 ? -1 : t < 621 ? 1 : 0};
          }) == 0x735ae3b5u);
    // Catch the net again after jumping into a low ceiling.
    CHECK(alternate(694, [](unsigned t) {
              if (t < 447) {
                  return Controls::fence(t - 1);
              }
              return Controls{0, false, (t >= 482 && t < 514) || (t >= 574 && t < 604), -1};
          }) == 0xf7393189u);
    // Crossing on the near side makes contact with the electric hazard.
    CHECK(alternate(630, [](unsigned t) {
              if (t < 447) {
                  return Controls::fence(t - 1);
              }
              return Controls{int(t >= 485 && t < 565), false, false, t < 485 || (t >= 565 && t < 620) ? -1 : 0};
          }) == 0xecdd24d5u);
    CHECK(s.dying() && s.deaths == deaths + 1 && !s.net.active);
    return {exit, lagoonExit, hauntExit, waterExit};
}

static std::array<Address, 4> skywayClear(Stage &s, Models &models, const Resources &gpu) {
    CHECK(s.cleared() && s.canAdvance() && Controls::startsNextCourse(Controls::coastRunTicks));
    CHECK(s.advance() && s.room().treetopsCourse() && s.room().viewId == 0);
    CHECK(s.mushrooms.size() == 9 && s.pulleys.size() == 6 && s.coins == 82);
    CHECK(!s.atCheckpoint() && s.extraLives == 3 && s.completedStars == 14);
    const unsigned priorDeaths = s.deaths;
    // The cartridge's entrance frame precedes the first timer decrement.
    std::uint32_t hash = 2166136261u, scroll = hash;
    for (unsigned t = 0; t < Controls::treetopsTicks; ++t) {
        s.step(Controls::treetops(t));
        CHECK(s.ticks == t && !s.dying() && !s.cleared());
        CHECK(s.atCheckpoint() == (t >= 738));
        hash = towerSample(hash, s);
        auto view = s.camera();
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        if (t == 96) {
            CHECK(s.koopas.size() == 1);
            auto &k = s.koopas.front().body;
            CHECK(k.grounded && k.x == 1589062 && k.y == 1663063 && k.vx == -2048);
        }
        if (t == 341) {
            // Same cue, different reactions on the second mushroom.
            CHECK(!s.koopas.empty() && s.enemies.size() == 1);
            auto &k = s.koopas.back().body;
            auto &e = s.enemies.front();
            CHECK(k.x == 2863786 && k.y == 1810229 && !k.vx);
            CHECK(e.x == 3431037 && e.y == 1761045 && e.vy == -8192);
        }
        if (t == 351) {
            CHECK(s.stomps == 1 && s.player.vy == -16128);
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x69fbe96eu && scroll == 0xfd349ab5u);
    CHECK(s.player.x == 7750009 && s.player.y == 1966080 && s.player.grounded);
    CHECK(s.coins == 85 && s.stomps == 1 && s.seconds() == 384 && !s.canAdvance());
    CHECK(s.completedStars == 14 && s.extraLives == 3 && !s.starCoinMask);

    // Keep the prefix above independently reproducible. The USA replay
    // continues through both traveling mushrooms and the final castle.
    for (unsigned t = Controls::treetopsTicks; t < Controls::skywayTicks; ++t) {
        s.step(Controls::skyway(t));
        CHECK(s.ticks == t && s.atCheckpoint() && !s.dying());
        CHECK(s.cleared() == (t + 1 == Controls::skywayTicks));
        hash = towerSample(hash, s);
        auto view = s.camera();
        // Keep the entire native view during the cartridge's victory zoom.
        if (t < 2642 || t >= 2826) {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        if (t == 754) {
            CHECK(s.stomps == 2 && s.player.vy == -16128 && s.player.y == 1754880);
        }
        if (t == 941) {
            CHECK(s.player.x == 9624714 && s.player.y == 1736977);
        }
        if (t == 1091 || t == 1731) {
            CHECK(s.player.grounded && std::ranges::any_of(s.mushrooms, &RockingMushroom::moving));
        }
        if (t == 1826 || t == 1902 || t == 2299) {
            CHECK(!s.koopas.empty());
            const auto &k = s.koopas.back();
            CHECK(k.phase == Koopa::Phase::Horizontal);
            if (t == 1826) {
                CHECK(k.body.x == 17732992 && k.body.y == 1643520 && k.body.vx == -2240);
            } else if (t == 1902) {
                CHECK(k.body.x == 17745152 && k.body.vx == 2624 && k.body.vy == 512);
            } else {
                CHECK(k.body.x == 19369984 && k.body.y == 1638912 && k.body.vx == 4096);
            }
        }
        if (t == 1840 || t == 1841 || t == 2123 || t == 2124) {
            CHECK(s.coins == 87u + unsigned(t >= 1841) + unsigned(t >= 2124));
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xf0066cc6u && scroll == 0x8eef847cu);
    CHECK(s.cleared() && s.goal.timeBonus == 17250 && s.goal.points == 800 && !s.goal.oneUp);
    CHECK(s.coins == 93 && s.extraLives == 3 && s.stomps == 2 && s.deaths == priorDeaths);
    CHECK(s.starCoinMask == 2 && s.completedStars == 14 && s.canAdvance());
    std::cout << "skyway_run_frames=" << Controls::skywayRunTicks << " coins=" << s.coins << '\n';

    auto exits = fenceClimb(s, models, gpu);

    // Jump earlier and brake through the landing on the second cap.
    // On the last jump the small player just clears the underside of
    // a flying Koopa for one tick before the collision.
    s.restart();
    for (unsigned t = 0; t <= 2317; ++t) {
        auto input = Controls::skyway(t);
        if (t >= 1663 && t < 1725) {
            input = {1, true, t < 1703};
        } else if (t >= 1725 && t < 1733) {
            input = {-1};
        }
        s.step(input);
        if (t == 1726) {
            CHECK(s.player.grounded && s.player.vx == 11616);
        }
        if (t == 2316) {
            CHECK(!s.dying() && s.player.vy == -14464 && s.coins == 91);
        }
        s.dirty.clear();
    }
    CHECK(s.dying() && s.deaths == priorDeaths + 1 && s.player.x == 19389227);

    // Stop on the grass before the second crossing. The red Koopa
    // reverses on both lips, including one outside the current view.
    s.restart();
    for (unsigned t = 0; t <= 1336; ++t) {
        s.step(t <= 242 ? Controls::treetops(t) : Controls{});
        if (t == 567 || t == 1081 || t == 1336) {
            CHECK(!s.koopas.empty());
            auto &b = s.koopas.back().body;
            if (t == 567) {
                CHECK(b.x == 2532851 && b.y == 1677212 && !b.vx && b.vy == 768);
            } else if (t == 1081) {
                CHECK(b.x == 3552365 && b.y == 1795250 && b.vx == 2048);
            } else {
                CHECK(b.x == 3298398 && b.y == 1692508 && b.vx == -2048);
            }
        }
        s.dirty.clear();
    }
    CHECK(s.player.x == 2329551 && s.player.y == 1638400 && !s.atCheckpoint());
    return exits;
}

static std::array<Address, 7> hauntRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 20);
    struct SandResources final : Resources {
        std::array<g3::Word, 3> tints{};
        void writeTexture(unsigned offset, std::span<const std::byte> bytes) override {
            Resources::writeTexture(offset, bytes);
            if (offset == WaveTexture::waterBase || offset == WaveTexture::coastBase ||
                offset == WaveTexture::towerBase) {
                CHECK(bytes.size() == sizeof(WaveTexture));
                auto &color = tints[offset == WaveTexture::towerBase ? 2 : offset == WaveTexture::coastBase];
                std::memcpy(&color, bytes.last(sizeof(color)).data(), sizeof(color));
            }
        }
        void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                        std::span<const g3::ActorPose> poses) override {
            Resources::loadActors(vertices, indices, poses);
            verifyVertexTable(vertices);
            verifyCompactVertices(vertices);
            // The continuous route keeps all three water banks resident.
            CHECK(tints[0] && tints[1] && tints[2] && tints[0] != tints[1]);
            CHECK(tints[2] == tints[0]);
            unsigned water = 0;
            for (auto pose : poses) {
                auto at = [&](unsigned i) -> const g3::Vertex & {
                    return vertices[pose.baseVertex + indices[pose.first + i]];
                };
                if (pose.count != 138 * 6 || at(6).texture != WaveTexture::waterBase / 8) {
                    continue;
                }
                ++water;
                CHECK(at(6).position[1] == 4 && at(7).position[1] == -17);
                for (unsigned i : {0u, 137u * 6}) {
                    CHECK(at(i).position[0] == 0 && at(i + 5).position[0] == 272);
                    CHECK(at(i).position[1] == -17 && at(i + 5).position[1] == -480);
                    for (unsigned j = i; j < i + 6; ++j) {
                        CHECK(!at(j).texture && !at(j).paletteMode && at(j).rgba == tints[i != 0]);
                    }
                }
            }
            CHECK(water == 1);
            // Unlike the iron ball, these 16x16 reflections are baked
            // into every joint pose. Stale UVs leave the spikes dark.
            float low = 16, high = 0;
            for (const auto &v : vertices) {
                if (v.texture >> 30 == 2 && ((v.texture >> 20) & 63) == 9) {
                    low = std::min(low, v.s);
                    high = std::max(high, v.s);
                }
            }
            CHECK(low < 4 && high > 12);
        }
    } gpu;
    Models models(cart, gpu, level);
    auto textures = gpu.textures.size(), palettes = gpu.palettes.size();
    Stage s(level);
    for (unsigned t = 0; t < Controls::driftRunTicks; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.advance());
        }
        s.step(Controls::ironRun(t));
        s.dirty.clear();
    }
    CHECK(Controls::startsNextCourse(Controls::driftRunTicks) && s.advance());
    CHECK(s.room().ironHall() && s.coins == 61 && s.extraLives == 3 && s.completedStars == 14);
    CHECK(s.room().ironBalls.size() == 11 && s.room().pendulum && s.room().leadRamp);
    auto capacity = s.ironBalls.capacity();
    std::uint32_t hash = 2166136261u, scroll = hash;
    unsigned strips = 0;
    for (unsigned t = 0; t < Controls::ironTicks; ++t) {
        s.step(Controls::ironRun(Controls::driftRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && !s.cleared() && !s.transfers && s.doors == unsigned(t >= 1498));
        CHECK(s.atCheckpoint() == (t >= 1587));
        CHECK(s.ironBalls.capacity() == capacity);
        auto &line = s.pendulum;
        CHECK(bool(line.grip) == (t >= 517 && t < 552));
        if (t == 78) {
            auto &ball = s.ironBalls.front();
            CHECK(ball.large && ball.body.x == 552960 && ball.body.y == 1471744 && ball.angle == 53504);
        } else if (t == 401) {
            CHECK(s.ironBalls.size() == 2 && s.ironBalls.front().body.vx == 3552);
        } else if (t == 517) {
            CHECK(line.grip == 487584 && line.phase == 3052 && line.amplitude == 3947);
            CHECK(line.lengths[0] == 151552 && line.angles[0] == 1134 && line.angles[2] == 339);
        } else if (t == 552) {
            CHECK(s.player.vx == 7928 && s.player.vy == -8192);
        } else if (t == 1260) {
            CHECK(s.ironBalls.size() == 2 && s.ironBalls.back().body.x == 11075584);
        } else if (t == 1497) {
            CHECK(s.room().ironHall() && view.x == 0 && view.y == 304);
        } else if (t == 1498) {
            CHECK(!s.room().ironHall() && s.ironBalls.empty() && !line.active);
        }
        for (auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
            strips += a.swingSpan();
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xaa06ac16u && scroll == 0x37d144adu && strips > 0);
    CHECK(s.room().address.area == 2 && s.ticks == 1366 && s.coins == 75 && s.seconds() == 470);
    CHECK(s.completedStars == 14 && !s.starCoinMask && !s.canAdvance());
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "iron_run_frames=" << Controls::ironRunTicks << " iron_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << " checkpoint=1" << '\n';

    CHECK(s.room().batteryHall() && s.batteries.size() == 4 && s.dunes.size() == 2 && s.sandButtons.size() == 2);
    CHECK(s.room().bulletZones.size() == 1 && !s.room().bulletZones[0].aimAtPlayer);
    const auto &zone = s.room().bulletZones[0].bounds;
    CHECK(zone.left == 624 && zone.right == 864);
    auto bulletCapacity = s.bullets.capacity();
    for (unsigned t = Controls::ironTicks; t < Controls::barrageTicks; ++t) {
        s.step(Controls::barrageRun(Controls::driftRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && s.atCheckpoint() && !s.cleared() && s.doors == 1 && s.stomps == unsigned(t >= 1949));
        CHECK(s.bullets.capacity() == bulletCapacity && s.ironBalls.capacity() == capacity);
        CHECK(!s.dunes[1].fraction && s.dunes[0].trough);
        if (t == 1620) {
            CHECK(s.bullets.size() == 1 && s.bullets.front().direction == -1);
            CHECK(s.bullets.front().x == 296 * Body::unit && s.bullets.front().y == 393 * Body::unit);
        } else if (t == 1869) {
            CHECK(!s.bullets.empty() && s.bullets.back().x == 806 * Body::unit &&
                  s.bullets.back().y == 360 * Body::unit);
        } else if (t == 1949) {
            CHECK(!s.bullets.empty() && s.bullets.back().fall && s.player.vy == -16128);
        } else if (t == 2173) {
            CHECK(s.player.grounded && s.player.y == 352 * Body::unit && s.batteries.back().timer == 191);
        } else if (t == 2198) {
            CHECK(s.sandButtons.front().remaining && s.dunes.front().fraction == 128);
            CHECK(s.ironBalls.size() == 1 && s.ironBalls.front().body.y == 1579008);
        }
        bool flying = false, clippedMount = false;
        for (const auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
            CHECK(!a.rotateZ || a.turn[0] || a.turn[1]);
            flying |= a.anchor[0] == 136 && a.anchor[1] == 89 && a.count > 100;
            clippedMount |= a.anchor[0] == -4 && a.anchor[1] == 121 && a.count == 18;
        }
        if (t == 1663) {
            CHECK(flying);
        } else if (t == 1724) {
            // The three cannon quads still share a draw when clipped.
            CHECK(clippedMount);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xa95674e0u && scroll == 0x95bc0520u);
    CHECK(s.ticks == 2044 && s.seconds() == 455 && s.coins == 75 && !s.canAdvance());
    CHECK(s.player.grounded && s.player.x == 3911024 && s.player.y == 1675595 && s.dunes[0].fraction == 3834);
    CHECK(s.ironBalls.size() == 1 && s.ironBalls.front().body.x == 4393139 && s.ironBalls.front().body.vx == -6704);
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "barrage_run_frames=" << Controls::barrageRunTicks << " barrage_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << " stomps=" << s.stomps << '\n';

    // The ROM clock can repeat or advance twice between display
    // samples. Hash the individual updates, including the switch press.
    CHECK(s.room().ironBalls.size() == 6 && s.room().pendulum && s.room().pendulum->units == 5);
    CHECK(s.room().sandSwitches[0].retracts && !s.room().sandSwitches[1].retracts);
    for (unsigned t = Controls::barrageTicks; t < Controls::tombTicks; ++t) {
        s.step(Controls::tombRun(Controls::driftRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && !s.cleared() && s.atCheckpoint() && !s.transfers && s.stomps == 1);
        CHECK(s.doors == 1 + unsigned(t >= 3360) && s.room().mummyRoom() == (t >= 3360));
        CHECK(s.ironBalls.capacity() == capacity && s.bullets.capacity() == bulletCapacity);
        CHECK(bool(s.pendulum.grip) == (t >= 2640 && t < 2650));
        if (t == 2280) {
            CHECK(s.player.vx == -8920 && s.player.x == 3897853 && s.player.y == 1664073);
        } else if (t == 2469) {
            CHECK(!s.player.grounded && s.player.vy == 1408 && s.player.vx == 15912);
        } else if (t == 2640) {
            auto &line = s.pendulum;
            CHECK(line.total == 80 * Body::unit && line.grip == 347178 && line.phase == 63924);
            CHECK(line.amplitude == 4351 && line.lengths[0] == 143360 && line.angles[2] == -949);
        } else if (t == 2650) {
            CHECK(s.player.vx == 12288 && s.player.vy == -8192);
        } else if (t == 2790) {
            CHECK(s.ironBalls.size() == 2 && s.ironBalls.back().body.x == 8257536 && s.coins == 77);
        } else if (t == 3033) {
            CHECK(s.sandButtons[1].remaining && s.ironBalls.size() == 1);
            CHECK(s.ironBalls.front().drawHeight == 12 * Body::unit && !s.ironBalls.front().body.vx);
        } else if (t == 3060) {
            CHECK(s.player.y == 365 * Body::unit && s.dunes[1].fraction && s.ironBalls.front().body.vx == 1696);
        } else if (t == 3165) {
            CHECK(s.player.grounded && s.player.y == 480 * Body::unit);
        } else if (t == 3167 || t == 3210) {
            CHECK(s.door.entering && s.door.drop && s.ironBalls.front().angle == 47608);
            CHECK(s.ironBalls.front().body.x == 9704900);
            CHECK(t != 3210 || s.facing == 1);
        } else if (t == 3359) {
            CHECK(view.iris() && view.wipePhase() == g3::Camera::blackPhase && view.x == 128);
        } else if (t == 3360) {
            CHECK(s.ironBalls.empty() && s.dunes.empty() && s.batteries.empty() && !s.pendulum.active);
            CHECK(s.player.y == 288 * Body::unit && s.player.vy == 1 && s.ticks == 2934);
        } else if (t == 3434) {
            CHECK(!s.player.grounded && s.player.vy == 1408 && s.ticks == 2934);
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xc73102bdu && scroll == 0xfd9a8242u);
    CHECK(s.ticks == 3137 && s.seconds() == 430 && s.coins == 78 && !s.canAdvance());
    CHECK(s.player.x == 2457424 && s.player.y == 1900544 && s.completedStars == 14);
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "tomb_run_frames=" << Controls::tombRunTicks << " tomb_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << " doors=" << s.doors << '\n';

    // Compare fixed-point player state against the USA replay. The DS
    // zoom starts at key pickup, so stop hashing the scroll just before it.
    for (unsigned t = Controls::tombTicks; t < Controls::mummyTicks; ++t) {
        s.step(Controls::mummyRun(Controls::driftRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        if (t < 4647) {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        CHECK(!s.deaths && s.cleared() == (t + 1 == Controls::mummyTicks));
        CHECK(s.atCheckpoint() && !s.transfers && s.doors == 2 && s.room().mummyRoom());
        const auto &walls = s.room().terrain.cells;
        // Four pairs at eight-tick intervals. The last one also caps the
        // taller left wall. Check actual panels, independent of physics.
        if (t >= 3822 && t <= 3847) {
            for (unsigned row = 0; row < 4; ++row) {
                bool closed = t >= 3823 + row * 8;
                CHECK((walls[28 - row][32] == 0x66) == closed);
                CHECK((walls[28 - row][47] == 0x66) == closed);
            }
            CHECK((walls[24][32] == 0x66) == (t == 3847));
        }
        if (t == 3638) {
            CHECK(s.worm.phase == SandWorm::Intro);
        } else if (t == 4066) {
            CHECK(s.worm.phase == SandWorm::Ready);
        } else if (t == 4128) {
            CHECK(s.worm.phase == SandWorm::Hurt && s.worm.damage == 50 && s.worm.stomped);
            CHECK(hash == 0x0a18fe07u && scroll == 0x6a42b48du);
        } else if (t == 4318) {
            CHECK(s.worm.phase == SandWorm::Defeat && s.worm.damage == 150 && s.worm.pounded);
        } else if (t == 4549) {
            CHECK(s.worm.phase == SandWorm::Key && s.worm.key.vx < 0);
            CHECK(hash == 0xc19a6175u && scroll == 0x79ed9636u);
        } else if (t == 4647) {
            CHECK(s.worm.phase == SandWorm::Victory && !s.worm.key.vx && !s.worm.key.vy);
            CHECK(hash == 0x7cd19721u && scroll == 0xb5fa8eb6u);
        }
        for (const auto &draw : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(draw));
        }
        s.dirty.clear();
    }
    for (unsigned y = 25; y <= 28; ++y) {
        CHECK(s.room().terrain.cells[y][32] == 0x66);
        CHECK(s.room().terrain.cells[y][47] == 0);
    }
    CHECK(hash == 0x2f2aa655u && s.ticks == 4728 && !s.seconds() && s.goal.timeBonus == 21200);
    CHECK(s.stomps == 2 && s.coins == 78 && s.completedStars == 14 && s.extraLives == 3);
    // The 40 integer steps leave the key ten fixed12 units right of
    // its marker. The walk retains this subpixel remainder.
    CHECK(s.worm.key.x == 2981898 && s.player.x == 4145162 && s.player.y == 1900544);
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    auto exitAddress = s.room().address;
    std::cout << "mummy_run_frames=" << Controls::mummyRunTicks << " mummy_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << " time_bonus=" << s.goal.timeBonus << '\n';

    // Jump eleven ticks too early and hit a body segment from the side.
    s.restart();
    CHECK(s.worm.phase == SandWorm::Absent && !s.worm.damage);
    for (unsigned t = 0; t <= 4128; ++t) {
        s.step(t < 4089 ? Controls::mummy(t) : Controls{1, true, t < 4115});
        CHECK(s.dying() == (t == 4128));
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && s.player.x == 2839456 && s.player.y == 1655936 && !s.worm.damage);

    // A short hop back from the second switch lands on the rolling ball.
    s.restart();
    for (unsigned t = 0; t <= 3147; ++t) {
        auto key = Controls::tomb(t);
        if (t >= 3101 && t < 3110) {
            key.jump = false;
        } else if (t >= 3141) {
            key = {0, true, false, -1};
        }
        s.step(key);
        CHECK(s.dying() == (t == 3147));
        s.dirty.clear();
    }
    CHECK(s.player.x == 9600687 && s.player.y == 1879552 && s.remainingFixed() == 1780096);

    // Jump ten frames earlier and the shot hits the player from the side.
    s.restart();
    CHECK(s.batteries.empty() && s.bullets.empty() && s.dunes.empty());
    for (unsigned t = 0; t <= 1944; ++t) {
        s.step(t < 1905 ? Controls::barrage(t) : Controls{1, true, t < 1931});
        CHECK(!s.stomps && s.dying() == (t == 1944));
        s.dirty.clear();
    }
    CHECK(s.player.x == 2922175 && s.player.y == 1518592 && s.remainingFixed() == 1890772);

    // A late jump misses the chain entirely. Restart must also restore
    // the staircase cells that the first large ball broke on the way in.
    s.restart();
    CHECK(s.room().ironHall() && !s.atCheckpoint() && s.coins == 61);
    for (unsigned t = 0; t <= 533; ++t) {
        s.step(t < 493 ? Controls::iron(t) : Controls{1, true, t >= 506 && t < 532});
        CHECK(!s.pendulum.grip && s.dying() == (t == 533));
        s.dirty.clear();
    }
    CHECK(s.player.x == 4714383 && s.player.y == 2023424 && s.remainingFixed() == 1998964);

    s.restart();
    for (unsigned t = 0; t < Controls::mummyTicks; ++t) {
        s.step(Controls::mummy(t));
        s.dirty.clear();
    }
    shoreOpening(s, models, gpu);
    auto coastExit = s.room().address;
    auto [towerExit, lagoonExit, hauntExit, waterExit] = skywayClear(s, models, gpu);
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    return {exitAddress, coastExit, s.room().address, towerExit, lagoonExit, hauntExit, waterExit};
}

// No cartridge or graphics driver needed. This empty shaft includes
// the full stop, which the secret exit replay leaves before reaching.
static void conveyorContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->address = {5, 10, 1};
    room->width = 512;
    room->height = 192;
    room->spawnX = 112;
    room->spawnY = 144;
    room->startTime = 400;
    std::fill_n(room->terrain.cells[10], 32, 1);
    // No stick input. Floor drift must not accumulate in running
    // speed. On takeoff, it transfers to the player exactly once.
    for (auto [panel, drift] : {std::pair{0x14000, -u / 2}, {0x14001, -u}, {0x15000, u / 2}, {0x15001, u}}) {
        room->terrain.flags[1] = panel;
        Stage s(*room);
        for (int i = 1; i <= 5; ++i) {
            s.step({});
            CHECK(s.player.x == 120 * u + drift * i && !s.player.vx && s.player.grounded);
        }
        s.step({0, true, true});
        CHECK(s.player.x == 120 * u + 6 * drift && s.player.vx == drift && !s.player.grounded);
    }
    room->terrain.flags[1] = 0x10000;
    for (bool large : {false, true}) {
        for (bool pound : {false, true}) {
            room->dryBones = {{192, 160, large}};
            Stage s(*room);
            s.step({0, true, true});
            s.step({});
            // Approach from one pixel above the corresponding head.
            s.player = {192 * u, (large ? 131 : 143) * u, 0, 2 * u, false};
            if (pound) {
                s.pound.phase = GroundPound::Phase::Dive;
            }
            s.step({});
            CHECK(s.stomps == 1 && !s.dying());
            auto &k = s.dryBones.front();
            if (!large || pound) {
                CHECK(k.down == (large || !pound ? 368u : 432u) && !k.shaking());
                continue;
            }
            CHECK(!k.down && k.shaking() && s.player.vy < 0);
            int x = k.body.x;
            s.player = {120 * u, 160 * u, 0, 0, true};
            for (int t = 1; t <= 54; ++t) {
                s.step({});
                CHECK(k.body.x == x && k.shakePose() < DryBones::shakePoses);
                if (t == 2 || t == 6) {
                    CHECK(k.mNodeAngle == (t == 2 ? -0x1000 : 0x1000));
                }
            }
            CHECK(!k.shaking() && !k.mNodeAngle);
            s.step({});
            CHECK(k.body.x == x - u / 2);
        }
    }
}

static void castleMaze(const Cartridge &cart) {
    constexpr int u = Body::unit;
    Level level(cart, {8, 12, 1});
    Stage s(level);
    auto maze = level.destination(2, 0, true);
    CHECK(maze && maze->finalMaze() && maze->regions.size() == 2);
    CHECK(maze->checkpoint && maze->checkpoint->entry == 2 && maze->checkpoint->line == 112);
    CHECK(maze->firebars.size() == 2 && maze->bubbles.size() == 1 && maze->lava == 496);
    CHECK(maze->regions[0].gates.size() == 2 && maze->regions[1].gates.size() == 3);
    CHECK(!maze->regions[0].panels.empty() && !maze->regions[1].panels.empty());
    Resources gpu;
    Models models(cart, gpu, level);
    bool first = false, upper = false, middle = false, returning = false;
    for (unsigned i = 0; i < Controls::mazeTicks; ++i) {
        s.step(Controls::maze(i));
        CHECK(!s.dying() && !s.deaths && !s.region.pending);
        if (s.doors == 6 && s.room().burnerHall()) {
            returning |= s.sandButtons.front().spent && s.lifts.front().active;
        }
        if (&s.room() == maze) {
            CHECK(s.form == Form::Super && (s.starCoinMask & 3) == 3);
            if (s.region.number == 1) {
                first |= s.region.passed == 3;
            } else if (s.region.number == 2) {
                upper |= s.region.passed == 1;
                middle |= s.region.passed == 7;
            }
        }
        if (i >= Controls::burnerTicks) {
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
        }
        s.dirty.clear();
    }
    CHECK(returning && first && upper && middle && s.atCheckpoint());
    CHECK(&s.room() == maze && s.starCoinMask == 7 && s.doors == 8 && !s.cleared());
    CHECK(s.player.column() == 2624 && s.player.row() == 416 && !s.player.vx);

    // A death in the lava keeps the two coins collected before the
    // checkpoint. The third coin must be available again on retry.
    s.player.x = 2344 * u;
    s.player.y = 505 * u;
    s.player.grounded = false;
    s.step({});
    CHECK(s.dying());
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.deaths == 1 && s.starCoinMask == 3);
    CHECK(&s.room() == maze && s.player.column() == 40 && s.starCoins.size() == 1);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && !s.region.number && s.room().finalHall());
}

static Address castleRescue(const Cartridge &cart, bool linked) {
    namespace fc = finalCastle;
    using B = CastleBoss;
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 12, 1});
    if (linked) {
        level.preloadNext(cart, 48);
    }
    Stage s(level);
    if (linked) {
        for (unsigned t = 0; t < Controls::snakeRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::rescueRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance() && s.completedStars == 49 && s.form == Form::Super);
    }
    using T = TowerBoss;
    Resources gpu;
    Models models(cart, gpu, level);
    bool pot = false, paired = false, pressed = false, rescued = false;
    unsigned clock = 0;
    for (unsigned i = 0; i < Controls::rescueTicks; ++i) {
        s.step(linked ? Controls::rescueRun(Controls::snakeRunTicks + i) : Controls::rescue(i));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == Controls::rescueTicks));
        if (s.room().finalArena()) {
            auto &b = s.castle;
            const auto &arena = *s.room().bridge;
            CHECK(arena.paired() && arena.trigger == 664 && arena.arenaLeft == 464 && arena.floor == 416);
            CHECK(s.doors == 9 && s.atCheckpoint() && s.starCoinMask == 7);
            if (b.phase == B::Intro) {
                if (!b.frame) {
                    clock = s.remainingFixed();
                }
                CHECK(clock && s.remainingFixed() == clock && s.player.grounded);
                CHECK((s.boss.phase != T::Absent) == (b.frame >= fc::release));
                pot |= b.frame == fc::emerge;
            }
            if (b.phase == B::Walk && s.boss.phase != T::Absent) {
                paired = true;
            }
            if (b.phase == B::Collapse) {
                if (!b.frame) {
                    pressed = true;
                    CHECK(s.player.row() == 400 && !b.clearedTiles);
                }
                unsigned tiles = b.frame < 13 ? 0 : std::min(20u, 1 + (b.frame - 13) / 5);
                CHECK(b.clearedTiles == tiles);
                for (unsigned j = 0; j < 20; ++j) {
                    CHECK(!s.room().terrain.cells[26][51 - j] == (j < tiles));
                }
            }
            if (b.phase == B::Victory) {
                CHECK(s.boss.phase == T::Absent && b.clearedTiles == 20);
                for (unsigned x = 51; x < 55; ++x) {
                    CHECK(!s.room().terrain.cells[19][x] == (b.frame >= fc::ledge));
                }
                rescued |= b.frame == fc::kiss;
            }
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
        }
        s.dirty.clear();
    }
    CHECK(pot && paired && pressed && rescued && s.cleared() && !s.canAdvance());
    CHECK(s.castle.frame == fc::clear && s.player.column() == 864 && s.player.row() == 416);
    CHECK(s.form == (linked ? Form::Fire : Form::Super) && s.stomps == 3 && !s.remainingFixed());
    CHECK(s.coins == (linked ? 39u : 6u) && s.extraLives == (linked ? 10u : 0u));
    Address cleared = s.room().address;
    const auto &floor = s.room().terrain;
    s.restart();
    CHECK(!s.cleared() && s.room().finalHall() && !s.atCheckpoint());
    CHECK(s.castle.phase == B::Absent && s.boss.phase == T::Absent);
    for (unsigned j = 0; j < 20; ++j) {
        CHECK(floor.cells[26][51 - j]);
    }
    for (unsigned j = 0; j < 4; ++j) {
        CHECK(floor.cells[19][51 + j]);
    }
    return cleared;
}

static void castleLoops(const Cartridge &cart) {
    constexpr int u = Body::unit;
    Level level(cart, {8, 12, 2});
    Stage s(level);
    auto original = std::make_unique<g3::Terrain>(s.room().terrain);
    auto unchanged = [&] {
        return !std::memcmp(s.room().terrain.cells, original->cells, sizeof(original->cells));
    };
    auto visit = [&](int x, int y) {
        s.player.x = x * u + u / 4;
        s.player.y = y * u;
        s.player.grounded = true;
        s.player.vx = s.player.vy = 0;
        s.dirty.clear();
        s.step({});
        CHECK(!s.dying());
    };
    for (int i = 0; i < 2; ++i) {
        visit(671, 416);
        CHECK(s.region.number == 1 && !s.region.pending);
        visit(672, 416);
        CHECK(s.region.pending && !s.region.passed && !unchanged());
        CHECK(s.dirty.size() == s.room().regions[0].panels.size());
        visit(911, 432);
        CHECK(s.region.pending && s.dirty.empty());
        int offset = s.player.column() - int(s.camera().x);
        visit(912, 432);
        CHECK(s.player.x == 400 * u + u / 4 && s.player.column() - int(s.camera().x) == offset);
        CHECK(!s.region.number && !s.region.pending && unchanged());
    }
    visit(672, 464);
    CHECK(s.region.passed == 3 && !s.region.pending);
    visit(912, 432);
    CHECK(s.player.column() == 912 && !s.region.number);
    visit(1488, 400);
    CHECK(s.region.number == 2 && s.region.passed == 1);
    visit(1840, 480);
    CHECK(s.region.pending && !s.region.passed && !unchanged());
    visit(2128, 432);
    CHECK(s.player.x == 1104 * u + u / 4 && !s.region.number && unchanged());
    visit(1488, 464);
    CHECK(s.region.pending);
    s.restart();
    CHECK(!s.region.number && !s.region.pending && unchanged());
}

static void burnerCycle() {
    constexpr int u = Body::unit;
    Course::Burner jet{400, 80, -1, 0, true};
    BurnerMotion m;
    m.advance(jet, {39, 0});
    CHECK(!m.active);
    m.advance(jet, {40, 0});
    CHECK(m.active && m.shown && m.scale == u && m.timer == 90);
    CHECK(!m.touches(jet, 320 * u, 80 * u, 0, 0));
    m.advance(jet, {40, 0});
    CHECK(m.touches(jet, 296 * u + 1, 85 * u - 1, 0, 0));
    CHECK(!m.touches(jet, 296 * u, 80 * u, 0, 0));
    CHECK(!m.touches(jet, 360 * u, 86 * u, 0, 0));
    for (int i = 2; i <= 89; ++i) {
        m.advance(jet, {40, 0});
    }
    CHECK(m.frame == 29 && m.scale == u && m.timer == 1);
    for (int i = 1; i <= 8; ++i) {
        m.advance(jet, {40, 0});
        CHECK(m.shown && m.scale == u - i * 0x1e0);
        CHECK(!m.touches(jet, 297 * u, 80 * u, 0, 0));
    }
    for (int i = 0; i < 120; ++i) {
        m.advance(jet, {40, 0});
        CHECK(!m.shown && m.timer == 120 - i);
        CHECK(m.touches(jet, 400 * u, 80 * u, 8 * u, 14 * u) == (i == 0));
    }
    m.advance(jet, {40, 0});
    CHECK(m.shown && m.scale == 0x100 && m.timer == 90);
    for (int i = 0; i < 8; ++i) {
        m.advance(jet, {40, 0});
    }
    CHECK(m.scale == u && m.timer == 82);
    m.advance(jet, {600, 0});
    CHECK(!m.active && !m.touches(jet, 350 * u, 80 * u, 0, 0));

    jet = {152, 80, 0, 1, false};
    for (int i = 0; i < 240; ++i) {
        m.advance(jet, {0, 0});
        CHECK(m.shown && m.touches(jet, 152 * u, 136 * u - 1, 0, 0));
        CHECK(!m.touches(jet, 152 * u, 136 * u, 0, 0));
    }
}

static void burnerRoom(const Cartridge &cart) {
    Level level(cart, {8, 12, 1});
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    auto first = level.destination(1, 4, true);
    auto second = level.destination(1, 9, true);
    CHECK(first && first->burnerHall() && first->burners.size() == 11);
    CHECK(second && second->burnerHall() && second->burners.size() == 11);
    CHECK(first->lifts.size() == 1 && first->sandSwitches.size() == 1);
    CHECK(first->terrain.cells[5][149] == 0x50);
    unsigned rotations = 0;
    bool revealed = false, moving = false, ducked = false;
    for (unsigned i = 0; i < Controls::burnerTicks; ++i) {
        s.step(Controls::burner(i));
        CHECK(!s.dying() && !s.deaths);
        CHECK(i < Controls::mirrorTicks || s.form == Form::Super);
        auto view = s.camera();
        rotations += view.rotationStep() != 0;
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (&s.room() == first) {
            const auto &button = s.sandButtons.front();
            if (!button.spent) {
                revealed |= button.revealed;
                CHECK(!s.lifts.front().active);
            } else if (s.lifts.front().active) {
                moving |= s.lifts.front().top() < 176 * Body::unit;
            }
        } else if (&s.room() == second && s.player.column() >= 2404 && s.player.column() <= 2412) {
            ducked |= s.crouched;
        }
        s.dirty.clear();
    }
    CHECK(revealed && moving && ducked);
    CHECK(rotations == 3 * 128 && !s.cleared() && s.doors == 5 && s.starCoinMask == 1);
    CHECK(s.room().viewId == 5 && !s.door.exitWait);
    s.restart();
    CHECK(!s.castleSwitches && !s.starCoinMask && !s.doors && s.room().viewId == 0);
    CHECK(first->terrain.cells[5][149] == 0x50);
}

static void mirrorRoom(const Cartridge &cart) {
    Level level(cart, {8, 12, 1});
    Stage s(level);
    CHECK(s.room().finalHall() && !s.room().viewId && s.room().lava == 240 && s.room().bubbles.size() == 10);
    auto chamber = level.destination(1, 2, true);
    CHECK(chamber && chamber->mirrorChamber() && chamber->sandSwitches.size() == 1);
    CHECK(level.destination(1, 1, true) == &s.room());
    CHECK(level.destination(1, 3, true) == chamber && level.destination(1, 4, true));
    auto &tiles = chamber->terrain.cells;
    auto original = std::make_unique<g3::Terrain>(chamber->terrain);
    unsigned rotations = 0, frozen = 0;
    for (unsigned i = 0; i < Controls::mirrorTicks; ++i) {
        s.step(Controls::mirror(i));
        CHECK(!s.dying() && !s.deaths);
        auto camera = s.camera();
        if (unsigned angle = camera.rotationStep()) {
            CHECK(&s.room() == chamber && camera.x == 128 && camera.y == 576);
            CHECK(s.sandButtons.front().spent && angle == rotations + 1);
            if (!rotations++) {
                frozen = s.ticks;
            }
            CHECK(s.ticks == frozen && s.dirty.empty());
        }
        s.dirty.clear();
    }
    CHECK(rotations == 128 && s.doors == 2 && s.room().viewId == 2 && !s.door.exitWait);
    CHECK(!s.cleared() && s.player.column() == 1344 && s.player.row() == 240);
    CHECK(tiles[46][20] != original->cells[46][20]); // newly usable right door
    for (int row = 36; row < 48; ++row) {
        for (int column = 8; column < 24; ++column) {
            CHECK(tiles[row][column] == original->cells[row][column + 32]);
        }
    }
    s.restart();
    CHECK(!s.room().viewId && !s.doors && !s.door.mirror);
    CHECK(!std::memcmp(tiles, original->cells, sizeof(original->cells)));
}

static Address snakeRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 10, 1});
    if (linked) {
        level.preloadNext(cart, 47);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::eruptionRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::snakeRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.snakeTower() && r.snake.cells.size() == 492 && r.snake.checkpoint == 173);
    CHECK(r.starCoins.size() == 3 && r.checkpoint && r.firebars.size() == 11 && r.ironBalls.size() == 3);
    CHECK(s.snake.head == 7 && !s.snake.running);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    unsigned releasing = 0, waiting = 0;
    bool shook = false, fell = false;
    for (unsigned t = 0; t < Controls::snakeTicks; ++t) {
        s.step(linked ? Controls::snakeRun(Controls::eruptionRunTicks + t) : Controls::snake(t));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::snakeTicks));
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;

        mix(s.stomps);
        mix(s.camera().y);
        mix(s.camera().x);
        auto &z = s.snake;
        mix(z.head);
        mix(z.offset);
        mix(z.running);
        mix(z.finish);
        mix(s.boss.phase);
        mix(s.boss.damage);
        mix(s.boss.body.x);
        mix(s.boss.body.y);
        for (auto &r : s.ironBalls) {
            mix(r.body.x);
            mix(r.body.y);
            mix(r.angle);
        }
        for (auto &k : s.firebars) {
            mix(k.active);
            mix(k.age);
        }
        mix(s.ring.collected);
        for (const auto &ball : s.ironBalls) {
            if (ball.group) {
                waiting |= 1u << ball.group;
                CHECK(ball.body.column() == r.ironBalls[ball.group - 1].x);
            } else if (ball.body.vx) {
                auto y = ball.body.row();
                if (y == 1888) {
                    releasing |= 2;
                }
                if (y == 1632 || y == 1712) {
                    releasing |= 4;
                }
                if (y == 1408) {
                    releasing |= 8;
                }
            }
        }
        if (z.finish == 2) {
            CHECK(z.position(r.snake, 0).x == 863 * Body::unit);
            shook = true;
        }
        if (z.finish == 58) {
            CHECK(z.position(r.snake, 0).y > 1104 * Body::unit && z.position(r.snake, 1).y == 1104 * Body::unit);
            fell = true;
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(s.boss.masked && s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90);
    CHECK(waiting == 14 && releasing == 14 && shook && fell);
    CHECK(s.starCoinMask == 7 && s.completedStars == (linked ? 46u : 0u));
    CHECK(s.room().snakeArena() && !s.transfers && s.doors == 1 && !s.sideExits);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.stomps == 3 && s.atCheckpoint() && !s.remainingFixed() &&
          !s.canAdvance());
    CHECK(!s.goal.points && s.goal.timeBonus == 15850 && !s.goal.oneUp);
    CHECK(s.coins == (linked ? 33u : 27u) && s.extraLives == (linked ? 10u : 0u));
    CHECK(skipped == (linked ? 127u : 127u) && hash == (linked ? 0x5f7be5f4u : 0xbbbf87c5u));
    return s.room().address;
}
static void snakeRetry(const Cartridge &cart) {
    Level level(cart, {8, 10, 1});
    Stage s(level);
    constexpr int u = Body::unit;
    const auto &room = s.room();
    const auto &path = room.snake;
    auto tile = [&](unsigned i) {
        auto p = path.cells[i];
        return room.terrain.cells[p.y / 16][p.x / 16];
    };
    CHECK(!tile(0) && tile(1) == path.tile && tile(7) == path.tile && !tile(8));
    for (unsigned i = 0; i < 60; ++i) {
        s.step({});
    }
    CHECK(!s.snake.running && !s.snake.offset && s.snake.head == 7);
    // The rear edge retracts without dragging a stationary rider.
    s.player = {568 * u, 3040 * u, 0, 0, true};
    s.step({});
    CHECK(s.snake.running && !s.snake.offset);
    s.dirty.clear();
    for (unsigned i = 0; i < 15; ++i) {
        s.step({});
    }
    CHECK(s.dirty.empty() && s.snake.offset == 15 && s.player.column() == 568);
    CHECK(s.snake.position(path, 0).x == 639 * u && s.snake.position(path, 7).x == 527 * u);
    s.step({});
    CHECK(s.dirty.size() == 2 && s.snake.head == 8 && !s.snake.offset);
    CHECK(!tile(1) && tile(8) == path.tile);
    s.restart();
    CHECK(!tile(8) && tile(1) == path.tile && !s.snake.running);
    // Both spike orientations must damage the small player.
    s.player = {584 * u, 2479 * u, 0, 2 * u};
    s.step({});
    CHECK(s.dying());
    s.restart();
    s.player = {616 * u, 2449 * u, 0, -3 * u};
    s.step({});
    CHECK(s.dying());
    s.restart();
    auto prior = s.deaths;
    for (unsigned i = 0; i < 7511; ++i) {
        s.step(Controls::snake(i));
    }
    CHECK(s.atCheckpoint() && s.starCoinMask == 7 && s.snake.running);
    s.player.y = (room.top + room.height + 100) * u;
    for (unsigned i = 0; i < 15 && s.deaths == prior; ++i) {
        s.step({});
    }
    for (unsigned i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(s.deaths == prior + 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.form == Form::Small && s.player.column() == 536 && s.player.row() == 2304);
    CHECK(!s.snake.running && s.snake.head == path.checkpoint + 7 && !s.snake.finish);
    CHECK(!tile(1) && tile(path.checkpoint + 1) == path.tile && s.ironBalls.empty());
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.player.column() == 312 && s.player.row() == 3056);
    CHECK(!tile(path.checkpoint + 1) && tile(1) == path.tile && !s.stomps);
    auto other = std::make_unique<Course>();
    cart.load({8, 10, 1}, *other);
    CHECK(other->snake.cells.size() == 492);
    cart.load({8, 10, 2}, *other);
    CHECK(other->snake.cells.empty() && other->ironBalls.empty() && other->firebars.empty());
    CHECK(other->maskedArena() && other->towerBoss && other->bubbles.size() == 2 && other->lava == 496);
}

static Address eruptionRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 8, 1});
    if (linked) {
        level.preloadNext(cart, 46);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::brigadeRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::eruptionRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.eruptionCourse() && r.kabombs.size() == 21 && s.eruption);
    CHECK(r.starCoins.size() == 2 && r.checkpoint);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    unsigned phases = 0, states = 0;
    for (unsigned t = 0; t < Controls::eruptionTicks; ++t) {
        s.step(linked ? Controls::eruptionRun(Controls::brigadeRunTicks + t) : Controls::eruption(t));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::eruptionTicks));
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;

        mix(s.stomps);
        mix(s.camera().y);
        mix(s.camera().x);
        auto &e = *s.eruption;
        mix(e.phase);
        mix(e.sequence);
        mix(e.remaining);
        mix(e.random.state);
        for (auto &r : e.rocks) {
            if (r.active) {
                mix(r.body.x);
                mix(r.body.y);
                mix(r.scale);
                mix(r.turn);
            }
        }
        for (auto &k : s.kabombs) {
            mix(k.phase);
            mix(k.body.x);
            mix(k.body.y);
            mix(k.fuse);
            mix(k.age);
        }
        phases |= 1u << e.phase;
        for (auto &k : s.kabombs) {
            states |= 1u << k.phase;
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(phases == 15 && (states & (1u << Kabomb::Walk)));
    CHECK(s.starCoinMask == 5 && s.completedStars == (linked ? 44u : 0u));
    CHECK(s.room().address.area == 1 && !s.transfers && !s.doors && !s.sideExits);
    CHECK(s.form == Form::Super && s.stomps == 6 && s.atCheckpoint() && !s.remainingFixed() && !s.canAdvance());
    CHECK(s.goal.points == 400 && s.goal.timeBonus == 16750 && !s.goal.oneUp);
    CHECK(s.coins == (linked ? 3u : 23u) && s.extraLives == (linked ? 10u : 0u));
    CHECK(skipped == (linked ? 13u : 46u) && hash == (linked ? 0x89f696a5u : 0xfe681a97u));
    return s.room().address;
}
static void eruptionRetry(const Cartridge &cart) {
    Level level(cart, {8, 8, 1});
    Stage s(level);
    using K = Kabomb;
    constexpr int u = Body::unit;
    // A large rock spans the center tile and its two neighbors.
    auto &e = *s.eruption;
    e.phase = Eruption::Rain;
    e.count = 1;
    e.rocks[0] = {{584 * u, 392 * u, 0, u}, 0, u, true};
    s.step({});
    for (unsigned x : {35, 36, 37}) {
        CHECK(!s.room().terrain.cells[25][x]);
    }
    CHECK(!e.rocks[0].active && e.phase == Eruption::Quiet);
    s.restart();
    for (unsigned x : {35, 36, 37}) {
        CHECK(s.room().terrain.cells[25][x]);
    }
    // A second hit cannot extend the fuse. The last 47 ticks stop the chase.
    auto &k = s.kabombs.front();
    k.body = {136 * u, 464 * u};
    k.phase = K::Walk;
    k.ignite();
    CHECK(k.phase == K::Jump && k.body.vy == -0x2000 && k.fuse == 0x120);
    s.step({});
    k.ignite();
    CHECK(k.fuse == 0x11f);
    k.phase = K::Run;
    k.fuse = 48;
    s.step({});
    CHECK(k.phase == K::Stand && k.fuse == 47);
    for (unsigned i = 0; i < 47; ++i) {
        s.step({});
    }
    CHECK(k.phase == K::Rise && (k.fuse == 16 || k.fuse == 20 || k.fuse == 24));
    auto rise = k.fuse;
    auto y = k.body.y;
    for (unsigned i = 0; i < rise; ++i) {
        s.step({});
    }
    CHECK(k.phase == K::Burst && k.body.y == y - int(rise) * 4 * u);
    for (unsigned i = 0; i < 15; ++i) {
        s.step({});
    }
    CHECK(k.phase == K::Burst);
    s.step({});
    CHECK(k.phase == K::Gone);
    s.restart();
    for (unsigned i = 0; i < 2310; ++i) {
        s.step(Controls::eruption(i));
    }
    CHECK(s.atCheckpoint() && s.starCoinMask == 5);
    s.player.y = (s.room().top + s.room().height + 100) * u;
    for (unsigned i = 0; i < 15 && !s.deaths; ++i) {
        s.step({});
    }
    CHECK(s.deaths == 1);
    for (unsigned i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.form == Form::Small && s.player.column() == 2088 && s.player.row() == 448);
    CHECK(s.eruption && s.eruption->phase == Eruption::Quiet && !s.eruption->sequence);
    CHECK(std::ranges::all_of(s.kabombs, [](const auto &enemy) { return enemy.phase == K::Waiting; }));
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.player.column() == 56 && s.player.row() == 464);
    CHECK(!s.stomps);
    s.kabombs.front().phase = K::Burst;
    s.kabombs.front().body = {s.player.x + 17 * u, s.player.y};
    s.step({});
    CHECK(s.dying());
    auto room = std::make_unique<Course>();
    cart.load({8, 8, 1}, *room);
    CHECK(room->kabombs.size() == 21);
    cart.load({8, 8, 2}, *room);
    CHECK(room->kabombs.empty() && room->starCoins.size() == 1 && room->starCoins.front().index == 1);
}

static Address brigadeRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 7, 1});
    if (linked) {
        level.preloadNext(cart, 45);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::volcanoRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::brigadeRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.brothersCourse() && r.hangTracks && r.koopas.size() == 23 && r.brothers.size() == 6);
    CHECK(r.lifts.size() == 4 && r.cannons.size() == 1 && r.starCoins.size() == 3);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    bool ledge = false, launch = false, hammer = false, fire = false, boomerang = false;
    unsigned longestChain = 0;
    for (unsigned t = 0; t < Controls::brigadeTicks; ++t) {
        s.step(linked ? Controls::brigadeRun(Controls::volcanoRunTicks + t) : Controls::brigade(t));
        longestChain = std::max(longestChain, s.stompChain());
        if (!linked && (t + 1 == 380 || t + 1 == 730)) {
            CHECK(std::ranges::any_of(s.koopas,
                                      [](const auto &k) { return k.phase == Koopa::Phase::Flipped && !k.age; }));
        }
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::brigadeTicks));
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;

        mix(s.stomps);
        mix(s.cannon.phase);
        mix(s.cannon.frame);
        mix(s.sledgeHold);
        mix(s.ring.collected);
        mix(s.camera().y);
        mix(s.camera().x);
        for (auto &e : s.brothers) {
            mix(e.age);
            mix(e.body.x);
            mix(e.body.y);
            mix(e.defeated);
            for (auto &shot : e.shots) {
                mix(shot.direction);
                if (shot.direction) {
                    mix(shot.body.x);
                    mix(shot.body.y);
                }
            }
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
        ledge |= s.ledge.attached();
        launch |= s.cannon.phase == Stage::Cannon::Launch;
        for (size_t i = 0; i < r.brothers.size(); ++i) {
            for (auto &shot : s.brothers[i].shots) {
                if (shot.direction) {
                    using B = Course::BrotherSpawn;
                    hammer |= r.brothers[i].kind == B::Sledge;
                    fire |= r.brothers[i].kind == B::Fire;
                    boomerang |= r.brothers[i].kind == B::Boomerang;
                }
            }
        }
    }
    CHECK(longestChain == (linked ? 4u : 2u));
    CHECK(ledge && launch && hammer && fire && boomerang);
    CHECK(s.ring.collected == 255);
    CHECK(s.starCoinMask == 7 && s.completedStars == (linked ? 41u : 0u));
    CHECK(s.room().address.area == 1 && !s.transfers && !s.doors && !s.sideExits);
    CHECK(s.form == Form::Super && s.stomps == 10 && s.atCheckpoint() && !s.remainingFixed() && !s.canAdvance());
    CHECK(s.goal.points == 800 && s.goal.timeBonus == 16450 && !s.goal.oneUp);
    CHECK(s.coins == (linked ? 79u : 9u) && s.extraLives == (linked ? 9u : 0u));
    CHECK(skipped == (linked ? 23u : 53u) && hash == (linked ? 0x178dbcc2u : 0x5db25a50u));
    return s.room().address;
}
static void brigadeRetry(const Cartridge &cart) {
    Level level(cart, {8, 7, 1});
    Stage s(level);
    for (unsigned i = 0; i < 2528; ++i) {
        s.step(Controls::brigade(i));
    }
    CHECK(s.atCheckpoint() && s.starCoinMask == 7 && s.sledgeHold && s.brothers.size() == 6);
    s.player.y = (s.room().top + s.room().height + 100) * Body::unit;
    for (unsigned i = 0; i < 15 && !s.deaths; ++i) {
        s.step({});
    }
    CHECK(s.deaths == 1);
    for (unsigned i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.starCoinMask == 1 && !s.sledgeHold);
    CHECK(s.form == Form::Small && s.player.column() == 1816 && s.player.row() == 720);
    CHECK(std::ranges::none_of(s.brothers, [](auto &enemy) { return enemy.defeated; }));
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.player.column() == 56);
    CHECK(!s.ring.age && !s.sledgeHold && !s.stomps);
    auto room = std::make_unique<Course>();
    cart.load({8, 7, 1}, *room);
    CHECK(room->brothers.size() == 6 && room->hangTracks);
    cart.load({8, 6, 2}, *room);
    CHECK(room->brothers.empty() && !room->hangTracks);
}

static Address volcanoRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 6, 1});
    if (linked) {
        level.preloadNext(cart, 44);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::balanceRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::volcanoRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.volcanoShaft() && r.wrapMask == 0xfffff && r.lava == 2544 && r.lavaSpeed == 0x200);
    CHECK(r.platforms.size() == 7 && r.cannons.size() == 2 && r.launchers.size() == 4 && r.starCoins.size() == 3);
    CHECK(r.walkerPipe && r.walkers.size() == 3 && r.koopas.size() == 5 && r.spiked.size() == 5);
    CHECK(r.horizontalDistance(255 * Body::unit) == Body::unit);
    CHECK(r.horizontalDistance(-255 * Body::unit) == Body::unit);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    bool wrapped = false, pipe = false, spun = false, emitted = false;
    for (unsigned t = 0; t < Controls::volcanoTicks; ++t) {
        s.step(linked ? Controls::volcanoRun(Controls::balanceRunTicks + t) : Controls::volcano(t));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::volcanoTicks));
        // The powered dive clears all three layers without landing in
        // between. Each impact is twelve updates after the previous one.
        if (t == 1794 || t == 1806 || t == 1818) {
            CHECK(s.pound.phase == GroundPound::Phase::Break && !s.player.grounded);
            CHECK(s.player.row() == 1312 + int((t - 1794) / 12) * 16);
        }
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        mix(s.stomps);
        mix(s.cannon.phase);
        mix(s.cannon.frame);
        mix(s.spin.active);
        mix(s.lavaHeight);
        mix(s.camera().y);
        mix(s.sideExits);
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
        wrapped |= t < 60 && s.player.column() > 200;
        pipe |= s.cannon.phase == Stage::Cannon::Launch;
        spun |= s.spin.active;
        emitted |= std::ranges::any_of(s.enemies, [](auto &e) { return e.emerging > 0; });
    }
    CHECK(wrapped && pipe && spun && emitted);
    CHECK(s.starCoinMask == 7 && s.completedStars == (linked ? 38u : 0u));
    CHECK(s.room().address.area == 2 && s.room().wrapMask == -1 && !s.transfers && !s.doors && s.sideExits == 1);
    CHECK(s.form == Form::Super && s.stomps == 2 && s.atCheckpoint() && !s.remainingFixed() && !s.canAdvance());
    CHECK(s.goal.points == 800 && s.goal.timeBonus == 16350 && !s.goal.oneUp);
    CHECK(s.coins == (linked ? 70u : 5u) && s.extraLives == (linked ? 9u : 0u));
    // Count the edge of the pad before its center enters the camera.
    CHECK(skipped == 106 && hash == 0xde2a778au);
    return s.room().address;
}
static void volcanoRetry(const Cartridge &cart) {
    Level level(cart, {8, 6, 1});
    Stage s(level);
    constexpr int unit = Body::unit;
    CHECK(s.lavaHeight == 2544 * unit && !s.atCheckpoint());
    for (unsigned i = 0; i < 600 && !s.dying(); ++i) {
        s.step({});
    }
    CHECK(s.dying() && s.deaths == 1);
    for (unsigned i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.lavaHeight == 2544 * unit && s.player.column() == 40);
    // The longer interval spans the mushroom transformation pause.
    constexpr unsigned spawns[]{820, 933, 1200, 1313};
    unsigned emitted = 0;
    for (unsigned i = 0; i < 1920; ++i) {
        s.step(Controls::volcano(i));
        if (std::ranges::any_of(s.enemies, [](auto &e) { return e.emerging == 32; })) {
            CHECK(emitted < std::size(spawns) && i == spawns[emitted]);
            ++emitted;
        }
    }
    CHECK(emitted == std::size(spawns));
    CHECK(s.atCheckpoint() && s.starCoinMask == 3 && s.form == Form::Super);
    for (unsigned i = 0; i < 600 && !s.dying(); ++i) {
        s.step({});
    }
    CHECK(s.dying() && s.deaths == 2);
    for (unsigned i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(s.atCheckpoint() && !s.dying() && s.player.column() == 168 && s.player.row() == 1776);
    CHECK(s.starCoinMask == 1 && s.lavaHeight == 2544 * unit && s.camera().y == 1664);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.player.row() == 2480 && s.lavaHeight == 2544 * unit);
    // The area loader also supports reusing one course during coverage checks.
    auto room = std::make_unique<Course>();
    cart.load({8, 6, 1}, *room);
    CHECK(room->walkerPipe && room->lavaSpeed);
    cart.load({8, 6, 2}, *room);
    CHECK(!room->walkerPipe && !room->lavaSpeed && room->wrapMask == -1);
}

static Address balanceRoute(const Cartridge &cart, bool linked, bool toss = false) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 5, 1});
    if (linked) {
        level.preloadNext(cart, 43);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::dryCastleRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::balanceRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.balanceHall() && r.islets.size() == 22 && r.bubbles.size() == 17 && r.lava == 480);
    CHECK(std::ranges::count(r.islets, true, &Course::Islet::wide) == 5);
    CHECK(r.scrollLimits.size() == 2 && r.scrollLimits[0].right == 2112 && r.scrollLimits[1].left == 2976);
    CHECK(r.islets[0].x == 528 && r.islets[0].y == 432 && r.islets[0].wide);
    CHECK(r.islets[2].x == 912 && r.islets[2].y == 464 && !r.islets[2].wide);
    CHECK(r.koopas.size() == 13 && r.walkers.size() == 5 && r.starCoins.size() == 3);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    bool wide = false, narrow = false, kicked = false;
    Body grip;
    unsigned lastPose = 0;
    for (unsigned t = 0; t < Controls::balanceTicks; ++t) {
        s.step(linked ? Controls::balanceRun(Controls::dryCastleRunTicks + t)
                      : toss ? Controls::balanceToss(t) : Controls::balance(t));
        CHECK(s.hasShell() == (toss && t >= 1059 && t < 1081));
        if (toss && t == 1076) {
            const auto &shell = s.koopas.at(0);
            CHECK(shell.phase == Koopa::Phase::Carried && shell.age == 24 && !s.carryMotion().tick);
        }
        if (toss && t == 1080) {
            grip = s.koopas.at(0).body;
        }
        if (toss && t == 1081) {
            // Throw left while moving right. Only movement in the
            // throw direction may contribute to the launch velocity.
            const auto &shell = s.koopas.at(0);
            CHECK(s.player.vx > 0 && shell.phase == Koopa::Phase::Slide && shell.playerKick);
            CHECK(shell.body.vx == -0x2800 && !shell.age && !shell.chain);
            CHECK(shell.body.x == grip.x - 6 * Body::unit && shell.body.y == grip.y);
        }
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::balanceTicks));
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        if (toss && t >= 1075 && t <= 1106) {
            auto actor = std::ranges::find_if(f.actors, [](const auto &a) { return a.anchor[3] == 0.25f; });
            CHECK(actor != f.actors.end());
            if (t >= 1076 && t < 1106) {
                CHECK(s.carryMotion().phase == CarryMotion::Throw && s.carryMotion().tick == t - 1076);
                CHECK(actor->anchor[2] == -1);
                // The ROM holds each throw key for two frames. The
                // follow-through still faces left after launch.
                CHECK((actor->pose != lastPose) == (t % 2 == 0));
            } else {
                CHECK(s.carryMotion().phase == (t == 1075 ? CarryMotion::Hold : CarryMotion::None));
            }
            lastPose = actor->pose;
        }
        s.dirty.clear();
        skipped += !f.changed;
        mix(s.stomps);
        mix(s.onBoard());
        for (auto &islet : s.islets) {
            mix(islet.deck.angle);
            mix(islet.deck.offset);
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
        if (room->balanceHall() && (s.player.column() < 2112 || s.player.column() >= 2976)) {
            CHECK(s.camera().y >= 288);
        }
        if (t == 335) {
            narrow = s.onBoard() && s.islets[2].deck.angle == -349 && s.player.row() == 427;
        }
        if (t == 1075) {
            wide = s.onBoard() && s.islets[12].deck.offset < 0;
            CHECK(s.starCoinMask == 1 && s.player.column() > 2650);
        }
        if (t == (toss ? 1102 : 1075)) {
            CHECK(s.starCoinMask == 1);
            kicked =
                std::ranges::any_of(s.starCoins, [](auto &coin) { return coin.spawn.index == 1 && coin.shellContact; });
        }
        if (t == (toss ? 1103 : 1076)) {
            CHECK(s.starCoinMask == 3 && s.movingCoins == 1);
        }
    }
    CHECK(wide && narrow && kicked);
    CHECK(s.starCoinMask == 7 && s.completedStars == (linked ? 35u : 0u));
    CHECK(s.room().address.area == 2 && s.transfers == 1 && !s.doors && s.islets.empty());
    CHECK(s.stomps == 4 && !s.atCheckpoint() && !s.remainingFixed() && !s.canAdvance());
    CHECK(s.goal.points == 400 && s.goal.timeBonus == 13100 && !s.goal.oneUp);
    CHECK(s.coins == (linked ? 65u : 18u) && s.extraLives == (linked ? 9u : 0u));
    CHECK(skipped == 108 && hash == (toss ? 0x7695346au : 0x6fc60809u));
    return s.room().address;
}

static void balanceRetry(const Cartridge &cart) {
    // At the tilt stop, keep the final angle and integrate gravity only
    // on the following step. Riders leaving do not brake the platform.
    Islet island;
    island.advance(false, true, 64 * Body::unit);
    CHECK(!island.deck.angle && island.deck.speed == 32);
    island.advance(false, true, 200 * Body::unit);
    CHECK(island.deck.angle == 32 && island.deck.speed == 96);
    for (int i = 0; i < 112; ++i) {
        island.advance(false, false, 0);
    }
    CHECK(island.deck.angle == Islet::limit && !island.deck.offset);
    island.advance(false, false, 0);
    CHECK(island.deck.angle == Islet::limit && island.deck.offset == -0x300);
    for (int i = 0; i < 16; ++i) {
        island.advance(false, false, 0);
    }
    CHECK(island.deck.velocity == -0x2000);
    Level level(cart, {8, 5, 1});
    Stage s(level);
    for (unsigned t = 0; t < 336; ++t) {
        s.step(Controls::balance(t));
    }
    CHECK(s.onBoard() && s.islets[2].deck.speed < 0);
    // Walk off the right edge into lava instead of jumping to safety.
    for (unsigned t = 0; t < 300 && (!s.deaths || s.dying()); ++t) {
        s.step({1, true});
    }
    CHECK(s.deaths == 1 && s.player.column() == 40 && s.player.row() == 464 && !s.onBoard());
    CHECK(!s.starCoinMask && !s.movingCoins && s.islets.size() == 22);
    for (auto &m : s.islets) {
        CHECK(!m.deck.angle && !m.deck.speed && !m.deck.offset && !m.previousAngle);
    }
}

static Address dryCastleRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 11, 1});
    if (linked) {
        level.preloadNext(cart, 42);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::scuttleRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::dryCastleRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.dryHall() && r.rails && r.rails->starts.size() == 14 && r.toggles.size() == 5);
    CHECK(r.squares.size() == 8 && r.pendulum && r.pendulum->units == 6 && r.rails->second.units == 7);
    CHECK(r.dryBones.size() == 2 && r.bubbles.size() == 8 && r.lava == 480 && r.starCoins.size() == 3);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned flags = 0, grips = 0, throws = 0, phases = 0, skipped = 0, hash = 2166136261u;
    bool reversed = false;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::dryCastleTicks; ++t) {
        s.step(linked ? Controls::dryCastleRun(t + Controls::scuttleRunTicks) : Controls::dryCastle(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::dryCastleTicks));
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        flags |= s.liftFlags;
        if (s.pendulum.grip) {
            grips |= s.player.column() < 2500 ? 1 : 2;
        }
        for (auto &rail : s.rails) {
            reversed |= rail.reverse;
        }
        for (auto &shot : s.castle.bones) {
            throws += shot.age == 2;
        }
        phases |= 1u << s.castle.phase;
        mix(s.liftFlags);
        mix(s.stomps);
        mix(s.pendulum.grip);
        mix(s.castle.phase);
        mix(s.castle.frame);
        mix(s.castle.body.x);
        mix(s.castle.body.y);
        mix(s.castle.clearedTiles);
        for (auto &shot : s.castle.bones) {
            if (shot.age) {
                mix(shot.age);
                mix(shot.body.x);
                mix(shot.body.y);
            }
        }
        for (auto &rail : s.rails) {
            if (rail.age) {
                mix(rail.x);
                mix(rail.y);
            }
        }
        for (auto &square : s.squares) {
            mix(square.angle);
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(reversed && flags == 3 && grips == 3 && throws == 3);
    for (auto phase : {CastleBoss::Intro, CastleBoss::Throw, CastleBoss::Breathe, CastleBoss::Jump,
                       CastleBoss::Collapse, CastleBoss::Victory}) {
        CHECK(phases & (1u << phase));
    }
    CHECK(hash == 0x1a34ebfdu && skipped == 1051);
    CHECK(s.room().dryBridge() && !s.room().lava && s.castle.clearedTiles == 14);
    CHECK(s.atCheckpoint() && s.doors == 1 && !s.transfers && !s.sideExits && !s.remainingFixed());
    CHECK(s.coins == (linked ? 47u : 13u) && s.extraLives == (linked ? 9u : 0u));
    CHECK(s.completedStars == (linked ? 35u : 0u) && !s.starCoinMask && s.goal.timeBonus == 22100);
    return r.address;
}
static void dryCastleStars(const Cartridge &cart) {
    Level level(cart, {8, 11, 1});
    Stage s(level);
    for (unsigned t = 0; t < dryStarsTicks; ++t) {
        s.step(dryStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == dryStarsTicks));
        CHECK(s.starCoinMask == (t < 187 ? 0u : t < 767 ? 1u : t < 2041 ? 3u : 7u));
        if (t == 680) {
            CHECK(s.onBoard() && s.player.column() == 1424 && s.player.row() == 400);
        } else if (t == 767) {
            CHECK(s.onBoard() && s.player.column() == 1358 && s.player.row() == 456);
        } else if (t == 1324) {
            CHECK(s.atCheckpoint() && s.liftFlags == 1);
        } else if (t == 2041) {
            CHECK(s.liftFlags == 6 && !s.doors);
        }
    }
    CHECK(s.room().dryBridge() && s.doors == 1 && !s.transfers && !s.remainingFixed());
    CHECK(s.form == Form::Small && s.coins == 12 && s.goal.timeBonus == 20850);

    // Stay on board after collecting the second coin. This time the
    // lift leaves a diagonal, drifts right and lands on a flat track.
    s.restart();
    for (unsigned t = 0; t <= 970; ++t) {
        s.step(t < 831 ? dryStars(t) : Controls{0, true});
        CHECK(!s.dying());
        if (t >= 831) {
            CHECK(s.onBoard() && s.starCoinMask == 3);
        }
    }
    CHECK(s.player.column() == 1506 && s.player.row() == 424);
}
static void dryCastleRetry(const Cartridge &cart) {
    Level level(cart, {8, 11, 1});
    Stage s(level);
    // Miss the first triangle after the checkpoint. The retry must
    // restore the upper track and discard both the rider and the switch.
    for (unsigned t = 0; t < 1143; ++t) {
        s.step(Controls::dryCastle(t));
    }
    CHECK(s.atCheckpoint() && s.liftFlags == 1);
    for (unsigned t = 0; t < 300 && (!s.deaths || s.dying()); ++t) {
        s.step({1, true});
    }
    CHECK(s.deaths == 1 && s.player.column() == 2280 && s.player.row() == 432);
    CHECK(s.liftFlags == 2 && !s.pendulum.grip && s.rails.size() == 14);

    // Release the second rope four ticks later to board the lower
    // platform. The door must stay off this route and the camera
    // must follow the player past the right edge of the doorway.
    s.restart();
    for (unsigned t = 0; t < 1660; ++t) {
        s.step(t < 1411 ? Controls::dryCastle(t) : dryPassage(t - 1411));
        CHECK(!s.dying() && s.room().dryHall());
    }
    CHECK(s.player.column() == 3178 && s.player.row() == 456 && s.player.grounded);
    CHECK(s.camera().x > 2928 && s.player.column() - int(s.camera().x) < 224 && !s.doors);

    // Cross the hidden lifts, latch the return platform, collect the
    // third Star Coin and ride back underneath the same scroll marker.
    for (unsigned t = 1660; t < 2670; ++t) {
        s.step(dryPassage(t - 1411));
        CHECK(!s.dying());
    }
    CHECK(s.starCoinMask == 4 && s.doors == 1 && s.room().dryBridge());
}

static Address scuttleRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 4, 1});
    if (linked) {
        level.preloadNext(cart, 41);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::morayRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::scuttleRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    const auto &r = s.room();
    CHECK(r.scuttleCourse() && r.stones.size() == 16 && r.webs && r.webs->nests.size() == 7 &&
          r.webs->zones.size() == 3);
    std::optional<FrameChanges> changes;
    FrameChanges::enter(changes, r.terrain);
    unsigned phases = 0, platforms = 0, peak = 0, skipped = 0, hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::scuttleTicks; ++t) {
        s.step(linked ? Controls::scuttleRun(t + Controls::morayRunTicks) : Controls::scuttle(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::scuttleTicks));
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        mix(s.activeStones.size());
        mix(s.scuttlebugs.size());
        mix(s.stomps);
        peak = std::max(peak, unsigned(s.scuttlebugs.size()));
        for (auto &a : s.scuttlebugs) {
            mix(a.phase);
            mix(a.body.x);
            mix(a.body.y);
            if (a.phase == Stage::Scuttlebug::Hanging) {
                // The 144-pixel thread exceeds a signed fixed12 product at full extension.
                CHECK(a.body.y >= a.anchorY && a.body.y <= a.anchorY + a.length);
            }
            phases |= 1u << a.phase;
        }
        for (auto z : s.webState.creators) {
            mix(z.count);
        }
        for (auto i : s.activeStones) {
            mix(s.stones[i].x);
            mix(s.stones[i].y);
            platforms |= 1u << i;
        }
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
        CHECK(s.starCoinMask == (t < 712 ? 0u : t < 1327 ? 1u : 3u));
    }
    CHECK(phases == 0x1ff && platforms == 0xffff && peak == 5 && skipped == 77 && hash == 0x64a6761fu);
    for (auto z : s.webState.creators) {
        CHECK(z.count == 2);
    }
    CHECK(s.atCheckpoint() && !s.transfers && !s.doors && s.stomps == 4);
    CHECK(s.coins == (linked ? 34u : 26u) && s.extraLives == (linked ? 9u : 0u));
    CHECK(s.completedStars == (linked ? 33u : 0u) && s.goal.points == 800 && s.goal.timeBonus == 12800);
    return r.address;
}

static void scuttleRetry(const Cartridge &cart) {
    Level level(cart, {8, 4, 1});
    Stage s(level);
    // Jump early from the horizontal movers and miss the longer platform.
    for (unsigned t = 0; t < 1649; ++t) {
        s.step(t < 1521 ? Controls::scuttle(t) : Controls{1, true, t >= 1561});
    }
    CHECK(!s.deaths && s.starCoinMask == 3 && s.atCheckpoint());
    s.step({1, true});
    CHECK(s.deaths == 1 && s.player.column() == 1688 && s.player.row() == 752);
    CHECK(s.starCoinMask == 1 && !s.stomps && s.scuttlebugs.empty() && !s.webState.spawned);
    for (auto z : s.webState.creators) {
        CHECK(!z.count && !z.delay);
    }
    s.step({1, true});
    CHECK(s.scuttlebugs.size() == 6 && s.webState.spawned == 0x3f);
}

static void scuttleStar(const Cartridge &cart) {
    Level level(cart, {8, 4, 1});
    Stage s(level);
    // Take the lower path after the second Star Coin. Hit the Star
    // block from below and jump back to catch the bouncing item.
    // These inputs run from the entrance without editing the stage.
    for (unsigned t = 0; t < 2170; ++t) {
        auto input = t < 1423   ? Controls::scuttle(t)
                     : t < 1450 ? Controls{-1, true}
                     : t < 1490 ? Controls{1, true, true}
                     : t < 1530 ? Controls{}
                     : t < 1561 ? Controls{-1, true, true}
                     : t < 1589 ? Controls{1, true}
                                : Controls{};
        s.step(input);
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && !s.extraLives);
        CHECK(s.star == (t < 1569 ? 0u : 2169 - t));
        unsigned hits = (t >= 1587) + (t >= 1712) + (t >= 2011);
        CHECK(s.starChain() == (t < 2159 ? hits : 0u));
    }
    CHECK(s.atCheckpoint() && s.starCoinMask == 3);
}

static Address morayRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 3, 1});
    if (linked) {
        level.preloadNext(cart, 40);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::crusherTowerRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::morayRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    std::optional<FrameChanges> changes;
    const Course *prior = nullptr;
    unsigned views = 0, skipped = 0, chasing = 0, peak = 0;
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::morayTicks; ++t) {
        s.step(linked ? Controls::morayRun(t + Controls::crusherTowerRunTicks) : Controls::moray(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::morayTicks));
        const auto &room = s.room();
        if (prior != &room) {
            prior = &room;
            CHECK(views < 3 && room.address.area == (views == 1 ? 2u : 1u) && room.viewId == (views == 2 ? 1u : 0u));
            CHECK(bool(room.morays) == (views == 1));
            if (room.morays) {
                CHECK(room.morays->eels.size() == 21 && room.bumpers.size() == 9);
                CHECK(room.underwater && room.fish.size() == 16 && room.currents.size() == 11);
            }
            ++views;
            FrameChanges::enter(changes, room.terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        auto &q = s.pursuit;
        chasing += q.chasing;
        peak = std::max(peak, unsigned(s.morays.size()));
        mix(q.x);
        mix(q.y);
        mix(q.age);
        mix(s.morays.size());
        mix(s.fish.size());
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(views == 3 && chasing == 4208 && peak == 6 && skipped == 270 && hash == 0x4e61866u);
    CHECK(s.atCheckpoint() && s.transfers == 2 && !s.doors && !s.sideExits);
    CHECK(s.coins == (linked ? 8u : 14u) && s.extraLives == (linked ? 9u : 0u));
    CHECK(s.starCoinMask == 5 && s.completedStars == (linked ? 31u : 0u));
    CHECK(s.goal.points == 2000 && s.goal.timeBonus == 13350);
    return s.room().address;
}

static void morayRetry(const Cartridge &cart) {
    Level level(cart, {8, 3, 1});
    Stage bubble(level);
    for (unsigned t = 0; t < 344; ++t) {
        bubble.step({1, true, (t >= 314 && t < 327) || t >= 332});
    }
    CHECK(bubble.pursuit.lock == 63 && bubble.player.vx == -3500 && bubble.player.vy == 4734);
    CHECK(bubble.bumpers.size() == 9);
    // Wait under the second coin until the giant moray opens the pocket.
    // A late escape hits its head, forcing a checkpoint restart in the shaft.
    Stage s(level);
    for (unsigned t = 0; t < 4452; ++t) {
        s.step(t < 4324 ? morayStars(t) : Controls{0, true});
        if (t == 4299) {
            CHECK(s.room().terrain.cells[19][185] && s.starCoinMask == 1);
        } else if (t == 4323) {
            CHECK(!s.room().terrain.cells[19][185] && s.starCoinMask == 3);
        } else if (t == 4340) {
            CHECK(s.dying() && s.pursuit.pause == 120);
        }
    }
    CHECK(s.atCheckpoint() && s.deaths == 1 && !s.dying() && !s.pursuit.chasing && !s.starCoinMask);
    CHECK(s.player.column() == 72 && s.player.row() == 768 && s.room().address.area == 2);
    CHECK(s.room().terrain.cells[19][185]);
}

static Address crusherTowerRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 9, 1});
    if (linked) {
        level.preloadNext(cart, 39);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    // The linked route includes two spike directions in previous rooms.
    CHECK(gpu.stoneBytes() == (StoneTextures::faces + (linked ? 2 : 0)) * sizeof(StoneTextures::Tile));
    if (linked) {
        for (unsigned t = 0; t < Controls::cisternRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::crusherTowerRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    std::optional<FrameChanges> changes;
    const Course *prior = nullptr;
    unsigned views = 0, skipped = 0, throws = 0, jumps = 0;
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::crusherTowerTicks; ++t) {
        s.step(linked ? Controls::crusherTowerRun(t + Controls::cisternRunTicks) : Controls::crusherTower(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::crusherTowerTicks));
        const auto &room = s.room();
        if (prior != &room) {
            prior = &room;
            CHECK(views < 2 && (views ? room.crusherArena() : room.crusherTower()));
            CHECK(room.stones.size() == (views ? 2u : 15u));
            ++views;
            FrameChanges::enter(changes, room.terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        auto &b = s.boss;
        throws += b.phase == TowerBoss::Throw && !b.frame;
        jumps += b.phase == TowerBoss::HighJump && !b.frame;
        mix(b.phase);
        mix(b.body.x);
        mix(b.body.y);
        mix(b.damage);
        mix(s.koopas.size());
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(views == 2 && s.doors == 1 && !s.transfers && !s.sideExits && s.atCheckpoint());
    CHECK(throws == 1 && jumps == 1 && skipped == 797 && hash == 0x4f73976eu);
    CHECK(s.boss.masked && s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90);
    CHECK(s.coins == (linked ? 94u : 22u) && s.extraLives == (linked ? 8u : 0u));
    CHECK(!s.starCoinMask && s.completedStars == (linked ? 31u : 0u));
    CHECK(!s.goal.points && s.goal.timeBonus == 19150 && s.stomps == 8);
    return s.room().address;
}

static void crusherTowerStars(const Cartridge &cart) {
    Level level(cart, {8, 9, 1});
    Stage s(level);
    const auto &hidden = level.start().terrain.cells[1296 / 16][608 / 16];
    CHECK(hidden == 0xb3);
    for (unsigned t = 0; t < crusherStarsTicks; ++t) {
        s.step(crusherStars(t));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == crusherStarsTicks));
        CHECK(s.starCoinMask == (t < 351 ? 0u : t < 2897 ? 1u : t < 4805 ? 3u : 7u));
        CHECK(s.atCheckpoint() == (t >= 3403));
        if (t == 4781) {
            // A wall kick lands on the block revealed above the door.
            CHECK(hidden != 0xb3 && s.player.grounded && s.player.column() == 624 && s.player.row() == 1296);
        }
    }
    CHECK(s.room().crusherArena() && s.doors == 1 && !s.transfers && !s.sideExits);
    CHECK(s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90 && s.stomps == 7);
    CHECK(s.goal.timeBonus == 18500 && s.coins == 25 && s.form == Form::Small);
    s.restart();
    CHECK(s.room().crusherTower() && hidden == 0xb3 && !s.starCoinMask);
}

static void crusherTowerRetry(const Cartridge &cart) {
    Level level(cart, {8, 9, 1});
    Stage s(level);
    // Stand still through the first throw. The projectile must stay
    // live through impact, then be discarded on a checkpoint restart.
    for (unsigned t = 0; t < 5176; ++t) {
        s.step(t < 5038 ? Controls::crusherTower(t) : Controls{0, true});
        if (t == 5037) {
            CHECK(s.boss.holdingShell() && s.koopas.empty());
        } else if (t == 5043) {
            CHECK(!s.boss.holdingShell() && s.koopas.size() == 1);
        } else if (t == 5058) {
            CHECK(s.dying() && s.deaths == 1);
        }
    }
    CHECK(s.room().crusherTower() && s.atCheckpoint() && !s.dying() && s.deaths == 1);
    CHECK(s.boss.phase == TowerBoss::Absent && s.koopas.empty());
    CHECK(s.player.x == 792 * Body::unit && s.player.y == 1872 * Body::unit);

    // Stomp the incoming shell and kick it back. Branch at impact
    // to check both recovery and an attack during the stun window.
    static constexpr Controls::Run counter[] = {{8, 1, true}, {4, 1}, {16, 1, true}, {32, -1},      {4, 0},
                                                {4, 1, true}, {8, 0}, {20, -1},      {4, -1, true}, {16, -1}};
    Stage kick(level);
    for (unsigned t = 0; t < 5110; ++t) {
        auto input = t < 5038 ? Controls::crusherTower(t) : Controls::sprint<counter>(t - 5038);
        if (t == 5093) {
            input.run = false; // Return the shell to the boss immediately.
        }
        kick.step(input);
        if (t == 5077) {
            CHECK(kick.koopas.size() == 1 && kick.koopas[0].phase == Koopa::Phase::Rest);
        } else if (t == 5101) {
            CHECK(kick.koopas.size() == 1 && kick.koopas[0].phase == Koopa::Phase::Slide && kick.koopas[0].body.vx < 0);
        }
    }
    CHECK(kick.boss.phase == TowerBoss::Stunned && kick.boss.frame == 1 && kick.koopas.empty());
    Stage wait = kick;
    for (unsigned i = 1; i < 255; ++i) {
        wait.step({0, true});
    }
    CHECK(wait.boss.phase == TowerBoss::Stunned && !wait.boss.damage);
    wait.step({0, true});
    CHECK(wait.boss.phase == TowerBoss::Ready && !wait.deaths);
    for (unsigned t = 5110; t < 5154; ++t) {
        kick.step(Controls::sprint<counter>(t - 5038));
    }
    CHECK(kick.boss.phase == TowerBoss::Hurt && kick.boss.damage == 0x30 && !kick.deaths);
}

static Address cisternRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 2, 1});
    if (linked) {
        level.preloadNext(cart, 38);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::graveyardRunTicks; ++t) {
            if (Controls::startsNextCourse(t)) {
                CHECK(s.cleared() && s.advance());
            }
            s.step(Controls::cisternRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.advance());
    }
    std::optional<FrameChanges> changes;
    const Course *prior = nullptr;
    unsigned views = 0, skipped = 0, ridden = 0, phases = 0;
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::cisternTicks; ++t) {
        s.step(linked ? Controls::cisternRun(t + Controls::graveyardRunTicks) : Controls::cistern(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::cisternTicks));
        const auto &room = s.room();
        if (prior != &room) {
            prior = &room;
            CHECK(views < 7 && room.address.area == (views == 0 || views == 6 ? 1u : 2u));
            CHECK(room.viewId == (views == 0 ? 0 : views == 6 ? 1 : views - 1));
            if (room.address.area == 2) {
                CHECK(room.water && room.water->alpha == 20);
                CHECK(room.waterSwitch.has_value() == (room.viewId != 2));
                CHECK(room.barrelCenters.size() == (room.viewId == 1 ? 5u : 0u));
                CHECK(room.growingBlocks.size() == (room.viewId == 4 ? 2u : 0u));
                if (room.waterSwitch) {
                    CHECK(room.waterSwitch->inverted == (room.viewId != 1));
                    CHECK(room.waterSwitch->event == room.water->event);
                }
            }
            ++views;
            FrameChanges::enter(changes, room.terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        for (auto &b : s.barrels) {
            mix(b.y);
            mix(b.turn);
            mix(b.ridden);
            phases |= 1u << b.phase;
            ridden += b.ridden;
        }
        mix(s.waterRise);
        mix(s.switchContacts);
        mix(s.waterTimer);
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(views == 7 && s.transfers == 6 && !s.doors && !s.sideExits && s.atCheckpoint());
    CHECK(ridden == 36 && phases == 11 && skipped == 661 && hash == 0xb5a7bb05u);
    CHECK(s.coins == (linked ? 72u : 12u) && s.extraLives == (linked ? 8u : 0u));
    CHECK(!s.starCoinMask && s.completedStars == (linked ? 31u : 0u));
    CHECK(s.goal.points == 200 && s.goal.timeBonus == 10850);
    return s.room().address;
}

static void cisternRetry(const Cartridge &cart) {
    Level level(cart, {8, 2, 1});
    Stage s(level);
    for (unsigned t = 0; t < 1500; ++t) {
        s.step(t < 466 ? Controls::cistern(t) : Controls{0, true});
        if (t == 466) {
            CHECK(s.switchContacts == 5 && s.waterTimer == 897);
        } else if (t == 1006) {
            CHECK(s.waterRise == 640 * Body::unit && s.waterTimer == 357);
        }
    }
    CHECK(!s.switchContacts && !s.waterTimer && !s.waterRise && !s.deaths);

    // Brake on the last barrel and stay on it until it ejects the rider.
    Stage ride(level);
    for (unsigned t = 0; t < 2045; ++t) {
        ride.step(t < 1981 ? Controls::cistern(t) : Controls{t < 2004 ? -1 : 0, true});
    }
    auto barrel = std::ranges::find_if(ride.barrels, [](const auto &b) { return b.ridden; });
    CHECK(barrel != ride.barrels.end());
    CHECK(barrel->phase == Stage::Barrel::Sink && ride.player.grounded);
    CHECK(ride.player.y == barrel->y - 16 * Body::unit);
    ride.step({0, true});
    CHECK(!barrel->ridden && barrel->phase == Stage::Barrel::Recover);
    CHECK(!ride.player.grounded && ride.player.vy == -Body::unit);

    // Wall jump off the left side of the last shaft. Rejoin the normal
    // route in the checkpoint pipe six ticks later with the first coin.
    Stage bonus(level);
    for (unsigned t = 0; t < 4912; ++t) {
        bonus.step(cisternFirstCoin(t));
        if (t == 2979) {
            CHECK(bonus.starCoinMask == 1 && !bonus.atCheckpoint());
        }
    }
    CHECK(bonus.atCheckpoint() && bonus.room().address.area == 1 && bonus.room().viewId == 1);
    Stage retry = bonus;
    for (unsigned t = 4906; t < Controls::cisternTicks; ++t) {
        bonus.step(Controls::cistern(t));
    }
    CHECK(bonus.cleared() && !bonus.deaths && bonus.starCoinMask == 1);
    for (unsigned t = 0; t < 76; ++t) {
        retry.step({1, true});
    }
    CHECK(retry.deaths == 1 && retry.atCheckpoint() && !retry.cleared() && retry.starCoinMask == 1);
    CHECK(retry.room().address.area == 2 && retry.room().viewId == 2);
    CHECK(retry.player.x == 952 * Body::unit && retry.player.y == 2192 * Body::unit);
    CHECK(!retry.switchContacts && !retry.waterTimer && !retry.waterRise && retry.barrels.empty());
}

static Address graveyardRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{8, 1, 1});
    if (linked) {
        level.preloadNext(cart, 37);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::tankRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::graveyardRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && s.advance());
    }
    CHECK(s.room().graveyard() && s.crows.size() == 9 && s.pumpkins.size() == 9 && s.boos.size() == 3);
    CHECK(s.room().batteries.size() == 11 && s.room().batteries.back().magnum);
    CHECK(s.room().batteries.back().top() == 627 && s.room().starCoins.size() == 2);
    FrameChanges changes(s.room().terrain);
    unsigned hash = 2166136261u, peak = 0, largeTicks = 0, phases = 0, skipped = 0;
    unsigned longestChain = 0;
    for (unsigned t = 0; t < Controls::graveyardTicks; ++t) {
        s.step(linked ? Controls::graveyardRun(offset + t) : Controls::graveyard(t));
        longestChain = std::max(longestChain, s.stompChain());
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::graveyardTicks));
        auto f = changes.prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        for (const auto &bird : s.crows) {
            phases |= 1u << bird.phase;
            mix(bird.phase);
            mix(bird.body.x);
            mix(bird.body.y);
        }
        for (const auto &b : s.bullets) {
            mix(b.x);
            mix(b.y);
            mix(b.fall);
            largeTicks += b.magnum;
        }
        peak = std::max(peak, unsigned(s.bullets.size()));
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(longestChain == 5);
    CHECK(peak == 3 && largeTicks == 179 && phases == 127 && skipped == 57 && hash == 0x829808f2);
    CHECK(s.player.column() == 4136 && s.player.row() == 736 && s.atCheckpoint() && !s.remainingFixed());
    CHECK(s.stomps == 9 && s.starCoinMask == 6 && s.completedStars == (linked ? 29u : 0u));
    CHECK(s.form == Form::Small && s.extraLives == (linked ? 8u : 0u) && s.coins == (linked ? 60u : 7u));
    CHECK(s.goal.timeBonus == 13300 && s.goal.points == 2000 && !s.transfers && !s.doors && !s.canAdvance());
    return s.room().address;
}

// Both outdoor Star Coins are beyond the checkpoint. A pit resets
// immediately, while a lethal contact runs the death sequence first.
static void graveyardRetry(const Cartridge &cart) {
    for (unsigned stop : {1260u, 1330u}) {
        Level level(cart, {8, 1, 1});
        Stage s(level);
        for (unsigned t = 0; t < stop; ++t) {
            s.step(Controls::graveyard(t));
        }
        CHECK(s.atCheckpoint() && !s.deaths && s.starCoinMask == 6);
        for (unsigned i = 0; i < 250 && !s.deaths; ++i) {
            s.step({});
        }
        CHECK(s.deaths == 1 && s.dying() == (stop == 1330));
        for (unsigned i = 0; i < 200 && s.dying(); ++i) {
            s.step({});
        }
        CHECK(!s.dying() && s.atCheckpoint() && s.player.column() == 2536 && s.player.row() == 688);
        CHECK(!s.starCoinMask && s.bullets.empty() && s.crows.size() == 9);
    }
}

// The fast route uses a crow after throwing the board left. Also test
// both spring launch speeds and the separate, coinless left-hand trip.
static void graveyardBonus(const Cartridge &cart) {
    for (bool left : {true, false}) {
        Level level(cart, {8, 1, 1});
        Stage s(level);
        CHECK(level.areas().size() == 2 && s.room().entranceZones.size() == 2);
        CHECK(s.room().jumpBoard && !s.boardMotion.active);
        static constexpr Controls::Run leftPath[] = {{24, 1, true}, {8, -1},       {8, -1, true},
                                                     {8, 1},        {72, 0, true}, {181, 0}};
        // Brake before releasing Run so the board drops onto the ledge.
        static constexpr Controls::Run bounce[] = {
            {9, -1},       {4, -1, false, 0, false}, {33, -1, true}, {16, 0, true}, {45, 1, true},
            {58, 0, true}, {14, 0},                  {73, 1},        {182, 1, true}};
        const unsigned start = left ? 672 : 757;
        const unsigned enter = left ? 791 : 1009;
        unsigned compressed = 0;
        for (unsigned t = 0; t < enter + 182; ++t) {
            auto input = t < start ? Controls::graveyardStars(t)
                         : left    ? Controls::sprint<leftPath>(t - start)
                                   : Controls::sprint<bounce>(t - start);
            s.step(input);
            unsigned tick = t + 1;
            compressed += s.jumpBoard.timer != 0;
            if (!left && tick == 855) {
                CHECK(!s.boardMotion.carried && s.boardMotion.body.grounded);
                CHECK(s.boardMotion.body.column() == 2023 && s.boardMotion.body.row() == 640);
            }
            if (!left && tick == 891) {
                // Release Jump on the last compression tick for a boost.
                // The route itself holds Jump for the lower launch.
                Stage boost = s;
                boost.step({0, true});
                CHECK(!boost.jumpBoard.timer && boost.player.vy == -0x4400);
            }
            if (!left && tick == 892) {
                CHECK(compressed == 17 && !s.jumpBoard.timer && s.player.vy == -0x2d00);
            }
            if (tick == enter) {
                CHECK(s.room().address.area == 2 && s.room().entranceZones.size() == 2 && s.sideExits == 1);
                CHECK(s.player.column() == (left ? 88 : 216) && s.player.row() == 224);
                CHECK(!s.boardMotion.active && s.room().starCoins.size() == 1);
            }
        }
        CHECK(s.room().graveyard() && s.sideExits == 2 && s.boardMotion.active && !s.boardMotion.carried);
        CHECK(s.player.column() == (left ? 1960 : 2088) && s.starCoinMask == (left ? 0u : 1u));
    }

    Level level(cart, {8, 1, 1});
    Stage s(level);
    for (unsigned t = 0; t < Controls::graveyardStarsTicks; ++t) {
        s.step(Controls::graveyardStars(t));
        CHECK(!s.deaths && !s.dying());
        if (t == 689) {
            CHECK(s.boardMotion.active && s.boardMotion.carried && s.carryMotion().phase == CarryMotion::Pickup);
        } else if (t == 699) {
            CHECK(s.boardMotion.carried && s.carryMotion().phase == CarryMotion::Hold);
        } else if (t == 760) {
            CHECK(s.boardMotion.carried && s.carryMotion().phase == CarryMotion::Throw);
        } else if (t == 765) {
            const auto &board = s.boardMotion.body;
            CHECK(!s.boardMotion.carried && board.vx == -0x3000 && !board.vy);
            CHECK(board.column() == 2020 && board.row() == 631);
        } else if (t == 790) {
            const auto &board = s.boardMotion.body;
            CHECK(!s.boardMotion.carried && board.vx == -0x1800 && board.vy == -0x2000);
        } else if (t == 867) {
            CHECK(s.room().address.area == 2 && !s.boardMotion.active);
        } else if (t == 962) {
            CHECK(s.room().address.area == 2 && s.starCoinMask == 1 && !s.atCheckpoint());
        }
    }
    CHECK(s.cleared() && s.sideExits == 2 && !s.transfers && !s.doors && s.starCoinMask == 7);
    CHECK(s.atCheckpoint() && s.coins == 8 && s.goal.points == 800 && s.goal.timeBonus == 12850);

    // A life lost after collecting the second outdoor coin restores
    // just the bonus-room coin saved at the checkpoint.
    Level retry(cart, {8, 1, 1});
    Stage lost(retry);
    for (unsigned t = 0; t < 1760; ++t) {
        lost.step(Controls::graveyardStars(t));
    }
    CHECK(lost.atCheckpoint() && lost.starCoinMask == 7);
    for (unsigned t = 0; t < 120 && !lost.deaths; ++t) {
        lost.step({});
    }
    CHECK(lost.deaths == 1 && !lost.dying() && lost.starCoinMask == 1 && !lost.boardMotion.active);
    CHECK(lost.player.column() == 2536 && lost.player.row() == 688);

    // A board thrown down a pit stops simulating below the view.
    Stage dropped(retry);
    dropped.boardMotion.active = true;
    int below = dropped.room().top + dropped.room().height + 25;
    dropped.boardMotion.body = {2007 * Body::unit, below * Body::unit};
    dropped.step({});
    CHECK(!dropped.boardMotion.active && dropped.boardMotion.body.row() == below);
}

static Address tankRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 11, 1});
    if (linked) {
        level.preloadNext(cart, 36);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::spinCliffsRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::tankRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && s.advance());
    }
    CHECK(s.room().tankHall() && s.room().stones.size() == 19 && s.bubbles.size() == 9);
    CHECK(s.room().koopas.size() == 7 && s.room().starCoins.size() == 3);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, views = 0, skipped = 0, peak = 0, bombs = 0, hits = 0, sweep = 0;
    for (unsigned t = 0; t < Controls::tankTicks; ++t) {
        s.step(linked ? Controls::tankRun(offset + t) : Controls::tank(t));
        if (room != &s.room()) {
            room = &s.room();
            ++views;
            if (views == 2) {
                CHECK(room->viewId == 1 && room->stones.size() == 5 && !room->lava);
            }
            if (views == 3) {
                CHECK(room->tankArena && s.tank.phase == Tank::Approach && s.doors == 2);
            }
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == Controls::tankTicks));
        skipped += !f.changed;
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(room->viewId);
        for (auto i : s.activeStones) {
            mix(i);
            mix(s.stones[i].x);
            mix(s.stones[i].y);
        }
        auto &q = s.tank;
        peak = std::max(peak, unsigned(s.bullets.size()));
        bombs += !q.bombs.empty();
        hits += q.phase == Tank::Sweep && q.frame == 0;
        sweep += q.phase == Tank::Sweep;
        mix(q.phase);
        mix(q.pilot);
        mix(q.damage);
        mix(q.body.x);
        mix(q.mole.y);
        mix(s.bullets.size());
        mix(q.bombs.size());
        mix(s.starCoinMask);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(views == 3 && skipped == 710 && hash == 0x6e0a401e);
    CHECK(hits == 2 && peak == 8 && sweep == 642 && bombs == 108);
    CHECK(s.tank.phase == Tank::Victory && s.tank.damage == 0x3000 && s.tank.tier == 2);
    CHECK(s.player.column() == 941 && s.player.row() == 496 && s.atCheckpoint() && !s.remainingFixed());
    CHECK(s.stomps == 11 && s.starCoinMask == 2 && s.completedStars == (linked ? 28u : 0u));
    CHECK(s.form == Form::Small && s.extraLives == (linked ? 8u : 0u) && s.coins == (linked ? 53u : 26u));
    CHECK(s.goal.timeBonus == 20400 && !s.transfers && !s.canAdvance());
    return room->address;
}

static void tankRetry(const Cartridge &cart) {
    Level level(cart, {6, 11, 1});
    Stage s(level);
    for (unsigned i = 0; i < 3500; ++i) {
        s.step(Controls::tank(i));
    }
    CHECK(s.atCheckpoint() && s.room().tankArena && s.starCoinMask == 2);
    for (unsigned j = 0; j < 650 && !s.dying(); ++j) {
        s.step({});
    }
    CHECK(s.dying() && s.deaths == 1);
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.room().tankHall() && !s.room().viewId);
    CHECK(s.player.column() == 2216 && s.player.row() == 432 && s.starCoinMask == 2);
    CHECK(s.tank.phase == Tank::Absent && s.bullets.empty() && s.tank.bombs.empty());
}

static Address spinCliffsRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 6, 1});
    if (linked) {
        level.preloadNext(cart, 35);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    auto input = linked ? Controls::spinCliffsRun : Controls::spinCliffs;
    unsigned offset = linked ? Controls::whirlpoolRunTicks : 0;
    unsigned end = linked ? Controls::spinCliffsRunTicks : Controls::spinCliffsTicks;
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, views = 0, skipped = 0, blue = 0, dives = 0, aim = 0, shots = 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(input(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && s.advance());
        CHECK(s.form == Form::Small && s.coins == 79 && s.completedStars == 25);
    }
    CHECK(s.room().spinCliffs() && s.chainChomps.size() == 3 && s.room().launchers.size() == 8);
    CHECK(s.room().blueTiles.size() == 200 && s.sandButtons.size() == 2 && s.room().koopas.size() == 8);
    for (unsigned t = offset; t < end; ++t) {
        s.step(input(t));
        if (room != &s.room()) {
            room = &s.room();
            ++views;
            CHECK(room->address.area == views);
            if (views == 2) {
                CHECK(room->launchers.size() == 1 && s.starCoinMask == 3);
            }
            if (views == 3) {
                CHECK(room->cannons.size() == 9 && s.starCoinMask == 7);
            }
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == end));
        skipped += !f.changed;
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(room->address.area);
        for (auto &h : s.chainChomps) {
            mix(h.phase);
            mix(h.pivot.x);
            mix(h.pivot.y);
            mix(h.yaw);
            mix(h.pitch);
            for (auto p : h.links) {
                mix(p.x);
                mix(p.y);
            }
            aim += h.phase == ChainChomp::Lunge;
        }
        blue += s.blueActive;
        dives += s.spin.diving;
        if (s.cannon.phase == Stage::Cannon::Launch && !s.cannon.frame) {
            ++shots;
        }
        mix(s.blueActive);
        mix(s.cannon.phase);
        mix(s.spin.angle);
        mix(s.coins);
        mix(s.starCoinMask);
        mix(s.transfers);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(views == 3 && skipped == 444 && blue == 788 && dives == 68 && aim == 362 && shots == 6);
    CHECK(s.cannon.phase == Stage::Cannon::Free && s.atCheckpoint() && s.transfers == 2);
    CHECK(s.form == Form::Small && s.stomps == 1 && s.goal.timeBonus == 14150 && s.goal.points == 400);
    CHECK(s.starCoinMask == 7 && s.extraLives == (linked ? 8u : 0u) && s.coins == (linked ? 27u : 48u));
    // The actor count includes partially visible pads past the left and top edges.
    CHECK(hash == (linked ? 0x4dd3bddeu : 0x36762311u));
    return s.room().address;
}

static void spinCliffsRetry(const Cartridge &cart) {
    Level level(cart, {6, 6, 1});
    Stage s(level);
    // The first switch opens the side chamber. Collected bricks stay
    // gone on expiry, then the room is rebuilt on a checkpoint retry.
    auto tile = [&](int x, int y) { return s.room().terrain.cells[y][x]; };
    CHECK(tile(26, 54) == 0x50);
    for (unsigned t = 0; t < 2940; ++t) {
        s.step(Controls::spinCliffs(t));
        if (t == 1240) {
            CHECK(s.blueActive && tile(26, 54) == 0x22);
        }
        if (t == 1999) {
            CHECK(!s.blueActive && !tile(26, 54));
        }
    }
    CHECK(s.atCheckpoint() && s.blueActive);
    // With Run held the shell stays in hand past the original
    // death tick. Release at contact to kick it into the wall.
    for (unsigned i = 0; i < 155; ++i) {
        if (i == 29) {
            Stage carry = s;
            for (unsigned t = i; t < 155; ++t) {
                carry.step({-1, true});
                CHECK(carry.hasShell() && !carry.dying() && !carry.deaths);
            }
        }
        s.step({-1, i != 29});
        if (i == 29) {
            CHECK(!s.hasShell() && s.koopas.at(0).playerKick);
        }
    }
    CHECK(s.dying() && s.deaths == 1);
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.starCoinMask == 3);
    CHECK(s.player.column() == 968 && s.player.row() == 624 && !s.blueActive);
    CHECK(tile(26, 54) == 0x50 && !s.sandButtons.front().revealed);
}

static Address lateWorldSix(const Cartridge &cart, bool water, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, water ? 5u : 10u, 1});
    if (linked) {
        level.preloadNext(cart, water ? 34 : 33);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    auto input = water ? (linked ? Controls::whirlpoolRun : Controls::whirlpool)
                       : (linked ? Controls::lavaTowerRun : Controls::lavaTower);
    unsigned offset = linked ? (water ? Controls::lavaTowerRunTicks : Controls::firebarsRunTicks) : 0;
    unsigned end = water ? (linked ? Controls::whirlpoolRunTicks : Controls::whirlpoolTicks)
                         : (linked ? Controls::lavaTowerRunTicks : Controls::lavaTowerTicks);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, views = 0, skipped = 0, spray = 0, hunt = 0, partial = 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(input(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && !s.deaths && s.advance());
        CHECK(s.completedStars == 22 && s.coins == (water ? 61u : 52u));
        CHECK(s.form == (water ? Form::Small : Form::Super));
    }
    if (water) {
        CHECK(s.room().whirlpoolCourse() && !s.hasWhirlpools());
    } else {
        CHECK(s.room().lavaTower() && s.room().dryBones.size() == 6 && s.room().beetles.size() == 5);
    }
    for (unsigned t = offset; t < end; ++t) {
        s.step(input(t));
        if (room != &s.room()) {
            room = &s.room();
            if (water) {
                // Main tunnel, upper room, main tunnel, lower room, main tunnel and exit.
                constexpr unsigned areas[]{1, 2, 2, 2, 2, 2, 1}, ids[]{0, 0, 1, 0, 2, 0, 1};
                CHECK(views < std::size(ids) && room->address.area == areas[views] && room->viewId == ids[views]);
                if (room->address.area == 2 && !room->viewId) {
                    CHECK(s.whirlpools.size() == 5 && room->drain && s.hasWhirlpools() && s.hasFunnelModels());
                } else {
                    CHECK(!s.hasWhirlpools() && s.activeWhirlpools().empty());
                }
            } else {
                CHECK(views < 2 && (views ? room->lavaArena() : room->lavaTower()));
            }
            ++views;
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == end));
        skipped += !f.changed;
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(room->address.area);
        mix(room->viewId);
        if (water) {
            for (auto &k : s.activeWhirlpools()) {
                mix(k.age);
                mix(k.phase);
                mix(k.scale);
            }
            for (auto &k : s.fish) {
                mix(k.body.x);
                mix(k.body.y);
                mix(k.phase);
                hunt += k.phase == Fish::Homing;
            }
            spray += std::ranges::count_if(f.actors, [](const auto &a) { return a.translucent; });
            partial += std::ranges::count_if(f.actors, [](const auto &a) { return a.translucent && a.anchor[0] < 0; });
        } else {
            mix(s.boss.phase);
            mix(s.boss.damage);
            mix(s.tilt.angle);
        }
        mix(s.coins);
        mix(s.starCoinMask);
        mix(s.transfers);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(s.atCheckpoint() && !s.canAdvance() && !s.remainingFixed() && s.form == Form::Small);
    CHECK(s.extraLives == (linked ? 7u : 0u) && s.completedStars == (linked ? 22u : 0u));
    if (water) {
        CHECK(views == 7 && s.transfers == 5 && s.sideExits == 1 && room->lifts.size() == 2);
        CHECK(room->lifts.front().axis == Course::Lift::Fall);
        CHECK(s.coins == (linked ? 79u : 18u) && s.starCoinMask == 7 && s.goal.points == 400 &&
              s.goal.timeBonus == 12550);
        // A negative screen X still leaves the right side of the funnel visible.
        CHECK(partial && partial < spray && hunt == 3195 && skipped == 642);
        CHECK(hash == (linked ? 0xae819420u : 0xb1d5af41u));
    } else {
        CHECK(views == 2 && s.doors == 1 && !s.transfers && s.stomps == 5);
        CHECK(s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90);
        CHECK(s.coins == (linked ? 61u : 8u) && s.goal.timeBonus == (linked ? 18100 : 18500));
        CHECK(skipped == (linked ? 622u : 597u) && hash == (linked ? 0x7e29e873u : 0x2921d241u));
    }
    return s.room().address;
}
static void lateWorldSixRetry(const Cartridge &cart, bool water) {
    Level level(cart, {6, water ? 5u : 10u, 1});
    Stage s(level);
    // Turn left into the lava or the pursuing fish after the checkpoint.
    for (unsigned i = 0; i < (water ? 3300u : 4696u); ++i) {
        s.step(water ? Controls::whirlpool(i) : Controls::lavaTower(i));
    }
    for (unsigned i = 0; i < (water ? 198u : 34u); ++i) {
        s.step({-1, true});
    }
    CHECK(s.dying() && s.deaths == 1 && s.atCheckpoint());
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.boss.phase == 0);
    CHECK(s.player.column() == (water ? 1848 : 536) && s.player.row() == (water ? 496 : 2128));
    CHECK(s.starCoinMask == (water ? 1u : 0u) && s.room().address.area == (water ? 2u : 1u));
}

static Address firebarsRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 4, 1});
    if (linked) {
        level.preloadNext(cart, 32);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::forestRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::forestRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && !s.deaths && s.room().pipeForest() && s.advance());
        CHECK(s.coins == 34 && s.completedStars == 22 && s.form == Form::Super);
    }
    CHECK(s.room().firebarCourse() && s.room().redSwitch && s.room().redTiles.size() == 2);
    CHECK(s.firebars.size() == 12 && s.room().firebars.front().flames() == 13);
    CHECK(s.room().placedCoins.size() == 8);
    if (!linked) {
        auto lifts = level.destination(1, 5), bonus = level.destination(1, 11);
        CHECK(lifts && lifts->viewId == 1 && lifts->lifts.size() == 2 && level.destination(1, 13) == lifts);
        CHECK(lifts->lifts[0].axis == Course::Lift::Vertical && lifts->lifts[1].axis == Course::Lift::Vertical);
        CHECK(bonus && bonus->viewId == 3 && bonus->firebars.size() == 3 && bonus->starCoins.size() == 1);
    }
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, views = 0, skipped = 0, red = 0, hang = 0, walk = 0;
    unsigned count = linked ? Controls::firebarsRunTicks - offset : Controls::firebarsTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::firebarsRun(t + offset) : Controls::firebars(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        if (room != &s.room()) {
            room = &s.room();
            constexpr unsigned order[]{0, 1, 3, 1, 2};
            CHECK(views < std::size(order) && room->viewId == order[linked && views == 2 ? 4 : views]);
            CHECK(s.firebars.size() == room->firebars.size());
            FrameChanges::enter(changes, room->terrain);
            ++views;
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        hang += s.ledge.below();
        walk += s.ledge.phase == Stage::Ledge::Walk;
        red += s.redTicks != 0;
        if (t == 120) {
            CHECK(s.firebars.front().active && s.firebars.front().age == 120);
            CHECK(std::ranges::count_if(f.actors, [](const auto &a) { return a.rotateZ && a.count == 6; }) == 13);
        }
        if (s.redTicks == 540 || t == (linked ? 2392u : 2183u)) {
            for (auto at : room->redTiles) {
                CHECK(room->terrain.cells[at.row][at.column] == (s.redTicks ? Course::redPanel : at.outline));
            }
        }
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(s.room().address.area);
        mix(s.room().viewId);
        for (auto &k : s.firebars) {
            mix(k.age);
            mix(k.active);
        }
        mix(s.redTicks);
        mix(s.placedCoinMask.to_ulong());
        mix(s.ledge.phase);
        mix(s.coins);
        mix(s.starCoinMask);
        mix(s.transfers);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(hash == (linked ? 0xef331e5au : 0xa6af218du));
    CHECK(hang == (linked ? 864u : 955u) && walk == (linked ? 53u : 299u) && red == 540);
    CHECK(skipped == (linked ? 271u : 460u));
    CHECK(views == (linked ? 3u : 5u) && s.transfers + 1 == views && s.atCheckpoint() && !s.canAdvance());
    CHECK(s.goal.points == 400 && s.player.column() == 3880 && s.player.row() == 480);
    CHECK(s.coins == (linked ? 52u : 15u) && s.form == (linked ? Form::Super : Form::Small));
    CHECK(s.extraLives == (linked ? 7u : 0u) && s.goal.timeBonus == (linked ? 10750 : 10250));
    CHECK(s.starCoinMask == (linked ? 0u : 4u) && s.completedStars == (linked ? 22u : 0u) && !s.remainingFixed());
    return s.room().address;
}
static void firebarsRetry(const Cartridge &cart) {
    Level level(cart, {6, 4, 1});
    Stage s(level);
    // Coast to a stop underneath the outer flame of the first bar.
    for (unsigned i = 0; i < 110; ++i) {
        s.step(Controls::firebars(i));
    }
    for (unsigned i = 110; i < 219; ++i) {
        s.step({});
    }
    CHECK(s.dying() && s.deaths == 1 && s.player.column() == 442);
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && !s.atCheckpoint() && s.player.column() == 88 && s.player.row() == 704);
    CHECK(!s.firebars.front().active && !s.firebars.front().age && !s.redTicks);
}

static Address forestRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 3, 1});
    if (linked) {
        level.preloadNext(cart, 31);
    }
    Stage s(level);
    struct ForestResources : Resources {
        std::vector<std::array<float, 3>> extents;
        void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                        std::span<const g3::ActorPose> poses) override {
            Resources::loadActors(vertices, indices, poses);
            for (auto pose : poses) {
                auto &bounds = extents.emplace_back();
                for (auto index : indices.subspan(pose.first, pose.count)) {
                    const auto &position = vertices[pose.baseVertex + index].position;
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        bounds[axis] = std::max(bounds[axis], std::abs(position[axis]));
                    }
                }
            }
        }
    } gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::tower6RunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::tower6Run(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && !s.deaths && s.room().tiltPlatform && s.advance());
        CHECK(s.coins == 5 && s.completedStars == 22 && s.form == Form::Super);
    }
    CHECK(s.room().pipeForest() && s.room().passages.size() == 4 && s.plants.size() == 9);
    CHECK(std::ranges::count(s.room().pipePlants, true, &Course::PlantRim::shooting) == 2);
    if (!linked) {
        auto red = level.destination(2, 0), lower = level.destination(2, 4);
        CHECK(red && red->ring && red->rollingLogs.size() == 3 && red->poison == 736 && red->viewId == 1);
        CHECK(lower && lower->rollingLogs.size() == 2 && lower->poison == 224 && !lower->viewId);
        CHECK(lower->pipePlants.size() == 7 && lower->starCoins.size() == 1 && lower->starCoins[0].index == 1);
        CHECK(level.destination(2, 3) == lower && level.destination(2, 2) == lower);
    }
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, rides = 0, views = 0, skipped = 0, shots = 0;
    unsigned count = linked ? Controls::forestRunTicks - offset : Controls::forestTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::forestRun(t + offset) : Controls::forest(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        if (room != &s.room()) {
            room = &s.room();
            CHECK(room->address.area == (views % 2 ? 2u : 1u));
            CHECK(room->viewId == (views == 1 ? 1u : 0u));
            CHECK(s.rollingLogs.size() == room->rollingLogs.size() && s.plantShots.empty());
            FrameChanges::enter(changes, room->terrain);
            ++views;
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        rides += s.onBoard();
        shots += s.plantShots.size();
        if (s.onBoard()) {
            // The shader turns the long axis back onto X after rolling.
            // A missing root transform leaves the contact line invisible.
            auto log = std::ranges::find_if(f.actors, [](const auto &a) { return a.rotateZ && a.yaw; });
            CHECK(log != f.actors.end() && log->anchor[2] == 0 && log->scaleY == 1);
            auto bounds = gpu.extents.at(log->pose);
            CHECK(bounds[0] == 32 && bounds[1] == 32 && bounds[2] == RollingLog::half);
            CHECK(f.actors.back().effect == g3::Actor::Effect::Water);
        }
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(s.room().address.area);
        mix(s.room().viewId);
        for (auto &k : s.rollingLogs) {
            mix(k.speed);
            mix(k.angle);
            mix(k.sum);
        }
        for (auto &k : s.plants) {
            mix(k.cycle);
            mix(k.yaw);
        }
        for (auto &k : s.plantShots) {
            mix(k.x);
            mix(k.y);
        }
        mix(s.coins);
        mix(s.starCoinMask);
        mix(s.transfers);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(hash == (linked ? 0xf0028321u : 0x3f22b579u));
    CHECK(rides == (linked ? 277u : 253u) && skipped == (linked ? 535u : 722u));
    CHECK(shots == (linked ? 123u : 382u));
    CHECK(views == (linked ? 5u : 7u) && s.transfers + 1 == views && s.atCheckpoint() && !s.canAdvance());
    CHECK(s.goal.points == (linked ? 100 : 800) && s.player.column() == 3272 && s.player.row() == 768);
    CHECK(s.coins == (linked ? 34u : 23u) && s.form == (linked ? Form::Super : Form::Small));
    CHECK(s.extraLives == (linked ? 7u : 0u) && s.goal.timeBonus == (linked ? 17550 : 17450));
    CHECK(s.starCoinMask == (linked ? 0u : 2u) && s.completedStars == (linked ? 22u : 0u) && !s.remainingFixed());
    return s.room().address;
}

static void forestRetry(const Cartridge &cart) {
    Level level(cart, {6, 3, 1});
    Stage s(level);
    // Stop giving input after landing on the first log. Let it roll
    // through a quarter turn and check the failed crossing resets.
    for (unsigned i = 0; i < 675; ++i) {
        s.step(Controls::forest(i));
    }
    CHECK(s.onBoard() && s.rollingLogs.size() == 3 && s.rollingLogs[0].sum == 2);
    for (unsigned i = 0; i < 122; ++i) {
        s.step({});
    }
    CHECK(s.dying() && s.player.row() == 743 && !s.onBoard() && s.deaths == 1);
    for (unsigned i = 0; i < 300 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && !s.atCheckpoint() && !s.transfers && s.rollingLogs.empty() && s.plantShots.empty());
    CHECK(s.player.column() == 72 && s.player.row() == 736 && s.room().address.area == 1);
}

static Address tower6Route(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 9, 1});
    if (linked) {
        level.preloadNext(cart, 30);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::tideRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::tideRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && !s.deaths && s.room().tideCourse() && s.advance());
        CHECK(s.coins == 90 && s.completedStars == 22 && s.form == Form::Super);
    }
    CHECK(s.room().spikeTower() && s.room().jumpBoard && s.room().dryBones.size() == 3);
    CHECK(s.room().skewers.size() == 11 && s.room().leftStops.size() == 2 && s.camera().x == 256);
    CHECK(std::ranges::count(s.room().skewers, true, &Course::Skewer::shortCycle) == 3);
    if (!linked) {
        auto bonus = level.destination(1, 7);
        CHECK(bonus && bonus->viewId == 2 && bonus->mixedSkewers && bonus->skewers.size() == 4);
        CHECK(level.destination(1, 4) && level.destination(1, 4)->viewId == 4);
        CHECK(bonus->starCoins.size() == 1 && bonus->starCoins[0].index == 2);
        for (auto spike : bonus->skewers) {
            CHECK(spike.travel == 14 && spike.delay == 120 && spike.hold == 30);
            CHECK(spike.extension(47) == 224 * Body::unit);
        }
    }
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, rides = 0, views = 0, skipped = 0;
    unsigned count = linked ? Controls::tower6RunTicks - offset : Controls::tower6Ticks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::tower6Run(t + offset) : Controls::tower6(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        if (room != &s.room()) {
            room = &s.room();
            constexpr unsigned order[]{0, 3, 4, 0};
            CHECK(views < std::size(order) && room->viewId == order[views]);
            FrameChanges::enter(changes, room->terrain);
            if (views == 1) {
                CHECK(room->skewers.size() == 5 && std::ranges::all_of(room->skewers, &Course::Skewer::horizontal));
            } else if (views == 3) {
                CHECK(room->tiltPlatform && room->towerBoss && room->towerBoss->runSpeed == 1);
            }
            ++views;
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        skipped += !f.changed;
        rides += s.onBoard();
        auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
        mix(s.room().viewId);
        mix(s.skewers.count);
        for (unsigned i = 0; i < s.skewers.count; ++i) {
            mix(s.skewers.tips[i]);
        }
        mix(s.tilt.angle);
        mix(s.tilt.offset);
        mix(s.boss.body.y);
        mix(s.boss.phase);
        mix(s.player.x);
        mix(s.player.y);
        mix(f.actors.size());
    }
    CHECK(hash == (linked ? 0xf4c34fddu : 0x34500f1eu));
    CHECK(rides == (linked ? 697u : 700u) && skipped == (linked ? 473u : 468u));
    CHECK(views == 4 && s.doors == 3 && s.atCheckpoint() && !s.canAdvance());
    CHECK(s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90 && s.stomps == 3);
    CHECK(s.coins == (linked ? 5u : 12u) && s.form == (linked ? Form::Super : Form::Small));
    CHECK(s.extraLives == (linked ? 7u : 0u) && s.goal.timeBonus == (linked ? 21350 : 21850));
    CHECK(!s.starCoinMask && s.completedStars == (linked ? 22u : 0u) && !s.remainingFixed());
    return s.room().address;
}

static void tower6Retry(const Cartridge &cart) {
    Level level(cart, {6, 9, 1});
    Stage s(level);
    // Walk off the left end after the ready animation. Falling on the
    // floor spikes must return to the marked shaft, not the arena.
    for (unsigned t = 0; t < 3600 && !s.dying(); ++t) {
        s.step(t < 3068 ? Controls::tower6(t) : Controls{-1, true, false});
    }
    CHECK(s.dying() && s.room().tiltPlatform && s.atCheckpoint() && s.player.row() == 494);
    for (int i = 0; i < 280 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.deaths == 1 && s.room().spikeTower());
    CHECK(s.player.column() == 488 && s.player.row() == 2080 && !s.room().viewId);
    CHECK(s.camera().x == 256 && s.camera().y == 1952 && !s.tilt.angle && !s.tilt.offset);
    CHECK(s.boss.phase == TowerBoss::Absent && s.skewers.count == 5 && !s.skewers.age[0] && !s.skewers.age[1]);

    // Re-enter the pipe in the mixed-axis Star Coin room and verify the
    // downward exit into the antechamber clears every active pillar.
    Level bonus(cart, {6, 9, 1}, 7);
    Stage pipe(bonus);
    CHECK(pipe.skewers.count == 4 && pipe.room().viewId == 2);
    for (int t = 0; t < 320; ++t) {
        pipe.step({0, false, false, 1});
    }
    CHECK(pipe.transfers == 1 && pipe.room().viewId == 4 && !pipe.skewers.count && !pipe.deaths);
    CHECK(pipe.player.column() == 800 && pipe.player.row() == 960 && pipe.player.grounded);
}

static Address tideRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 2, 1});
    if (linked) {
        level.preloadNext(cart, 29);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::cliffRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::tideRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && !s.deaths && s.room().cliffCourse() && s.advance());
        CHECK(s.coins == 74 && s.completedStars == 22 && s.form == Form::Super);
    }
    CHECK(s.room().tideCourse() && s.room().spiked.size() == 4 && !s.room().viewId);
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned hash = 2166136261u, swimming = 0, pipe = 0, views = 0, launches = 0;
    unsigned count = linked ? Controls::tideRunTicks - offset : Controls::tideTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::tideRun(t + offset) : Controls::tide(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        if (room != &s.room()) {
            room = &s.room();
            CHECK(room->viewId == views && room->water && room->water->alpha == 31);
            FrameChanges::enter(changes, room->terrain);
            if (views == 1) {
                CHECK(room->cannons.size() == 4 && room->spiked.size() == 18 && room->ring &&
                      room->starCoins.size() == 3);
                CHECK(room->cannons[0].bend() == 0 && room->cannons[1].bend() == 26);
                CHECK(room->cannons[2].bend() == -8 && room->cannons[3].bend() == 8);
            }
            if (!linked) {
                // Includes the creation step and multiple reversals.
                // Reference from ov054 Surface::AdvanceWave for each view.
                constexpr unsigned expected[] = {0x8631f47eu, 0x3c916145u, 0x18851d0eu};
                Stage probe(s.room());
                unsigned heights = 2166136261u;
                for (unsigned i = 0; i < 8192; ++i) {
                    heights = (heights ^ probe.waterRise) * 16777619u;
                    probe.advanceTide(*room->water);
                }
                CHECK(views < std::size(expected) && heights == expected[views]);
            }
            ++views;
        }
        if (s.cannon.phase == Stage::Cannon::Launch && !s.cannon.frame) {
            CHECK(s.cannon.bend() == 26 && s.player.vx == 20283 && s.player.vy == -27348);
            ++launches;
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        for (int x : {int(room->viewId), s.waterRise, int(s.swimming), int(s.pipe()), s.player.x, s.player.y,
                      int(f.actors.size())}) {
            hash = (hash ^ x) * 16777619u;
        }
        swimming += s.swimming;
        pipe += s.pipe() != Pipe::None;
    }
    CHECK(hash == (linked ? 0x5e1132a4u : 0x641abcaau));
    CHECK(swimming == (linked ? 889u : 902u) && pipe == (linked ? 434u : 437u));
    CHECK(views == 3 && s.transfers == 2 && launches == 1 && s.atCheckpoint() && !s.canAdvance());
    CHECK(s.player.column() == 2536 && s.player.row() == 208 && s.goal.timeBonus == (linked ? 20750 : 20800));
    CHECK(s.coins == (linked ? 90u : 28u) && s.form == (linked ? Form::Super : Form::Small));
    CHECK(!s.starCoinMask && s.completedStars == (linked ? 22u : 0u) && !s.remainingFixed());
    return s.room().address;
}

static Address cliffRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{6, 1, 1});
    if (linked) {
        level.preloadNext(cart, 28);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::peteyRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::cliffRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && s.room().peteyRoom() && !s.deaths && s.advance());
        CHECK(s.completedStars == 22 && s.coins == 59 && s.form == Form::Super);
    }
    const auto &room = s.room();
    CHECK(room.cliffCourse() && room.batteries.size() == 7 && room.koopas.size() == 4);
    CHECK(room.hangTracks && room.starCoins.size() == 3 && room.bulletCapacity() == 10);
    if (!linked) {
        Stage idle = s;
        const auto &column = room.batteries.back();
        const auto &state = idle.batteries.back();
        CHECK(column.x == 216 && column.top() == 416 && column.leader[0] == 1);
        for (unsigned t = 0; t < 31; ++t) {
            idle.step({});
        }
        CHECK(idle.bullets.empty());
        idle.step({});
        CHECK(idle.bullets.size() == 2 && idle.bullets[0].y == 440 * Body::unit && idle.bullets[0].direction == 1);
        CHECK(idle.bullets[1].y == 424 * Body::unit && idle.bullets[1].direction == -1);
        for (unsigned t = 32; t < 97; ++t) {
            idle.step({});
        }
        CHECK(state.yaw(column, 1) == 0x4400 && state.yaw(column, 0) == 0x4000);
        for (unsigned t = 97; t < 161; ++t) {
            idle.step({});
        }
        CHECK(idle.bullets.size() == 4 && idle.bullets[2].direction == -1 && idle.bullets[3].direction == 1);
    }
    std::optional<FrameChanges> changes;
    FrameChanges::enter(changes, room.terrain);
    unsigned hash = 2166136261u, hanging = 0, shots = 0;
    unsigned count = linked ? Controls::cliffRunTicks - offset : Controls::cliffTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::cliffRun(t + offset) : Controls::cliff(t));
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        CHECK(s.bullets.size() <= 10);
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        for (int x : {int(s.ledge.phase), int(s.ledge.frame), int(s.bullets.size()), s.player.x, s.player.y,
                      int(f.actors.size())}) {
            hash = (hash ^ x) * 16777619u;
        }
        hanging += s.ledge.below();
        shots += !s.bullets.empty();
        if (!linked && t == 310) {
            // Branch with real inputs to exercise climb, lower, and the
            // fixed jump separately from the through route.
            Stage probe = s;
            using L = Stage::Ledge;
            CHECK(probe.ledge.phase == L::Hang);
            for (int i = 0; i < 15; ++i) {
                probe.step({-1, true, false, -1});
            }
            CHECK(probe.ledge.phase == L::Walk);
            for (int i = 0; i < 16; ++i) {
                probe.step({0, true, false, 1});
            }
            CHECK(probe.ledge.phase == L::Hang);
            for (int i = 0; i < 14; ++i) {
                probe.step({0, true, false, -1});
            }
            CHECK(probe.ledge.phase == L::Walk);
            probe.step({0, true, true});
            CHECK(probe.ledge.phase == L::Jump && probe.player.vy < 0);
        }
    }
    CHECK(hash == (linked ? 0x59004732u : 0xbb114141u));
    CHECK(hanging == (linked ? 101u : 103u) && shots == (linked ? 1050u : 1096u));
    CHECK(s.atCheckpoint() && !s.canAdvance() && s.player.column() == 4296 && s.player.row() == 480);
    CHECK(s.goal.timeBonus == 12950 && !s.remainingFixed() && s.stomps == 3);
    CHECK(s.coins == (linked ? 74u : 10u) && s.form == (linked ? Form::Super : Form::Small));
    CHECK(!s.starCoinMask && s.completedStars == (linked ? 22u : 0u));
    return room.address;
}

static Address peteyRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 10, 1});
    if (linked) {
        level.preloadNext(cart, 27);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned offset = linked ? Controls::capsRunTicks : 0;
    for (unsigned t = 0; t < offset; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::peteyRun(t));
        s.dirty.clear();
    }
    if (linked) {
        CHECK(s.cleared() && s.room().mushroomRun() && !s.deaths && s.advance());
        CHECK(s.coins == 36 && s.completedStars == 21 && s.form == Form::Super);
    }
    CHECK(s.room().iceCastleHall());
    unsigned hash = 2166136261u;
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned count = linked ? Controls::peteyRunTicks - offset : Controls::peteyTicks;
    unsigned longestChain = 0;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::peteyRun(t + offset) : Controls::petey(t));
        longestChain = std::max(longestChain, s.stompChain());
        CHECK(!s.deaths && !s.dying() && !s.transform && s.cleared() == (t + 1 == count));
        if (&s.room() != room) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        auto f = changes->prepare(models, s, s.camera(), !s.dirty.empty());
        s.dirty.clear();
        // The castle hall needs crouch and slope poses on its own.
        // A linked run also has earlier ice levels in the same bank.
        for (const auto &actor : f.actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        auto &k = s.petey;
        for (int x : {int(k.phase), k.body.x, k.body.y, k.yaw, int(k.clip), int(k.pose()), int(k.frame), int(k.damage),
                      k.key.x, k.key.y, s.player.x, s.player.y, int(f.actors.size())}) {
            hash = (hash ^ x) * 16777619u;
        }
        if (k.phase == Petey::Absent) {
            continue;
        }
        CHECK(room->peteyArena && k.pose() < room->peteyArena->clips[k.clip].size());
        if (k.phase == Petey::Lift && !k.frame && !k.damage && !linked) {
            // Without the first dodge even Small Mario in a stationary
            // pose is struck. Leave the live replay untouched.
            Stage idle = s;
            for (int i = 0; i < 340 && !idle.dying(); ++i) {
                idle.step({});
            }
            CHECK(idle.dying() && !idle.petey.damage && idle.atCheckpoint());
        }
        if (k.phase == Petey::Slam && !k.damage && k.frame == 61) {
            CHECK(!k.exposed());
            auto next = k;
            next.advance(*room->peteyArena, s.player.x);
            CHECK(next.exposed() && next.pose() == 31);
            for (int i = 0; i < 40; ++i) {
                next.advance(*room->peteyArena, s.player.x);
            }
            CHECK(next.phase == Petey::Stunned && next.timer == 540);
            for (int i = 0; i < 540; ++i) {
                next.advance(*room->peteyArena, s.player.x);
            }
            CHECK(next.phase == Petey::Wake);
        }
    }
    CHECK(longestChain == 5);
    CHECK(hash == (linked ? 0x391900ccu : 0xde63eb1au));
    CHECK(s.room().peteyRoom() && s.atCheckpoint() && s.doors == 1 && s.starCoinMask == 1);
    CHECK(s.petey.phase == Petey::Victory && s.petey.damage == 90 && s.stomps == 13);
    CHECK(s.goal.timeBonus == 20150 && !s.remainingFixed() && !s.canAdvance());
    CHECK(s.coins == (linked ? 59u : 21u) && s.form == (linked ? Form::Super : Form::Small));
    return s.room().address;
}

// This is a gate replay, never a course clear. The boss is in area 2.
static void iceGateRoute(const Cartridge &cart) {
    Level level(cart, {5, 10, 1});
    Stage s(level);
    const auto &room = s.room();
    CHECK(room.iceCastleHall() && room.dryBones.size() == 16);
    CHECK(std::ranges::count_if(room.dryBones, &Course::BoneSpawn::large) == 2);
    CHECK(room.groundPlants.size() == 10 && room.jumpBoard && room.checkpoint && room.starCoins.size() == 3);
    auto door = room.find(1);
    CHECK(door && door->door() && door->targetArea == 2);
    const auto capacity = s.plantShots.capacity();
    unsigned hash = 2166136261u, shaking = 0, projectiles = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::iceGateTicks; ++t) {
        s.step(Controls::iceGate(t));
        CHECK(!s.dying() && !s.deaths && !s.transform && s.plantShots.capacity() == capacity);
        CHECK(s.atCheckpoint() == (t >= 1111));
        mix(s.player.x);
        mix(s.player.y);
        mix(s.starCoinMask);
        mix(s.coins);
        mix(s.camera().x);
        for (auto &k : s.dryBones) {
            mix(k.body.x);
            mix(k.body.y);
            mix(k.down);
            mix(k.mNodeAngle);
            shaking += k.shaking();
        }
        for (auto &k : s.groundPlants) {
            mix(k.base.x);
            mix(k.base.y);
            mix(k.defeated);
        }
        for (auto &k : s.plantShots) {
            mix(k.x);
            mix(k.y);
            ++projectiles;
        }
        if (t == 1025) {
            // The player and the plant share the belt under the ice wall.
            CHECK(s.player.column() == 2919 && s.player.row() == 480);
            CHECK(s.groundPlants[5].base.column() == 2967);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x0f30f1f8u && shaking == 50 && projectiles == 5);
    CHECK(s.stomps == 10 && s.coins == 21 && s.starCoinMask == 1);
    CHECK(!s.cleared() && !s.canAdvance() && s.player.grounded && !s.doors);
    CHECK(s.player.column() == door->position().x && s.player.row() == door->position().y);
    s.player.y = (room.top + room.height + 44) * Body::unit;
    for (unsigned t = 0; t < 150 && !s.deaths; ++t) {
        s.step({});
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.player.column() == 3128 && s.player.row() == 480 && s.plantShots.empty());
    CHECK(s.groundPlants[5].base.column() == 2928);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.player.column() == 40 && s.player.row() == 464);
}

static void bulletGenerators() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 24;
    room->spawnY = 144;
    room->startTime = 400;
    room->terrain.flags[1] = 0x10000;
    std::fill_n(room->terrain.cells[10], 32, 1);
    room->bulletZones = {{{32, 128, 64, 160, 0}, true}, {{80, 160, 96, 176, 0}, true}};
    Stage s(*room);
    for (unsigned t = 0; t < 30; ++t) {
        s.step({});
    }
    CHECK(s.bullets.empty() && s.barrageDelays[0] == 1 && s.barrageDelays[1] == 31);
    // Leaving the first rectangle pauses its last tick. The second
    // timer runs independently, including on the far edge.
    s.player.x = 96 * u;
    s.step({});
    CHECK(s.barrageDelays[0] == 1 && s.barrageDelays[1] == 30);
    s.player.x = 64 * u;
    s.step({});
    CHECK(s.barrageDelays[0] == 286 && s.barrageDelays[1] == 30);
    CHECK(s.bullets.size() == 1 && s.bullets.front().x == 264 * u && s.bullets.front().y == 152 * u);
    auto shot = s.bullets.front();
    CHECK(shot.direction == -1 && shot.roll(s.ticks) == fixedTurn(0));
    CHECK(shot.roll(s.ticks + 20) == fixedTurn(0x1400));
    CHECK(shot.roll(s.ticks + 60) == fixedTurn(-0x1400));
    CHECK(shot.roll(s.ticks + 80) == fixedTurn(0x1400));
    s.step({0, true, true});
    CHECK(s.player.y < 160 * u && s.bullets.front().x == 263 * u && s.bullets.front().y == shot.y);
    s.restart();
    CHECK(s.bullets.empty() && s.barrageDelays[0] == 31 && s.barrageDelays[1] == 31 && !s.barrageRandom.state);
}

static void heightMotion() {
    constexpr int u = Body::unit;
    RideHeightMushroom sink({152, 368, 0x19f3}), rise({520, 432, 0x1a41});
    CHECK(sink.top == 367 * u && sink.base == 656 * u && sink.halfWidth == 30 * u);
    CHECK(!sink.rising() && rise.rising() && rise.ridden == 175 * u);
    for (auto *m : {&sink, &rise}) {
        int initial = m->top;
        m->advance(true, false);
        CHECK(m->engaged && m->top == initial && !m->mHeightSpeed);
        int step = m->rising() ? 0x400 : -0x400;
        for (int i = 1; i <= 8; ++i) {
            m->advance(true, true);
            CHECK(m->mHeightSpeed == step * i && m->previousTop - m->top == step * i);
        }
        m->advance(false, true);
        CHECK(m->engaged && !m->mHeightSpeed && m->top == m->previousTop);
        for (int i = 0; i < 80; ++i) {
            m->advance(true, true);
        }
        CHECK(m->mHeight == m->ridden && !m->mHeightSpeed && m->top == m->base - m->ridden - 33 * u);
        m->advance(false, false);
        CHECK(!m->engaged && m->mHeight == m->ridden);
        for (int i = 0; i < 80; ++i) {
            m->advance(false, false);
        }
        CHECK(m->top == initial && !m->mHeightSpeed && m->mHeight == m->start);
    }
}

static void broozerMotion() {
    using B = Broozer;
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 24;
    room->spawnY = 144;
    room->startTime = 400;
    room->broozers.push_back({128, 160});
    auto &t = room->terrain;
    t.flags[1] = 0x10000;
    t.flags[2] = 0x80001;
    t.flags[3] = 0x80000000;
    std::fill_n(t.cells[10], 32, 3);
    t.cells[8][5] = t.cells[9][5] = 2;
    t.cells[8][4] = t.cells[9][4] = 1;
    Stage s(*room);
    for (unsigned i = 0; i < 120 && t.cells[9][5]; ++i) {
        s.step({});
    }
    const auto &e = s.broozers.front();
    CHECK(e.state == B::Charge && e.pause == 8 && e.body.grounded && !e.body.vx);
    CHECK(!t.cells[8][5] && !t.cells[9][5] && s.dirty.size() == 2);
    int x = e.body.x;
    for (int i = 0; i < 7; ++i) {
        s.step({});
        CHECK(e.body.x == x && !e.speed);
    }
    s.step({});
    CHECK(e.body.vx == -0x80 && e.speed == 0x300 && !e.pause);
    for (int i = 0; i < 80; ++i) {
        s.step({});
    }
    CHECK(e.body.column() == 92 && !e.body.vx && t.cells[8][4] == 1 && t.cells[9][4] == 1);
    s.restart();
    CHECK(t.cells[8][5] == 2 && t.cells[9][5] == 2);
    s.step({});
    for (unsigned i = 1; i <= 3; ++i) {
        auto &enemy = s.broozers.front();
        s.player = {enemy.body.x - u, enemy.body.y - 34 * u, 0, 2 * u};
        s.step({});
        CHECK(enemy.hits == i && s.stomps == i && s.player.vy < 0 && s.player.vx == -u);
        CHECK(enemy.state == (i == 3 ? B::Falling : B::Stunned));
        for (int j = 0; j < 6; ++j) {
            s.step({});
        }
    }
    CHECK(!s.deaths);
}

static void shaftMotion() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 3072;
    room->spawnX = 296;
    room->spawnY = 1736;
    room->startTime = 400;
    room->shaftLift = {304, 1760};
    Stage s(*room);
    constexpr int unit = Body::unit;
    s.player.x = 368 * unit;
    s.step({});
    CHECK(!s.onBoard() && !s.shaftLift.tick && s.shaftLift.y == 1760 * unit);

    s.restart();
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned tick = 1; tick <= 2000; ++tick) {
        s.step({});
        const auto &lift = s.shaftLift;
        CHECK(lift.tick == std::min(tick, 1965u));
        mix(lift.y);
        mix(lift.turn[0]);
        mix(lift.turn[1]);
        if (tick == 1) {
            CHECK(s.onBoard() && lift.y == 1760 * unit + unit / 2);
            CHECK(s.player.y == lift.y - 8 * unit);
        } else if (tick == 696 || tick == 760) {
            CHECK(lift.turn[0] == 2896 && lift.turn[1] == (tick == 696 ? -2896 : 2896));
        } else if (tick == 1303) {
            CHECK(!s.onBoard() && lift.y - s.player.y > 12 * unit);
        } else if (tick == 1413 || tick == 2000) {
            CHECK(s.onBoard() && s.player.y == lift.y - 8 * unit);
        }
    }
    CHECK(hash == 0x224719ecu);
    s.restart();
    CHECK(!s.shaftLift.tick && s.shaftLift.y == 1760 * unit && !s.onBoard());
}

static void snowMechanics() {
    using Drift = Snowfield::Drift;
    Drift d;
    d.update(32, 12, false, false);
    CHECK(d.floor[12] == 0xc000 && d.draw[12] == 0xf080 && d.floor[9] == Drift::full);
    d.update(32, 12, false, true);
    CHECK(d.floor[12] == -0x4000 && d.draw[12] == 0xb000);
    CHECK(d.height(10, 0x4000) == 0x1000);
    d.update(32, 30, true, true);
    CHECK(d.draw[30] == 0xd800 && d.floor[30] == 0x6000);
    CHECK(d.floor[31] == Drift::full && d.height(32, 0x7fff) == Drift::full);
    CHECK(d.floor[12] > -0x4000 && d.draw[12] > 0xb000);
    for (int t = 0; t < 256 && d.changed; ++t) {
        d.update(32, -1, false, false);
    }
    CHECK(!d.changed && d.floor == Drift{}.floor && d.draw == Drift{}.draw);

    Snowfield snow;
    snow.buried = 180;
    Controls input{1, true, true};
    snow.control(input, true);
    CHECK(!input.jump && !input.run && !input.direction && snow.buried == 173);
    input = {1, true, true};
    snow.control(input, true);
    CHECK(snow.buried == 172);
    input = {-1, true, true};
    snow.control(input, true);
    CHECK(snow.buried == 165);
    snow.buried = 1;
    snow.control(input, false);
    CHECK(snow.buried);
    snow.control(input, true);
    CHECK(!snow.buried);
}

// Exercise the same timing without requiring live terrain or Vulkan.
static void blockCycles() {
    constexpr int unit = Body::unit;
    Snowfield::Growing stack;
    for (int i = 1; i <= 4; ++i) {
        stack.strike();
        stack.advance();
        CHECK(stack.offset == 0x2400 && stack.scale == (i <= 3 ? 0x10e0 : unit));
        for (int j = 1; j < 20; ++j) {
            stack.advance();
        }
        CHECK(stack.height == std::min(i, 3) * 16 * unit && stack.hold == 256);
        CHECK(!stack.velocity && !stack.offset && stack.scale == unit);
    }
    for (int i = 0; i < 256; ++i) {
        stack.advance();
    }
    CHECK(stack.height == 48 * unit);
    stack.advance();
    CHECK(stack.height == 46 * unit);
    for (int i = 0; i < 23; ++i) {
        stack.advance();
    }
    CHECK(!stack.height && !stack.hold);
    using Flying = Snowfield::FlyingCoin;
    Flying f;
    f.phase = Flying::Flight;
    f.body.vx = -0xa00;
    f.hold = 409;
    for (int i = 1; i <= 408; ++i) {
        f.advance();
        CHECK(f.body.x == -0xa00 * i);
        if (i == 33) {
            CHECK(f.body.y == -16 * unit);
        }
        if (i == 97) {
            CHECK(f.body.y == 16 * unit);
        }
    }
    f.advance();
    CHECK(f.hold == 409 && f.body.vx == 0xa00 && f.body.x == -407 * 0xa00);
    auto dive = f;
    dive.strike(true);
    CHECK(dive.phase == Flying::Used && !dive.body.vy && !dive.body.vx);
    int y = f.body.y;
    f.strike(false);
    for (int i = 0; i < 13; ++i) {
        f.advance();
        CHECK(f.body.y < y && f.phase == Flying::Bump);
    }
    f.advance();
    CHECK(f.body.y == y && f.phase == Flying::Used);
}

// Take two short detours from the standard 5-1 input stream. Replay
// from the entrance each time so terrain edits do not leak across runs.
static void snowBlockContacts(const Cartridge &cart) {
    Level level(cart, {5, 1, 1});
    Stage s(level);
    using Flying = Snowfield::FlyingCoin;
    for (unsigned t = 0; t <= 1070; ++t) {
        s.step(t < 956 ? Controls::snow(t) : Controls{1, true, (t >= 1003 && t < 1017) || (t >= 1039 && t < 1042)});
        CHECK(!s.dying() && !s.deaths);
        if (t == 1041) {
            CHECK(s.snow.flying.phase == Flying::Bump && s.coins == 8);
        }
        if (t == 1069) {
            CHECK(s.coins == 8);
        }
    }
    CHECK(s.snow.flying.phase == Flying::Used && s.coins == 9);
    s.restart();
    CHECK(s.snow.flying.phase == Flying::Waiting && !s.coins);
    for (unsigned t = 0; t < 1260; ++t) {
        s.step(t < 1159 ? Controls::snow(t) : Controls{1, true, t >= 1217 && t < 1226});
        if (t == 1236) {
            CHECK(s.snow.growing.offset > 0);
        }
    }
    CHECK(!s.deaths && !s.dying() && s.snow.growing.height == 16 * Body::unit && !s.snow.growing.offset);

    // A Hammer Bro. on this node uses the alternate row only after
    // death. Crossing the checkpoint itself must not move the actor.
    level.start().snow->hammerHere = true;
    s.restart();
    Resources gpu;
    Models models(cart, gpu, level);
    CHECK(!s.snow.growing.height && s.snow.brothers.size() == 1 && s.snow.hammerStart.x == 568);
    bool thrown = false;
    for (unsigned t = 0; t < 960; ++t) {
        s.step(Controls::snow(t));
        thrown |= !s.snow.hammers.empty();
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(thrown && s.atCheckpoint() && s.snow.hammerStart.x == 568);
    s.player.y = 623 * Body::unit;
    s.step({});
    CHECK(s.dying() || s.deaths == 1);
    for (unsigned i = 0; i < 256 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.deaths == 1 && s.atCheckpoint() && s.snow.brothers.size() == 1 &&
          s.snow.hammerStart.x == 2776);
}

static Address snowRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 1, 1});
    if (linked) {
        level.preloadNext(cart, 21);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::skipperRunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::skipperRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.canAdvance() && s.advance());
    }
    CHECK(s.room().snowCourse() && s.room().snow);
    const auto &field = *s.room().snow;
    CHECK(field.drifts.size() == 5 && field.branches.size() == 13 && field.spikes.size() == 7 && s.room().flyingCoin &&
          field.growing && field.hammerStarts[0] && field.hammerStarts[1]);
    CHECK(!field.hammerHere && s.snow.brothers.empty());
    unsigned hash = 2166136261u, actions = 0;
    auto mix = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned t = 0; t < Controls::snowTicks; ++t) {
        s.step(Controls::snow(t));
        CHECK(!s.dying() && !s.transform && !s.deaths && !s.snow.buried);
        const auto &k = s.snow;
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(k.rider);
        const auto &f = k.flying;
        const auto &g = k.growing;
        mix(f.phase);
        mix(f.body.x);
        mix(f.body.y);
        mix(f.rider);
        mix(g.height);
        mix(g.offset);
        mix(g.rider);
        if (f.phase == Snowfield::FlyingCoin::Flight) {
            actions |= 256;
        }
        if (g.rider) {
            actions |= 512;
        }
        if (k.rider >= 0) {
            actions |= 1u << k.rider;
        }
        for (auto &d : k.drifts) {
            mix(d.changed);
            for (unsigned bits = d.changed; bits; bits &= bits - 1) {
                unsigned i = std::countr_zero(bits);
                mix(d.floor[i]);
                mix(d.draw[i]);
            }
        }
        for (auto &e : k.spikes) {
            mix(e.state);
            mix(e.yaw);
            mix(e.ball.x);
            mix(e.ball.y);
            if (e.state == Snowfield::Spike::Carry) {
                actions |= 32;
            }
        }
        for (auto &e : k.branches) {
            mix(e.phase);
            mix(e.body.y);
            mix(e.angle);
            if (e.phase == Snowfield::Branch::Fall) {
                actions |= 64;
            }
        }
        for (auto &e : k.balls) {
            mix(e.body.x);
            mix(e.body.y);
            mix(e.size);
            actions |= 128;
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    // Three drifts ridden. Exercise carrying, falling snow, rolling
    // snowballs, flying block motion and the jump off the growing block.
    CHECK(actions == 0x3eb && hash == (linked ? 0xe83d9c9eu : 0x206230d0u));
    CHECK(s.cleared() && s.atCheckpoint() && !s.canAdvance());
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 53u : 10u));
    CHECK(s.completedStars == (linked ? 18u : 0u) && !s.starCoinMask && s.stomps == 8);
    CHECK(s.goal.timeBonus == 18200 && !s.seconds() && s.player.column() == 4792 && s.player.row() == 480);
    return s.room().address;
}

static Address frostRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 2, 1});
    if (linked) {
        level.preloadNext(cart, 22);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::snowRunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::snowRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.canAdvance() && s.advance());
    }
    CHECK(s.room().frostCourse() && s.room().viewId == 1);
    unsigned hash = 2166136261u, sides = 0, bends = 0, duck = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::frostTicks; ++t) {
        s.step(Controls::frost(t));
        auto view = s.camera();
        CHECK(!s.dying() && !s.deaths && !s.transform);
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        if (s.crouched) {
            ++duck;
        }
        if (t == 600) {
            const auto &cave = s.room();
            CHECK(cave.iceCave() && cave.beetles.size() == 38 && s.swoopers.size() == 12 && s.plants.size() == 7);
            CHECK(cave.starCoins.size() == 2 && cave.jumpBoard && cave.jumpBoard->x == 1984 && cave.checkpoint);
        }
        if (t == 1895 && linked) {
            // Releasing Down with the standing probes still inside the
            // brick ledge cannot raise the player through its underside.
            auto released = s;
            released.step({1, true, false});
            CHECK(released.crouched && released.player.x > s.player.x);
        }
        for (const auto &a : s.beetles) {
            sides |= 1u << a.side;
            bends += a.turn != 0;

            mix(a.body.x);
            mix(a.body.y);
            mix(a.centerX);
            mix(a.centerY);
            mix(a.frame);
            mix(a.direction);
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(sides == 15 && duck == 52 && bends == (linked ? 2503u : 2538u));
    CHECK(hash == (linked ? 0xd4a8e0c6u : 0x529d14fbu));
    CHECK(s.cleared() && s.atCheckpoint() && s.transfers == 2 && !s.doors && !s.canAdvance());
    CHECK(s.room().frostCourse() && s.room().viewId == 0 && s.room().address.area == 1);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 56u : 2u));
    CHECK(s.completedStars == (linked ? 18u : 0u) && !s.starCoinMask && s.stomps == 2);
    CHECK(!s.seconds() && s.goal.timeBonus == 17550 && s.player.column() == 632 && s.player.row() == 944);
    return s.room().address;
}

static void frostSecretRoute(const Cartridge &cart) {
    Level level(cart, {5, 2, 1});
    Stage s(level);
    for (unsigned t = 0; t < frostSecretTicks; ++t) {
        s.step(frostSecret(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.form == Form::Small);
        CHECK(s.cleared() == (t + 1 == frostSecretTicks));
        CHECK(s.atCheckpoint() == (t >= 2233));
        CHECK(s.starCoinMask == (t < 1814 ? 0 : t < 2285 ? 2 : 6));
        if (t == 1338) {
            CHECK(s.room().viewId == 3 && s.room().address.area == 1 && s.transfers == 2);
        } else if (t == 2042) {
            CHECK(s.room().iceCave() && s.player.column() == 2192 && s.transfers == 3);
        } else if (t == 2249) {
            CHECK(s.jumpBoard.timer == 17 && s.player.column() == 1988);
        } else if (t == 2266) {
            CHECK(!s.jumpBoard.timer && s.player.vy == -0x4400);
        } else if (t == 2574) {
            // Running straight into the next pit loses only the coin
            // collected after crossing the checkpoint from the right.
            auto retry = s;
            for (int i = 0; i < 100 && !retry.deaths; ++i) {
                retry.step({1, true});
            }
            CHECK(retry.deaths == 1 && retry.atCheckpoint() && retry.starCoinMask == 2);
        } else if (t == 3111) {
            CHECK(s.pipe() == Pipe::Down && s.transfers == 3);
        } else if (t == 3225) {
            CHECK(s.room().viewId == 2 && s.room().address.area == 1 && s.transfers == 4);
        }
    }
    CHECK(s.alternateExit() && s.goal.points == 800 && s.goal.timeBonus == 17150);
    CHECK(s.stomps == 2 && s.coins == 2 && s.ticks == 3033);
    auto next = s.nextAddress();
    CHECK(next && next->world == 5 && next->course == 3 && next->area == 1);
}

static void frostRetry(const Cartridge &cart) {
    Level level(cart, {5, 2, 1});
    Stage s(level);
    // Miss the jump over the beetle after the checkpoint.
    for (unsigned t = 0; t <= 1783; ++t) {
        s.step(t < 1780 ? Controls::frost(t) : Controls{1, true, false});
        CHECK(s.dying() == (t == 1783));
    }
    for (int i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(s.atCheckpoint() && s.room().iceCave() && s.deaths == 1 && !s.dying() && !s.crouched);
    CHECK(s.player.column() == 2024 && s.player.row() == 480 && s.coins == 2 && s.beetles.empty());
    s.restart();
    // Restart resets the course state and retains the session death count.
    CHECK(!s.atCheckpoint() && s.room().viewId == 1 && !s.coins && s.deaths == 1);
}

static Address glideRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 3, 1});
    if (linked) {
        level.preloadNext(cart, 24);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::tower5RunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::tower5Run(t));
            s.dirty.clear();
        }
        CHECK(s.room().liftArena() && s.cleared() && s.canAdvance());
        CHECK(s.coins == 71 && s.completedStars == 18 && s.starCoinMask == 2);
        CHECK(s.advance());
        CHECK(s.form == Form::Super && s.coins == 71 && s.completedStars == 19 && !s.starCoinMask);
        CHECK(!s.doors && !s.atCheckpoint());
    }
    CHECK(s.room().iceHills() && s.snails.size() == 5);
    unsigned hash = 2166136261u, phases = 0, slip = 0, duck = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < (linked ? Controls::glideRunTicks - Controls::tower5RunTicks : Controls::glideTicks);
         ++t) {
        s.step(Controls::iceHills(t, linked));
        // The first slope carries one chain through all six hits.
        CHECK(s.slideChain() == (t < 400 ? s.slideHits : 0u));
        auto view = s.camera();
        CHECK(!s.dying() && !s.deaths && !s.transform);
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        slip += s.slipping;
        duck += s.crouched;
        for (const auto &a : s.snails) {
            phases |= 1u << a.phase;
            mix(a.phase);
            mix(a.body.x);
            mix(a.body.y);
            mix(a.yaw);
            mix(a.clip);
            mix(a.animation);
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(hash == (linked ? 0x5064714au : 0x3ceca017u));
    CHECK(slip == 287 && duck == 87 && s.slideHits == 6 && s.stomps == 8);
    for (auto phase : {Snailicorn::Patrol, Snailicorn::Jump, Snailicorn::Charge, Snailicorn::Slide, Snailicorn::Recover,
                       Snailicorn::Gone}) {
        CHECK(phases & (1u << phase));
    }
    CHECK(s.cleared() && s.atCheckpoint() && !s.transfers && !s.doors && !s.canAdvance());
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 84u : 7u));
    CHECK(s.completedStars == (linked ? 19u : 0u) && s.starCoinMask == 1);
    CHECK(!s.seconds() && s.goal.timeBonus == (linked ? 12900u : 12950u));
    CHECK(s.player.column() == 4584 && s.player.row() == 1008);
    return s.room().address;
}

static void glideRetry(const Cartridge &cart) {
    Level level(cart, {5, 3, 1});
    Stage s(level);
    // Run into the first Snailicorn instead of jumping off its back.
    for (unsigned t = 0; t < 1300 && !s.dying(); ++t) {
        s.step(t < 1170 ? Controls::glide(t) : Controls{1, true, false});
    }
    CHECK(s.dying() && s.ticks == 1190 && s.atCheckpoint());
    for (int i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.atCheckpoint() && s.deaths == 1 && s.starCoinMask == 1);
    CHECK(s.player.column() == 2184 && s.player.row() == 720 && s.coins == 2 && !s.slideHits);
    for (const auto &a : s.snails) {
        CHECK(a.phase == Snailicorn::Dormant);
    }
    s.restart();
    CHECK(!s.starCoinMask && !s.atCheckpoint() && s.deaths == 1);
}

// Keep the timed benchmark unchanged. These two detours collect the
// first and third Star Coins with ordinary controls in either form.
static Controls tower5Stars(unsigned t) {
    if (t >= 500 && t < 610) {
        // Run out to the right, coast through the coin and return.
        return {t < 532 ? 1 : t < 575 ? 0 : -1, true};
    }
    if (t >= 3922 && t < 3965) {
        // Tap jump to pass above the iron balls but below the ledge.
        return {t < 3945 ? 1 : -1, true, t < 3925};
    }
    return Controls::tower5(t);
}

static Address tower5Route(const Cartridge &cart, bool linked, bool allStars = false) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 9, 1});
    if (linked) {
        level.preloadNext(cart, 23);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::frostRunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::frostRun(t));
            s.dirty.clear();
        }
        CHECK(s.room().frostCourse() && s.cleared() && s.canAdvance());
        CHECK(s.coins == 56 && s.completedStars == 18 && !s.starCoinMask);
        CHECK(s.advance());
        CHECK(s.form == Form::Super && s.coins == 56 && s.completedStars == 18 && !s.starCoinMask);
        CHECK(!s.transfers && !s.atCheckpoint());
    }
    CHECK(s.room().liftTower() && s.room().ironBalls.size() == 8 && s.dryBones.size() == 7);
    CHECK(s.room().scrollPath.size() == 9 && s.room().lifts.size() == 1);
    unsigned hash = 2166136261u, riding = 0, balls = 0, large = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::tower5Ticks; ++t) {
        s.step(allStars ? tower5Stars(t) : Controls::tower5(t));
        if (allStars) {
            unsigned expected = t >= (linked ? 561u : 565u) ? 1u : 0u;
            expected |= t >= (linked ? 2331u : 2350u) ? 2u : 0u;
            expected |= t >= (linked ? 3960u : 3961u) ? 4u : 0u;
            CHECK(s.starCoinMask == expected);
        }
        auto view = s.camera();
        CHECK(!s.dying() && !s.deaths && !s.transform);
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        if (s.room().liftTower() && t < 5300) {
            auto feet = s.player.row() - int(view.y);
            CHECK(feet >= 32 && feet <= 192);
        }
        riding += s.onBoard();
        if (!s.lifts.empty()) {
            mix(s.lifts.front().top());
        }
        for (const auto &a : s.ironBalls) {
            ++balls;
            large += a.large;
            mix(a.body.x);
            mix(a.body.y);
            mix(a.angle);
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    if (allStars) {
        CHECK(hash == (linked ? 0x865f45e0u : 0x69159478u));
    } else {
        CHECK(hash == (linked ? 0x0136d690u : 0x0bf10ec8u));
    }
    CHECK(riding == (allStars ? 3888u : 3780u) && balls == 9920 && large == 1759);
    CHECK(s.cleared() && !s.atCheckpoint() && s.doors == 1 && !s.transfers && !s.canAdvance());
    CHECK(s.room().liftArena() && s.boss.phase == TowerBoss::Gone && s.boss.damage == 0x90);
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.coins == (linked ? 71u : 12u) + (allStars ? 3u : 0u));
    CHECK(s.completedStars == (linked ? 18u : 0u) && s.starCoinMask == (allStars ? 7u : 2u) && s.stomps == 3);
    CHECK(!s.seconds() && s.goal.timeBonus == 18600 && s.player.column() == 353 && s.player.row() == 464);
    return s.room().address;
}

static void tower5Retry(const Cartridge &cart) {
    Level level(cart, {5, 9, 1});
    level.preloadNext(cart, 0);
    CHECK(!level.nextCourse());
    level.preloadNext(cart);
    const Level *hills = level.nextCourse();
    CHECK(hills && hills->start().iceHills());
    level.preloadNext(cart, 2);
    CHECK(level.nextCourse() == hills && hills->nextCourse());
    const auto *house = hills->nextCourse();
    CHECK(house->start().winterHouse() && house->start().address.area == 1);
    level.preloadNext(cart, 3);
    CHECK(hills->nextCourse() == house && house->nextCourse());
    CHECK(house->nextCourse()->start().mushroomRun() && !house->nextCourse()->nextCourse());
    Stage s(level);
    // The first ball emerges from the channel beyond the right edge.
    // Standing still on the rising line must take a hit.
    for (unsigned t = 0; t <= 438; ++t) {
        s.step({});
        CHECK(s.dying() == (t == 438));
    }
    for (int i = 0; i < 180 && s.dying(); ++i) {
        s.step({});
    }
    CHECK(!s.dying() && s.deaths == 1 && !s.atCheckpoint() && s.ironBalls.empty());
    CHECK(s.camera().y == 2624 && s.player.row() == 2752 && s.lifts.empty());
    s.step({});
    CHECK(s.lifts.size() == 1 && s.lifts.front().started && s.onBoard() && s.camera().y == 2623);
}

// Count the normal exit only after traversing the original entrance,
// stairwell, first lift and outdoor door with controller inputs.
static Address manorRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 8, 1});
    if (linked) {
        level.preloadNext(cart, 25);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::glideRunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::manorRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.room().iceHills() && !s.deaths && s.advance());
        CHECK(s.form == Form::Super && s.coins == 84 && s.completedStars == 20);
    }
    CHECK(s.room().winterHouse() && s.room().address.area == 1 && s.broozers.size() == 8);
    auto &hall = s.room();
    // Snapshot just the breakable cells before the first actor update.
    std::vector<Course::Spawn> bricks;
    for (int row = hall.top / 16; row < (hall.top + hall.height) / 16; ++row) {
        for (int col = 0; col < hall.width / 16; ++col) {
            auto tile = hall.terrain.flags[hall.terrain.cells[row][col]];
            if ((tile & 0x1c0000) && !(tile & 0x20000000)) {
                bricks.push_back({col, row});
            }
        }
    }
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    std::optional<FrameChanges> changes;
    const Course *room = nullptr;
    unsigned count = linked ? Controls::manorRunTicks - Controls::glideRunTicks : Controls::manorTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::manorRun(t + Controls::glideRunTicks) : Controls::manor(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == count));
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(s.shaftLift.tick);
        mix(s.coins);
        for (auto &e : s.broozers) {
            if (e.visible()) {
                mix(e.body.x);
                mix(e.body.y);
                mix(e.yaw);
                mix(e.frame);
            }
        }
        if (&s.room() != room) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        skipped += !changes->prepare(models, s, view, !s.dirty.empty()).changed;
        s.dirty.clear();
    }
    CHECK(hash == (linked ? 0xb5667735u : 0x703ebaabu) && skipped == (linked ? 254u : 243u));
    CHECK(std::ranges::count_if(bricks, [&](auto at) { return !hall.terrain.cells[at.y][at.x]; }) == 18);
    CHECK(!hall.terrain.cells[165][17] && !hall.terrain.cells[166][18]);
    CHECK(s.room().ghostExit() && s.room().goal && !s.room().goal->secret && !s.canAdvance());
    CHECK(s.doors == 1 && !s.transfers && !s.starCoinMask && s.stomps == unsigned(linked));
    CHECK(s.coins == (linked ? 22u : 40u) && s.extraLives == (linked ? 6u : 0u));
    CHECK(s.form == (linked ? Form::Super : Form::Small) && s.goal.timeBonus == 15350 && s.goal.points == 100);
    return s.room().address;
}

// The second area shares the Star Coin room and alternate shaft
// across distinct views. Check both without counting additional clears.
static void winterHouseRooms(const Cartridge &cart) {
    Level main(cart, {5, 8, 1});
    Stage s(main);
    CHECK(main.size() == 5 && s.room().winterHouse() && s.room().shaftLift);
    CHECK(s.room().shaftLift->x == 304 && s.room().shaftLift->y == 1760 && s.room().boos.size() == 2);
    auto shaft = main.destination(2, 1, true);
    CHECK(shaft && shaft->viewId == 1 && shaft->shaftLift && shaft->hasVine());
    CHECK(!main.destination(2, 1) && shaft != main.destination(2, 4, true));
    auto enter = [&](int x, int y) {
        s.player = {x * Body::unit, y * Body::unit, 0, 2 * Body::unit, true};
        for (int t = 0; t < 320; ++t) {
            s.step({0, true, false, t < 40 ? -1 : 0});
        }
    };
    enter(32, 2480);
    CHECK(s.doors == 1 && s.room().address.area == 2 && s.room().viewId == 2 && !s.room().shaftLift);
    CHECK(s.broozers.size() == 6 && !s.dying());
    CHECK(s.room().starCoins.size() == 1 && s.room().starCoins.front().index == 1);
    enter(896, 2544);
    CHECK(s.doors == 2 && &s.room() == &main.start() && !s.shaftLift.tick);
    enter(48, 592);
    CHECK(s.doors == 3 && s.room().ghostExit() && s.room().goal && !s.room().goal->secret);

    Level alternate(cart, {5, 8, 2});
    Stage a(alternate);
    CHECK(alternate.size() == 2 && a.room().viewId == 1 && a.room().shaftLift);
    CHECK(a.room().shaftLift->x == 1168 && a.room().shaftLift->y == 1368);
    CHECK(a.broozers.empty());
    CHECK(a.room().pumpkins.size() == 5 && a.room().boos.size() == 1);
    unsigned hash = 2166136261u;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    for (unsigned t = 0; t < Controls::shaftTicks; ++t) {
        a.step(Controls::shaft(t));
        CHECK(!a.dying() && !a.deaths && a.cleared() == (t + 1 == Controls::shaftTicks));
        mix(a.player.x);
        mix(a.player.y);
        mix(a.camera().x);
        mix(a.camera().y);
        mix(a.shaftLift.tick);
        mix(a.coins);
    }
    CHECK(hash == 0xaba52692u);
    CHECK(a.room().ghostExit() && a.room().viewId == 1 && a.room().goal && a.room().goal->secret);
    CHECK(a.doors == 1 && !a.transfers && a.coins == 15 && !a.starCoinMask && !a.canAdvance());
    CHECK(a.goal.timeBonus == 17750 && a.goal.points == 400 && !a.shaftLift.tick);
}

// Both routes start at the front door. Only the detour leaves
// the rising lift early to collect the third Star Coin.
static void manorSecretRoute(const Cartridge &cart) {
    Level level(cart, {5, 8, 1});
    Stage s(level);
    for (bool detour : {false, true}) {
        if (detour) {
            s.restart();
        }
        unsigned count = detour ? manorSecretTicks : manorShaftStart + Controls::shaftTicks;
        for (unsigned t = 1; t <= count; ++t) {
            auto input = detour ? manorSecret(t - 1)
                         : t <= manorShaftStart ? manorToShaft(t - 1)
                                                : Controls::shaft(t - 1 - manorShaftStart);
            s.step(input);
            s.dirty.clear();
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t == count));
            CHECK(s.net.active == ((t >= 1402 && t < 1829) || (detour && t >= 4244 && t < 4592)));
            CHECK(s.starCoinMask == (detour && t >= 4005 ? 4 : 0));
            if (t == 1736) {
                // Broozer has cleared a two-tile gap underneath the remaining bricks.
                for (int x = 4; x < 10; ++x) {
                    const auto &cells = s.room().terrain.cells;
                    CHECK(cells[124][x] && !cells[125][x] && !cells[126][x]);
                }
            }
            if (detour) {
                unsigned doors = (t >= 2082) + (t >= 4952);
                CHECK(s.doors == doors && s.room().address.area == doors + 1);
                CHECK(s.room().viewId == unsigned(doors != 0));
            }
        }
        CHECK(s.doors == 2 && !s.transfers && s.alternateExit() && s.goal.points == 400);
        CHECK(s.coins == (detour ? 22u : 18u) && s.stomps == (detour ? 2u : 0u));
        CHECK(s.goal.timeBonus == (detour ? 14650 : 15550));
        auto next = s.nextAddress();
        CHECK(next && next->world == 5 && next->course == 11 && next->area == 1);
    }
}

static void manorStarsRoute(const Cartridge &cart) {
    Level level(cart, {5, 8, 1});
    Stage s(level);
    for (unsigned t = 1; t <= manorStarsTicks; ++t) {
        s.step(manorStars(t - 1));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == manorStarsTicks));
        CHECK(s.starCoinMask == (t < 1313 ? 0 : t < 2421 ? 1 : t < 6079 ? 3 : 7));
        CHECK(s.net.active == ((t >= 3476 && t < 3903) || (t >= 6318 && t < 6666)));
        // The bonus room and lift shaft are distinct views of area 2.
        unsigned doors = (t >= 2186) + (t >= 2660) + (t >= 4156) + (t >= 7026);
        constexpr unsigned areas[] = {1, 2, 1, 2, 3}, views[] = {0, 2, 0, 1, 1};
        CHECK(s.doors == doors && s.room().address.area == areas[doors] && s.room().viewId == views[doors]);
        if (t == 1313) {
            CHECK(s.stomps == 3);
            const auto &cells = s.room().terrain.cells;
            CHECK(!cells[168][17] && !cells[168][18] && !cells[169][17] && !cells[169][18]);
        }
        if (t == 2421) {
            CHECK(s.broozers.size() == 6 && !s.shaftLift.tick);
        }
        if (t == 2660) {
            CHECK(&s.room() == &level.start() && s.player.column() == 32 && s.player.row() == 2480);
        }
    }
    CHECK(s.alternateExit() && !s.transfers && s.stomps == 5 && s.coins == 21);
    CHECK(s.goal.points == 400 && s.goal.timeBonus == 13000);
    auto next = s.nextAddress();
    CHECK(next && next->world == 5 && next->course == 11 && next->area == 1);
}

static void capsRetry(const Cartridge &cart) {
    Level level(cart, {5, 4, 1});
    Stage s(level);
    const auto &room = s.room();
    CHECK(room.mushroomRun() && room.scrollPath.size() == 3 && room.retrySegment == 1);
    CHECK(room.heightMushrooms.size() == 33 && room.koopas.size() == 10 && room.ring);
    CHECK(room.batteries.empty() && room.bulletZones.size() == 3);
    CHECK(std::ranges::all_of(room.bulletZones, &Course::BulletZone::aimAtPlayer));
    CHECK(room.bulletZones[0].bounds.left == 832 && room.bulletZones[1].bounds.left == 1344 &&
          room.bulletZones[2].bounds.left == 384);
    CHECK(room.starCoins.size() == 3 && room.checkpoint && room.goal);
    CHECK(s.camera().x == 0 && s.camera().y == 304 && s.activeHeightMushrooms().size() == 2);
    // Omit the jump off the first sinking cap after the checkpoint.
    for (unsigned t = 0; t < 5100 && !s.deaths; ++t) {
        s.step(t < 4940 ? Controls::caps(t) : Controls{1, true});
        if (t == 4939) {
            CHECK(s.atCheckpoint() && s.camera().x == 2136);
        }
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && s.camera().x == 2064 && s.camera().y == 304);
    CHECK(s.player.column() == 2232 && s.player.row() == 416 && !s.starCoinMask);
    CHECK(s.bullets.empty() && !s.barrageRandom.state && s.barrageDelays.size() == 3);
    CHECK(std::ranges::all_of(s.barrageDelays, [](unsigned delay) { return delay == 31; }));
    for (auto &m : s.heightMushrooms) {
        CHECK(m.mHeight == m.start && !m.engaged && !m.mHeightSpeed);
    }
    for (int i = 0; i < 60; ++i) {
        s.step({});
    }
    CHECK(s.camera().x == 2071 && s.deaths == 1);
    s.restart();
    CHECK(!s.atCheckpoint() && s.camera().x == 0 && s.player.column() == 24);
}

static Address capsRoute(const Cartridge &cart, bool linked) {
    Level level(cart, linked ? Address{1, 1, 1} : Address{5, 4, 1});
    if (linked) {
        level.preloadNext(cart, 26);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    if (linked) {
        for (unsigned t = 0; t < Controls::manorRunTicks; ++t) {
            if (s.cleared() && Controls::startsNextCourse(t)) {
                CHECK(s.advance());
            }
            s.step(Controls::capsRun(t));
            s.dirty.clear();
        }
        CHECK(s.cleared() && s.room().ghostExit() && !s.deaths && s.advance());
        CHECK(s.form == Form::Super && s.coins == 22 && s.completedStars == 20);
    }
    CHECK(s.room().mushroomRun());
    const auto capacity = s.bullets.capacity();
    unsigned launches = 0;
    unsigned hash = 2166136261u, skipped = 0;
    auto mix = [&](unsigned v) { hash = (hash ^ v) * 16777619u; };
    std::optional<FrameChanges> changes;
    FrameChanges::enter(changes, s.room().terrain);
    unsigned count = linked ? Controls::capsRunTicks - Controls::manorRunTicks : Controls::capsTicks;
    for (unsigned t = 0; t < count; ++t) {
        s.step(linked ? Controls::capsRun(t + Controls::manorRunTicks) : Controls::caps(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == count));
        auto view = s.camera();
        mix(s.player.x);
        mix(s.player.y);
        mix(view.x);
        mix(view.y);
        mix(s.onBoard());
        mix(s.coins);
        CHECK(s.bullets.capacity() == capacity);
        for (auto &shot : s.bullets) {
            mix(shot.x);
            mix(shot.y);
            mix(shot.fall);
            if (shot.rollStart == s.ticks) {
                ++launches;
                CHECK(shot.y == s.player.y - (linked ? 16 : 8) * Body::unit);
            }
        }
        for (auto delay : s.barrageDelays) {
            mix(delay);
        }
        if (t == 746) {
            CHECK(launches == 1 && s.bullets.front().x == 566 * Body::unit && s.barrageDelays[2] == 286);
        } else if (t == 1069) {
            // Omit the jump over the second shot. The larger body
            // reaches it two updates sooner and loses its power-up.
            Stage idle = s;
            unsigned hit = linked ? 37 : 39;
            for (unsigned i = 0; i < hit; ++i) {
                CHECK(!idle.dying() && !idle.transform);
                idle.step({0, true});
            }
            CHECK(linked ? idle.transform != 0 : idle.dying());
        }
        for (auto &m : s.activeHeightMushrooms()) {
            mix(m.top);
            mix(m.mHeightSpeed);
        }
        for (auto &k : s.koopas) {
            mix(k.body.x);
            mix(k.body.y);
        }
        skipped += !changes->prepare(models, s, view, !s.dirty.empty()).changed;
        s.dirty.clear();
    }
    // A resting Koopa shaking before wake-up changes five otherwise identical frames.
    CHECK(hash == (linked ? 0xb5f3d7f5u : 0x042e5de0u) && skipped == 389 && launches == 9);
    CHECK(s.atCheckpoint() && s.starCoinMask == 4 && s.player.column() == 4120 && s.player.row() == 480);
    CHECK(s.goal.timeBonus == 10600 && s.goal.points == 200 && !s.canAdvance());
    CHECK(s.stomps == 6 && s.coins == (linked ? 36u : 12u) && s.form == (linked ? Form::Super : Form::Small));
    return s.room().address;
}

// Keep the denominator independent of the preload chain. A readable
// area proves that the loader works, even in a course we cannot finish.
static void pulseSurfaces() {
    constexpr int u = Body::unit;
    for (unsigned size : {0u, 0x100u}) {
        int amplitude = size ? 24 : 64;
        auto frame = [&](unsigned t) { return PulseFrame::at(PulseFrame::index(size, t)); };
        CHECK(frame(0).halfWidth == 14 * u && !frame(0).drawExtra && frame(0).thickness == 32 * u);
        CHECK(frame(88).drawExtra > 0 && frame(88).halfWidth == frame(0).halfWidth);
        CHECK(frame(174).halfWidth == (14 + amplitude) * u && frame(174).thickness == 16 * u);
        CHECK(frame(262).drawExtra < frame(174).drawExtra && frame(262).halfWidth == frame(174).halfWidth);
        for (unsigned t = 0; t < PulseFrame::period; ++t) {
            CHECK(PulseFrame::index(size | 0x10, t) == PulseFrame::index(size, t + 174));
            CHECK(PulseFrame::index(size, t) == PulseFrame::index(size, t + 348));
            if (t < 128) {
                CHECK(frame(t).halfWidth == frame(0).halfWidth);
            } else if (t < 174) {
                CHECK(frame(t).halfWidth <= frame(t + 1).halfWidth);
            } else if (t < 302) {
                CHECK(frame(t).halfWidth == frame(174).halfWidth);
            } else {
                CHECK(frame(t).halfWidth >= frame(t + 1).halfWidth);
            }
        }
    }
    auto room = std::make_unique<Course>();
    room->width = 256;
    room->height = 192;
    room->spawnX = 120;
    room->spawnY = 112;
    room->pulses.push_back({128, 128, 7});
    for (int side : {-1, 1}) {
        Stage s(*room);
        s.player = {(128 + side * 18) * u, 131 * u, 0, 2 * u};
        s.step({});
        CHECK(s.onBoard() && std::abs(s.player.y - 132 * u) < 32);
        s.player = {128 * u, 129 * u, 0, -3 * u};
        s.step({});
        CHECK(!s.onBoard() && s.player.y < 128 * u);
        // Start ten pixels off-centre. The quiver cannot move the rider.
        // A full expansion carries them out and contraction pulls them in.
        Stage rider(*room);
        rider.player = {(128 + side * 10) * u, 127 * u, 0, 2 * u};
        for (unsigned t = 0; t < PulseFrame::period; ++t) {
            rider.step({});
            CHECK(rider.onBoard() && rider.player.y == 128 * u);
            int x = (rider.player.x - 128 * u) * side;
            if (rider.ticks <= 128) {
                CHECK(x == 10 * u);
            } else if (rider.ticks == 174) {
                CHECK(x > 34 * u && x < 36 * u);
            } else if (rider.ticks == 347) {
                CHECK(std::abs(x) < u);
            }
        }
    }
}

static Address tornadoRoute(const Cartridge &cart) {
    Level level(cart, {6, 7, 1});
    auto &room = level.start();
    CHECK(room.tornadoCourse() && room.cloudZones.size() == 8 && room.tornadoes.size() == 2);
    CHECK(room.tornadoes[0].x == 960 && room.tornadoes[1].x == 2608);
    CHECK(room.cloudZones[0].left == 1408 && room.cloudZones[1].left == 1440);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned active = 0, thrown = 0;
    auto step = [&](unsigned t) {
        s.step(Controls::sandSpin(t - 1));
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    };
    for (unsigned t = 1; t <= Controls::sandSpinTicks; ++t) {
        step(t);
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::sandSpinTicks));
        CHECK(s.transfers == unsigned(t >= 2185));
        CHECK(s.clouds.size() == (t < 2185 ? 8u : 0u));
        CHECK(s.hasFunnelModels() == (t < 2185) && !s.hasWhirlpools());
        for (unsigned i = 0; i < s.clouds.size(); ++i) {
            const auto &r = s.clouds[i];
            if (r.phase != CloudRider::Absent) {
                active |= 1u << i;
            }
            for (const auto &shell : r.shells) {
                if (shell.state == CloudRider::Shell::Thrown) {
                    thrown |= 1u << i;
                }
            }
        }
        if (t == 662) {
            CHECK(s.clouds[0].phase == CloudRider::Growing && s.clouds[1].phase == CloudRider::Growing);
            CHECK(s.clouds[0].age > s.clouds[1].age);
        }
        auto lift = t >= 297 && t < 334 ? &room.tornadoes[0] : t >= 1123 && t < 1145 ? &room.tornadoes[1] : nullptr;
        CHECK(s.spin.tornado == lift);
        if (lift) {
            unsigned age = t - (lift == &room.tornadoes[0] ? 297 : 1123);
            CHECK(s.spin.active && !s.player.grounded);
            CHECK(s.spin.angle == std::uint16_t(age * 0x800));
            CHECK(s.player.vy == (age < 9 ? 0 : -Body::unit));
        }
        if (t == 334 || t == 1145) {
            CHECK(s.spin.active && s.spin.speed == 0x1000 && s.player.vy == -0x5800);
            CHECK(s.player.vx == (t == 334 ? 0x800 : -0x800));
        }
        CHECK(s.starCoinMask == unsigned(t >= 566));
        CHECK(s.atCheckpoint() == (t >= 1039));
    }
    CHECK(active == 0xff && (thrown & 0xc) == 0xc);
    CHECK(s.room().goal && !s.room().goal->secret && s.room().viewId == 1);
    CHECK(s.coins == 20 && s.stomps == 1 && s.player.column() == 792 && s.player.row() == 1232);
    s.restart();
    for (unsigned t = 1; t <= 310; ++t) {
        step(t);
    }
    CHECK(s.spin.tornado && s.spin.active);
    s.restart();
    CHECK(!s.spin.tornado && !s.spin.active && s.clouds.size() == 8);
    for (const auto &r : s.clouds) {
        CHECK(r.phase == CloudRider::Absent && !r.delay);
    }
    CHECK(room.entranceZones.size() == 1);
    const auto &pit = room.entranceZones.front();
    CHECK(pit.left == 1440 && pit.top == 496 && pit.right == 1488 && pit.bottom == 544);
    CHECK(pit.standing && !pit.climbing && !pit.immediate && pit.area == 2 && pit.entry == 0);
    for (unsigned t = 1; t <= sandStarsTicks; ++t) {
        s.step(sandStars(t - 1));
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == sandStarsTicks));
        bool shaft = t >= 1268 && t < 2272;
        bool plant = t >= 3482 && t < 3879;
        CHECK(s.room().address.area == (shaft || plant ? 2u : 1u));
        CHECK(s.room().viewId == unsigned(plant || t >= 4527));
        CHECK(s.sideExits == unsigned(t >= 1268));
        CHECK(s.transfers == unsigned((t >= 2272) + (t >= 3482) + (t >= 3879) + (t >= 4527)));
        CHECK(s.starCoinMask == (t < 566 ? 0 : t < 1375 ? 1 : t < 3694 ? 3 : 7));
        CHECK(s.atCheckpoint() == (t >= 2414));
        if (t == 1268) {
            CHECK(s.player.column() == 1064 && s.player.row() == 112 && s.camera().y == 96);
            CHECK(s.room().spiked.size() == 3 && s.room().groundPlants.empty());
        }
        if (t == 3482) {
            CHECK(s.room().spiked.empty() && s.room().groundPlants.size() == 1);
            CHECK(s.groundPlants.size() == 1 && s.groundPlants.front().giant);
        }
    }
    CHECK(s.room().goal && !s.room().goal->secret && s.coins == 22 && s.stomps == 1);
    CHECK(s.player.column() == 792 && s.player.row() == 1232);
    return room.address;
}

static Address swingRoute(const Cartridge &cart) {
    Level level(cart, {6, 8, 1});
    auto &room = level.start();
    CHECK(room.swingCourse() && room.swings.size() == 12 && room.koopas.size() == 14);
    CHECK(std::ranges::count_if(room.koopas, [](const auto &k) {
              return k.winged && !k.horizontal && !k.vertical && k.direction == Course::KoopaSpawn::RightOrUp;
          }) == 2);
    unsigned caps = 0, fixed = 0, loops = 0;
    for (auto &at : room.swings) {
        caps += at.mushroom;
        fixed += !at.mushroom && at.path.empty();
        loops += at.loop;
        if (at.path.empty()) {
            continue;
        }
        CHECK(unsigned(at.start) < at.path.size());
        for (std::size_t i = !at.loop; i < at.path.size(); ++i) {
            auto a = at.path[i ? i - 1 : at.path.size() - 1], b = at.path[i];
            int dx = a.x - b.x, dy = a.y - b.y;
            auto squared = std::int64_t(dx) * dx + std::int64_t(dy) * dy;
            CHECK(squared > 1800 * 1800 && squared < 2300 * 2300);
        }
    }
    CHECK(caps == 6 && fixed == 1 && loops == 3);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned grips = 0, tilts = 0;
    for (unsigned t = 1; t <= Controls::swingPathTicks; ++t) {
        s.step(Controls::swingPath(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::swingPathTicks));
        CHECK(s.atCheckpoint() == (t >= 1594));
        unsigned held = 0;
        for (unsigned i = 0; i < s.swings.size(); ++i) {
            if (!s.swings[i].occupied) {
                continue;
            }
            if (room.swings[i].mushroom) {
                tilts |= 1u << i;
                CHECK(s.player.grounded && s.swings[i].angle);
            } else {
                grips |= 1u << i;
                ++held;
                CHECK(!s.player.grounded && s.pendulum.riderAngle == s.swings[i].angle);
            }
        }
        CHECK(held == unsigned(bool(s.pendulum.grip)));
        if (t == 457 || t == 2656) {
            CHECK(s.pendulum.heldTicks == 1 && s.pendulum.phase == (t == 457 ? 448 : 480));
        }
        if (t == 467 || t == 2629 || t == 2911) {
            CHECK(!held && s.player.vx > 0 && s.player.vy < 0);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(std::popcount(grips) == 5 && std::popcount(tilts) == 5);
    CHECK(s.room().goal && !s.room().goal->secret && !s.transfers && !s.sideExits);
    CHECK(s.coins == 59 && !s.starCoinMask && s.stomps == 4 && s.player.column() == 7368 && s.player.row() == 752);
    s.restart();
    for (unsigned t = 0; t < 461; ++t) {
        s.step(Controls::swingPath(t));
        s.dirty.clear();
    }
    CHECK(s.pendulum.grip && s.pendulum.heldTicks == 5);
    s.restart();
    CHECK(!s.pendulum.grip && !s.atCheckpoint() && !s.pendulum.cooldown);
    for (auto &platform : s.swings) {
        CHECK(!platform.direction && !platform.occupied && !platform.angle);
    }
    for (unsigned t = 1; t <= swingStarsTicks; ++t) {
        s.step(swingStars(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == swingStarsTicks));
        CHECK(s.atCheckpoint() == (t >= 2228));
        CHECK(s.starCoinMask == (t < 1040 ? 0 : t < 1802 ? 1 : t < 3617 ? 3 : 7));
        if (t == 1040) {
            CHECK(s.pendulum.grip && s.player.row() == 474);
        } else if (t == 1802) {
            CHECK(s.stomps == 3 && s.player.vy < 0 && s.player.row() == 107);
        } else if (t == 1932 || t == 2151) {
            CHECK(s.player.row() == (t == 1932 ? 560 : 86));
        } else if (t == 3617) {
            CHECK(s.player.grounded && s.player.column() == 6101 && s.player.row() == 560);
        }
        s.dirty.clear();
    }
    CHECK(!s.transfers && !s.sideExits && s.coins == 59 && s.stomps == 5);
    CHECK(s.player.column() == 7368 && s.player.row() == 752);
    return room.address;
}

static void swampSecretRoute(const Cartridge &cart) {
    Level level(cart, {4, 1, 1});
    Stage s(level);
    const auto &cells = s.room().terrain.cells;
    CHECK(s.room().vineBlock && cells[38][178] == 0xb4 && !cells[36][178] && !cells[35][178]);
    Resources gpu;
    Models models(cart, gpu, level);
    for (unsigned t = 0; t < swampSecretTicks; ++t) {
        s.step(swampSecret(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.form == Form::Small);
        CHECK(s.cleared() == (t + 1 == swampSecretTicks));
        CHECK(s.atCheckpoint() == (t >= 703));
        CHECK(s.starCoinMask == (t < 528 ? 0 : t < 1489 ? 1 : 3));
        CHECK(s.net.active == (t >= 2184 && t < 2287));
        if (s.net.active) {
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
        }
        if (t == 2122) {
            CHECK(!s.net.vine && !s.net.tip && cells[38][178] == 0xb4);
        } else if (t == 2123) {
            CHECK(s.net.vine && s.net.vineX == 2856 && s.net.tip == 608);
        } else if (t == 2184) {
            CHECK(s.player.row() == 586 && cells[38][178] == 0x18);
            CHECK(cells[36][178] == 0x17 && cells[35][178] == 0x16);
        } else if (t == 2317) {
            CHECK(s.pipe() == Pipe::Down && !s.transfers);
        } else if (t == 2422) {
            CHECK(s.room().viewId == 1 && s.transfers == 1 && !s.net.vine);
        }
    }
    CHECK(s.alternateExit() && s.goal.points == 800 && s.goal.timeBonus == 12200);
    CHECK(s.coins == 6 && s.stomps == 5 && s.ticks == 2985);
    auto next = s.nextAddress();
    CHECK(next && next->world == 4 && next->course == 9 && next->area == 1);
    s.restart();
    CHECK(s.room().viewId == 0 && !s.net.vine && !s.net.tip && !s.atCheckpoint());
    CHECK(cells[38][178] == 0xb4 && !cells[36][178] && !cells[35][178]);
}

static Address swampRoute(const Cartridge &cart) {
    Level level(cart, {4, 1, 1});
    auto &room = level.start();
    CHECK(room.swampCourse() && room.swamp && room.swamp->points.size() == 85 && room.poison == 752);
    CHECK(room.webs && room.webs->nests.size() == 24 && room.koopas.size() == 9);
    for (int length : {112, 128, 144}) {
        CHECK(std::ranges::any_of(room.webs->nests, [=](auto &nest) { return nest.reach == length; }));
    }
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned clips = 0, lastPoint = 0;
    for (unsigned t = 1; t <= Controls::swampRideTicks; ++t) {
        s.step(Controls::swampRide(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::swampRideTicks));
        CHECK(s.atCheckpoint() == (t >= 704));
        CHECK(s.starCoinMask == (t < 529 ? 0u : t < 1490 ? 1u : t < 3166 ? 3u : 7u));
        auto &d = s.swimmer;
        CHECK(d.started == (t >= 707) && d.stopped == (t >= 2887));
        CHECK(d.target >= lastPoint && d.target <= lastPoint + 1);
        lastPoint = d.target;
        CHECK(d.boost == (t >= 1570 && t < 1870 ? 1870 - t : 0));
        CHECK(d.clip < 4 && d.frame < 2 * Course::SwampPath::frames);
        clips |= 1u << d.clip;
        if (t == 707 || t == 1525 || t == 1570 || t == 2887) {
            CHECK(d.occupied && s.player.grounded);
        }
        if (t == 1600 || t == 2000) {
            CHECK(d.speed == (t == 1600 ? 4096 : 2048));
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(clips == 15 && lastPoint == 84 && s.swimmer.x / Body::unit == 3055);
    CHECK(s.room().goal && !s.room().goal->secret && !s.transfers && !s.sideExits);
    CHECK(s.coins == 7 && s.stomps == 7 && s.player.column() == 4584 && s.player.row() == 736);
    // Running off the moving surface into the poison resets the path
    // at the checkpoint and keeps only the first Star Coin.
    s.restart();
    for (unsigned t = 0; t < 707; ++t) {
        s.step(Controls::swampRide(t));
        s.dirty.clear();
    }
    CHECK(s.swimmer.occupied && s.atCheckpoint());
    for (unsigned i = 0; i < 200 && (!s.deaths || s.dying()); ++i) {
        s.step({1, true});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(!s.swimmer.started && !s.swimmer.boost && !s.swimmer.occupied);
    CHECK(s.player.column() == 1880 && s.player.row() == 688);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.swimmer.target && !s.starCoinMask);
    return room.address;
}

static void cloudSurfaces() {
    constexpr int u = Body::unit;
    // The collision line extends four pixels beyond the visible ends.
    // Check both truncated edge segments on the widest possible cloud.
    Course::CloudSpan at{32, 64, CloudPlatform::maxSpans};
    for (int x : {28, 96, 579}) {
        CloudPlatform cloud;
        Body before{x * u, 63 * u};
        Body p{x * u, 65 * u, 0, 2 * u};
        CHECK(cloud.advance(at, p, before, false));
        CHECK(p.grounded && p.y == 64 * u + 0x2a00);
        CHECK(std::ranges::max(cloud.draw) == 0xb00);
        CHECK(std::popcount(cloud.changed) == (x == 96 ? 4 : 3));
        p.vy = -u;
        for (unsigned i = 0; i < 64; ++i) {
            CHECK(!cloud.advance(at, p, before, false));
        }
        CHECK(!cloud.changed && !std::ranges::max(cloud.floor) && !std::ranges::max(cloud.draw));
        p = {x * u, 67 * u, 0, 4 * u};
        CHECK(cloud.advance(at, p, before, true));
        CHECK(p.y == 74 * u && std::ranges::max(cloud.draw) == 5 * u);
    }
    for (int x : {27, 580}) {
        CloudPlatform cloud;
        Body p{x * u, 65 * u, 0, 2 * u};
        CHECK(!cloud.advance(at, p, Body{x * u, 63 * u}, false) && !cloud.changed);
    }
}

static Address cloudClimbRoute(const Cartridge &cart) {
    Level level(cart, {4, 2, 1});
    auto &room = level.start();
    CHECK(room.seesawCourse() && room.swings.size() == 19 && room.koopas.size() == 11 && room.ring);
    CHECK(room.entranceZones.size() == 1 && room.entranceZones.front().climbing);
    CHECK(level.areas().size() == 2);
    auto &upper = *level.areas().back();
    CHECK(upper.cloudSteps() && upper.cloudSpans.size() == 5 && upper.passages.size() == 1);
    CHECK(upper.entranceZones.size() == 1 && !upper.entranceZones.front().climbing);
    CHECK(std::ranges::any_of(upper.cloudSpans, [](auto &at) { return at.x == 240 && at.spans == 34; }));
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned widths = 0;
    for (unsigned t = 1; t <= Controls::cloudClimbTicks; ++t) {
        s.step(Controls::cloudClimb(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::cloudClimbTicks));
        CHECK(s.atCheckpoint() == (t >= 757));
        CHECK(s.starCoinMask == (t < 695 ? 0u : t < 882 ? 1u : t < 2197 ? 3u : 7u));
        CHECK(s.room().cloudSteps() == (t >= 1604 && t < 2492));
        for (std::size_t i = 0; i < s.swings.size(); ++i) {
            if (s.swings[i].occupied) {
                widths |= 1u << room.swings[i].widthIndex();
            }
        }
        if (t == 1026) {
            CHECK(s.ring.active());
        } else if (t == 1476 || t == 1848) {
            CHECK(s.net.tip == (t == 1476 ? 608 : 304));
        } else if (t == 1560 || t == 2040) {
            CHECK(s.net.active && s.net.vine);
        } else if (t == 1604) {
            CHECK(s.net.entrance == 155 && s.sideExits == 1 && s.cloudPlatforms.size() == 5);
        } else if (t == 1827) {
            auto &cloud = s.cloudPlatforms.front();
            CHECK(s.onBoard() && std::ranges::max(cloud.floor) == 0x2a00 && std::ranges::max(cloud.draw) == 0xb00);
        } else if (t == 2041) {
            CHECK(std::ranges::none_of(s.cloudPlatforms, [](auto &cloud) { return cloud.changed; }));
        } else if (t == 2492) {
            CHECK(s.transfers == 1 && s.cloudPlatforms.empty() && !s.player.grounded);
            CHECK(s.player.column() == 3848 && s.player.row() == 528);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(widths == 15 && s.sideExits == 1 && s.transfers == 1 && room.goal && !room.goal->secret);
    CHECK(s.coins == 29 && !s.stomps && s.player.column() == 5096 && s.player.row() == 736);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && !s.net.active && !s.net.tip);
    CHECK(room.terrain.cells[38][220] == 0x56 && upper.terrain.cells[19][24] == 0x56);
    CHECK(!room.terrain.cells[36][220] && !upper.terrain.cells[17][24]);
    // Missing the next jump after the second Star Coin must restore
    // the first coin only, with the upper room's pipe and vine reset.
    for (unsigned t = 0; t < 892; ++t) {
        s.step(Controls::cloudClimb(t));
        s.dirty.clear();
    }
    CHECK(s.starCoinMask == 3);
    for (unsigned i = 0; i < 305 && (!s.deaths || s.dying()); ++i) {
        s.step({1, true});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.player.column() == 2008 && s.player.row() == 720);
    return room.address;
}

static Address eelCrossingRoute(const Cartridge &cart) {
    Level level(cart, {4, 3, 1});
    CHECK(level.areas().size() == 4);
    for (const auto &room : level.areas()) {
        CHECK(room->eelCourse());
        if (room->address.area == 1) {
            CHECK(!room->morays && room->currents.empty());
        } else if (room->scrollPath.empty()) {
            CHECK(room->morays && room->morays->eels.size() == 2 && room->starCoins.size() == 1);
            CHECK(room->currents.size() == 1 && room->currents[0].horizontal() && !room->currents[0].event);
        } else {
            CHECK(room->scrollPath.size() == 3 && room->retrySegment == 1);
            CHECK(room->morays && room->morays->eels.size() == 16 && room->fish.size() == 21);
            CHECK(std::ranges::count_if(room->morays->eels, &Course::MorayRoom::Eel::giant) == 5);
            CHECK(room->currents.size() == 6 && room->waterSwitch && room->waterSwitch->inverted);
            CHECK(
                std::ranges::all_of(room->currents, [&](auto &jet) { return jet.event == room->waterSwitch->event; }));
        }
    }
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned giants = 0;
    for (unsigned t = 1; t <= Controls::eelCrossingTicks; ++t) {
        s.step(Controls::eelCrossing(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::eelCrossingTicks));
        CHECK(s.atCheckpoint() == (t >= 3119));
        CHECK(s.starCoinMask == (t < 2133 ? 0u : t < 3733 ? 1u : t < 5717 ? 3u : 7u));
        CHECK(!s.pursuit.chasing);
        for (auto &e : s.morays) {
            if (e.clip == Stage::Moray::Chase) {
                auto &at = s.room().morays->eels[e.index];
                CHECK(e.left && at.giant && !e.cooldown);
                CHECK(e.x == (at.x + 256 - int(e.age)) * Body::unit && e.y == at.y * Body::unit);
                if (e.age == 1) {
                    ++giants;
                }
            }
        }
        if (t == 4724) {
            CHECK(s.currentPause == Stage::currentPauseTicks);
        } else if (t == 5190) {
            CHECK(s.currentPause == 74 && s.player.grounded);
        } else if (t == 5315) {
            CHECK(s.transfers == 2 && !s.currentPause && s.room().currents.size() == 1);
        } else if (t == 5943) {
            CHECK(s.transfers == 3 && !s.currentPause && s.camera().x == 2800 && s.camera().y == 320);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(giants == 5 && s.transfers == 4 && !s.sideExits && s.room().goal && !s.room().goal->secret);
    CHECK(s.goal.oneUp && s.extraLives == 1);
    CHECK(s.coins == 26 && s.stomps == 1 && s.player.column() == 680 && s.player.row() == 240);

    // Stop swimming after the bonus pipe. Only the first Star Coin
    // predates the checkpoint. Resume at path point one with live jets.
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && s.morays.empty());
    for (unsigned t = 0; t < 6500; ++t) {
        s.step(Controls::eelCrossing(t));
        s.dirty.clear();
    }
    CHECK(s.starCoinMask == 7 && !s.deaths);
    for (unsigned i = 0; i < 1450 && (!s.deaths || s.dying()); ++i) {
        s.step({});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.player.column() == 1608 && s.player.row() == 432 && !s.currentPause);
    CHECK(s.camera().x == 1600 && s.camera().y == 320);
    return level.start().address;
}

static Address bombBatteryRoute(const Cartridge &cart) {
    Level level(cart, {7, 5, 1});
    auto &main = level.start();
    CHECK(level.areas().size() == 4 && main.bombBattery() && main.batteries.size() == 16);
    CHECK(level.destination(3, 0) && level.destination(3, 0)->find(0)->shortPipe());
    CHECK(main.bobOmbs.size() == 15 && main.starCoins.size() == 2);
    auto &cells = main.terrain.cells;
    auto wall = cells[21][87], cap = cells[30][279];
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level, true);
    for (bool secret : {false, true}) {
        unsigned ticks = secret ? Controls::bombBatterySecretTicks : Controls::bombBatteryTicks;
        auto controls = secret ? Controls::bombBatterySecret : Controls::bombBattery;
        unsigned longestChain = 0;
        for (unsigned t = 1; t <= ticks; ++t) {
            s.step(controls(t - 1));
            longestChain = std::max(longestChain, s.stompChain());
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t == ticks));
            CHECK(s.atCheckpoint() == (t >= 976));
            CHECK(s.starCoinMask == (t < 702 ? 0u : t < 1762 ? 1u : 5u));
            // The cached list must agree with a full scan, including
            // on direction changes and when entering a room without cannons.
            size_t active = 0;
            for (size_t i = 0; i < s.batteries.size(); ++i) {
                if (s.batteries[i].timer >= 0) {
                    CHECK(active < s.activeBatteries.size() && s.activeBatteries[active] == i);
                    ++active;
                }
            }
            CHECK(active == s.activeBatteries.size());
            if (t == 600) {
                CHECK(std::ranges::any_of(s.bobOmbs,
                                          [](auto &b) { return b.phase == Stage::BobOmb::Held && b.fuse == 49; }));
            } else if (t == 651) {
                CHECK(cells[21][87] != wall);
            } else if (t == 1074 || t == 1090) {
                CHECK(!s.bullets.empty());
                auto &shot = s.bullets.back();
                CHECK(shot.x == (t == 1074 ? 2552 : 2600) * Body::unit && shot.y == 473 * Body::unit);
                CHECK(shot.direction == (t == 1074 ? -1 : 1));
            } else if (secret && t == 2126) {
                CHECK(std::ranges::any_of(s.bobOmbs,
                                          [](auto &b) { return b.phase == Stage::BobOmb::Flight; }));
            } else if (t == 2867) {
                CHECK(cells[30][279] == cap && cells[30][280] == cap);
            } else if (t == 2868) {
                CHECK(cells[30][279] != cap && cells[30][280] != cap);
            } else if (t == 3021) {
                CHECK(s.room().address.area == 2 && s.transfers == 1 && s.batteries.empty());
            } else if (t == 3329) {
                CHECK(s.room().address.area == 1 && s.room().viewId == 1 && s.transfers == 2);
            }
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
            s.dirty.clear();
        }
        CHECK(longestChain == 4);
        auto next = s.nextAddress();
        CHECK(next && next->world == 7 && next->course == (secret ? 8u : 6u));
        CHECK(s.room().goal && s.room().goal->secret == secret && !s.extraLives);
        CHECK(s.transfers == (secret ? 2u : 0u) && !s.sideExits);
        CHECK(s.goal.points == (secret ? 800u : 200u) && s.coins == (secret ? 38u : 23u));
        CHECK(s.totalStars() == 2 && s.rememberedStars() == (secret ? 5u : 0u));
        s.replay();
        CHECK(s.completedStars == 2 && s.rememberedStars() == 5 && s.totalStars() == 2);
        CHECK(s.starCoins.size() == 2 && s.starCoins[0].remembered && s.starCoins[1].remembered);
        CHECK(&s.room() == &main && !s.starCoinMask && !s.atCheckpoint());
        CHECK(cells[21][87] == wall && cells[30][279] == cap);
    }
    return main.address;
}

static Address thunderCastleRoute(const Cartridge &cart) {
    Level level(cart, {7, 11, 1});
    auto &hall = level.start();
    CHECK(level.areas().size() == 2 && hall.snakeHall() && hall.checkpoint);
    CHECK(hall.snake.length == 10 && hall.snake.second && hall.snake.second->length == 10);
    CHECK(hall.thwomps.size() == 2 && hall.sparks.size() == 2 && hall.spikeBalls.size() == 5 &&
          hall.burners.size() == 8);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    bool bolt = false;
    using Spiny = Thunder::Spiny;
    for (unsigned t = 1; t <= Controls::thunderCastleTicks; ++t) {
        s.step(Controls::thunderCastle(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::thunderCastleTicks));
        CHECK(s.atCheckpoint() == (t >= 2513));
        CHECK(s.starCoinMask == (t < 755 ? 0 : t < 4061 ? 1 : t < 6309 ? 3 : 7));
        auto &boss = s.thunder;
        CHECK(boss.spinies.size() == unsigned((t >= 7800 && t < 7867) || (t >= 7912 && t < 8424)));
        if (t == 755) {
            CHECK(s.snake.running && !s.secondSnake.running);
        } else if (t == 4061) {
            CHECK(s.secondSnake.running);
        } else if (t == 7027) {
            CHECK(s.room().thunderRoom() && boss.phase == Thunder::Intro);
        } else if (t == 7770) {
            // Run into the first throw. Its inherited velocity keeps
            // the egg over solid ground while the second is released.
            auto both = s;
            for (unsigned i = t; i < 7960; ++i) {
                both.step({i < 7800 ? 1 : i < 7830 ? -1 : 0, true});
            }
            auto &pair = both.thunder.spinies;
            CHECK(!both.dying() && pair.size() == 2);
            CHECK(pair[0].phase == Spiny::Walk && pair[0].body.vx == 0x800);
            CHECK(pair[1].phase == Spiny::Egg && pair[1].body.vy > 0);
        } else if (t == 7800 || t == 7912) {
            CHECK(boss.phase == Thunder::Throw && boss.pose() == 55 && !boss.holding());
            CHECK(boss.spinies.size() == 1 && boss.spinies[0].age == 0);
            auto &egg = boss.spinies[0].body;
            CHECK(egg.column() == (t == 7800 ? 586 : 724) && egg.row() == 59);
            CHECK(egg.vx == (t == 7800 ? -5248 : 784) && egg.vy == 2 * Body::unit);
        } else if (t == 7968) {
            CHECK(boss.spinies.front().body.vy == -4 * Body::unit);
        } else if (t == 8045) {
            CHECK(boss.spinies.front().phase == Spiny::Uncurl);
        } else if (t == 8058) {
            // Without steering after the stomp, the player lands on
            // the walking Spiny even while the boss is recovering.
            auto fall = s;
            for (unsigned i = t; i < 8095; ++i) {
                fall.step({0, true});
            }
            CHECK(fall.dying() && fall.deaths == 1 && fall.thunder.phase == Thunder::Recover);
        } else if (t == 8066) {
            CHECK(boss.spinies.front().phase == Spiny::Walk && boss.spinies.front().body.vx == -0x800);
        } else if (t == 8745) {
            CHECK(boss.phase == Thunder::Key);
        }
        CHECK(boss.holding() == ((t >= 7745 && t < 7800) || (t >= 7857 && t < 7912)));
        bolt |= boss.phase == Thunder::Charge && boss.lightning();
        CHECK(boss.damage == 50u * (unsigned(t >= 7617) + unsigned(t >= 8058) + unsigned(t >= 8569)));
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(bolt && s.thunder.phase == Thunder::Victory && s.doors == 1 && !s.transfers && !s.sideExits);
    CHECK(s.player.column() == 1173 && s.player.row() == 224 && s.goal.timeBonus == 16250);
    CHECK(s.coins == 11 && !s.extraLives && s.stomps == 3);
    s.restart();
    CHECK(s.thunder.phase == Thunder::Absent && !s.thunder.damage && s.thunder.spinies.empty() && !s.snake.running &&
          !s.secondSnake.running);
    // Jump ahead of the chain at the first Star Coin. Landing on
    // the spikes below must hurt even when the chain is moving.
    for (unsigned i = 0; i < 726; ++i) {
        s.step(Controls::thunderCastle(i));
    }
    for (unsigned i = 726; i < 799; ++i) {
        int dir = i < 744 || (i >= 786 && i < 794) ? 0 : i >= 762 && i < 770 ? -1 : 1;
        bool jump = i < 744 || (i >= 750 && i < 756) || (i >= 786 && i < 794);
        s.step({dir, true, jump, 0});
    }
    CHECK(s.dying() && s.deaths == 1 && s.starCoinMask == 1);
    return hall.address;
}

static Address swingCastleRoute(const Cartridge &cart) {
    Level level(cart, {4, 10, 1});
    auto &hall = level.start();
    CHECK(level.areas().size() == 2 && hall.swingHall());
    CHECK(hall.decks.size() == 8 && hall.thwomps.size() == 8 && hall.checkpoint);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    auto bricks = [&](unsigned id) {
        for (int y = 11; y < 14; ++y) {
            for (int x = 147; x < 151; ++x) {
                CHECK(s.room().terrain.cells[y][x] == id);
            }
        }
    };
    bricks(0x1b);
    bool carried = false;
    for (unsigned t = 1; t <= Controls::swingCastleTicks; ++t) {
        s.step(Controls::swingCastle(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::swingCastleTicks));
        CHECK(s.atCheckpoint() == (t >= 1359));
        auto &boss = s.kuribo;
        if (t == 1359) {
            bricks(0);
        } else if (t == 3582) {
            CHECK(s.room().kuriboRoom() && boss.phase == Kuribo::Walk && boss.body.column() == 552);
            CHECK(s.heightMushrooms.size() == 2 && !boss.switchTicks);
        } else if (t == 3641) {
            CHECK(boss.switchTicks == 540);
        } else if (t == 3730) {
            CHECK(s.player.grounded && s.player.y == s.heightMushrooms.front().top);
        } else if (t == 3805) {
            // An ordinary jump rebounds without consuming a hit.
            CHECK(s.player.vy == -0x6000 && boss.squash == 32 && !boss.damage);
        }
        if (boss.phase == Kuribo::Carry && boss.frame) {
            carried = true;
            CHECK(s.player.y == boss.body.y + s.room().kuriboArena->carry[boss.pose()].y);
        }
        CHECK(boss.damage == 90u * (unsigned(t >= 3854) + unsigned(t >= 3948) + unsigned(t >= 4149)));
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(carried && s.kuribo.phase == Kuribo::Victory && s.doors == 1 && !s.transfers && !s.sideExits);
    CHECK(s.player.column() == 900 && s.player.row() == 448 && s.goal.timeBonus == 21300);
    CHECK(s.coins == 9 && !s.starCoinMask && !s.extraLives && s.stomps == 4);
    s.restart();
    CHECK(s.kuribo.phase == Kuribo::Absent && !s.kuribo.damage && s.thwomps.size() == 8);
    bricks(0x1b);
    return hall.address;
}

static Address frameTowerRoute(const Cartridge &cart) {
    Level level(cart, {4, 9, 1});
    auto &hall = level.start();
    CHECK(level.areas().size() == 3 && hall.stones.size() == 12 && hall.viewId == 1);
    Resources gpu;
    Models models(cart, gpu, level);
    CHECK(gpu.stoneBytes() == (StoneTextures::faces + 1) * sizeof(StoneTextures::Tile));
    Stage s(level);
    for (unsigned t = 1; t <= Controls::frameTowerTicks; ++t) {
        s.step(Controls::frameTower(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::frameTowerTicks));
        CHECK(s.starCoinMask == unsigned(t >= 1236));
        CHECK(s.atCheckpoint() == (t >= 1850));
        CHECK(s.net.behind == (t >= 716 && t < 1638));
        CHECK(s.net.turning == (t >= 694 && t < 716 ? 8u : t >= 1616 && t < 1638 ? 32u : 0u));
        if (t == 566) {
            auto &shaft = s.room();
            CHECK(shaft.frameTower() && !shaft.viewId && shaft.stones.size() == 11);
            CHECK(shaft.netPanels.size() == 11 && shaft.sparks.size() == 5 && shaft.ring);
            CHECK(shaft.placedCoins.size() == 67 && shaft.starCoins.size() == 3 && shaft.checkpoint);
            CHECK(std::count_if(shaft.placedCoins.begin(), shaft.placedCoins.end(), [](auto c) { return c.behind; }) ==
                  27);
            for (int row = 0; row < 256; ++row) {
                auto coins = shaft.coinsInRows(row, row);
                CHECK(std::all_of(coins.begin(), coins.end(), [row](auto c) { return c.row == row; }));
                CHECK(std::count_if(shaft.placedCoins.begin(), shaft.placedCoins.end(),
                                    [row](auto c) { return c.row == row; }) == int(coins.size()));
            }
        } else if (t == 694) {
            CHECK(s.net.step == 0x600);
            auto reverse = s;
            reverse.net.step = -s.net.step;
            for (unsigned step = 1; step <= 22; ++step) {
                reverse.step({});
                CHECK(reverse.player.y == s.player.y && reverse.net.behind == (step == 22));
                CHECK(reverse.net.angle == (step == 22 ? 0u : 0x10000 - step * 0x600));
            }
            CHECK(reverse.net.flipped == 8 && reverse.player.column() == 603);
        } else if (t == 716) {
            CHECK(s.net.active && s.player.column() == 603 && s.net.flipped == 8);
        } else if (t == 1638) {
            CHECK(s.net.active && s.net.flipped == 40 && s.placedCoinMask.count() == 4);
        } else if (t == 2603) {
            CHECK(s.room().frameArena() && s.door.exitWait == 77 && !s.boss.masked);
        }
        if (t >= 2603) {
            unsigned hits = unsigned(t >= 2861) + unsigned(t >= 3067) + unsigned(t >= 3259);
            CHECK(s.boss.damage == 0x30 * hits && s.stomps == hits + 1);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.boss.phase == TowerBoss::Gone && s.doors == 2 && !s.transfers && !s.sideExits);
    CHECK(s.player.column() == 445 && s.player.row() == 432 && s.goal.timeBonus == 21950);
    CHECK(s.coins == 9 && s.placedCoinMask.count() == 9 && !s.extraLives);
    s.restart();
    CHECK(s.placedCoinMask.none() && !s.net.flipped && !s.net.behind);
    return hall.address;
}

static Address turntableHouseRoute(const Cartridge &cart) {
    Level level(cart, {4, 8, 1});
    auto &hall = level.start();
    CHECK(level.areas().size() == 5 && hall.passages.size() == 3);
    CHECK(hall.turntables.size() == 4 && hall.balloons.size() == 3 && hall.balloonHeights.size() == 100);
    CHECK(hall.redTiles.size() == 10 && hall.blueTiles.size() == 38);
    auto mouth = hall.find(1), exit = hall.find(2);
    CHECK(mouth && exit && mouth->pathSteps == 2 && mouth->pipe() == Pipe::Right && mouth->targetId == 2);
    CHECK(exit->pipe() == Pipe::Up && !exit->targetArea);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned t = 1; t <= Controls::turntableHouseTicks; ++t) {
        s.step(Controls::turntableHouse(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::turntableHouseTicks));
        CHECK(s.starCoinMask == (t >= 2877 ? 2u : 0u));
        CHECK(s.blueActive == (t >= 1481 && t < 2160));
        CHECK(s.transfers == unsigned(t >= 1734) + unsigned(t >= 3667));
        if (t == 402 || t == 611 || t == 943) {
            CHECK(s.ridingTable == (t == 402 ? 1u : t == 611 ? 3u : 2u));
        } else if (t == 440) {
            CHECK(s.player.grounded && s.player.column() == 1144 && s.ridingTable == 1);
        } else if (t == 472) {
            CHECK(!s.ridingTable && s.player.column() == 1215 && s.player.grounded);
        } else if (t == 1200) {
            CHECK(s.balloons[0].scale == 0xc00 && s.balloons[0].body.column() < 2100);
            CHECK(s.balloons[1].scale == 0x3000);
        } else if (t == 1780) {
            CHECK(s.player.column() == 1872 && s.player.row() == 528 && !s.insidePipe());
        } else if (t == 2163 || t == 2621 || t == 3220) {
            CHECK(s.redTicks == 540);
            for (auto tile : s.room().redTiles) {
                CHECK(s.room().terrain.cells[tile.row][tile.column] == Course::redPanel);
            }
        } else if (t == 2446) {
            CHECK(s.room().address.area == 2 && s.room().viewId == 3 && !s.redTicks && s.turntables.empty());
            CHECK(s.balloons.size() == 2 && s.room().redTiles.size() == 14);
            for (auto tile : hall.redTiles) {
                CHECK(hall.terrain.cells[tile.row][tile.column] == tile.outline);
            }
        } else if (t == 3161 || t == 3978) {
            CHECK(!s.redTicks);
            for (auto tile : s.room().redTiles) {
                CHECK(s.room().terrain.cells[tile.row][tile.column] == tile.outline);
            }
        } else if (t == 3713) {
            CHECK(s.player.column() == 368 && s.player.row() == 368 && s.redTicks == 265);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(!s.room().goal->secret && s.room().address.area == 3 && s.room().viewId == 0);
    CHECK(s.doors == 2 && s.coins == 15 && !s.atCheckpoint() && !s.stomps);
    CHECK(s.player.column() == 1576 && s.player.row() == 224 && s.goal.points == 100 && s.goal.timeBonus == 15300);
    s.restart();
    CHECK(!s.ridingTable && !s.redTicks && !s.blueActive && !s.starCoinMask);
    CHECK(s.turntables.size() == 4 && !s.turntables[0].phase && s.balloons[0].scale == 0x3000);
    return hall.address;
}

// Compare the four-sample instance and the swept collision surface with
// ov091's full 33-point, edge-tapered array over a complete wave period.
static void waveFloorChecks() {
    constexpr int unit = Body::unit;
    WaveFloor wave;
    for (unsigned t = 0; t < 128; ++t) {
        CHECK(wave.phase == t);
        std::array<int, 33> line{};
        for (unsigned i = 1; i <= 32; ++i) {
            line[i] = 32 * unit + 16 * fixedTurn(t * 0x200 + (i - 1) * 0x2000)[1];
        }
        line[0] = line[32] = 48 * unit;
        for (int i = 0; i < 4; ++i) {
            for (int j : {1 + i, 31 - i}) {
                line[j] = 48 * unit + ((line[j] - 48 * unit) * i / 4);
            }
        }
        auto samples = wave.samples();
        for (int i = 0; i <= 32; ++i) {
            CHECK(wave.height(i) == line[i]);
            CHECK(wave.heightAt(i * 8 * unit) == line[i]);
            int k = (i + 7) & 7, weight = std::clamp(std::min(i, 32 - i) - 1, 0, 4);
            int value = samples[k & 3] * (k < 4 ? 1 : -1);
            CHECK((48 - 4 * weight) * unit + 4 * weight * value == line[i]);
            if (i) {
                CHECK(wave.heightAt((8 * i - 4) * unit) == (line[i - 1] + line[i]) / 2);
            }
        }
        wave.advance();
    }
    CHECK(wave.phase == 0);
}

static Address fingerHouseRoute(const Cartridge &cart) {
    Level level(cart, {7, 9, 1});
    auto &hub = level.start();
    CHECK(level.areas().size() == 9 && hub.passages.size() == 5 && hub.doorBackgrounds.size() == 5);
    CHECK(hub.terrain.cells[28][63] == 0x164 && hub.terrain.cells[30][63] == 0x174);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (bool secret : {false, true}) {
        s.restart();
        unsigned ticks = secret ? Controls::fingerSecretTicks : Controls::fingerHouseTicks;
        bool climbed = false;
        for (unsigned t = 1; t <= ticks; ++t) {
            s.step(secret ? Controls::fingerSecret(t - 1) : Controls::fingerHouse(t - 1));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t == ticks));
            CHECK(s.starCoinMask == (!secret && t >= 2091 ? 4u : 0u));
            CHECK(s.blueActive == (t >= 1493 && t < (secret ? 2168u : 2033u)));
            climbed |= s.net.active;
            if (t == 182 || t == 183) {
                CHECK(s.timedDoors == (t == 183));
                CHECK(hub.terrain.cells[28][63] == (t == 183 ? 0x3a : 0x164));
            } else if (t == 269) {
                CHECK(s.sandButtons.front().remaining == 540);
            } else if (t == 455) {
                CHECK(s.room().viewId == 2 && s.fingerAngles.size() == 14 && s.lifts.size() == 2);
                CHECK(hub.terrain.cells[28][63] == 0x164 && hub.terrain.cells[30][63] == 0x174);
            } else if (t == 536 || t == 537) {
                CHECK(s.sandButtons.front().revealed == (t == 537));
                CHECK((s.hiddenBlock().phase == Snowfield::FlyingCoin::Used) == (t == 537));
                CHECK(!s.lifts.front().active);
            } else if (t == 1050) {
                CHECK(s.lifts.front().active && s.sandButtons.front().remaining);
            } else if (t == 1493) {
                CHECK(s.room().address.area == 2 && s.room().boos.size() == 2 && s.room().hasVine());
                CHECK(s.room().terrain.cells[23][20] == 0x56 && s.room().terrain.cells[23][19] == 0x50);
            } else if (secret && t == 1932) {
                CHECK(s.net.vineX == 328 && s.room().terrain.cells[23][20] == 0x18);
            } else if (secret && t == 2168) {
                auto hall = level.destination(2, 0, true);
                CHECK(hall && hall->terrain.cells[23][19] == 0x22);
            }
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
            s.dirty.clear();
        }
        CHECK(climbed == secret && s.doors == 3 && !s.transfers && !s.stomps && !s.atCheckpoint());
        auto next = s.nextAddress();
        CHECK(next && next->world == 7 && next->course == (secret ? 10u : 2u));
        CHECK(s.room().goal->secret == secret && s.coins == (secret ? 1u : 8u));
        CHECK(s.player.column() == (secret ? 1992 : 728) && s.player.row() == 224);
        CHECK(s.goal.timeBonus == (secret ? 18050u : 17550u));
    }
    // Enter the upper door from the hub without setting the player's position.
    // The floor and its switch are local to the room, the Star Coin persists.
    s.restart();
    for (unsigned t = 0; t < fingerDipTicks; ++t) {
        s.step(fingerDip(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == fingerDipTicks));
        CHECK(s.starCoinMask == (t < 800 ? 0u : t < 3682 ? 2u : 6u));
        auto actors = models.draw(s, s.camera());
        for (const auto &actor : actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (t == 485) {
            CHECK(s.room().viewId == 1 && s.dipFloor.size() == 14 && s.room().dippingSurface->depth == 144);
            CHECK(s.player.row() == 896 && s.player.grounded);
            CHECK(!actors.empty() && actors.back().translucent && !actors.back().curved && actors.back().anchor[2] == 224);
        } else if (t == 623 || t == 624 || t == 653 || t == 654) {
            int depth = t == 623 ? 0 : t == 624 ? 0x2000 : t == 653 ? 0x20000 : 0x1fe00;
            CHECK(s.player.grounded && s.player.y == 896 * Body::unit + depth);
            CHECK(s.dipFloor[0].depth == depth && s.dipFloor[1].depth == depth && !s.dipFloor[2].depth);
            if (depth) {
                CHECK(s.dipFloor[1].hold == (t == 654 ? 95 : 96));
                CHECK(std::ranges::count_if(actors, [](auto &a) { return a.curved && a.translucent; }) == 3);
                CHECK(actors.back().translucent && actors.back().anchor[2] == 184);
            }
        } else if (t == 970) {
            CHECK(s.player.row() == 896 && std::ranges::all_of(s.dipFloor, [](auto &v) { return !v.depth; }));
        } else if (t == 1350 || t == 1351) {
            CHECK(s.sandButtons.front().remaining == 1890 - t && s.timedDoors == (t == 1351));
        } else if (t == 1747) {
            CHECK(&s.room() == &hub && s.dipFloor.empty() && !s.dip.target && s.doors == 2);
        }
        s.dirty.clear();
    }
    CHECK(s.doors == 5 && s.coins == 14 && !s.alternateExit() && s.goal.timeBonus == 16150);

    // A fifth pound can carry the surface below the solid tiles. Keep the
    // player on the tiles until the rising floor picks them up again.
    s.restart();
    for (unsigned t = 0; t < 585; ++t) {
        s.step(fingerDip(t));
    }
    for (unsigned t = 0; t < 375; ++t) {
        bool jump = t % 75 < 10;
        s.step({0, true, jump, jump ? 0 : 1});
        CHECK(s.player.y <= 1008 * Body::unit && !s.dying());
    }
    CHECK(s.dipFloor[1].depth > 112 * Body::unit && s.player.row() == 1008);
    for (unsigned t = 0; t < 180; ++t) {
        s.step({});
    }
    CHECK(s.player.row() == 896 && !s.dying());

    // Visit all five hall doors from the normal course entry. Check both
    // the simulated contacts and the four samples sent to the vertex shader.
    s.restart();
    std::bitset<128> phases;
    bool rodeWave = false;
    for (unsigned t = 0; t < fingerStarsTicks; ++t) {
        s.step(fingerStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == fingerStarsTicks));
        CHECK(s.starCoinMask == (t < 800 ? 0u : t < 2140 ? 2u : t < 6084 ? 3u : 7u));
        auto actors = models.draw(s, s.camera());
        for (const auto &actor : actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (auto floor = s.room().waveFloor) {
            CHECK(floor->x == 2144 && floor->y == 256 && s.pumpkins.size() == 3);
            phases.set(s.waveFloor.phase);
            for (const auto &p : s.pumpkins) {
                CHECK(!p.active() || p.body.row() <= 240);
            }
            int offset = s.player.x - floor->x * Body::unit;
            if (s.player.grounded && offset > 16 * Body::unit && offset < 240 * Body::unit) {
                CHECK(s.player.y == floor->y * Body::unit - s.waveFloor.heightAt(offset));
                rodeWave = true;
            }
            if (s.camera().wipePhase() == g3::Camera::blackPhase) {
                CHECK(actors.empty());
            } else {
                CHECK(!actors.empty());
                auto &draw = actors.back();
                auto samples = s.waveFloor.samples();
                CHECK(draw.count == 192 && draw.curved && draw.translucent);
                CHECK(draw.turn[0] == samples[0] && draw.turn[1] == samples[1]);
                CHECK(draw.scaleY == samples[2] && draw.paletteShift == unsigned(samples[3] + Body::unit));
            }
        } else if (t == 2820) {
            CHECK(s.room().viewId == 3 && s.fingerAngles.size() == 8 && s.sandButtons.empty());
            CHECK(s.room().fingerTarget && s.room().fingerTarget->power);
        } else if (t == 3900) {
            CHECK(s.room().viewId == 4 && s.timedDoors && s.coins == 14);
        }
        s.dirty.clear();
    }
    CHECK(phases.all() && rodeWave && !s.alternateExit());
    CHECK(s.doors == 11 && s.coins == 22 && s.goal.timeBonus == 14700);

    // Take the lower return door instead of starting the lifts.
    s.restart();
    for (unsigned t = 0; t < 455; ++t) {
        s.step(Controls::fingerHouse(t));
    }
    s.player = {448 * Body::unit, 496 * Body::unit, 0, 2 * Body::unit, true};
    for (unsigned t = 0; t < 300 && s.doors < 2; ++t) {
        s.step({0, true, false, -1});
    }
    CHECK(&s.room() == &hub && s.timedDoors && hub.terrain.cells[28][63] == 0x3a);
    s.restart();
    CHECK(!s.timedDoors && !s.doors && hub.terrain.cells[28][63] == 0x164);
    return hub.address;
}

static Address skyPipesRoute(const Cartridge &cart) {
    Level level(cart, {7, 8, 1});
    CHECK(level.areas().size() == 3);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned frozen = 0;
    for (unsigned t = 1; t <= Controls::skyPipesTicks; ++t) {
        s.step(Controls::skyPipes(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::skyPipesTicks));
        CHECK(s.atCheckpoint() == (t >= 1736));
        CHECK(s.starCoinMask == (t < 906 ? 0u : t < 2226 ? 1u : 3u));
        CHECK((s.room().address.area == 2) == (t >= 195 && t < 4328));
        if (t == 300) {
            auto &room = s.room();
            CHECK(room.pipePoints.size() == 49 && room.passages.size() == 34 && room.pipePlants.size() == 8);
            CHECK(room.find(30)->targetId == 31 && !room.find(31)->targetArea);
            CHECK(room.find(25)->targetId == 26 && room.find(25)->pathSteps == 1);
            CHECK(room.find(26)->targetId == 25 && room.find(26)->pathSteps == -1);
            CHECK(!room.find(39)->targetArea);
        } else if (t == 811) {
            frozen = s.ticks;
        }
        if (t >= 811 && t <= 876) {
            CHECK(s.ticks == frozen && s.insidePipe() == (t < 844));
            CHECK(s.room().terrain.cells[105][24] == 0x18 && s.coins == 2);
            if (t < 844) {
                CHECK(s.player.column() == 432 + 2 * int(t - 811) && s.player.row() == 1680);
            }
        }
        // The two bends in the Star Coin pipe are crossed in reverse
        // order coming back. Each bend takes one extra tick to snap.
        if (t == 2010 || t == 2059 || t == 2366 || t == 2415) {
            CHECK(s.insidePipe() && s.player.row() == 864);
            CHECK(s.player.column() == (t == 2010 || t == 2415 ? 576 : 672));
            CHECK(s.camera().y == 784 && s.coins == 18);
        } else if (t == 4216) {
            CHECK(s.growingBlocks.size() == 1 && s.growingBlocks.front().level == 3);
            CHECK(s.pipe() == Pipe::Left && s.player.row() == 432);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 10 && s.room().viewId == 1 && !s.stomps && s.coins == 21);
    CHECK(s.player.column() == 1048 && s.player.row() == 240 && s.goal.timeBonus == 21800);

    // A retry after the second Star Coin restores just the first.
    s.restart();
    for (unsigned t = 0; t < 2558; ++t) {
        s.step(Controls::skyPipes(t));
    }
    CHECK(s.starCoinMask == 3 && s.atCheckpoint());
    s.player.y = (s.room().top + s.room().height + 100) * Body::unit;
    for (unsigned t = 0; t < 180 && (!s.deaths || s.dying()); ++t) {
        s.step({});
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && s.starCoinMask == 1 && !s.insidePipe());
    CHECK(s.player.column() == 424 && s.player.row() == 1104);

    // Path 12 uses the endpoint direction even though the record for
    // entrance 23 describes a left-facing opening.
    s.player = {496 * Body::unit, 496 * Body::unit, 0, 2 * Body::unit, true};
    s.step({0, true, false, 1});
    CHECK(s.pipe() == Pipe::Up);
    for (unsigned t = 0; t < 160 && s.pipe() == Pipe::Up; ++t) {
        s.step({});
    }
    CHECK(s.pipe() == Pipe::Right && s.player.column() == 528 && s.player.row() == 608);
    return level.start().address;
}

static Address waveRideRoute(const Cartridge &cart) {
    Level level(cart, {7, 3, 1});
    CHECK(level.areas().size() == 3 && level.start().wigglers.size() == 2);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    for (unsigned t = 1; t <= Controls::waveRideTicks; ++t) {
        s.step(Controls::waveRide(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::waveRideTicks));
        CHECK(!s.atCheckpoint() && s.starCoinMask == (t < 2831 ? 0u : t < 5138 ? 1u : 3u));
        CHECK(!s.room().wavePath.empty() == (t >= 278 && t < 5895));
        auto &w = s.pathWiggler;
        if (t == 278) {
            auto &room = s.room();
            CHECK(room.wavePath.size() == 16 && room.ring && room.ceilingPipes.size() == 2);
            CHECK(room.walkers.size() == 5 && room.koopas.size() == 9 && room.brothers.size() == 2);
            CHECK(s.camera().x == 32 && !w.age);
        } else if (t == 492 || t == 493) {
            CHECK(s.player.grounded == (t == 493));
        } else if (t >= 1436 && t <= 1445) {
            // The eight-tick path pause stops translation while the wave continues.
            CHECK(s.player.grounded && w.point == 4);
            CHECK((w.shift == 0) == (t > 1436 && t < 1445));
            CHECK(s.player.column() == (t == 1445 ? 1005 : 1004));
        } else if (t == 2228) {
            CHECK(s.enemies.size() == 1 && s.enemies.front().emerging == 32);
            CHECK(s.enemies.front().column() == 1920 && s.enemies.front().row() == 304);
        } else if (t == 2300) {
            CHECK(!s.enemies.empty() && s.enemies.front().grounded && s.enemies.front().row() == 422);
        } else if (t == 4100) {
            CHECK(s.enemies.size() == 3 && s.stomps == 5 && s.camera().x == 3599);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 2 && s.room().viewId == 1 && s.stomps == 12 && s.coins == 10);
    CHECK(s.player.column() == 1256 && s.player.row() == 240 && s.goal.timeBonus == 8600);

    // Staying still lets a Goomba catch the rider. There is no checkpoint.
    s.restart();
    for (unsigned t = 0; t < 2500; ++t) {
        s.step(t < 2296 ? Controls::waveRide(t) : Controls{0, true});
        if (t == 2363) {
            CHECK(s.dying());
        }
    }
    CHECK(s.deaths == 1 && !s.dying() && s.player.column() == 40 && s.player.row() == 224);
    CHECK(&s.room() == &level.start() && !s.pathWiggler.age && s.enemies.empty());
    return level.start().address;
}

static Address steerRoute(const Cartridge &cart) {
    Level level(cart, {7, 2, 1});
    CHECK(level.areas().size() == 3);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    constexpr int u = Body::unit;
    for (unsigned t = 1; t <= Controls::steerTicks; ++t) {
        s.step(Controls::steer(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::steerTicks));
        CHECK(s.atCheckpoint() == (t >= 5325));
        CHECK(s.starCoinMask == (t < 8802 ? 0u : 4u));
        CHECK(s.room().shiftingShaft() == (t >= 411 && t < 9449));
        if (t == 739 || t == 740) {
            auto &lift = s.shiftingLift;
            CHECK(lift.started == (t == 740) && lift.x == 56 * u && lift.y == 3048 * u);
            CHECK(s.room().cameraFence && s.koopas.size() == 9);
        } else if (t == 9290) {
            auto &lift = s.shiftingLift;
            CHECK(lift.stopped && !lift.angle && lift.y == 912 * u);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 2 && s.room().viewId == 1);
    CHECK(s.stomps == 5 && s.coins == 9 && s.goal.timeBonus == 9600);
    CHECK(s.player.column() == 1256 && s.player.row() == 496);

    // Walk off after the checkpoint. The camera stops following the fall.
    s.restart();
    for (unsigned t = 0; t < 5400; ++t) {
        s.step(Controls::steer(t));
    }
    for (int t = 5400; t < 5531; ++t) {
        s.step(Controls{t < 5520 ? -1 : 0, true});
        CHECK(s.deaths == unsigned(t == 5530));
    }
    CHECK(s.atCheckpoint() && !s.dying() && s.room().shiftingShaft());
    CHECK(s.player.column() == 40 && s.player.row() == 1952);
    auto &lift = s.shiftingLift;
    CHECK(!lift.started && lift.x == 120 * u && lift.y == 1976 * u);
    for (int t = 5531; t < 5600; ++t) {
        s.step(Controls{t < 5570 ? 1 : 0, true});
    }
    CHECK(s.player.grounded && lift.started && lift.y < 1976 * u && s.deaths == 1);
    return level.start().address;
}

static Address cloudRailsRoute(const Cartridge &cart) {
    Level level(cart, {7, 1, 1});
    auto &room = level.start();
    CHECK(room.railClouds() && level.areas().size() == 4 && room.liftTracks.size() == 6);
    unsigned count = 0;
    for (auto &view : level.areas()) {
        count += view->liftTracks.size();
        CHECK(view->lifts.size() == view->liftTracks.size());
        for (auto &rail : view->liftTracks) {
            CHECK(unsigned(rail.start) < rail.path.size());
            auto at = rail.path[rail.start];
            // The circular rail starts between tile junctions.
            int tolerance = rail.loop ? 8 * Body::unit : 0;
            CHECK(std::abs(at.x - rail.origin.x * Body::unit) <= tolerance);
            CHECK(std::abs(at.y - rail.origin.y * Body::unit) <= tolerance);
        }
        if (view->viewId == 3) {
            CHECK(view->swings.size() == 4 && view->cloudSpans.size() == 5);
            for (auto &swing : view->swings) {
                CHECK(!swing.path.empty());
            }
        } else if (view->viewId == 1) {
            CHECK(view->ring && view->checkpoint && view->liftTracks.size() == 8);
        }
    }
    CHECK(count == 15);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    for (bool bonus : {false, true}) {
        s.restart();
        unsigned ticks = bonus ? Controls::cloudRailsBonusTicks : Controls::cloudRailsTicks;
        auto input = bonus ? Controls::cloudRailsBonus : Controls::cloudRails;
        for (unsigned t = 1; t <= ticks; ++t) {
            s.step(input(t - 1));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t == ticks));
            CHECK(s.atCheckpoint() == (!bonus && t >= 3014));
            unsigned stars = t < 1562 ? 0 : bonus ? (t < 3137 ? 1 : 3) : (t < 3772 ? 1 : 5);
            CHECK(s.starCoinMask == stars);
            if (t == 172 || t == 173) {
                CHECK(s.lifts[0].started == (t == 173));
                CHECK(s.lifts[0].offset == room.liftTracks[0].start);
            } else if (t == 1405 || t == 2460) {
                // The player stays on deck during both free flights.
                auto &lift = s.lifts[t == 1405 ? 1 : 5];
                CHECK(lift.started && s.player.grounded && s.player.y == lift.top());
                CHECK(s.player.row() == (t == 1405 ? 691 : 466));
            } else if (t == 1792 || t == 1793) {
                auto &lift = s.lifts[3];
                CHECK(lift.track->loop && !lift.track->waitForRider && lift.started);
                CHECK(lift.offset == (t == 1792 ? 0 : int(lift.track->path.size()) - 2));
            } else if (bonus && t == 3050) {
                CHECK(s.room().viewId == 3 && s.pendulum.grip);
            }
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
            s.dirty.clear();
        }
        CHECK(s.room().viewId == 2 && s.transfers == (bonus ? 3u : 2u));
        CHECK(s.coins == (bonus ? 10u : 8u) && s.stomps == 1 && s.goal.points == 400);
        CHECK(s.goal.timeBonus == (bonus ? 14900u : 14250u));
    }
    // Miss the jump from the upper rail. The checkpoint restores the
    // pipe entrance and keeps only the first Star Coin.
    s.restart();
    for (unsigned t = 0; t < 4200; ++t) {
        s.step(t < 3879 ? Controls::cloudRails(t) : t < 3975 ? Controls{1, true} : Controls{});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.room().viewId == 1 && s.player.column() == 64 && s.player.row() == 1168);
    return room.address;
}

static Address skyRailsRoute(const Cartridge &cart) {
    Level level(cart, {7, 7, 1});
    auto &room = level.start();
    CHECK(room.switchbackCourse() && room.scrollPath.size() == 10 && room.retrySegment == 4);
    CHECK(room.wheelTracks.size() == 2 && room.lifts.size() == 6 && room.cloudSpans.size() == 1);
    CHECK(room.koopas.size() == 13 && room.starCoins.size() == 3 && !room.forwardLifts());
    auto verify = [](const Course::TileTrack &rail) {
        CHECK(!rail.loop && unsigned(rail.start) < rail.path.size());
        auto at = rail.path[rail.start];
        CHECK(at.x == rail.origin.x * Body::unit && at.y == rail.origin.y * Body::unit);
        for (size_t i = 1; i < rail.path.size(); ++i) {
            auto a = rail.path[i - 1], b = rail.path[i];
            CHECK(std::abs(a.x - b.x) <= Body::unit && std::abs(a.y - b.y) <= Body::unit);
        }
    };
    CHECK(room.liftTracks.size() == 1);
    verify(room.liftTracks.front());
    for (auto &rail : room.wheelTracks) {
        verify(rail);
    }
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    for (unsigned t = 1; t <= Controls::skyRailsTicks; ++t) {
        s.step(Controls::skyRails(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::skyRailsTicks));
        CHECK(s.atCheckpoint() == (t >= 4260));
        CHECK(s.starCoinMask == (t < 1092 ? 0u : t < 4044 ? 1u : t < 4437 ? 3u : 7u));
        auto camera = s.camera();
        if (t == 1092) {
            CHECK(s.wheels[0].rider == 1 && s.player.grounded);
        } else if (t == 3331) {
            CHECK(camera.x == 1192 && camera.y == 591);
            CHECK(std::ranges::any_of(s.lifts, [&](const auto &lift) {
                return lift.track && lift.started && lift.offset == 1258 && lift.top() == s.player.y;
            }));
        } else if (t == 4129) {
            CHECK(camera.x == 879 && camera.y == 499);
        } else if (t == 5772) {
            CHECK(std::ranges::none_of(s.lifts, [](const auto &lift) { return lift.track && lift.active; }));
        } else if (t == 7572) {
            CHECK(s.wheels[1].rider == 1 && s.wheels[1].rise < -160 * Body::unit);
        }
        for (const auto &actor : models.draw(s, camera)) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.coins == 28 && s.stomps == 3 && s.goal.points == 400 && s.goal.timeBonus == 11000);
    // Stop after the checkpoint. The climbing camera leaves the player
    // behind. The remembered marker starts at point four (zero-based).
    s.restart();
    for (unsigned t = 0; t < 5328; ++t) {
        s.step(t < 4380 ? Controls::skyRails(t) : Controls{});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && s.starCoinMask == 3);
    CHECK(s.player.column() == 984 && s.player.row() == 624);
    CHECK(s.camera().x == 880 && s.camera().y == 512);
    return room.address;
}

static Address stoneTowerRoute(const Cartridge &cart) {
    Level level(cart, {7, 10, 1});
    CHECK(level.start().stoneTower() && level.areas().size() == 5);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    CHECK(gpu.stoneBytes() == sizeof(StoneTextures));
    constexpr unsigned walls[] = {5, 33, 0, 37, 4};
    for (unsigned t = 1; t <= Controls::stoneTowerTicks; ++t) {
        s.step(Controls::stoneTower(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::stoneTowerTicks));
        unsigned room = t < 445 ? 0 : t < 2879 ? 1 : t < 3133 ? 2 : t < 5370 ? 3 : 4;
        CHECK(s.room().address.area == (room == 4 ? 2u : 1u));
        CHECK(s.room().viewId == (room == 4 ? 0u : room) && s.stones.size() == walls[room]);
        CHECK(s.atCheckpoint() == (t >= 2942));
        CHECK(s.starCoinMask == (t < 1047 ? 0u : t < 3794 ? 1u : t < 5093 ? 3u : 7u));
        if (t == 445) {
            CHECK(s.pipe() == Pipe::Up && !s.player.grounded && s.player.row() == 2786);
        } else if (t == 564) {
            CHECK(s.pipe() == Pipe::None && s.player.grounded && s.player.row() == 2752);
        } else if (t == 5370) {
            CHECK(s.room().stoneArena() && s.boss.masked && s.boss.phase == TowerBoss::Intro);
            CHECK(!s.player.grounded && s.player.row() == 320);
        } else if (t == 5550) {
            CHECK(s.player.grounded && s.player.y == s.stones.front().y && s.boss.body.y == s.player.y);
        } else if (t == 5569) {
            CHECK(s.boss.phase == TowerBoss::Ready);
            // Kind 0 opens its final attack cycle with a leap. The
            // masked World 8 variant instead starts with a high jump.
            auto finalCycle = s;
            finalCycle.boss.damage = 0x60;
            finalCycle.step({});
            CHECK(finalCycle.boss.phase == TowerBoss::Leap);
        }
        CHECK(s.boss.damage == (t < 5632 ? 0u : t < 5763 ? 0x30u : t < 5833 ? 0x60u : 0x90u));
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 1 && s.doors == 3 && !s.sideExits && s.stomps == 3);
    CHECK(s.boss.phase == TowerBoss::Gone && s.coins == 5 && s.goal.timeBonus == 19450);
    auto address = s.room().address;
    // Leave the player idle in the arena. The thrown shell should
    // cost a life, restoring only the first Star Coin on retry.
    s.restart();
    for (unsigned t = 0; t < 6010; ++t) {
        s.step(t < 5569 ? Controls::stoneTower(t) : Controls{});
        if (t == 5889) {
            CHECK(s.boss.phase == TowerBoss::Throw && s.koopas.size() == 1);
        } else if (t == 5900) {
            CHECK(s.dying() && s.deaths == 1 && s.starCoinMask == 7);
        }
        s.dirty.clear();
    }
    CHECK(!s.dying() && s.deaths == 1 && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(s.room().stoneTower() && s.room().viewId == 2 && s.koopas.empty() && s.stones.empty());
    CHECK(s.player.column() == 1304 && s.player.row() == 1376 && s.boss.phase == TowerBoss::Absent);
    return address;
}

static Address skySpinRoute(const Cartridge &cart) {
    Level level(cart, {7, 4, 1});
    auto &main = level.start();
    CHECK(main.skySpin() && main.checkpoint && main.starCoins.size() == 3);
    CHECK(main.launchers.size() == 10 && main.springs.size() == 7 && main.ring);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    // The spring at (200, 1728) extends in both directions. Its
    // origin can be outside the camera even while the mesh overlaps.
    auto seesSpring = [&](int x, int y) {
        auto view = s.camera();
        view.x = 200 - x;
        view.y = 1728 - y;
        return std::ranges::any_of(models.draw(s, view), [&](const auto &draw) {
            return draw.anchor[0] == x && draw.anchor[1] == y && draw.anchor[3] == 0.65f;
        });
    };
    CHECK(seesSpring(-24, 32) && seesSpring(48, -12) && seesSpring(-24, -12));
    CHECK(!seesSpring(-49, 32) && !seesSpring(48, -49));

    unsigned launches = 0;
    for (unsigned t = 1; t <= Controls::skySpinTicks; ++t) {
        bool driven = s.spin.driven;
        s.step(Controls::skySpin(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::skySpinTicks));
        CHECK(s.atCheckpoint() == (t >= 2178));
        CHECK(s.starCoinMask == (t < 895 ? 0u : t < 1330 ? 1u : t < 2871 ? 3u : 7u));
        CHECK(s.transfers == unsigned(t >= 3311) && s.room().viewId == s.transfers);
        launches += driven && s.spin.active;
        if (t == 1218 || t == 2005 || t == 2122 || t == 2819 || t == 3170) {
            CHECK(s.spin.active && s.player.vy == -0x4000);
        } else if (t == 2454) {
            CHECK(!s.spin.active && s.player.vy == -0x4000);
        } else if (t == 3311) {
            CHECK(!s.spin.active && s.launchers.size() == 2 && s.springs.empty());
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(launches == 8 && s.coins == 17 && !s.extraLives);
    CHECK(s.room().goal && !s.room().goal->secret && s.goal.points == 400 && !s.sideExits);
    CHECK(s.player.column() == 2136 && s.player.row() == 560);
    s.restart();
    CHECK(&s.room() == &main && !s.spin.active && !s.spin.driven && !s.starCoinMask && !s.atCheckpoint());
    CHECK(std::ranges::all_of(s.launchers,
                              [](const auto &pad) { return !pad.occupied && !pad.returning && !pad.depression; }));
    return main.address;
}

static Address skyVineRoute(const Cartridge &cart) {
    Level level(cart, {7, 6, 1});
    auto &main = level.start();
    CHECK(level.areas().size() == 4 && main.skyVine() && main.hasVine());
    CHECK(main.koopas.size() == 45 && main.pipePlants.size() == 4 && main.starCoins.size() == 2);
    auto &cells = main.terrain.cells;
    auto brick = cells[54][132], vine = cells[58][132];
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    for (bool secret : {false, true}) {
        unsigned ticks = secret ? Controls::skyVineSecretTicks : Controls::skyVineTicks;
        auto controls = secret ? Controls::skyVineSecret : Controls::skyVine;
        for (unsigned t = 1; t <= ticks; ++t) {
            s.step(controls(t - 1));
            CHECK(!s.dying() && !s.deaths && s.cleared() == (t == ticks));
            CHECK(s.atCheckpoint() == (t >= 771));
            CHECK(s.starCoinMask == (t < 2437 ? 0u : secret || t < 2873 ? 1u : t < 3800 ? 3u : 7u));
            if (t == 933) {
                CHECK(s.form == Form::Super);
            } else if (t == 1107) {
                CHECK(cells[54][132] != brick && cells[58][132] == vine);
            } else if (t == 1422) {
                CHECK(s.net.active && s.net.vine && cells[58][132] != vine);
            } else if (t == 1540) {
                CHECK(s.room().vineRoom() && s.net.entrance == 155 && s.sideExits == 1);
                CHECK(s.room().cloudSpans.size() == 1 && s.mushrooms.size() == 1);
            } else if (t == 2000 || t == 2260) {
                CHECK(s.player.grounded && s.mushrooms.front().moving());
                CHECK(s.player.column() == (t == 2000 ? 644 : 955));
            } else if (t == 2646) {
                CHECK(s.room().address.area == 1 && s.room().viewId == (secret ? 3u : 0u));
            } else if (t == 3285 && !secret) {
                CHECK(s.room().address.area == 3 && s.transfers == 1);
            }
            for (const auto &actor : models.draw(s, s.camera())) {
                CHECK(gpu.coverage.valid(actor));
            }
            s.dirty.clear();
        }
        CHECK(s.room().goal && s.room().goal->secret == secret && !s.coins && !s.extraLives);
        auto next = s.nextAddress();
        CHECK(next && next->world == 7 && next->course == (secret ? 7u : 4u));
        CHECK(s.transfers == (secret ? 1u : 2u) && s.sideExits == s.transfers);
        CHECK(s.goal.points == (secret ? 400u : 100u) && s.stomps == (secret ? 4u : 6u));
        s.restart();
        CHECK(&s.room() == &main && !s.net.active && !s.net.tip && !s.starCoinMask && !s.atCheckpoint());
        CHECK(cells[54][132] == brick && cells[58][132] == vine);
    }
    return main.address;
}

static Address vineWheelsRoute(const Cartridge &cart) {
    Level level(cart, {4, 7, 1});
    auto &room = level.start();
    CHECK(level.areas().size() == 4 && room.vineSwamp() && room.poison == 704);
    CHECK(room.vines.size() == 10 && room.wheels.size() == 5 && room.koopas.size() == 18);
    CHECK(room.pipePlants.size() == 7 && room.scrollLimits.size() == 2 && !room.pendulum);
    Stage s(level);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned grabbed = 0, ridden = 0;
    for (unsigned t = 1; t <= Controls::vineWheelsTicks; ++t) {
        s.step(Controls::vineWheels(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::vineWheelsTicks));
        CHECK(s.atCheckpoint() == (t >= 717));
        CHECK(s.starCoinMask == (t < 932 ? 0u : t < 1834 ? 1u : t < 2945 ? 3u : 7u));
        CHECK(s.transfers == (t < 1493 ? 0u : t < 2120 ? 1u : t < 2713 ? 2u : t < 3110 ? 3u : t < 3422 ? 4u : 5u));
        if (s.pendulum.grip) {
            grabbed |= 1u << s.riderVine;
            CHECK(std::ranges::none_of(s.vines, [](const auto &v) { return v.grip != 0; }));
        }
        for (unsigned i = 0; i < s.wheels.size(); ++i) {
            if (s.wheels[i].rider >= 0) {
                ridden |= 1u << i;
            }
        }
        if (t == 1344) {
            CHECK(s.pendulum.points[0].x == 2864 * Body::unit && s.pendulum.amplitude > 0x2000);
        } else if (t == 1834) {
            CHECK(s.room().sandSwitches.size() == 1 && s.sandButtons.front().remaining);
        } else if (t == 2945) {
            CHECK(s.room().pipePlants.size() == 3 && s.room().viewId == 1);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(std::popcount(grabbed) == 7 && std::popcount(ridden) == 4);
    CHECK(s.room().goal && !s.room().goal->secret && s.room().viewId == 2);
    CHECK(s.player.column() == 4328 && s.player.row() == 1264 && s.coins == 34 && s.stomps == 5);

    // Stay outside past both bonus rooms. Catch the shorter vines in
    // the gap, then swing past the three staggered pipe mouths.
    s.restart();
    constexpr unsigned fork = 1017;
    static constexpr Controls::Run direct[] = {
        {48, 1},       {16, 1, true}, {8, -1},       {24, 1, true}, {56, 1},       {8, -1},       {8, 0},
        {32, 1, true}, {8, 1},        {40, 1, true}, {24, 1},       {40, 1, true}, {52, 1},       {36, 0, true},
        {12, -1},      {6, 0, true},  {21, 1},       {49, 1, true}, {7, 1},        {12, 1, true}, {30, 1},
        {18, -1},      {12, 1, true}, {18, -1},      {60, 0, true}, {14, 1},       {49, 1, true}, {7, 1},
        {49, 1, true}, {43, 1},       {48, 1, true}, {6, 1},        {60, 1, true}, {304, 1},      {44, 1, true},
        {46, 1},       {70, 1, true}, {389, 1}};
    for (unsigned t = 0; t < 2791; ++t) {
        s.step(t < fork ? Controls::vineWheels(t) : Controls::sprint<direct>(t - fork));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == 2790));
    }
    CHECK(s.transfers == 1 && s.starCoinMask == 1 && s.coins == 31 && s.stomps == 8);

    // Drop into the poison after the first coin. The retry restores
    // the checkpoint snapshot, including untouched wheel positions.
    s.restart();
    for (unsigned t = 0; t < 1240; ++t) {
        s.step(t < fork ? Controls::vineWheels(t) : Controls{0, true});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 0);
    CHECK(s.player.column() == 1976 && s.player.row() == 688);
    CHECK(std::ranges::all_of(s.wheels, [](const auto &w) { return !w.travel && !w.velocity && w.rider < 0; }));

    // Move the first wheel inside solid ground to exercise rollback.
    s.restart();
    auto &w = s.wheels.front();
    w.hub.x = 144;
    w.active = true;
    w.angle = 0xf000;
    w.turn = fixedTurn(w.angle);
    w.rider = 0;
    s.step({});
    CHECK(!w.travel && !w.velocity && w.angle == 0xf000 && w.rider < 0);
    w.rider = 0;
    w.roll();
    CHECK(w.velocity == -8 && w.travel == 64 && w.rider < 0);
    w.roll();
    CHECK(w.velocity == -4 && w.travel == 96);
    w.roll();
    CHECK(!w.velocity && w.travel == 96);
    return room.address;
}

static Address deepSwampRoute(const Cartridge &cart) {
    Level level(cart, {4, 6, 1});
    auto &room = level.start();
    CHECK(room.deepSwamp() && room.swamp && room.swamp->points.size() == 46 && room.poison == 736);
    CHECK(room.swamp->scale == Body::unit && room.swamp->retryIndex == 31 && !room.webs);
    CHECK(std::ranges::count_if(room.koopas, [](const auto &k) {
              return k.horizontal && k.red && k.direction == Course::KoopaSpawn::Nearest;
          }) == 3);
    CHECK(room.pipePlants.size() == 10 && room.starCoins.size() == 2 && room.ring);
    CHECK(room.sandSwitches.size() == 1 && room.blueTiles.size() == 33);
    CHECK(room.redSwitch && room.redSwitch->inverted && room.redTiles.size() == 2);
    struct SwampResources : Resources {
        void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                        std::span<const g3::ActorPose> poses) override {
            Resources::loadActors(vertices, indices, poses);
            bool found = false;
            for (const auto &v : vertices) {
                if ((v.texture & 0xffff) == 0x70000 / 8) {
                    CHECK((v.texture & 0xf0000) == 0xf0000);
                    found = true;
                }
            }
            CHECK(found);
        }
    } gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned boosts = 0, clips = 0;
    for (unsigned t = 1; t <= Controls::deepSwampTicks; ++t) {
        s.step(Controls::deepSwamp(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::deepSwampTicks));
        CHECK(s.atCheckpoint() == (t >= 3526));
        CHECK(s.starCoinMask == (t < 1258 ? 0u : t < 4055 ? 1u : t < 5750 ? 3u : 7u));
        CHECK(s.transfers == (t < 5435 ? 0u : t < 5992 ? 1u : t < 6308 ? 2u : 3u));
        const auto &d = s.swimmer;
        CHECK(d.clip < 4 && d.frame < 2 * Course::SwampPath::frames);
        clips |= 1u << d.clip;
        boosts += d.boost == 300;
        if (t == 232) {
            CHECK(d.started && d.occupied && d.target == 1);
        } else if (t == 3100) {
            CHECK(d.lowered && d.clip == 3 && !d.occupied && d.y > *room.poison * Body::unit);
            CHECK(s.player.grounded && s.player.row() == 672);
        } else if (t == 1580) {
            CHECK(s.stomps == 2 && std::ranges::any_of(s.koopas, [](const auto &k) {
                      return k.phase == Koopa::Phase::Slide && k.playerKick && k.chain == 1;
                  }));
            CHECK(std::ranges::any_of(s.koopas, [](const auto &k) {
                return k.phase == Koopa::Phase::Flipped && k.body.column() == 1573 && k.body.vx == -Body::unit;
            }));
        } else if (t == 4634) {
            CHECK(std::ranges::any_of(s.koopas, [](const auto &k) {
                return k.phase == Koopa::Phase::Horizontal && k.red && k.age == 80 && k.body.vx == -0x200 &&
                       k.turnDirection == 1 && !k.flightFrame;
            }));
        } else if (t == 5140) {
            CHECK(d.occupied && s.stomps == 3);
        } else if (t == 5319) {
            CHECK(s.redTicks == 454 && s.player.grounded && s.player.row() == 640);
            for (auto cell : room.redTiles) {
                CHECK(room.terrain.cells[cell.row][cell.column] == Course::redPanel);
            }
        }
        CHECK(s.blueActive == (t >= 3938 && t < 4478));
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(boosts == 3 && clips == 15 && s.stomps == 4 && s.coins == 27);
    CHECK(s.room().goal && !s.room().goal->secret && !s.sideExits && s.room().viewId == 1);
    CHECK(s.player.column() == 1560 && s.player.row() == 240);

    // Stay aboard past the bonus pipe. Move forward as the last
    // ceiling plant extends and jump over the lower patrol before
    // crossing the far bank to the exit.
    s.restart();
    constexpr unsigned fork = 5140;
    static constexpr Controls::Run direct[] = {{622, 0},      {18, 1},  {224, 0},      {7, 0, true},
                                               {139, 0},      {100, 1}, {60, 1, true}, {272, 1},
                                               {34, 1, true}, {18, 1},  {496, 1, true}};
    for (unsigned t = 0; t < 7130; ++t) {
        s.step(t < fork ? Controls::deepSwamp(t) : Controls::sprint<direct>(t - fork));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == 7129));
        if (t == 6249) {
            CHECK(s.swimmer.stopped && s.swimmer.target == 45 && !s.redTicks && s.stomps == 4);
        }
    }
    CHECK(s.transfers == 1 && s.starCoinMask == 3 && s.coins == 17 && s.atCheckpoint());
    CHECK(s.room().goal && !s.room().goal->secret && !s.sideExits);

    // Stay aboard during the dive, then retry and run off after the
    // checkpoint. Only the second death selects the later path start.
    s.restart();
    for (unsigned t = 0; t < 2884; ++t) {
        s.step(t < 2720 ? Controls::deepSwamp(t) : Controls{0, true});
        s.dirty.clear();
    }
    CHECK(s.dying() && !s.atCheckpoint() && s.deaths == 1);
    s.restart();
    for (unsigned t = 0; t < 3725; ++t) {
        s.step(t < 3465 ? Controls::deepSwamp(t) : Controls{1, true});
        s.dirty.clear();
        if (t == 3667) {
            CHECK(s.atCheckpoint() && s.deaths == 2 && !s.dying() && s.starCoinMask == 1);
            CHECK(s.player.column() == 2664 && s.player.row() == 672 && !s.swimmer.started);
        }
    }
    CHECK(s.swimmer.target == 32 && s.swimmer.occupied && s.swimmer.x / Body::unit == 2720);
    return room.address;
}

static void lagoonStarsRoute(const Cartridge &cart) {
    Level level(cart, {3, 3, 1});
    Stage s(level);
    for (unsigned i = 0; i < lagoonStarsTicks; ++i) {
        s.step(lagoonStars(i));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == lagoonStarsTicks));
        CHECK(s.starCoinMask == (i < 1700 ? 0 : i < 4450 ? 1 : i < 5763 ? 3 : 7));
        CHECK(s.transfers == unsigned(i >= 268) + unsigned(i >= 3629) + unsigned(i >= 4953) + unsigned(i >= 6184));
        if (i == 3731) {
            const auto &room = s.room();
            CHECK(room.address.area == 3 && room.underwater && room.bloopers.size() == 7);
            CHECK(std::ranges::count(room.bloopers, true, &Course::BlooperSpawn::followFacing) == 3);
        }
        if (i == 4450) {
            CHECK(s.room().address.area == 3 && s.player.column() == 689 && s.player.row() == 487);
        }
        if (i == 5763) {
            CHECK(s.room().address.area == 2 && s.player.column() == 2447 && s.player.row() == 454);
        }
    }
    CHECK(s.room().address.area == 1 && s.room().viewId == 1 && s.atCheckpoint());
    CHECK(s.coins == 50 && s.goal.points == 200 && s.goal.timeBonus == 18850);
}

static void bombStarsRoute(const Cartridge &cart) {
    Level level(cart, {4, 5, 1});
    Stage s(level);
    for (unsigned i = 0; i < bombStarsTicks; ++i) {
        s.step(bombStars(i));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == bombStarsTicks));
        CHECK(s.starCoinMask == (i < 1639 ? 0 : i < 2505 ? 1 : i < 4465 ? 3 : 7));
        CHECK(s.transfers == unsigned(i >= 188) + unsigned(i >= 3916) + unsigned(i >= 4944) + unsigned(i >= 5279));
        if (i == 2346 || i == 2347) {
            CHECK(s.room().terrain.cells[21][178] == (i == 2346 ? 0x54 : 0));
        }
        if (i == 2360) {
            CHECK(s.bobOmbs.size() == 1);
            const auto &victim = s.bobOmbs.front();
            CHECK(victim.phase == Stage::BobOmb::Flight && victim.body.column() == 2802 && victim.body.row() == 340);
        }
    }
    CHECK(s.room().address.area == 1 && !s.room().viewId && s.atCheckpoint());
    CHECK(s.coins == 1 && s.stomps == 5 && s.goal.points == 800 && s.goal.timeBonus == 14650);
}

static void bombPassageRoute(const Cartridge &cart) {
    Level level(cart, {4, 5, 1});
    Stage s(level);
    for (unsigned i = 0; i < bombPassageTicks; ++i) {
        s.step(bombPassage(i));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (i + 1 == bombPassageTicks));
        CHECK(s.starCoinMask == (i < 3408 ? 0 : 4));
        CHECK(s.transfers == unsigned(i >= 188) + unsigned(i >= 2859) + unsigned(i >= 3887) + unsigned(i >= 4222));
        if (i == 2438 || i == 2728) {
            CHECK(s.room().address.area == 2 && s.stomps == 3);
            CHECK(s.room().terrain.cells[29][236] == (i == 2438 ? 0x1b : 0));
        }
        if (i == 3135 || i == 3408) {
            CHECK(s.room().address.area == 3 && s.stomps == 4);
            CHECK(s.room().terrain.cells[11][12] == (i == 3135 ? 0x1b : 0));
        }
    }
    CHECK(s.room().address.area == 1 && !s.room().viewId && s.atCheckpoint());
    CHECK(s.coins == 1 && s.goal.points == 800 && s.goal.timeBonus == 15850);
}

static Address bombBridgesRoute(const Cartridge &cart) {
    Level level(cart, {4, 5, 1});
    auto &start = level.start();
    CHECK(level.areas().size() == 4 && !start.hasBombs());
    auto &cave = *level.areas()[1];
    CHECK(cave.bombCave() && cave.address.area == 2 && cave.bobOmbs.size() == 8 && cave.bombPipes.size() == 2);
    CHECK(cave.ceilingSpinies.size() == 8 && cave.drawbridges.size() == 6 && cave.starCoins.size() == 2);
    CHECK(level.areas().back()->bobOmbs.size() == 5 && level.areas().back()->bombPipes.empty());
    auto &cells = cave.terrain.cells;
    CHECK(cells[21][44] == 0x1b && cells[22][44] == 0x1b && cells[23][42] == 0x1b);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    using Bomb = Stage::BobOmb;
    using Spiny = Stage::CeilingSpiny;
    unsigned spinyStates = 0, bridges = 0;
    for (unsigned t = 1; t <= Controls::bombBridgesTicks; ++t) {
        s.step(Controls::bombBridges(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::bombBridgesTicks));
        CHECK(s.atCheckpoint() == (t >= 1199));
        CHECK(s.transfers == (t < 189 ? 0u : t < 2247 ? 1u : 2u));
        if (&s.room() == &cave) {
            CHECK(s.player.row() <= cave.top + cave.height);
            for (auto &enemy : s.ceilingSpinies) {
                spinyStates |= 1u << enemy.phase;
            }
            for (unsigned i = 0; i < s.drawbridges.size(); ++i) {
                if (s.drawbridges[i].active && !s.drawbridges[i].angle) {
                    bridges |= 1u << i;
                }
            }
        }
        if (t == 530 || t == 561 || t == 570 || t == 587 || t == 588 || t == 810) {
            CHECK(s.bobOmbs.size() == 1);
            auto &bomb = s.bobOmbs.front();
            CHECK(!bomb.origin);
            if (t == 530) {
                CHECK(bomb.phase == Bomb::Emerge && bomb.body.column() == 688 && bomb.body.row() == 336);
            } else if (t == 561) {
                CHECK(bomb.phase == Bomb::Walk && bomb.body.row() == 352);
            } else if (t == 570) {
                CHECK(bomb.phase == Bomb::Lit && bomb.fuse == 240 && s.stomps == 1);
            } else if (t == 587) {
                CHECK(bomb.phase == Bomb::Held && bomb.fuse == 223);
            } else if (t == 588) {
                CHECK(bomb.phase == Bomb::Kick && bomb.body.vx == 0x600 && bomb.fuse == 222);
            } else {
                CHECK(bomb.phase == Bomb::Blast && !bomb.fuse);
            }
        }
        if (t >= 810 && t <= 826) {
            CHECK(cells[21][44] == (t < 812 ? 0x1b : 0));
            CHECK(cells[22][44] == (t < 815 ? 0x1b : 0));
            CHECK(cells[23][42] == (t < 817 ? 0x1b : 0));
            CHECK(cells[23][44] == (t < 818 ? 0x1b : 0));
            CHECK(s.bobOmbs.size() == unsigned(t < 826));
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    for (auto phase : {Spiny::Walk, Spiny::Drop, Spiny::Slide}) {
        CHECK(spinyStates & (1u << phase));
    }
    CHECK(bridges == 0x3f && s.room().goal && !s.room().goal->secret && !s.sideExits);
    CHECK(s.coins == 1 && s.stomps == 2 && !s.starCoinMask && s.player.column() == 648 && s.player.row() == 736);

    // Keeping hold through expiry catches the player in the blast.
    s.restart();
    CHECK(cells[21][44] == 0x1b && cells[22][44] == 0x1b && cells[23][42] == 0x1b);
    for (unsigned t = 0; t < 811; ++t) {
        s.step(t < 587 ? Controls::bombBridges(t) : Controls{1, true});
        s.dirty.clear();
    }
    CHECK(s.dying() && s.deaths == 1 && !s.atCheckpoint());

    // A late takeoff at the last bridge misses the far edge. Reset
    // both the terrain journal and the room's actor state on retry.
    s.restart();
    for (unsigned t = 0; t < 2054; ++t) {
        s.step(t < 1935 ? Controls::bombBridges(t) : Controls{1, true, t >= 1978});
        s.dirty.clear();
    }
    CHECK(s.atCheckpoint() && s.deaths == 2 && !s.dying() && &s.room() == &cave);
    CHECK(s.player.column() == 1624 && s.player.row() == 448 && !s.activeBombs);
    CHECK(cells[21][44] == 0x1b && cells[22][44] == 0x1b && cells[23][42] == 0x1b);
    return start.address;
}

static Address wigglerTrailRoute(const Cartridge &cart) {
    Level level(cart, {4, 4, 1});
    auto &room = level.start();
    CHECK(room.wigglerCourse() && room.hasVine() && level.areas().size() == 3);
    auto *exit = level.destination(1, 6);
    CHECK(room.wigglers.size() == 9 && exit && exit->wigglers.size() == 1);
    CHECK(level.destination(2, 0) && level.destination(2, 0)->find(0)->shortPipe());
    CHECK(std::ranges::count_if(room.wigglers, &Course::WigglerSpawn::wide) == 1);
    CHECK(room.koopas.size() == 16);
    CHECK(std::ranges::count_if(room.koopas, [](const auto &k) {
              return k.vertical && k.direction == Course::KoopaSpawn::RightOrUp;
          }) == 8);
    auto &cells = room.terrain.cells;
    CHECK(cells[42][138] == 0x56 && cells[36][128] == 0xb4);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned seen[2]{};
    bool frozen = false, faster = false, reversed = false;
    for (unsigned t = 1; t <= Controls::wigglerTrailTicks; ++t) {
        s.step(Controls::wigglerTrail(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::wigglerTrailTicks));
        CHECK(s.player.row() < 768 && s.atCheckpoint() == (t >= 1093));
        CHECK(s.room().viewId == unsigned(t >= 2292));
        CHECK(s.starCoinMask == (t < 671 ? 0u : t < 1554 ? 1u : t < 1967 ? 3u : 7u));
        for (auto &w : s.wigglers) {
            seen[s.room().viewId] |= 1u << w.origin;
            CHECK(w.point(0).x == w.head.x && w.point(0).y == w.head.y);
            CHECK(w.delay[4] >= 36 && w.delay[4] <= 72);
            if (!s.room().wigglers[w.origin].wide) {
                continue;
            }
            // The head and tail pause together, but the stomp clip
            // reaches the tail twelve updates after the head.
            if (t == 1435 || t == 1447) {
                CHECK(w.angry && w.pause == 1531 - t && w.head.column() == 2056 && w.point(4).x == 2020 * Body::unit);
                CHECK(w.pose(0).clip == 1 && w.pose(4).clip == (t == 1447));
                frozen = true;
            } else if (t == 1568) {
                CHECK(!w.pause && w.delay[4] == 36 && w.head.vx == Body::unit && w.pose(4).clip == 2);
                faster = true;
            } else if (t == 1571) {
                CHECK(w.turn == 8 && w.facing == 1 && !w.head.vx);
                reversed = true;
            }
        }
        if (t == 1093 || t == 1423) {
            CHECK(s.net.vineX == (t == 1093 ? 2216 : 2056) && s.net.tip == (t == 1093 ? 672 : 576));
        } else if (t == 1200 || t == 1510) {
            CHECK(s.net.active);
        }
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(frozen && faster && reversed && seen[0] == 0x1ff && seen[1] == 1);
    CHECK(s.transfers == 1 && !s.sideExits && s.room().goal && !s.room().goal->secret);
    CHECK(s.coins == 21 && s.stomps == 15 && !s.extraLives && s.player.column() == 4472 && s.player.row() == 752);

    // Miss the first wall jump at the third Star Coin. The checkpoint
    // restores both vine blocks and only the first Star Coin.
    s.restart();
    CHECK(!s.atCheckpoint() && !s.starCoinMask && !s.net.tip && s.wigglers.empty());
    for (unsigned i = 0; i < 1952; ++i) {
        s.step(Controls::wigglerTrail(i));
        s.dirty.clear();
    }
    CHECK(s.starCoinMask == 3 && cells[42][138] == 0x18 && cells[36][128] == 0x18);
    for (unsigned i = 0; i < 300 && (!s.deaths || s.dying()); ++i) {
        s.step({});
        s.dirty.clear();
    }
    CHECK(s.deaths == 1 && !s.dying() && s.atCheckpoint() && s.starCoinMask == 1);
    CHECK(!s.net.active && !s.net.tip && cells[42][138] == 0x56 && cells[36][128] == 0xb4);
    CHECK(!cells[40][138] && !cells[34][128]);
    return room.address;
}

static Address brickRoute(const Cartridge &cart) {
    Level level(cart, {5, 7, 1});
    CHECK(level.areas().size() == 3);
    auto &cave = *level.areas()[1];
    auto &seq = cave.bricks;
    CHECK(cave.brickCave() && cave.checkpoint && cave.koopas.size() == 6 && cave.broozers.size() == 7);
    CHECK(seq.steps.size() == 50 && seq.first == 1 && seq.last == 50 && seq.period == 30);
    auto checkBridge = [&](unsigned filled) {
        unsigned cells = 0;
        for (const auto &rect : seq.steps) {
            for (int y = rect.row; y < rect.row + rect.height; ++y) {
                for (int x = rect.column; x < rect.column + rect.width; ++x) {
                    CHECK(cave.terrain.cells[y][x] == (rect.event <= filled ? Course::BrickSequence::tile : 0));
                    ++cells;
                }
            }
        }
        CHECK(cells == 86);
    };
    checkBridge(0);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    bool dropped = false, slid = false;
    for (unsigned t = 1; t <= Controls::brickRunTicks; ++t) {
        s.step(Controls::brickRun(t - 1));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::brickRunTicks));
        CHECK(s.transfers == (t < 288 ? 0u : t < 4403 ? 1u : 2u));
        if (t >= 288 && t <= 361) {
            CHECK(&s.room() == &cave && s.player.column() == 40 && s.player.row() == 288);
        }
        for (const auto &k : s.koopas) {
            dropped |= k.buzzy && k.phase == Koopa::Phase::Drop;
            slid |= k.buzzy && k.phase == Koopa::Phase::Slide;
        }
        if (t < 4403) {
            unsigned expected = t < 2351 ? 0u : std::min(50u, 1 + (t - 2351) / 30);
            CHECK(s.brickStep == expected);
            if (t >= 2351 && t <= 3821) {
                bool event = (t - 2351) % 30 == 0;
                const auto &rect = seq.steps[expected - 1];
                CHECK(s.dirty.size() == (event ? unsigned(rect.width * rect.height) : 0u));
                if (event) {
                    checkBridge(expected);
                }
            }
        }
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
    }
    CHECK(dropped && slid && s.room().goal && !s.room().goal->secret && s.room().viewId == 1);
    CHECK(s.atCheckpoint() && !s.starCoinMask && s.coins == 5 && s.stomps == 1);
    CHECK(s.player.column() == 1384 && s.player.row() == 784);
    checkBridge(50);
    s.restart();
    checkBridge(0);
    // Leave the switch early and run off the unfinished bridge.
    // The checkpoint is in the cave. Undo the partial sequence there too.
    for (unsigned t = 0; t < 2731; ++t) {
        s.step(Controls::brickRun(t + (t >= 2530 ? 1313 : 0)));
        s.dirty.clear();
        if (t == 2529) {
            checkBridge(6);
        }
    }
    CHECK(s.deaths == 1 && s.atCheckpoint() && !s.dying() && &s.room() == &cave);
    CHECK(s.player.column() == 2424 && s.player.row() == 368 && !s.brickStep && !s.sandButtons.front().spent);
    checkBridge(0);
    return level.start().address;
}

static Address pulseCapsRoute(const Cartridge &cart) {
    Level level(cart, {5, 5, 1});
    Stage s(level);
    auto &room = s.room();
    CHECK(room.pulseCourse() && room.pulses.size() == 22 && room.koopas.size() == 4);
    CHECK(room.redSwitch && room.redSwitch->inverted && room.ring && room.starCoins.size() == 2);
    CHECK(room.pulses.front().x == 168 && room.pulses.front().y == 416);
    Resources gpu;
    Models models(cart, gpu, level);
    for (unsigned t = 0; t < Controls::pulseCapsTicks; ++t) {
        s.step(Controls::pulseCaps(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::pulseCapsTicks));
        if (t == 79 || t == 135) {
            CHECK(s.onBoard() && s.player.row() == (t == 79 ? 416 : 384));
        }
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(room.goal && !room.goal->secret && !s.transfers && s.atCheckpoint());
    CHECK(s.starCoinMask == 5 && s.coins == 10 && s.stomps == 1 && s.form == Form::Small);
    CHECK(s.player.column() == 3384 && s.player.row() == 480);
    s.restart();

    // Reuse the resident rooms and meshes. The longer route visits the
    // upper room and returns through the zone below the bottom of its view.
    CHECK(level.areas().size() == 2);
    auto &upper = *level.areas().back();
    CHECK(upper.vineRoom() && upper.entranceZones.size() == 1 && room.entranceZones.size() == 1);
    CHECK(upper.cloudSpans.size() == 1 && upper.cloudSpans.front().spans == 12);
    CHECK(upper.blueTiles.size() == 25 && upper.launchers.size() == 1 && upper.starCoins.size() == 1);
    auto &field = room.terrain.cells;
    auto &sky = upper.terrain.cells;
    CHECK(field[21][135] == 0x56 && !field[19][135] && !sky[23][1]);
    Stage bonus(level);
    unsigned blue = 0, ascents = 0;
    for (unsigned t = 1; t <= Controls::vineRoomTicks; ++t) {
        bool spinning = bonus.spin.active;
        bonus.step(Controls::vineRoom(t - 1));
        bonus.dirty.clear();
        CHECK(!bonus.deaths && !bonus.dying() && bonus.cleared() == (t == Controls::vineRoomTicks));
        for (auto &actor : models.draw(bonus, bonus.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        blue += bonus.blueActive;
        ascents += !spinning && bonus.spin.active;
        if (t == 1145) {
            CHECK(!field[19][135] && bonus.net.tip == 321);
        } else if (t == 1162) {
            CHECK(field[19][135] == 0x16 && field[18][135] == 0x17);
        } else if (t == 1201) {
            CHECK(bonus.net.active && bonus.net.grab == 18 && !bonus.net.punch);
        } else if (t == 1524) {
            CHECK(bonus.sideExits == 1 && bonus.net.entrance == 95 && bonus.player.row() == 496);
        } else if (t == 1619) {
            CHECK(bonus.net.active && !bonus.net.entrance && bonus.player.row() == 401);
            CHECK(sky[23][1] == 0x16 && !sky[22][1]);
        } else if (t == 2474) {
            CHECK(bonus.starCoinMask == 3 && bonus.blueActive && bonus.sideExits == 1);
        } else if (t == 2653) {
            CHECK(bonus.sideExits == 2 && bonus.room().pulseCourse() && bonus.player.column() == 2408);
        }
    }
    CHECK(blue == 403 && ascents == 2 && !bonus.net.active && bonus.atCheckpoint());
    CHECK(bonus.starCoinMask == 7 && bonus.coins == 22 && bonus.stomps == 1 && bonus.form == Form::Small);
    CHECK(bonus.sideExits == 2 && !bonus.transfers && bonus.player.column() == 3384 && bonus.player.row() == 480);
    bonus.restart();
    CHECK(field[21][135] == 0x56 && !field[19][135] && !sky[23][1] && !bonus.net.active && !bonus.net.tip);
    return room.address;
}

static Address iceFieldsRoute(const Cartridge &cart) {
    Level level(cart, {5, 6, 1});
    Stage s(level);
    CHECK(s.room().iceFields() && s.room().viewId == 0 && s.snails.size() == 3);
    CHECK(s.room().blueTiles.size() == 38 && s.sandButtons.size() == 1 && !s.blueActive);
    CHECK(s.room().starCoins.size() == 3 && s.room().koopas.size() == 17);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned active = 0, seen = 0;
    bool second = false;
    for (unsigned t = 0; t < Controls::iceFieldsTicks; ++t) {
        s.step(Controls::iceFields(t));
        s.dirty.clear();
        if (t + 1 == 1540) {
            CHECK(std::ranges::any_of(s.koopas, [](const auto &k) {
                return k.phase == Koopa::Phase::Flipped && k.body.column() == 3104 && k.body.vx == Body::unit;
            }));
        }
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::iceFieldsTicks));
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        for (unsigned i = 0; i < s.snails.size(); ++i) {
            if (s.snails[i].phase != Snailicorn::Dormant) {
                seen |= 1u << i;
            }
        }
        // The barrier to the left of the switch turns into coins.
        // A collected cell must stay empty when the timer expires.
        if (s.blueActive) {
            if (!active) {
                CHECK(s.starCoinMask == 1 && s.room().terrain.cells[18][155] == 0x22);
            }
            ++active;
            second |= s.starCoinMask == 3;
        }
    }
    CHECK(seen == 7 && active == 540 && second && !s.blueActive && s.sandButtons[0].spent);
    CHECK(!s.room().terrain.cells[18][155] || !s.room().terrain.cells[19][155]);
    CHECK(s.room().goal && !s.room().goal->secret && !s.transfers && s.atCheckpoint());
    CHECK(s.starCoinMask == 7 && s.coins == 13 && s.stomps == 7 && s.form == Form::Small);
    CHECK(s.player.column() == 4328 && s.player.row() == 448);
    return s.room().address;
}

static Address spinRiverRoute(const Cartridge &cart, bool secret) {
    Level level(cart, {2, 7, 1});
    Stage s(level);
    CHECK(s.room().spinRiver() && s.room().water && s.waterLevel() == 464);
    CHECK(s.launchers.size() == 8 && s.surfaceFish.size() == 2 && s.room().koopas.size() == 7);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned spinning = 0, jumping = 0;
    unsigned ticks = secret ? Controls::spinRiverSecretTicks : Controls::spinRiverTicks;
    for (unsigned t = 0; t < ticks; ++t) {
        s.step(secret ? Controls::spinRiverSecret(t) : Controls::spinRiver(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == ticks));
        spinning += s.spin.active;
        for (auto &fish : s.surfaceFish) {
            jumping += fish.phase == SurfaceFish::Jump;
        }
        if (t == 24) {
            // A distant idle pad still rotates and stays visible as its
            // origin passes the top left corner of the camera.
            auto top = s.launchers.back().top;
            auto view = s.camera();
            view.x = top.x + 4;
            view.y = top.y + 14;
            CHECK(s.spin.idleAngle != 0);
            CHECK(std::ranges::any_of(models.draw(s, view), [&](const auto &actor) {
                return actor.spring && actor.yaw && actor.anchor[0] == -4 && actor.anchor[1] == -2 &&
                       actor.turn == fixedTurn(s.spin.idleAngle);
            }));
        }
        if (s.room().address.area == 2) {
            CHECK(s.room().water && s.waterLevel() == 496 && s.launchers.size() == 1 && s.room().koopas.size() == 1);
        }
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(spinning == (secret ? 1204u : 1135u) && jumping == 216);
    auto next = s.nextAddress();
    CHECK(next && next->world == 2 && next->course == (secret ? 10u : 9u));
    CHECK(s.atCheckpoint() && s.room().goal && s.room().goal->secret == secret);
    CHECK(s.room().address.area == (secret ? 3u : 2u) && s.transfers == (secret ? 2u : 1u));
    CHECK(s.starCoinMask == (secret ? 7u : 3u) && s.coins == 8 && s.stomps == (secret ? 2u : 1u));
    CHECK(s.player.column() == (secret ? 840 : 1448) && s.player.row() == (secret ? 496 : 480));
    return s.room().address;
}

static Address sharkRoute(const Cartridge &cart) {
    Level level(cart, {1, 6, 1});
    Stage s(level);
    CHECK(s.room().sharkCourse() && s.room().water && s.waterLevel() == 224);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned spawned = 0, ambushes = 0, transfers = 0;
    for (unsigned t = 0; t < Controls::sharkTicks; ++t) {
        s.step(Controls::sharks(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == Controls::sharkTicks));
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        for (auto &shark : s.sharks) {
            if (shark.age == 1) {
                ++spawned;
                ambushes += shark.sign > 0;
            }
            CHECK(unsigned(shark.frame) < Stage::Shark::frames * Body::unit);
        }
        if (s.transfers != transfers) {
            ++transfers;
            CHECK(transfers == s.transfers);
            const auto &room = s.room();
            if (transfers == 1 || transfers == 3) {
                CHECK(room.underwater && room.sharkZones.size() == 2 && room.sharkAmbushes.size() == 4);
                CHECK(room.bumpers.size() == 6 && !room.morays && room.fish.size() == 6 && room.kelp.size() == 3);
                CHECK(room.currents.size() == 6 && room.sandSwitches.size() == 2 && !room.blueTiles.empty());
                CHECK(s.starCoinMask == (transfers == 1 ? 0u : 3u));
            } else {
                CHECK(!room.underwater && s.sharks.empty() && s.bumpers.empty());
                CHECK(room.viewId == (transfers == 2 ? 2u : 1u) && s.starCoinMask == (transfers == 2 ? 1u : 7u));
            }
        }
    }
    CHECK(spawned == 20 && ambushes == 4 && transfers == 4);
    CHECK(s.atCheckpoint() && s.starCoinMask == 7 && s.coins == 9 && !s.stomps && s.form == Form::Small);
    CHECK(s.player.column() == 744 && s.player.row() == 224);

    // Stay underwater instead of taking the first ceiling pipe.
    // The ambushes and creator timers now run without a room reset.
    constexpr unsigned fork = 1906;
    static constexpr Controls::Run direct[] = {{10, 1, true, -1},
                                               {10, 1, false, -1},
                                               {10, 1, true, -1},
                                               {24, 1},
                                               {216, 1, true},
                                               {12, -1, true},
                                               {12, 1},
                                               {12, -1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {216, 1, true},
                                               {12, 0},
                                               {12, 1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {276, 1, true},
                                               {12, 0},
                                               {12, 1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {168, 1, true},
                                               {12, 1},
                                               {420, 1, true},
                                               {12, 1},
                                               {12, 1, true},
                                               {12, 1},
                                               {252, 1, true},
                                               {36, 1, false, -1},
                                               {6, 0, false, -1},
                                               {6, 1, true, -1},
                                               {6, -1, false, -1},
                                               {12, -1, true, -1},
                                               {6, 0, false, -1},
                                               {6, -1, true, -1},
                                               {6, 0, false, -1},
                                               {24, 0, true, -1},
                                               {6, 0, false, -1},
                                               {30, 0, true, -1},
                                               {30, 1, false, -1},
                                               {12, 1, true, -1},
                                               {6, 0, false, -1},
                                               {18, 1, true, -1},
                                               {6, 1, false, -1},
                                               {6, 1, true, -1},
                                               {48, 1, false, -1},
                                               {60, 1, true, -1},
                                               {6, 1, false, -1},
                                               {90, 1, true, -1},
                                               {6, 0, false, -1},
                                               {6, 1, true, -1},
                                               {6, 1, false, -1},
                                               {48, 1, true, -1},
                                               {6, 1, false, -1},
                                               {144, 1, true, -1},
                                               {6, 1, false, -1},
                                               {170, 1},
                                               {20, 1, true},
                                               {20, 0},
                                               {80, 1, true},
                                               {20, -1},
                                               {450, 1, true},
                                               {12, 1}};
    Level through(cart, {1, 6, 1});
    Stage swimmer(through);
    for (unsigned t = 0; t < 5216; ++t) {
        swimmer.step(t < fork ? Controls::sharks(t) : Controls::sprint<direct>(t - fork));
        swimmer.dirty.clear();
        CHECK(!swimmer.dying() && !swimmer.deaths && swimmer.cleared() == (t == 5215));
    }
    CHECK(swimmer.transfers == 2 && swimmer.starCoinMask == 5 && swimmer.atCheckpoint() && swimmer.coins == 13);
    return s.room().address;
}

static Address striderRoute(const Cartridge &cart) {
    Level level(cart, {3, 4, 1});
    Stage s(level);
    CHECK(s.room().striderCourse() && s.striders.size() == 11 && s.wheels.size() == 3 && s.barrels.size() == 5);
    CHECK(s.room().redSwitch && s.room().redSwitch->inverted && !s.room().redTiles.empty());
    CHECK(s.room().water && s.waterLevel() == 400);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned rides = 0, barrels = 0, drops = 0, transfers = 0;
    for (unsigned t = 0; t < Controls::striderTicks; ++t) {
        s.step(Controls::striders(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == Controls::striderTicks));
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        rides += s.onBoard();
        for (auto &b : s.barrels) {
            barrels += b.ridden;
        }
        for (auto &skater : s.striders) {
            drops += skater.bombAge == 1;
        }
        if (s.transfers != transfers) {
            ++transfers;
            CHECK(transfers == s.transfers);
            if (transfers == 1 || transfers == 3) {
                CHECK(s.room().viewId == 1 && s.striders.size() == 4 && s.wheels.size() == 3 && s.barrels.empty());
            } else if (transfers == 2) {
                CHECK(s.room().viewId == 2 && s.striders.empty() && s.wheels.empty() && s.room().fish.size() == 5);
            } else {
                CHECK(s.room().address.area == 2 && s.striders.empty() && s.wheels.empty());
            }
        }
    }
    CHECK(rides == 41 && barrels == 5 && drops > 0);
    CHECK(transfers == 4 && s.atCheckpoint() && s.starCoinMask == 2 && s.coins == 15 && s.stomps == 9);
    CHECK(s.player.column() == 792 && s.player.row() == 224 && s.form == Form::Small);
    return s.room().address;
}

static Address jumpingFishRoute(const Cartridge &cart) {
    Level level(cart, {3, 6, 1});
    Stage s(level);
    CHECK(s.room().jumpingFishCourse() && s.room().surfaceJumpers.size() == 7 && s.room().spinyFishZones.size() == 2);
    CHECK(s.room().water && s.waterLevel() == 480 && s.surfaceFish.size() == 9);
    Resources gpu;
    Models models(cart, gpu, level);
    auto step = [&](Controls input) {
        s.step(input);
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying());
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    };
    unsigned jumped = 0;
    for (unsigned t = 1; t <= Controls::jumpingFishTicks; ++t) {
        step(Controls::jumpingFish(t - 1));
        CHECK(s.cleared() == (t == Controls::jumpingFishTicks));
        for (unsigned i = 0; i < s.surfaceFish.size(); ++i) {
            if (s.surfaceFish[i].phase == SurfaceFish::Jump) {
                jumped |= 1u << i;
            }
        }
        if (t == 1570) {
            CHECK(s.starCoinMask == 3 && s.atCheckpoint() && !s.transfers);
        }
        if (t == 2198) {
            CHECK(s.room().address.area == 2 && s.player.column() == 336 && s.surfaceFish.empty());
            CHECK(s.room().water && s.waterLevel() == 336);
        }
    }
    CHECK(jumped == 0x1ff);
    CHECK(s.atCheckpoint() && s.transfers == 1 && s.starCoinMask == 7 && s.stomps == 6 && s.coins == 16);
    CHECK(s.player.column() == 1048 && s.player.row() == 320 && s.form == Form::Small);

    // Take the lower pipe and swim out of the submerged side exit.
    static constexpr Controls::Run lower[] = {{56, 1, true},  {8, 1},         {16, 1, true},
                                              {40, 1},        {208, 1, true}, {8, 0},
                                              {8, 0, true},   {80, 1},        {128, 1, true},
                                              {48, 1},        {176, 1, true}, {8, 1},
                                              {48, 1, true},  {8, 1},         {48, 1, true},
                                              {8, 1},         {72, 1, true},  {8, 1},
                                              {48, 1, true},  {8, 1},         {16, 1, true},
                                              {16, 1},        {24, 1, true},  {64, 1},
                                              {88, 1, true},  {8, 1},         {8, 1, true},
                                              {8, 1},         {96, 1, true},  {8, 1},
                                              {16, 1, true},  {32, 1},        {16, 1, true},
                                              {32, 1},        {64, 1, true},  {8, 1},
                                              {112, 1, true}, {8, -1, true},  {260, 0, false, 1},
                                              {16, 1, true},  {8, 1},         {48, 1, true},
                                              {8, 1},         {8, -1, true},  {8, 0},
                                              {40, 1, true},  {16, -1},       {24, 1, true},
                                              {8, 1},         {16, 1, true},  {40, 1},
                                              {496, 1, true}, {14, 1}};
    Level lowerLevel(cart, {3, 6, 1});
    Stage lowerRoute(lowerLevel);
    for (unsigned t = 0; t < 2666; ++t) {
        lowerRoute.step(Controls::sprint<lower>(t));
        lowerRoute.dirty.clear();
        CHECK(!lowerRoute.deaths && !lowerRoute.dying());
        if (t == 1915) {
            CHECK(lowerRoute.room().address.area == 2 && lowerRoute.player.column() == 328);
        }
    }
    CHECK(lowerRoute.cleared() && lowerRoute.transfers == 1 && lowerRoute.coins == 29 && !lowerRoute.starCoinMask);
    return s.room().address;
}

static Address pipeMazeRoute(const Cartridge &cart) {
    Level level(cart, {3, 5, 1});
    Stage s(level);
    CHECK(s.room().pipeMaze() && s.plants.size() == 29 && s.room().passages.size() == 2);
    Resources gpu;
    Models models(cart, gpu, level);
    unsigned visits = 0;
    bool up = false, down = false;
    for (unsigned t = 1; t <= Controls::pipeMazeTicks; ++t) {
        s.step(Controls::pipeMaze(t - 1));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == Controls::pipeMazeTicks));
        // The shared collision and draw list must preserve spawn order.
        auto next = s.nearbyPlants.begin();
        for (unsigned i = 0; i < s.plants.size(); ++i) {
            const auto &plant = s.plants[i];
            if (next != s.nearbyPlants.end() && *next == i) {
                ++next;
                ++visits;
            } else {
                CHECK(plant.cycle == -2);
            }
            if (plant.rim.shooting && plant.cycle == 88 && !s.plantShots.empty()) {
                const auto &shot = s.plantShots.back();
                if (shot.x == plant.rim.x * Body::unit + 9 * plant.yaw / 4) {
                    bool inverted = plant.rim.direction == Pipe::Down;
                    CHECK(shot.y == (plant.rim.y + (inverted ? 24 : -24)) * Body::unit);
                    down |= inverted;
                    up |= !inverted;
                }
            }
        }
        CHECK(next == s.nearbyPlants.end());
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(up && down && visits * 2 < s.plants.size() * Controls::pipeMazeTicks);
    CHECK(s.atCheckpoint() && !s.transfers && s.coins == 3 && !s.starCoinMask && s.form == Form::Small);
    CHECK(s.player.column() == 3352 && s.player.row() == 480);
    // Collect the first coin in the enclosed shaft, return to the
    // checkpoint through both pipes and carry all three coins to the flag.
    s.restart();
    const auto toggleCapacity = s.toggles.capacity();
    for (unsigned t = 1; t <= pipeStarsTicks; ++t) {
        s.step(pipeStars(t - 1));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == pipeStarsTicks));
        CHECK(s.starCoinMask == (t < 1467 ? 0 : t < 2461 ? 1 : t < 2934 ? 3 : 7));
        CHECK(s.atCheckpoint() == (t >= 2442));
        unsigned transfers = (t >= 917) + (t >= 1332) + (t >= 1625) + (t >= 2005);
        CHECK(s.transfers == transfers);
        CHECK(s.room().address.area == (transfers % 2 ? 2u : 1u));
        CHECK(s.plants.size() == (transfers % 2 ? 5u : 29u));
        CHECK(s.toggles.capacity() == toggleCapacity);
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    }
    CHECK(s.coins == 3 && !s.stomps && s.form == Form::Small && !s.alternateExit());
    CHECK(s.player.column() == 3352 && s.player.row() == 480 && s.goal.timeBonus == 17650);
    return s.room().address;
}

static Address worldCannon(const Cartridge &cart, Address start, unsigned target) {
    using W = WorldCannon;
    const bool spare = start.world == 6;
    const auto controls = spare ? Controls::spareWarp : Controls::warp;
    const unsigned ticks = spare ? Controls::spareWarpTicks : Controls::warpTicks;
    const unsigned enter = spare ? 227 : 169;
    // The approach and centering differ. The barrel animation and flight
    // share the same timeline from the instant the player is inside.
    const unsigned carry = spare ? 297 : 237;
    Level level(cart, start);
    level.preloadNext(cart, normalCourseOrder().size());
    Stage s(level);
    CHECK(s.room().warp && s.room().warp->world == target && !s.canAdvance());
    Resources gpu;
    Models models(cart, gpu, level);
    auto checkDraw = [&] {
        for (auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
    };
    // The rim supports a landing without claiming a player who released Down.
    for (unsigned i = 0; i < enter + 11; ++i) {
        auto input = controls(i);
        input.vertical = 0;
        s.step(input);
        s.dirty.clear();
    }
    CHECK(s.warp.phase == W::Free && !s.cleared());
    s.restart();
    unsigned clock = 0;
    for (unsigned t = 1; t <= ticks; ++t) {
        s.step(controls(t - 1));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == ticks));
        if (t == enter) {
            CHECK(s.warp.phase == W::Center && s.player.row() == 408);
            clock = s.remainingFixed();
        }
        if (t >= enter) {
            CHECK(clock && clock == s.remainingFixed());
        }
        if (t == carry) {
            CHECK(s.warp.phase == W::Carry && s.player.column() == 408 && s.player.row() == 440);
        }
        if (t == carry + 53) {
            CHECK(W::extension(s.warp.pose()) == 48);
        }
        if (t == carry + 178) {
            CHECK(W::pitch(s.warp.pose()) == 0x11c00 && W::tilt(s.warp.pose()) == -0x4000);
        }
        if (t == carry + 225) {
            CHECK(W::tilt(s.warp.pose()) == -0x2000);
        }
        if (t == carry + 241) {
            CHECK(s.warp.phase == W::Flight && s.player.vx == 8190 && s.player.vy == -11584);
        }
        if (t == carry + 367) {
            CHECK(s.warp.phase == W::Hidden && s.player.column() == 659 && s.player.row() == 236);
        }
        checkDraw();
    }
    CHECK(s.canAdvance() && s.camera().wipePhase() == g3::Camera::blackPhase);
    s.form = Form::Fire;
    s.coins = 48;
    s.extraLives = 2;
    CHECK(s.advance() && s.warp.phase == W::Free && !s.cleared() && !s.room().warp);
    const auto &dest = s.room().address;
    CHECK(dest.world == target && dest.course == 1 && dest.area == 1);
    CHECK(s.form == Form::Fire && s.coins == 48 && s.extraLives == 2 && !s.camera().wipePhase());
    checkDraw();
    return start;
}

// The normal exits in 7-4, 7-5 and 7-6 form a loop. The second lap
// collects the same eight Star Coins and another forty regular coins.
static void revisitCourses(const Cartridge &cart) {
    Resources gpu;
    CourseSession live(cart, gpu, std::make_unique<Level>(cart, Address{7, 4, 1}));
    auto &s = live.stage;
    std::optional<FrameChanges> changes(std::in_place, s.room().terrain);
    struct Visit {
        Controls (*controls)(unsigned);
        unsigned ticks, mask, total;
    };
    constexpr Visit loop[]{{Controls::skySpin, Controls::skySpinTicks, 7, 3},
                           {Controls::bombBattery, Controls::bombBatteryTicks, 5, 5},
                           {Controls::skyVine, Controls::skyVineTicks, 7, 8}};
    for (unsigned lap = 0; lap < 2; ++lap) {
        unsigned slot = 4;
        for (auto v : loop) {
            CHECK(s.room().address.world == 7 && s.room().address.course == slot++);
            CHECK(s.rememberedStars() == (lap ? v.mask : 0u) && !s.starCoinMask);
            for (unsigned t = 0; t < v.ticks; ++t) {
                s.step(v.controls(t));
                CHECK(!s.deaths && s.cleared() == (t + 1 == v.ticks));
                if (lap) {
                    CHECK(s.totalStars() == 8 && !s.movingCoins);
                }
                for (const auto &actor : live.models->draw(s, s.camera())) {
                    CHECK(gpu.coverage.valid(actor));
                }
                s.dirty.clear();
            }
            CHECK(s.starCoinMask == v.mask && s.totalStars() == (lap ? 8u : v.total));
            gpu = Resources{};
            CHECK(live.advance(cart, gpu, changes, true));
            CHECK(s.completedStars == (lap ? 8u : v.total));
        }
        CHECK(s.coins == 40 * (lap + 1) && s.rememberedStars() == 7);
    }
}

// The linked model bank can hide a missing pose in a standalone course.
// Replay the same inputs with only the current course resident, including
// every handoff, and compare the simulation with the preloaded reference.
static void liveCampaign(const Cartridge &cart) {
    Address start{1, 1, 1};
    Level chain(cart, start);
    chain.preloadNext(cart, normalCourseOrder().size() - 1);
    Stage reference(chain);
    Resources gpu;
    CourseSession live(cart, gpu, std::make_unique<Level>(cart, start));
    auto &s = live.stage;
    const Course *room = &s.room();
    std::optional<FrameChanges> changes(std::in_place, room->terrain);
    unsigned transitions = 0;
    for (unsigned t = 0; t < Controls::rescueRunTicks; ++t) {
        if (Controls::startsNextCourse(t)) {
            gpu = Resources{};
            CHECK(reference.advance() && live.advance(cart, gpu, changes, true));
            room = &s.room();
            ++transitions;
        }
        auto input = Controls::rescueRun(t);
        reference.step(input);
        s.step(input);
        if (room != &s.room()) {
            room = &s.room();
            FrameChanges::enter(changes, room->terrain);
        }
        const auto &expected = reference.room();
        CHECK(room->address.world == expected.address.world && room->address.course == expected.address.course &&
              room->address.area == expected.address.area && room->viewId == expected.viewId);
        CHECK(s.player.x == reference.player.x && s.player.y == reference.player.y &&
              s.player.vx == reference.player.vx && s.player.vy == reference.player.vy);
        CHECK(s.form == reference.form && s.storedPower() == reference.storedPower() && s.coins == reference.coins &&
              s.extraLives == reference.extraLives && s.completedStars == reference.completedStars &&
              s.starCoinMask == reference.starCoinMask && s.remainingFixed() == reference.remainingFixed());
        auto view = s.camera(), other = reference.camera();
        CHECK(view.x == other.x && view.y == other.y && s.cleared() == reference.cleared());
        auto frame = changes->prepare(*live.models, s, view, !s.dirty.empty());
        for (const auto &actor : frame.actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
        reference.dirty.clear();
    }
    CHECK(transitions == 48 && !s.deaths && s.cleared() && !s.nextAddress() && s.totalStars() == 52);
    CHECK(s.completedStars + std::popcount(s.starCoinMask) == 52);
}

static void ridgeStarsRoute(const Cartridge &cart) {
    Level level(cart, {1, 4, 1});
    auto *bonus = level.destination(2, 0);
    CHECK(bonus && bonus->sandSwitches.size() == 1 && bonus->sandSwitches[0].hidden && bonus->sandSwitches[0].blue);
    const auto &tiles = bonus->terrain.cells;
    CHECK(tiles[26][28] == 0x50 && tiles[25][22] == 0x22);
    Stage s(level);
    CHECK(s.form == Form::Small && s.storedPower() == Reward::None);
    for (unsigned t = 1; t <= ridgeStarsTicks; ++t) {
        s.step(ridgeStars(t - 1));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t == ridgeStarsTicks));
        if (t == 1423) {
            CHECK(s.room().address.area == 3 && s.starCoinMask == 1 && s.form == Form::Mini);
        } else if (t == 2860) {
            const auto &field = s.room().terrain.cells;
            CHECK(!field[29][129] && !field[29][130] && s.form == Form::Super);
        } else if (t == 3265) {
            CHECK(&s.room() == bonus && s.sandButtons.front().revealed && tiles[26][28] == 0x18 && !s.blueActive);
        } else if (t == 3491) {
            CHECK(s.blueActive && tiles[25][22] == 0x50 && tiles[28][8] == 0x22);
        } else if (t == 3640) {
            CHECK(s.starCoinMask == 3 && s.blueActive);
        } else if (t == 4000) {
            CHECK(s.pipe() != Pipe::None && s.blueActive);
        } else if (t == 4100) {
            // Leaving before expiry restores the coin steps but keeps the spent block.
            CHECK(s.room().address.area == 1 && !s.blueActive && tiles[25][22] == 0x22 && tiles[26][28] == 0x18);
        } else if (t == 4507 || t == 4620) {
            CHECK(s.crouched && s.form == Form::Super && s.starCoinMask == (t == 4507 ? 3 : 7));
        }
    }
    CHECK(s.transfers == 4 && s.form == Form::Super && s.starCoinMask == 7);
    s.restart();
    CHECK(tiles[26][28] == 0x50 && tiles[25][22] == 0x22 && !s.starCoinMask);
}

static void skyStarsRoute(const Cartridge &cart) {
    Level level(cart, {1, 5, 1});
    auto *bonus = level.destination(2, 2);
    CHECK(bonus && bonus->springBonus() && bonus->springs.size() == 13);
    CHECK(bonus->mushrooms.size() == 1 && bonus->mushrooms.front().travels);
    CHECK(bonus->entranceZones.size() == 6 && !level.destination(1, 4));
    for (auto &zone : bonus->entranceZones) {
        CHECK(zone.standing && zone.area == 1 && zone.entry == 4);
        CHECK(level.destination(zone.area, zone.entry, zone.standing));
    }
    Stage s(level);
    bool carried = false;
    for (unsigned t = 0; t < skyStarsTicks; ++t) {
        s.step(skyStars(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == skyStarsTicks));
        CHECK((&s.room() == bonus) == (t >= 1298 && t < 1990));
        if (&s.room() == bonus) {
            carried |= s.player.grounded && s.mushrooms.front().moving() && s.player.vx > 3 * Body::unit;
            CHECK(s.starCoinMask == (t < 1827 ? 3u : 7u));
        } else if (t == 1990) {
            CHECK(s.sideExits == 1 && s.player.column() == 3432 && s.player.row() == 544);
            CHECK(!s.atCheckpoint() && s.starCoinMask == 7);
        }
    }
    CHECK(carried && s.transfers == 1 && s.sideExits == 1 && s.atCheckpoint());
    CHECK(s.coins == 23 && s.starCoinMask == 7 && s.goal.points == 1000 && s.goal.timeBonus == 16950);
}

static void desertStarsRoute(const Cartridge &cart) {
    Level level(cart, {2, 1, 1});
    Stage s(level);
    // Clean USA boot, DS frames 36111..38491 inclusive. Restoring
    // a savestate can shorten the pipe transition by one update.
    // Subtract the 57 coins from World 1 in the reference trace.
    std::uint32_t hash = 2166136261u;
    for (unsigned t = 0; t < desertStarsTicks; ++t) {
        s.step(desertStars(t));
        hash = towerSample(hash, s);
        if (t == 1124) {
            CHECK(s.player.grounded && !s.onBoard() && s.player.x == 14173455 && s.player.y == 416 * Body::unit);
        }
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == desertStarsTicks));
        CHECK(s.starCoinMask == (t < 346 ? 0u : t < 660 ? 1u : t < 1115 ? 3u : 7u));
        CHECK(s.room().address.area == (t < 1618 ? 1u : 2u));
    }
    CHECK(s.atCheckpoint() && s.transfers == 1 && !s.stomps && s.form == Form::Small);
    CHECK(hash == 0x9386e481u && s.coins == 21 && s.goal.points == 800 && s.goal.timeBonus == 13100);
}

static void cloudStarsRoute(const Cartridge &cart) {
    Level level(cart, {2, 2, 1});
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    // Jump immediately instead of waiting for the rider to pass the
    // Flower block. The impact knocks down both Lakitu and the cloud.
    for (unsigned t = 0; t < 510; ++t) {
        s.step(t < 503 ? cloudStars(t) : Controls{0, true, true});
        s.dirty.clear();
    }
    CHECK(s.clouds.front().phase == CloudRider::Falling && s.riddenCloud < 0 && s.scatterCoins.empty());
    s.restart();
    // USA cartridge replay from the 2-2 entrance, before rounding to pixels.
    std::uint32_t positions = 2166136261u, coins = positions;
    for (unsigned t = 1; t <= cloudStarsTicks; ++t) {
        s.step(cloudStars(t - 1));
        coins = (coins ^ s.coins) * 16777619u;
        positions = ((positions ^ s.player.x) * 16777619u ^ s.player.y) * 16777619u;
        for (const auto &actor : models.draw(s, s.camera())) {
            CHECK(gpu.coverage.valid(actor));
        }
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t == cloudStarsTicks));
        CHECK(s.form == (t < 219 ? Form::Small : t < 635 ? Form::Super : Form::Fire));
        CHECK((s.riddenCloud >= 0) == (t >= 919 && t < 1889));
        CHECK(s.starCoinMask == (t < 1469 ? 0 : t < 2114 ? 1 : t < 3301 ? 3 : 7));
        CHECK(s.atCheckpoint() == (t >= 2398));
        bool bonus = t >= 2930 && t < 3589;
        CHECK(s.room().address.area == (bonus ? 2u : 1u) && s.room().viewId == unsigned(bonus));
        CHECK(s.transfers == unsigned((t >= 2930) + (t >= 3589)));
        if (t == 2040) {
            CHECK(!s.player.grounded && s.player.row() == 919 && s.player.vy == 0x3c80);
        }
        if (t == 950) {
            // First floor contact and steering, checked with the USA cartridge.
            CHECK(s.player.column() == 1544 && s.player.row() == 795);
        }
        if (t == 890) {
            CHECK(s.clouds.front().phase == CloudRider::Following && s.shots.size() == 1);
        }
        if (t == 891) {
            CHECK(s.clouds.front().phase == CloudRider::Empty && s.shots.empty());
            CHECK(s.scatterCoins.size() == 1 && !s.scatterCoins.front().age);
        }
    }
    CHECK(positions == 0x85d3cd91u);
    // Subtract the entrance save's 81 carried coins modulo 100.
    CHECK(coins == 0x08e787eau);
    CHECK(s.coins == 43 && !s.stomps && !s.sideExits && s.scatterCoins.empty());
    CHECK(s.room().goal && !s.room().goal->secret && s.player.column() == 5048 && s.player.row() == 944);
}

static void tideCloudsRoute(const Cartridge &cart) {
    for (bool fall : {false, true}) {
        Level level(cart, {6, 2, 1});
        auto *upper = level.destination(2, 6);
        CHECK(upper && upper->tideClouds() && upper->lifts.size() == 1 && !upper->scrollPath.empty());
        CHECK(upper->cloudSpans.size() == 3 && upper->entranceZones.size() == 11);
        CHECK(upper->flyingRow.size() == 128);
        unsigned lives = 0;
        for (int i = 0; i < 128; ++i) {
            auto block = upper->flyingRow[i];
            CHECK(block.x == 520 + i * 16 && block.y == 320);
            lives += block.life;
        }
        CHECK(lives == 8);
        Stage s(level);
        unsigned back = fall ? 2392 : 5237;
        for (unsigned t = 0; t < tideCloudsTicks; ++t) {
            s.step(fall && t >= 2240 ? Controls{1, true} : tideClouds(t));
            s.dirty.clear();
            CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == tideCloudsTicks));
            CHECK((&s.room() == upper) == (t >= 2102 && t < back));
            CHECK(s.flyingRow.size() <= 34);
            if (t == 2102) {
                CHECK(s.player.column() == 88 && s.sideExits == 1 && s.transfers == 1);
            } else if (t == back) {
                CHECK(s.room().tideCourse() && s.room().viewId == 1 && s.flyingRow.empty() && !s.nextFlyingBlock);
                if (fall) {
                    CHECK(s.player.column() == 1912 && s.sideExits == 2 && s.transfers == 1);
                    break;
                }
                CHECK(s.player.column() == 2672 && s.sideExits == 1 && s.transfers == 2);
            } else if (t == 2548) {
                CHECK(s.coins == 23 && !s.extraLives && !s.flyingRow.empty());
            } else if (t == 2922) {
                CHECK(s.extraLives == 1 && s.player.grounded);
            } else if (t == 4802) {
                CHECK(s.nextFlyingBlock == 128 && s.flyingRow.empty() && s.player.row() == 400);
            }
        }
        if (!fall) {
            CHECK(s.atCheckpoint() && s.transfers == 3 && s.coins == 30 && s.extraLives == 1);
            CHECK(s.goal.timeBonus == 17350 && s.goal.points == 1000);
        }
    }
}

static void openingVineRoute(const Cartridge &cart) {
    // Take both return zones from a fresh start. A fall at the far
    // edge skips the pipe, while the inner gap permits all three coins.
    for (bool far : {false, true}) {
        Level level(cart, {1, 1, 1});
        const auto &main = level.start();
        CHECK(main.vineBlock && main.entranceZones.size() == 1 && main.entranceZones.front().climbing);
        auto *upper = level.destination(2, 0);
        CHECK(upper && upper->vineRoom() && upper->ring && upper->cloudSpans.size() == 5);
        CHECK(upper->entranceZones.size() == 2 && level.destination(1, 1, true) == &main);
        CHECK(level.destination(1, 7, true) == &main);
        Stage s(level);
        const unsigned back = far ? 2065 : 2080;
        for (unsigned t = 0; t < openingVineTicks; ++t) {
            s.step(far && t >= 1918 ? Controls{1, true} : openingVine(t));
            s.dirty.clear();
            CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == openingVineTicks));
            CHECK((&s.room() == upper) == (t >= 1332 && t < back));
            if (t == 1066) {
                CHECK(s.net.vine && s.net.tip == 352);
            } else if (t == 1210) {
                CHECK(s.net.active && s.player.row() == 283);
            } else if (t == 1332) {
                CHECK(s.net.entrance == 155 && s.sideExits == 1);
            } else if (t == 1757) {
                CHECK(s.ring.active() && s.ring.collected == 0xff && s.ring.rewardDelay == 36);
            } else if (t == back) {
                CHECK(&s.room() == &main && s.sideExits == 2 && s.player.column() == (far ? 3032 : 2424));
                // The last cloud holds three more coins beyond the inner gap.
                CHECK(s.coins == (far ? 27u : 24u) && s.form == Form::Fire && s.starCoinMask == 1);
                if (far) {
                    break;
                }
            }
        }
        if (!far) {
            CHECK(s.transfers == 2 && s.sideExits == 2 && s.coins == 40 && s.starCoinMask == 7);
            CHECK(s.form == Form::Fire && s.stomps == 5 && s.goal.timeBonus == 16750);
        }
    }
}

static void relayStarsRoute(const Cartridge &cart, bool bonus) {
    const auto controls = bonus ? relayBonus : relayStars;
    const unsigned ticks = bonus ? relayBonusTicks : relayStarsTicks;
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart);
    Stage s(level);
    for (unsigned i = 0; i < Controls::starTicks; ++i) {
        s.step(controls(i));
        s.dirty.clear();
    }
    CHECK(s.cleared() && s.starCoinMask == 7 && s.advance());
    CHECK(s.form == Form::Super && s.coins == 32 && s.completedStars == 3);
    for (unsigned i = Controls::starTicks; i < ticks; ++i) {
        const auto t = i - Controls::starTicks;
        s.step(controls(i));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.form == Form::Super && s.cleared() == (i + 1 == ticks));
        CHECK(s.starCoinMask == (t < 498 ? 0u : t < 1517 ? 1u : t < (bonus ? 3468u : 2823u) ? 3u : 7u));
        CHECK((s.room().address.area == 3) == (bonus && t >= 1939 && t < 2372));
        if (bonus && t == 2372) {
            CHECK(s.atCheckpoint() && s.transfers == 2 && s.coins == 56 && s.player.column() == 2896);
        }
        if (t == 1405) {
            CHECK(s.hasShell() && s.player.column() == 2048);
        } else if (t == 1517) {
            CHECK(!s.hasShell() && s.pound.phase == GroundPound::Phase::Break);
        }
    }
    CHECK(s.atCheckpoint() && s.transfers == (bonus ? 3u : 1u) && s.room().address.area == 2 && s.room().viewId == 1);
    CHECK(s.alternateExit() && s.totalStars() == 6 && s.coins == (bonus ? 60u : 56u) && s.stomps == 1);
    CHECK(s.goal.points == 200 && s.goal.timeBonus == (bonus ? 16200 : 16400));
}

static void castleStarsClearRoute(const Cartridge &cart) {
    Level level(cart, {1, 8, 1});
    Stage s(level);
    for (unsigned t = 0; t < castleStarsClearTicks; ++t) {
        s.step(castleStarsClear(t));
        s.dirty.clear();
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == castleStarsClearTicks));
        CHECK(s.starCoinMask == (t < 1426 ? 0u : t < 2070 ? 1u : t < 2520 ? 3u : 7u));
        CHECK(s.room().address.area == (t < 2316 ? 1u : t < 2821 ? 2u : t < 3377 ? 1u : 3u));
    }
    CHECK(s.atCheckpoint() && s.transfers == 2 && s.doors == 1 && s.stomps == 2);
    CHECK(s.coins == 20 && s.goal.timeBonus == 21500 && s.player.column() == 1288 && s.player.row() == 464);
}

static void courseCoverage(const Cartridge &cart) {
    tideCloudsRoute(cart);
    openingVineRoute(cart);
    relayStarsRoute(cart, false);
    relayStarsRoute(cart, true);
    castleStarsClearRoute(cart);
    ridgeStarsRoute(cart);
    skyStarsRoute(cart);
    desertStarsRoute(cart);
    cloudStarsRoute(cart);
    skewerRetry(cart);
    reserveRoute(cart);
    fireRoute(cart);
    coinBrickRoute(cart);
    auto clears = driftRun(cart);
    for (auto exit : hauntRun(cart)) {
        clears.push_back(exit);
    }
    snowBlockContacts(cart);
    snowRoute(cart, false);
    clears.push_back(snowRoute(cart, true));
    frostRetry(cart);
    frostSecretRoute(cart);
    frostRoute(cart, false);
    clears.push_back(frostRoute(cart, true));
    winterHouseRooms(cart);
    manorSecretRoute(cart);
    drainSecretRoute(cart);
    relaySecretRoute(cart);
    towerPassageRoute(cart);
    boardContacts(cart);
    boardThrowRoute(cart);
    wheelBonusRoute(cart);
    doorDetours(cart);
    skywayStarRoute(cart);
    skywaySecretRoute(cart);
    manorStarsRoute(cart);
    tower5Retry(cart);
    tower5Route(cart, false);
    clears.push_back(tower5Route(cart, true));
    // Collecting all three Star Coins still counts as one course.
    tower5Route(cart, false, true);
    tower5Route(cart, true, true);
    glideRetry(cart);
    glideRoute(cart, false);
    clears.push_back(glideRoute(cart, true));
    manorRoute(cart, false);
    clears.push_back(manorRoute(cart, true));
    iceGateRoute(cart);
    capsRetry(cart);
    capsRoute(cart, false);
    clears.push_back(capsRoute(cart, true));
    peteyRoute(cart, false);
    clears.push_back(peteyRoute(cart, true));
    cliffRoute(cart, false);
    clears.push_back(cliffRoute(cart, true));
    tideRoute(cart, false);
    clears.push_back(tideRoute(cart, true));
    tower6Route(cart, false);
    clears.push_back(tower6Route(cart, true));
    tower6Retry(cart);
    forestRoute(cart, false);
    clears.push_back(forestRoute(cart, true));
    forestRetry(cart);
    firebarsRoute(cart, false);
    clears.push_back(firebarsRoute(cart, true));
    firebarsRetry(cart);
    for (bool water : {false, true}) {
        lateWorldSix(cart, water, false);
        clears.push_back(lateWorldSix(cart, water, true));
        lateWorldSixRetry(cart, water);
    }
    spinCliffsRoute(cart, false);
    clears.push_back(spinCliffsRoute(cart, true));
    spinCliffsRetry(cart);
    tankRoute(cart, false);
    clears.push_back(tankRoute(cart, true));
    tankRetry(cart);
    graveyardRoute(cart, false);
    clears.push_back(graveyardRoute(cart, true));
    graveyardRetry(cart);
    graveyardBonus(cart);
    cisternRoute(cart, false);
    clears.push_back(cisternRoute(cart, true));
    cisternRetry(cart);
    crusherTowerRoute(cart, false);
    clears.push_back(crusherTowerRoute(cart, true));
    crusherTowerStars(cart);
    crusherTowerRetry(cart);
    morayRoute(cart, false);
    clears.push_back(morayRoute(cart, true));
    morayRetry(cart);
    scuttleRoute(cart, false);
    clears.push_back(scuttleRoute(cart, true));
    scuttleRetry(cart);
    scuttleStar(cart);
    dryCastleRoute(cart, false);
    clears.push_back(dryCastleRoute(cart, true));
    dryCastleStars(cart);
    dryCastleRetry(cart);
    balanceRoute(cart, false);
    balanceRoute(cart, false, true);
    clears.push_back(balanceRoute(cart, true));
    balanceRetry(cart);
    volcanoRoute(cart, false);
    clears.push_back(volcanoRoute(cart, true));
    volcanoRetry(cart);
    brigadeRoute(cart, false);
    clears.push_back(brigadeRoute(cart, true));
    brigadeRetry(cart);
    eruptionRoute(cart, false);
    clears.push_back(eruptionRoute(cart, true));
    eruptionRetry(cart);
    snakeRoute(cart, false);
    clears.push_back(snakeRoute(cart, true));
    snakeRetry(cart);
    mirrorRoom(cart);
    burnerRoom(cart);
    castleLoops(cart);
    castleMaze(cart);
    castleRescue(cart, false);
    clears.push_back(castleRescue(cart, true));
    // The boss room may be in a different area of the same map slot.
    CHECK(std::ranges::equal(clears, normalCourseOrder(), [](Address actual, MapCourse expected) {
        return actual.world == expected.world && actual.course == expected.course;
    }));
    // Optional map exits have their own replays and never change rescue-run.
    clears.push_back(tornadoRoute(cart));
    clears.push_back(swingRoute(cart));
    swampSecretRoute(cart);
    clears.push_back(swampRoute(cart));
    clears.push_back(cloudClimbRoute(cart));
    clears.push_back(eelCrossingRoute(cart));
    clears.push_back(wigglerTrailRoute(cart));
    lagoonStarsRoute(cart);
    bombPassageRoute(cart);
    bombStarsRoute(cart);
    clears.push_back(bombBridgesRoute(cart));
    clears.push_back(bombBatteryRoute(cart));
    clears.push_back(thunderCastleRoute(cart));
    clears.push_back(swingCastleRoute(cart));
    clears.push_back(frameTowerRoute(cart));
    clears.push_back(turntableHouseRoute(cart));
    clears.push_back(fingerHouseRoute(cart));
    clears.push_back(skyPipesRoute(cart));
    clears.push_back(waveRideRoute(cart));
    clears.push_back(steerRoute(cart));
    clears.push_back(cloudRailsRoute(cart));
    clears.push_back(skyRailsRoute(cart));
    clears.push_back(stoneTowerRoute(cart));
    clears.push_back(skySpinRoute(cart));
    clears.push_back(skyVineRoute(cart));
    clears.push_back(vineWheelsRoute(cart));
    clears.push_back(deepSwampRoute(cart));
    clears.push_back(brickRoute(cart));
    clears.push_back(pulseCapsRoute(cart));
    clears.push_back(iceFieldsRoute(cart));
    clears.push_back(spinRiverRoute(cart, false));
    spinRiverRoute(cart, true);
    clears.push_back(sharkRoute(cart));
    clears.push_back(striderRoute(cart));
    clears.push_back(jumpingFishRoute(cart));
    clears.push_back(pipeMazeRoute(cart));
    clears.push_back(worldCannon(cart, {1, 9, 1}, 5));
    clears.push_back(worldCannon(cart, {2, 10, 1}, 5));
    clears.push_back(worldCannon(cart, {3, 10, 1}, 6));
    clears.push_back(worldCannon(cart, {4, 11, 1}, 7));
    clears.push_back(worldCannon(cart, {5, 11, 1}, 8));
    // There is no map node for this room. Verify it by direct selection
    // and keep it out of the five mapped cannon exits.
    const auto mapped = clears.size();
    clears.push_back(worldCannon(cart, {6, 12, 1}, 8));
    auto room = std::make_unique<Course>();
    unsigned slots = 0, loaded = 0, verified = 0;
    for (unsigned world = 1; world <= 8; ++world) {
        unsigned courses = 0, areas = 0, exits = 0;
        for (unsigned c = 1; auto count = Address::areaCount(world, c); ++c) {
            ++courses;
            for (unsigned a = 1; a <= count; ++a) {
                Address at{world, c, a};
                CHECK(at.index() == loaded + areas);
                cart.load(at, *room);
                ++areas;
            }
            exits += std::ranges::any_of(clears, [&](Address at) { return at.world == world && at.course == c; });
        }
        std::cout << "world=" << world << " loaded_areas=" << areas << " course_slots=" << courses
                  << " verified_clears=" << exits << " unverified=" << courses - exits << '\n';
        slots += courses;
        loaded += areas;
        verified += exits;
    }
    CHECK(slots == 86 && loaded == 176 && verified == slots && verified == clears.size() && mapped == 85);
    std::cout << "route=rescue-run warp_courses=5 optional_courses=31 spare_courses=1 mapped_clears=" << mapped
              << " loaded_areas=" << loaded << " course_slots=" << slots
              << " verified_clears=" << verified << " unverified=" << slots - verified
              << '\n';
}

static void wheelsRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 11);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned i = 0; i < Controls::oasisRunTicks; ++i) {
        if (Controls::startsNextCourse(i)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::wheelsRun(i));
        s.dirty.clear();
    }
    CHECK(Controls::startsNextCourse(Controls::oasisRunTicks) && s.advance());
    CHECK(s.room().wheelRoom() && s.wheels.size() == 5 && s.room().jumpBoard);
    CHECK(s.completedStars == 14 && s.coins == 8 && s.extraLives == 3);
    auto textures = gpu.textures.size(), palettes = gpu.palettes.size();
    std::uint32_t hash = 2166136261u, scroll = hash, positions = hash;
    unsigned hands = 0;
    // USA clean boot, frames 52682..57256. The first independent
    // sample of the boss position is six ticks after the room change.
    for (unsigned t = 0; t < Controls::wheelsTicks; ++t) {
        s.step(Controls::wheelsRun(Controls::oasisRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        if (t >= 3471) {
            positions = ((positions ^ s.boss.body.x) * 16777619u ^ s.boss.body.y) * 16777619u;
        }
        CHECK(!s.deaths && s.cleared() == (t + 1 == Controls::wheelsTicks));
        CHECK(s.atCheckpoint() == (t >= 2361));
        hands += s.hanging;
        if (t == 2141) {
            CHECK(s.jumpBoard.scale() == 0x200 && s.player.vx == 0);
        } else if (t == 2149) {
            CHECK(s.player.vy == -0x4400 && !s.jumpBoard.timer);
        } else if (t == 2238) {
            CHECK(s.room().squareRoom() && s.squares.size() == 8 && s.toggles.size() == 3 && !s.liftFlags);
            CHECK(view.x == 1792 && view.y == 800);
        } else if (t == 2496 || t == 2953) {
            CHECK(s.liftFlags == (t == 2496 ? 1u : 3u));
        } else if (t == 3464 || t == 3465) {
            CHECK(view.x == 256 && view.y == 320);
            CHECK(s.room().address.area == (t == 3464 ? 1u : 3u));
        } else if (t == 3813 || t == 4030) {
            CHECK(s.boss.damage == (t == 3813 ? 0x30u : 0x90u));
            CHECK(s.player.vy == (t == 3813 ? -0x4000 : 0x6000));
        }
        for (auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x7417456du && scroll == 0xdb2dae55u && positions == 0x3e493e45u);
    CHECK(hands && s.transfers == 2 && s.doors == 1 && s.room().address.area == 3);
    CHECK(s.boss.phase == TowerBoss::Gone && s.stomps == 2 && s.ticks == 4053);
    CHECK(s.goal.timeBonus == 11200 && !s.seconds() && s.coins == 31 && !s.starCoinMask);
    CHECK(s.completedStars == 14 && s.extraLives == 3 && !s.canAdvance());
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    std::cout << "wheels_run_frames=" << Controls::wheelsRunTicks << " wheels_hash=" << std::hex << hash
              << " scroll=" << scroll << " boss_positions=" << positions << std::dec << '\n';

    // Omitting the jump input gives only the low bounce. A fresh
    // attempt must release the board and both activated lift groups.
    s.restart();
    CHECK(!s.atCheckpoint() && !s.liftFlags && s.room().wheelRoom());
    for (unsigned t = 0; t <= 2149; ++t) {
        s.step(t < 2142 ? Controls::wheels(t) : Controls{});
    }
    CHECK(!s.jumpBoard.timer && s.player.vy == -0x2d00);
    s.restart();
    for (unsigned t = 0; t < 2500; ++t) {
        s.step(Controls::wheels(t));
    }
    CHECK(s.atCheckpoint() && s.liftFlags == 1);
    s.player = {1968 * Body::unit, 766 * Body::unit, 0, 4 * Body::unit};
    s.step({});
    CHECK(s.dying());
    for (int t = 0; t < 256 && s.dying(); ++t) {
        s.step({});
    }
    CHECK(!s.dying() && s.room().squareRoom() && s.atCheckpoint() && !s.liftFlags);
    for (int t = 0; t < 60; ++t) {
        s.step({});
    }
    CHECK(s.player.column() == 1824 && s.player.row() == 912 && s.player.grounded);
}

static void oasisRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 10);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned i = 0; i < Controls::drainRunTicks; ++i) {
        if (Controls::startsNextCourse(i)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::oasisRun(i));
        s.dirty.clear();
    }
    CHECK(Controls::startsNextCourse(Controls::drainRunTicks) && s.cleared() && s.advance());
    auto &room = s.room();
    CHECK(room.duneCourse() && room.dunes.size() == 4 && room.sandSwitches.size() == 3);
    CHECK(room.pipePlants.size() == 10 && room.groundPlants.size() == 2);
    for (unsigned id : {0x7c, 0x7d, 0x8c, 0x8d}) {
        for (auto tile : room.terrain.panels[id]) {
            CHECK((tile >> 12) == 13 && (tile & 1023));
        }
    }
    CHECK(std::ranges::any_of(room.pipePlants,
                              [](auto at) { return at.direction == Pipe::Right && at.x == 1248 && at.y == 416; }));
    CHECK(std::ranges::any_of(room.pipePlants,
                              [](auto at) { return at.direction == Pipe::Down && at.x == 1648 && at.y == 656; }));
    CHECK(std::ranges::count(room.walkers, true, &Course::WalkerSpawn::winged) == 2);
    CHECK(s.coins == 6 && s.extraLives == 3 && s.completedStars == 14 && !s.starCoinMask);
    auto hidden = std::ranges::find(room.sandSwitches, true, &Course::SandSwitch::hidden);
    CHECK(hidden != room.sandSwitches.end());
    auto &brick = room.terrain.cells[hidden->y / 16 + 1][hidden->x / 16];
    CHECK(brick == 0x50);
    // USA clean boot frames 48354..51735. The original zooms in on
    // the victory animation starting at tick 3125.
    std::uint32_t hash = 2166136261u, scroll = hash;
    bool sideways = false, flat = false, raised = false, winged = false;
    auto textures = gpu.textures.size(), palettes = gpu.palettes.size();
    for (unsigned t = 0; t < Controls::oasisTicks; ++t) {
        s.step(Controls::oasisRun(Controls::drainRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && s.cleared() == (t + 1 == Controls::oasisTicks));
        winged |= std::ranges::any_of(s.enemies, [](const Stage::Walker &e) { return e.winged; });
        for (auto &a : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(a));
            sideways |= a.swapAxes;
            flat |= !a.spring && a.count == 12 && a.anchor[3] == 0.7f;
            raised |= a.spring && a.count == 156 && a.scaleY == 96.f;
        }
        if (t == 1929) {
            CHECK(brick == 0x18 && s.dirty.size() == 1);
        }
        if (t == 1980) {
            CHECK(s.player.vx == -0x2400 && s.player.vy == -0x3700);
        }
        if (t == 2296) {
            for (const auto &plant : s.groundPlants) {
                CHECK(plant.base.y == 384 * Body::unit);
            }
            CHECK(s.onBoard() && s.player.grounded && s.player.vy == 0);
        }
        if (t == 3124) {
            CHECK(hash == 0xd284583cu && scroll == 0xe3de3505u);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x98232fd4u && scroll == 0xbc072539u);
    CHECK(sideways && flat && raised && winged);
    CHECK(gpu.textures.size() == textures && gpu.palettes.size() == palettes);
    CHECK(s.stomps == 5 && s.coins == 8 && s.atCheckpoint() && !s.transfers && !s.sideExits);
    CHECK(s.goal.points == 400 && s.goal.timeBonus == 16750 && s.completedStars == 14 && s.extraLives == 3);
    std::cout << "oasis_run_frames=" << Controls::oasisRunTicks << " oasis_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << '\n';
    s.restart();
    CHECK(brick == 0x50 && !s.atCheckpoint() && !s.cleared());
    for (auto &sw : s.sandButtons) {
        CHECK(!sw.revealed && !sw.contacts && !sw.remaining);
    }
    for (auto &d : s.dunes) {
        CHECK(!d.fraction);
    }
}

static void chuteRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 9);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned t = 0; t < Controls::cloudRunTicks; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::chuteRun(t));
        s.dirty.clear();
    }
    CHECK(s.cleared() && s.advance());
    CHECK(s.room().sewerCourse() && s.room().address.area == 1 && !s.room().slideChute);
    CHECK(s.coins == 87 && s.completedStars == 14 && s.extraLives == 2 && !s.starCoinMask);
    // Original USA game, clean boot, frames 42142..44251 inclusive.
    // Check fixed-point motion, counters and both camera axes every tick.
    std::uint32_t hash = 2166136261u, scroll = 2166136261u;
    std::uint32_t aim = 2166136261u;
    constexpr unsigned impacts[] = {393, 403, 413, 431, 442};
    for (unsigned t = 0; t < Controls::sewerTicks; ++t) {
        s.step(Controls::sewerRun(Controls::cloudRunTicks + t));
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        CHECK(!s.deaths && !s.cleared() && !s.stomps);
        CHECK(s.slideHits == std::ranges::count_if(impacts, [t](auto hit) { return t >= hit; }));
        CHECK(s.slideChain() == (t < 501 ? s.slideHits : 0u));
        CHECK(s.atCheckpoint() == (t >= 2090));
        CHECK(s.sideExits == unsigned(t >= 2027));
        if (t >= 1530 && t <= 1983) {
            aim = (aim ^ std::uint32_t(s.groundPlants[0].yaw)) * 16777619u;
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (t == 243) {
            auto &room = s.room();
            CHECK(room.slideChute && room.address.area == 2 && room.find(room.spawnId)->slideEntry());
            CHECK(room.manholes.size() == 4 && room.gates.size() == 10 && room.arrows.size() == 6);
            CHECK(s.transfers == 1 && s.player.vy == 1 && s.ticks == 99);
            CHECK(view.wipePhase() == g3::Camera::blackPhase);
        } else if (t == 389 || t == 890) {
            CHECK(s.slipping && s.player.vx == (t == 389 ? 16384 : -16384));
            CHECK(s.slideTurn()[0] == 2896 && s.slideTurn()[1] == -2896);
            CHECK(std::ranges::count(s.openManholes, true) == int(t == 890));
        } else if (t == 925) {
            CHECK(!s.slipping && !s.player.vx && s.gateAges[1] > 0 && s.gateAges[1] < Stage::gateOpen);
        } else if (t == 964) {
            CHECK(s.gateAges[1] == Stage::gateOpen && s.player.vx < 0);
        } else if (t + 1 == Controls::chuteTicks) {
            CHECK(hash == 0x025a053eu && scroll == 0xe5c43305u);
            CHECK(s.ticks == 786 && s.seconds() == 483 && !s.gateAges[1] && !s.atCheckpoint());
            CHECK(s.swoopers.size() == 1 && s.groundPlants.size() == 1 && s.room().plantHeads.size() == 90);
            std::cout << "chute_run_frames=" << Controls::chuteRunTicks << " chute_hash=" << std::hex << hash
                      << " scroll=" << scroll << std::dec << '\n';
        } else if (t == 1038 || t == 1070) {
            const auto &bat = s.swoopers[0];
            CHECK(bat.phase == (t == 1038 ? Swooper::Turn : Swooper::Rise));
            CHECK(bat.body.x == (t == 1038 ? 2457600 : 2557952) && bat.body.y == (t == 1038 ? 3720448 : 3847424));
        } else if (t == 1202 || t == 1230 || t == 1258) {
            CHECK(s.pound.cover && std::ranges::count(s.openManholes, true) == 2 + int(t - 1202) / 28);
        } else if (t == 1577) {
            CHECK(s.gateAges[2] == 1 && !s.player.vx);
        } else if (t == 1690) {
            CHECK(s.gateAges[8] == 2 && s.player.vy < 0);
        } else if (t == 1983) {
            CHECK(s.ticks == 1763 && s.player.column() == 1423 && s.room().sideExits.size() == 1);
        } else if (t >= 1984 && t <= 2061) {
            CHECK(s.ticks == 1764 && view.iris() == (t < 2061));
            if (t == 2027) {
                CHECK(!view.irisRadius() && s.room().viewId == 1 && s.room().sideExits.size() == 3);
                CHECK(s.player.column() == 1800 && s.player.row() == 304 && s.gateAges.empty() && s.swoopers.empty());
            }
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x83724955u && scroll == 0x5b96b35fu && aim == 0x641769e1u);
    CHECK(s.transfers == 1 && !s.doors && s.ticks == 1812 && s.seconds() == 460);
    std::cout << "sewer_run_frames=" << Controls::sewerRunTicks << " sewer_hash=" << std::hex << hash
              << " scroll=" << scroll << std::dec << '\n';

    // Return through the left boundary. The covers reset on re-entry,
    // while a fall here must still resume from the other view's flag.
    for (int i = 0; i < 160; ++i) {
        s.step({-1, true});
        auto view = s.camera();
        hash = towerSample(hash, s);
        scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
    }
    CHECK(hash == 0x7c4b8c61u && scroll == 0x629c465fu);
    CHECK(s.sideExits == 2 && s.transfers == 1 && s.room().slideChute && !s.slipping);
    CHECK(s.openManholes.size() == 4 && std::ranges::count(s.openManholes, true) == 0);
    s.player.y = (s.room().top + s.room().height + 100) * Body::unit;
    s.step({});
    CHECK(s.deaths == 1 && s.atCheckpoint() && !s.sideExits && !s.transfers && s.seconds() == 500);
    CHECK(s.room().viewId == 1 && s.player.column() == 1800 && s.player.row() == 304);
    s.restart();
    CHECK(!s.atCheckpoint() && !s.transfers && !s.slideHits && !s.slipping && s.room().address.area == 1);
    CHECK(s.coins == 87 && s.completedStars == 14 && s.extraLives == 2);
    for (unsigned t = 0; t <= 243; ++t) {
        s.step(Controls::chute(t));
    }
    CHECK(s.room().slideChute && std::ranges::count(s.openManholes, true) == 0);
    CHECK(s.gateAges.size() == 10 && !s.gateAges[1]);

    // Alternate DS inputs. Miss the jump over the bat, or walk across
    // the lowered gate into the plant. Include the freeze and death arc.
    for (bool bat : {true, false}) {
        s.restart();
        hash = 2166136261u;
        for (unsigned t = 0; t < (bat ? 1380u : 1730u); ++t) {
            auto input = Controls::sewer(t);
            if (bat && t >= Controls::chuteTicks) {
                input = {t < 1076 ? -1 : 1, true};
            } else if (!bat && t >= 1625) {
                input = {1, true};
            }
            s.step(input);
            CHECK(s.dying() == (t >= (bat ? 1317u : 1664u)));
            hash = towerSample(hash, s);
        }
        CHECK(hash == (bat ? 0x78d6f01au : 0x87e5a5b5u));
    }

    // Three USA cartridge inputs. The faster cadence breaks the surface
    // and re-enters the water. Staying beside the switch instead lets the
    // water cover the entire display, including the last animated row.
    for (unsigned cadence : {26u, 18u, 0u}) {
        s.restart();
        const auto deaths = s.deaths;
        hash = scroll = 2166136261u;
        unsigned end = cadence == 26 ? Controls::floodTicks : cadence ? 3360 : 2980;
        for (unsigned t = 0; t < end; ++t) {
            auto input = Controls::floodRun(Controls::cloudRunTicks + t);
            if (!cadence && t >= 2735) {
                input = {t < 2750 ? -1 : 1, true};
            } else if (cadence == 18 && t >= 2830) {
                input.jump = (t - 2830) % cadence < 8;
            }
            s.step(input);
            auto view = s.camera();
            if (cadence || t >= 2735) {
                hash = towerSample(hash, s);
                scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
            }
            CHECK(s.deaths == deaths && !s.cleared());
            auto draws = models.draw(s, view);
            for (const auto &actor : draws) {
                CHECK(gpu.coverage.valid(actor));
            }
            if (t == 2240) {
                CHECK(s.room().placedCoins.size() == 2 && s.placedCoinMask.none());
                CHECK(s.room().water && s.room().waterSwitch && s.room().water->event == s.room().waterSwitch->event);
                CHECK(s.room().water->alpha == 20 && s.waterLevel() == 672);
            } else if (t == 2255) {
                CHECK(s.coins == 89 && s.placedCoinMask.count() == 2);
            } else if (t == 2737 || t == 2738) {
                CHECK(s.switchContacts == t - 2736 && s.player.row() == 592 && s.player.grounded);
            } else if (t == 2741 || t == 2813 || t == 2964 || t == 2965) {
                CHECK(s.waterLevel() == 672 - int(std::min(t - 2740, 224u)));
                CHECK(!draws.empty() && draws.back().effect == g3::Actor::Effect::Water);
                CHECK(draws.back().count == (!cadence && t >= 2964 ? 6u : 137u * 6));
                if (t == 2813 && cadence == 26) {
                    CHECK(draws.back().flatWaterRows == 9);
                }
            } else if (t == 2830) {
                CHECK(s.swimming == bool(cadence));
            } else if (t == 2893) {
                CHECK(s.swimming == (cadence == 26));
            }
            s.dirty.clear();
        }
        if (cadence == 26) {
            CHECK(hash == 0x26fd2e1du && scroll == 0x2dac988fu);
            CHECK(s.sideExits == 2 && s.room().viewId == 2 && s.coins == 96 && s.ticks == 3049);
            CHECK(!s.room().water && !s.swimming && !s.waterRise && !s.switchContacts);
            std::cout << "flood_run_frames=" << Controls::floodRunTicks << " flood_hash=" << std::hex << hash
                      << " scroll=" << scroll << std::dec << '\n';
            drainExit(s, models, gpu, hash, scroll);
        } else if (cadence) {
            CHECK(hash == 0xfae916dbu && scroll == 0x115a4a73u);
        } else {
            CHECK(hash == 0xb75ea7cau && scroll == 0x321be829u);
            CHECK(s.waterLevel() == 448 && s.player.grounded && !s.swimming);
        }
    }
}

static void cloudRun(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 8);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    for (unsigned t = 0; t < Controls::dunesTicks; ++t) {
        if (Controls::startsNextCourse(t)) {
            CHECK(s.cleared() && s.advance());
        }
        s.step(Controls::cloudRun(t));
        s.dirty.clear();
    }
    CHECK(s.cleared() && s.canAdvance() && s.advance());
    const auto &room = s.room();
    CHECK(room.cloudCourse() && room.address.area == 1 && room.platforms.size() == 6);
    CHECK(s.plants.size() == 2 && room.cloudZones.size() == 1 && room.cloudZones.front().left == 1008 &&
          room.cloudZones.front().right == 4320);
    CHECK(s.mushrooms.size() == 2 && room.cannons.size() == 1);
    CHECK(s.completedStars == 14 && s.coins == 81 && s.extraLives == 2 && !s.starCoinMask);
    // The red pipe is solid in the collision map but its BG2 panel on
    // disk is blank. Its rim and shaft must survive the terrain bake.
    CHECK(room.terrain.cells[56][180] == 0xc8 && room.terrain.panels[0xc8][0] >> 12 == 11);
    CHECK(room.terrain.panels[0xde][0] && room.terrain.panels[0xde][0] != room.terrain.panels[0xc8][0]);

    // USA clean boot, frames 39348..41243. The camera stays at the
    // original 4:3 framing during the DS victory zoom.
    std::uint32_t hash = 2166136261u, scroll = 2166136261u, rider = 2166136261u;
    for (unsigned t = 0; t < Controls::cloudTicks; ++t) {
        CHECK(!s.cleared());
        s.step(Controls::cloudRun(Controls::dunesTicks + t));
        CHECK(!s.deaths);
        hash = towerSample(hash, s);
        auto view = s.camera();
        if (t >= 1639 && t < 1823) {
            CHECK(view.x == 4804 && view.y == 768);
        } else {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        if ((t >= 176 && t <= 807) || (t >= 1256 && t <= 1446)) {
            auto &b = s.clouds.front().body;
            for (int v : {b.x, b.y, b.vx}) {
                rider = (rider ^ std::uint32_t(v)) * 16777619u;
            }
        }
        if (t == 90) {
            CHECK(s.koopas.size() == 3);
            for (auto &enemy : s.koopas) {
                CHECK(enemy.body.grounded);
            }
        } else if (t == 609) {
            CHECK(s.clouds.front().shells[0].state == CloudRider::Shell::Thrown);
            CHECK(s.clouds.front().shells[0].body.vx == 4096 && s.clouds.front().shells[0].body.vy == -12288);
        } else if (t == 807) {
            CHECK(s.clouds.front().phase == CloudRider::Falling && s.stomps == 1 && s.player.vy == -16128);
            CHECK(s.plants[1].extension() == 32);
        } else if (t == 1201 || t == 1359) {
            CHECK(s.onBoard() && s.player.y == (t == 1201 ? 3634746 : 3714430));
        }
        s.dirty.clear();
    }
    CHECK(hash == 0x4bc94868u && scroll == 0x337f2407u && rider == 0xc039e425u);
    CHECK(s.cleared() && !s.canAdvance() && s.atCheckpoint() && s.goal.timeBonus == 18400 && s.goal.points == 100);
    CHECK(!s.transfers && !s.starCoinMask && s.coins == 87 && s.completedStars == 14 && s.extraLives == 2);
    s.restart();
    CHECK(s.coins == 81 && s.completedStars == 14 && !s.stomps && !s.atCheckpoint());
    // Stop on the vertical cannon, launch through the eleven coins and
    // hold Up at the high pipe. Check the transfer and first free steps.
    std::uint32_t bonusHash = 2166136261u;
    for (unsigned t = 0; t <= 1581; ++t) {
        auto input = t < 1138 ? Controls::cloud(t) : Controls{};
        if (t >= 1138 && t < 1190) {
            input.vertical = 1;
        } else if (t >= 1310 && t < 1375) {
            input.vertical = -1;
        }
        s.step(input);
        bonusHash = towerSample(bonusHash, s);
        if (t == 1313) {
            CHECK(s.cannon.phase == Stage::Cannon::Launch && s.camera().y == 570);
        } else if (t == 1349) {
            CHECK(s.camera().y == 352 && s.player.row() == 415 && !s.player.vy);
        } else if (t == 1454) {
            CHECK(s.transfers == 1 && s.room().address.area == 2 && s.camera().y == 560);
        }
        s.dirty.clear();
    }
    CHECK(bonusHash == 0xa06f0193u && s.coins == 98 && !s.deaths && s.player.grounded && s.ticks == 1359);
    std::cout << "cloud_run_frames=" << Controls::cloudRunTicks << " cloud_hash=" << std::hex << hash
              << " bonus_pipe_hash=" << bonusHash << std::dec << '\n';
}

static void desert(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 7);
    Resources gpu;
    Models models(cart, gpu, level);
    Stage s(level);
    unsigned exits = 0;
    for (unsigned i = 0; i < Controls::castleClearTicks; ++i) {
        if (s.cleared() && Controls::startsNextCourse(i)) {
            CHECK(s.advance());
            ++exits;
        }
        s.step(Controls::dunes(i));
        s.dirty.clear();
    }
    CHECK(exits == 6 && s.cleared() && s.canAdvance() && s.advance());
    CHECK(s.room().address.world == 2 && s.room().address.course == 1 && s.room().address.area == 1);
    CHECK(s.coins == 57 && s.extraLives == 2 && s.completedStars == 13 && !s.starCoinMask);
    CHECK(s.lifts.size() == 12 && s.spiked.size() == 13 && s.starCoins.size() == 3);
    CHECK(std::count_if(s.spiked.begin(), s.spiked.end(), [](auto &e) { return e.origin.segments == 1; }) == 1);

    // USA clean-boot replay, DS frames 36111..38467 inclusive. Include
    // the pipe and flag sequence in the fixed-point player state hash.
    std::uint32_t hash = 2166136261u, scroll = 2166136261u;
    for (unsigned i = 0; i < Controls::desertTicks; ++i) {
        CHECK(!s.cleared());
        s.step(Controls::dunes(Controls::castleClearTicks + i));
        CHECK(!s.deaths);
        hash = towerSample(hash, s);
        auto view = s.camera();
        // The DS moves the camera one tick before the room change
        // under black and zooms during the salute. Keep 4:3 throughout.
        if (i == 1593) {
            CHECK(view.wipePhase() == g3::Camera::blackPhase);
        } else if (i >= 2100 && i < 2284) {
            CHECK(view.x == 772 && view.y == 320);
        } else {
            scroll = ((scroll ^ view.x) * 16777619u ^ view.y) * 16777619u;
        }
        for (const auto &actor : models.draw(s, view)) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (i == 447) {
            CHECK(s.onBoard() && s.player.y == 1447685);
        } else if (i == 957) {
            CHECK(s.onBoard() && s.player.x == 12164943);
        } else if (i == 1382) {
            CHECK(s.onBoard() && s.player.row() == 243);
        } else if (i == 1594) {
            CHECK(s.transfers == 1 && s.room().address.area == 2 && s.lifts.empty() && s.spiked.size() == 1);
        }
        s.dirty.clear();
    }
    CHECK(hash == 0xf5580ab1u && scroll == 0x46ca4708u && s.ticks == 2159);
    CHECK(s.cleared() && !s.canAdvance() && s.atCheckpoint() && s.goal.timeBonus == 13100 && s.goal.points == 800);
    CHECK(s.coins == 81 && s.starCoinMask == 1 && s.completedStars == 13 && s.extraLives == 2);
    std::cout << "dunes_frames=" << Controls::dunesTicks << " desert_hash=" << std::hex << hash << std::dec << '\n';

    // Miss the first jump. The head and body must move independently.
    s.restart();
    for (unsigned t = 0; t < 129; ++t) {
        s.step({1, true});
        CHECK(s.dying() == (t == 128));
    }
    CHECK(s.deaths == 1 && s.player.x == 2537538 && s.player.y == 1642624);

    // A later takeoff misses the far edge. Jump while submerged,
    // then press into the wall as the sand pulls the player down.
    s.restart();
    hash = 2166136261u;
    for (unsigned t = 0; t < 825; ++t) {
        auto input = Controls::desert(t);
        if (t >= 637) {
            input.jump = t < 666 || (t >= 712 && t < 749);
        }
        s.step(input);
        hash = towerSample(hash, s);
    }
    CHECK(hash == 0x76a0743bu && s.deaths == 1 && s.player.row() == 443);
}

static void tower(const Cartridge &cart) {
    stairContacts(cart);
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, 6);
    Stage stage(level);
    Resources gpu;
    Models models(cart, gpu, level);
    // The linked courses share topology across animation frames.
    CHECK(gpu.indexCount < gpu.vertexCount);
    std::uint32_t hash = 2166136261u;
    unsigned exits = 0;
    unsigned flags = 0, visible = 0;
    for (unsigned i = 0; i < Controls::ascentTicks; ++i) {
        if (stage.cleared()) {
            CHECK(stage.advance());
            ++exits;
        }
        stage.step(Controls::ascent(i));
        stage.dirty.clear();
        // DS gameplay ticks after removing the three map transitions.
        // The underground detour bypasses the first course's marker.
        if (stage.flag.frame == 1) {
            constexpr unsigned crossings[] = {4538, 7274, 10987};
            CHECK(flags < std::size(crossings) && i == crossings[flags]);
            ++flags;
        }
        CHECK(stage.atCheckpoint() ==
              ((i >= 4538 && i < Controls::relayTicks) || (i >= 7274 && i < Controls::summitTicks) || i >= 10987));
        if (i < Controls::summitTicks) {
            continue;
        }
        CHECK(exits == 3 && stage.room().address.course == 7 && !stage.dying());
        auto actors = models.draw(stage, stage.camera());
        for (const auto &actor : actors) {
            CHECK(gpu.coverage.valid(actor));
        }
        if (stage.flag.frame) {
            ++visible;
            CHECK(std::ranges::any_of(actors, [](auto &actor) { return actor.anchor[3] == 0.15f; }));
        }
        if (i == Controls::summitTicks) {
            CHECK(stage.stones.size() == 49 && stage.dryBones.size() == 3 && actors.size() >= 3);
            CHECK(stage.room().paletteIndex == 1 && stage.room().terrain.palette[0x2010] == 0x3c60);
            CHECK(stage.player.y == 2448 * Body::unit + 768);
        }
        // A2DE tower-entry replay. Include all lift waits, the stomp
        // and the Star Coin, independent of the graphics backend.
        hash = towerSample(hash, stage);
        if (i + 1 == Controls::towerTicks) {
            CHECK(hash == 0x57b152c0u && stage.stomps == 1 && stage.coins == 96 && stage.starCoinMask == 1);
        }
    }
    CHECK(hash == 0xd205cfb3u && stage.stomps == 1 && stage.coins == 99 && stage.starCoinMask == 5);
    CHECK(flags == 3 && visible == 112 && stage.seconds() == 438);
    CHECK(!stage.deaths && !stage.cleared() && !stage.canAdvance() && stage.completedStars == 7 &&
          stage.extraLives == 1);
    // A fall past the room boundary retries immediately. The first Star
    // Coin was banked at the flag. The high coin must reappear.
    stage.player.y = (stage.room().top + stage.room().height + 100) * Body::unit;
    stage.step({});
    CHECK(!stage.dying() && stage.deaths == 1 && stage.atCheckpoint() && stage.seconds() == 500);
    CHECK(stage.player.column() == 344 && stage.player.row() == 1344 && stage.coins == 99 && stage.starCoinMask == 1);
    CHECK(std::ranges::any_of(stage.starCoins, [](auto &coin) { return coin.spawn.index == 2; }));
    CHECK(std::ranges::none_of(stage.starCoins, [](auto &coin) { return !coin.spawn.index; }));
    // An enemy hit runs the full death animation before retrying.
    stage.enemies.push_back(stage.player);
    stage.step({});
    CHECK(stage.dying());
    for (unsigned i = 0; stage.dying() && i < 256; ++i) {
        stage.step({});
    }
    CHECK(!stage.dying() && stage.deaths == 2 && stage.atCheckpoint() && stage.starCoinMask == 1);
    CHECK(stage.player.column() == 344 && stage.player.row() == 1344 && !stage.flag.frame);
    stage.restart();
    CHECK(!stage.atCheckpoint() && stage.coins == 78 && !stage.starCoinMask && stage.seconds() == 500 &&
          stage.player.grounded);
    CHECK(stage.completedStars == 7 && !stage.stomps && stage.extraLives == 1);
    sideRoom(stage, models, gpu);
    std::cout << "ascent_frames=" << Controls::ascentTicks << " ascent_hash=" << std::hex << hash << std::dec
              << " vertices=" << gpu.vertexCount << " indices=" << gpu.indexCount << '\n';
}

// Time only gameplay. Read the process clock at course boundaries so
// a fast section never needs a timing call on every simulation tick.
constexpr unsigned boundaries[]{0,
                                Controls::starTicks,
                                Controls::relayTicks,
                                Controls::summitTicks,
                                Controls::duelTicks,
                                Controls::ridgeTicks,
                                Controls::skyTicks,
                                Controls::castleClearTicks,
                                Controls::dunesTicks,
                                Controls::cloudRunTicks,
                                Controls::drainRunTicks,
                                Controls::oasisRunTicks,
                                Controls::wheelsRunTicks,
                                Controls::blocksRunTicks,
                                Controls::driftRunTicks,
                                Controls::mummyRunTicks,
                                Controls::coastRunTicks,
                                Controls::skywayRunTicks,
                                Controls::tower3RunTicks,
                                Controls::lagoonRunTicks,
                                Controls::hauntRunTicks,
                                Controls::skipperRunTicks,
                                Controls::snowRunTicks,
                                Controls::frostRunTicks,
                                Controls::tower5RunTicks,
                                Controls::glideRunTicks,
                                Controls::manorRunTicks,
                                Controls::capsRunTicks,
                                Controls::peteyRunTicks,
                                Controls::cliffRunTicks,
                                Controls::tideRunTicks,
                                Controls::tower6RunTicks,
                                Controls::forestRunTicks,
                                Controls::firebarsRunTicks,
                                Controls::lavaTowerRunTicks,
                                Controls::whirlpoolRunTicks,
                                Controls::spinCliffsRunTicks,
                                Controls::tankRunTicks,
                                Controls::graveyardRunTicks,
                                Controls::cisternRunTicks,
                                Controls::crusherTowerRunTicks,
                                Controls::morayRunTicks,
                                Controls::scuttleRunTicks,
                                Controls::dryCastleRunTicks,
                                Controls::balanceRunTicks,
                                Controls::volcanoRunTicks,
                                Controls::brigadeRunTicks,
                                Controls::eruptionRunTicks,
                                Controls::snakeRunTicks,
                                Controls::rescueRunTicks};
constexpr std::string_view sections[]{
    "1-1",         "1-2",         "1-3",       "tower",   "1-4",           "1-5",        "castle",
    "2-1",         "2-2",         "2-3",       "2-4",     "wheels",        "blocks",     "drift",
    "mummy",       "coast",       "skyway",    "tower3",  "lagoon",        "haunt",      "skipper",
    "snow",        "frost",       "tower5",    "glide",   "manor",         "caps",       "petey",
    "cliff",       "tide",        "tower6",    "forest",  "firebars",      "lava-tower", "whirlpool",
    "spin-cliffs", "tank-castle", "graveyard", "cistern", "crusher-tower", "moray",      "scuttle",
    "dry-castle",  "balance",     "volcano",   "brigade", "eruption",      "snake",      "rescue"};
static_assert(std::size(boundaries) == std::size(sections) + 1);
using CpuSample = std::array<std::clock_t, std::size(boundaries)>;

struct CpuRoute {
    std::string_view name;
    unsigned count;
    Controls (*input)(unsigned);
    // Several routes share a prefix but finish at different points.
    unsigned finish = 0;
    std::string_view lastSection{};
    unsigned end(unsigned part) const {
        return finish && part == count ? finish : boundaries[part];
    }
};

constexpr CpuRoute duelReplay{"duel", 4, Controls::duel};
constexpr CpuRoute castleReplay{"castle", 7, Controls::castle, Controls::castleTicks};
constexpr CpuRoute wheelsReplay{"wheels-run", 12, Controls::wheelsRun};
constexpr CpuRoute blocksReplay{"blocks-run", 13, Controls::blocksRun};
constexpr CpuRoute driftReplay{"drift-run", 14, Controls::driftRun};
// The normal exit is the shared prefix into the castle. Earlier house
// checkpoints and the secret exit override only the final section.
constexpr unsigned houseSections = 20;
static_assert(boundaries[houseSections] == Controls::hauntRunTicks);
constexpr unsigned reefSections = houseSections - 1, towerSections = reefSections - 1;
constexpr CpuRoute shortcutReplay{"shortcut-run", houseSections, Controls::shortcutRun, Controls::shortcutRunTicks,
                                  "shortcut"};
constexpr CpuRoute hauntReplay{"haunt-run", houseSections, Controls::hauntRun};
constexpr CpuRoute stairwellReplay{"stairwell-run", houseSections, Controls::stairwellRun, Controls::stairwellRunTicks,
                                   "stairwell"};
constexpr CpuRoute galleryReplay{"gallery-run", houseSections, Controls::galleryRun, Controls::galleryRunTicks,
                                 "gallery"};
constexpr CpuRoute pumpkinReplay{"pumpkin-run", houseSections, Controls::pumpkinRun, Controls::pumpkinRunTicks,
                                 "pumpkin"};
constexpr CpuRoute parlorReplay{"parlor-run", houseSections, Controls::parlorRun, Controls::parlorRunTicks, "parlor"};
constexpr CpuRoute stairsReplay{"stairs-run", houseSections, Controls::stairsRun, Controls::stairsRunTicks, "stairs"};
constexpr CpuRoute foyerReplay{"foyer-run", houseSections, Controls::foyerRun, Controls::foyerRunTicks, "foyer"};
constexpr CpuRoute skipperReplay{"skipper-run", houseSections + 1, Controls::skipperRun};
constexpr CpuRoute snowReplay{"snow-run", houseSections + 2, Controls::snowRun};
constexpr CpuRoute frostReplay{"frost-run", houseSections + 3, Controls::frostRun};
constexpr CpuRoute tower5Replay{"tower5-run", houseSections + 4, Controls::tower5Run};
constexpr CpuRoute glideReplay{"glide-run", houseSections + 5, Controls::glideRun};
constexpr CpuRoute manorReplay{"manor-run", houseSections + 6, Controls::manorRun};
constexpr CpuRoute capsReplay{"caps-run", houseSections + 7, Controls::capsRun};
constexpr CpuRoute peteyReplay{"petey-run", houseSections + 8, Controls::peteyRun};
constexpr CpuRoute cliffReplay{"cliff-run", houseSections + 9, Controls::cliffRun};
constexpr CpuRoute tideReplay{"tide-run", houseSections + 10, Controls::tideRun};
constexpr CpuRoute tower6Replay{"tower6-run", houseSections + 11, Controls::tower6Run};
constexpr CpuRoute forestReplay{"forest-run", houseSections + 12, Controls::forestRun};
constexpr CpuRoute firebarsReplay{"firebars-run", houseSections + 13, Controls::firebarsRun};
constexpr CpuRoute lavaTowerReplay{"lava-tower-run", houseSections + 14, Controls::lavaTowerRun};
constexpr CpuRoute whirlpoolReplay{"whirlpool-run", houseSections + 15, Controls::whirlpoolRun};
constexpr CpuRoute spinCliffsReplay{"spin-cliffs-run", houseSections + 16, Controls::spinCliffsRun};
constexpr CpuRoute tankReplay{"tank-castle-run", houseSections + 17, Controls::tankRun};
constexpr CpuRoute graveyardReplay{"graveyard-run", houseSections + 18, Controls::graveyardRun};
constexpr CpuRoute cisternReplay{"cistern-run", houseSections + 19, Controls::cisternRun};
constexpr CpuRoute crusherTowerReplay{"crusher-tower-run", houseSections + 20, Controls::crusherTowerRun};
constexpr CpuRoute morayReplay{"moray-run", houseSections + 21, Controls::morayRun};
constexpr CpuRoute scuttleReplay{"scuttle-run", houseSections + 22, Controls::scuttleRun};
constexpr CpuRoute dryCastleReplay{"dry-castle-run", houseSections + 23, Controls::dryCastleRun};
constexpr CpuRoute balanceReplay{"balance-run", houseSections + 24, Controls::balanceRun};
constexpr CpuRoute volcanoReplay{"volcano-run", houseSections + 25, Controls::volcanoRun};
constexpr CpuRoute brigadeReplay{"brigade-run", houseSections + 26, Controls::brigadeRun};
constexpr CpuRoute eruptionReplay{"eruption-run", houseSections + 27, Controls::eruptionRun};
constexpr CpuRoute snakeReplay{"snake-run", houseSections + 28, Controls::snakeRun};
constexpr CpuRoute rescueReplay{"rescue-run", houseSections + 29, Controls::rescueRun};
static_assert(rescueReplay.count == std::size(sections));
constexpr CpuRoute lagoonReplay{"lagoon-run", reefSections, Controls::lagoonRun};
constexpr CpuRoute surgeReplay{"surge-run", reefSections, Controls::surgeRun, Controls::surgeRunTicks, "surge"};
constexpr CpuRoute coralReplay{"coral-run", reefSections, Controls::coralRun, Controls::coralRunTicks, "coral"};
constexpr CpuRoute reefReplay{"reef-run", reefSections, Controls::reefRun, Controls::reefRunTicks, "reef"};
constexpr CpuRoute fenceReplay{"fence-run", towerSections, Controls::fenceRun, Controls::fenceRunTicks, "fence"};
constexpr CpuRoute tower3Replay{"tower3-run", towerSections, Controls::tower3Run};
constexpr CpuRoute loftReplay{"loft-run", towerSections, Controls::loftRun, Controls::loftRunTicks, "loft"};
constexpr CpuRoute doorwayReplay{"doorway-run", towerSections, Controls::doorwayRun, Controls::doorwayRunTicks,
                                 "doorway"};
constexpr CpuRoute dodgeReplay{"dodge-run", towerSections, Controls::dodgeRun, Controls::dodgeRunTicks, "dodge"};
constexpr CpuRoute skywayReplay{"skyway-run", towerSections - 1, Controls::skywayRun};
constexpr CpuRoute treetopsReplay{"treetops-run", towerSections - 1, Controls::treetopsRun, Controls::treetopsRunTicks,
                                  "treetops"};
constexpr CpuRoute coastReplay{"coast-run", 16, Controls::coastRun};
constexpr CpuRoute jetsReplay{"jets-run", 16, Controls::jetsRun, Controls::jetsRunTicks, "jets"};
constexpr CpuRoute shoalReplay{"shoal-run", 16, Controls::shoalRun, Controls::shoalRunTicks, "shoal"};
constexpr CpuRoute shoreReplay{"shore-run", 16, Controls::shoreRun, Controls::shoreRunTicks, "shore"};
constexpr CpuRoute mummyReplay{"mummy-run", 15, Controls::mummyRun};
constexpr CpuRoute tombReplay{"tomb-run", 15, Controls::tombRun, Controls::tombRunTicks, "tomb"};
constexpr CpuRoute barrageReplay{"barrage-run", 15, Controls::barrageRun, Controls::barrageRunTicks, "barrage"};
constexpr CpuRoute ironReplay{"iron-run", 15, Controls::ironRun, Controls::ironRunTicks, "iron"};

// Use one table for help and dispatch as new replay endpoints are added.
struct CpuBenchmark {
    std::string_view option;
    const CpuRoute &route;
};
constexpr CpuBenchmark cpuBenchmarks[]{
    {"--benchmark", duelReplay},
    {"--benchmark-castle", castleReplay},
    {"--benchmark-wheels", wheelsReplay},
    {"--benchmark-blocks", blocksReplay},
    {"--benchmark-drift", driftReplay},
    {"--benchmark-iron", ironReplay},
    {"--benchmark-barrage", barrageReplay},
    {"--benchmark-tomb", tombReplay},
    {"--benchmark-mummy", mummyReplay},
    {"--benchmark-shore", shoreReplay},
    {"--benchmark-shoal", shoalReplay},
    {"--benchmark-jets", jetsReplay},
    {"--benchmark-coast", coastReplay},
    {"--benchmark-treetops", treetopsReplay},
    {"--benchmark-skyway", skywayReplay},
    {"--benchmark-fence", fenceReplay},
    {"--benchmark-dodge", dodgeReplay},
    {"--benchmark-doorway", doorwayReplay},
    {"--benchmark-loft", loftReplay},
    {"--benchmark-tower3", tower3Replay},
    {"--benchmark-reef", reefReplay},
    {"--benchmark-coral", coralReplay},
    {"--benchmark-surge", surgeReplay},
    {"--benchmark-lagoon", lagoonReplay},
    {"--benchmark-foyer", foyerReplay},
    {"--benchmark-stairs", stairsReplay},
    {"--benchmark-parlor", parlorReplay},
    {"--benchmark-pumpkin", pumpkinReplay},
    {"--benchmark-gallery", galleryReplay},
    {"--benchmark-stairwell", stairwellReplay},
    {"--benchmark-haunt", hauntReplay},
    {"--benchmark-shortcut", shortcutReplay},
    {"--benchmark-skipper", skipperReplay},
    {"--benchmark-snow", snowReplay},
    {"--benchmark-frost", frostReplay},
    {"--benchmark-tower5", tower5Replay},
    {"--benchmark-glide", glideReplay},
    {"--benchmark-manor", manorReplay},
    {"--benchmark-caps", capsReplay},
    {"--benchmark-petey", peteyReplay},
    {"--benchmark-cliff", cliffReplay},
    {"--benchmark-tide", tideReplay},
    {"--benchmark-tower6", tower6Replay},
    {"--benchmark-forest", forestReplay},
    {"--benchmark-firebars", firebarsReplay},
    {"--benchmark-lava-tower", lavaTowerReplay},
    {"--benchmark-whirlpool", whirlpoolReplay},
    {"--benchmark-spin-cliffs", spinCliffsReplay},
    {"--benchmark-tank-castle", tankReplay},
    {"--benchmark-graveyard", graveyardReplay},
    {"--benchmark-cistern", cisternReplay},
    {"--benchmark-crusher-tower", crusherTowerReplay},
    {"--benchmark-moray", morayReplay},
    {"--benchmark-scuttle", scuttleReplay},
    {"--benchmark-dry-castle", dryCastleReplay},
    {"--benchmark-balance", balanceReplay},
    {"--benchmark-volcano", volcanoReplay},
    {"--benchmark-brigade", brigadeReplay},
    {"--benchmark-eruption", eruptionReplay},
    {"--benchmark-snake", snakeReplay},
    {"--benchmark-rescue", rescueReplay},
};

// Time portable work up to the point where a backend receives its actor
// tables. Exclude cartridge and level loading, driver work and teardown.
static void benchmarkModels(const Cartridge &cart) {
    struct Sink final : g3::ActorUpload {
        std::clock_t finish = 0;
        std::array<size_t, 3> counts{};
        void writeTexture(unsigned, std::span<const std::byte>) override {}
        void writePalette(unsigned, std::span<const std::byte>) override {}
        void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                        std::span<const g3::ActorPose> poses) override {
            finish = std::clock();
            counts = {vertices.size(), indices.size(), poses.size()};
        }
    };
    auto measure = [&](std::string_view name, Address first, unsigned count) {
        Level level(cart, first);
        if (count > 1) {
            level.preloadNext(cart, count - 1);
        }
        std::array<double, 9> samples;
        std::array<size_t, 3> expected{};
        for (unsigned i = 0; i <= samples.size(); ++i) {
            Sink sink;
            auto start = std::clock();
            Models models(cart, sink, level);
            CHECK(start != std::clock_t(-1) && sink.finish >= start && sink.finish != std::clock_t(-1));
            if (!i) {
                CHECK(sink.counts[0] && sink.counts[1] && sink.counts[2]);
                expected = sink.counts;
            } else {
                CHECK(sink.counts == expected);
                samples[i - 1] = 1000.0 * (sink.finish - start) / CLOCKS_PER_SEC;
            }
        }
        std::ranges::sort(samples);
        std::cout << "models=" << name << " courses=" << count << " vertices=" << expected[0]
                  << " indices=" << expected[1] << " poses=" << expected[2] << " samples=" << samples.size()
                  << " median_cpu_ms=" << samples[samples.size() / 2] << '\n';
    };
    measure("balance", {8, 5, 1}, 1);
    measure("reef", {3, 3, 1}, 1);
    measure("swim-carry", {2, 4, 1}, 1);
    measure(reefReplay.name, {1, 1, 1}, reefReplay.count);
}

template <bool prepare> static CpuSample cpuSample(const Cartridge &cart, CpuRoute route) {
    Level level(cart, {1, 1, 1});
    level.preloadNext(cart, route.count - 1);
    Stage stage(level);
    Resources resources;
    Models models(cart, resources, level);
    const Course *room = nullptr;
    std::optional<FrameChanges> changes;
    unsigned skipped = 0;
    CpuSample sample{};
    sample[0] = std::clock();
    unsigned count = route.count;
    for (unsigned part = 1; part <= count; ++part) {
        if (part > 1) {
            CHECK(stage.cleared() && stage.advance());
        }
        unsigned end = route.end(part);
        for (unsigned i = boundaries[part - 1]; i < end; ++i) {
            stage.step(route.input(i));
            if constexpr (prepare) {
                if (room != &stage.room()) {
                    room = &stage.room();
                    FrameChanges::enter(changes, room->terrain);
                }
                auto view = stage.camera();
                skipped += !changes->prepare(models, stage, view, !stage.dirty.empty()).changed;
            }
            stage.dirty.clear();
        }
        sample[part] = std::clock();
    }
    CHECK(!stage.deaths && sample[0] != std::clock_t(-1) && sample[count] > sample[0]);
    // Account for camera motion during cannon launches and the last
    // scene step on pipe entry, even while the game clock is paused.
    // These counts are cumulative. From caps-run onward they include
    // the visible wake-up warning of the resting Koopa in World 5-4.
    if (route.name == "rescue-run") {
        CHECK(stage.cleared() && stage.room().finalArena() && !stage.canAdvance() && !stage.remainingFixed());
        CHECK(stage.completedStars == 49 && stage.starCoinMask == 7 && stage.doors == 9);
        CHECK(stage.coins == 39 && stage.extraLives == 10 && stage.stomps == 3 && stage.castle.clearedTiles == 20);
    } else if (route.name == "snake-run") {
        CHECK(skipped == (prepare ? 18477u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && !stage.transfers && !stage.sideExits && stage.completedStars == 46 &&
              stage.starCoinMask == 7);
        CHECK(stage.coins == 33u && stage.extraLives == 10u && stage.stomps == 3 && stage.goal.timeBonus == 15850);
    } else if (route.name == "eruption-run") {
        CHECK(skipped == (prepare ? 18350u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && !stage.transfers && !stage.sideExits && stage.completedStars == 44 &&
              stage.starCoinMask == 5);
        CHECK(stage.coins == 3 && stage.extraLives == 10 && stage.stomps == 6 && stage.goal.timeBonus == 16750);
    } else if (route.name == "brigade-run") {
        CHECK(skipped == (prepare ? 18337u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 1 && !stage.transfers && !stage.sideExits && stage.completedStars == 41 &&
              stage.starCoinMask == 7);
        CHECK(stage.coins == 79 && stage.extraLives == 9 && stage.stomps == 10 && stage.goal.timeBonus == 16450);
    } else if (route.name == "volcano-run") {
        CHECK(skipped == (prepare ? 18314u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && !stage.transfers && stage.sideExits == 1 &&
              stage.completedStars == 38 && stage.starCoinMask == 7);
        CHECK(stage.coins == 70 && stage.extraLives == 9 && stage.stomps == 2 && stage.goal.timeBonus == 16350);
    } else if (route.name == "balance-run") {
        CHECK(skipped == (prepare ? 18208u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && !stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.area == 2 && stage.transfers == 1 && stage.completedStars == 35 &&
              stage.starCoinMask == 7);
        CHECK(stage.coins == 65 && stage.extraLives == 9 && stage.stomps == 4 && stage.goal.timeBonus == 13100);
    } else if (route.name == "dry-castle-run") {
        CHECK(skipped == (prepare ? 18100u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().dryBridge() && stage.doors == 1 && stage.completedStars == 35 && !stage.starCoinMask);
        CHECK(stage.coins == 47 && stage.extraLives == 9 && !stage.stomps && stage.goal.timeBonus == 22100);
    } else if (route.name == "scuttle-run") {
        CHECK(skipped == (prepare ? 17049u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().scuttleCourse() && !stage.transfers && stage.completedStars == 33 &&
              stage.starCoinMask == 3);
        CHECK(stage.coins == 34 && stage.extraLives == 9 && stage.stomps == 4 && stage.goal.timeBonus == 12800);
    } else if (route.name == "moray-run") {
        CHECK(skipped == (prepare ? 16972u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().morayCourse() && stage.transfers == 2 && stage.completedStars == 31 &&
              stage.starCoinMask == 5);
        CHECK(stage.coins == 8 && stage.extraLives == 9 && stage.goal.timeBonus == 13350);
    } else if (route.name == "crusher-tower-run") {
        CHECK(skipped == (prepare ? 16702u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().crusherArena() && stage.doors == 1 && stage.completedStars == 31 && !stage.starCoinMask);
        CHECK(stage.coins == 94 && stage.extraLives == 8 && stage.goal.timeBonus == 19150);
    } else if (route.name == "cistern-run") {
        CHECK(skipped == (prepare ? 15905u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().address.course == 2 && stage.transfers == 6 && stage.completedStars == 31 &&
              !stage.starCoinMask);
        CHECK(stage.coins == 72 && stage.extraLives == 8 && stage.goal.timeBonus == 10850);
    } else if (route.name == "graveyard-run") {
        CHECK(skipped == (prepare ? 15244u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().graveyard() && stage.completedStars == 29 && stage.starCoinMask == 6);
        CHECK(stage.stomps == 9 && stage.coins == 60 && stage.extraLives == 8 && stage.goal.timeBonus == 13300);
    } else if (route.name == "tank-castle-run") {
        CHECK(skipped == (prepare ? 15187u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().tankArena && stage.completedStars == 28 && stage.starCoinMask == 2);
        CHECK(stage.doors == 2 && stage.coins == 53 && stage.extraLives == 8 && stage.goal.timeBonus == 20400);
    } else if (route.name == "spin-cliffs-run") {
        CHECK(skipped == (prepare ? 14477u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.room().spinCliffs() && stage.completedStars == 25 && stage.starCoinMask == 7);
        CHECK(stage.transfers == 2 && stage.coins == 27 && stage.extraLives == 8 && stage.goal.timeBonus == 14150);
    } else if (route.name == "whirlpool-run" || route.name == "lava-tower-run") {
        CHECK(stage.cleared() && !stage.canAdvance() && stage.atCheckpoint() && !stage.remainingFixed());
        CHECK(stage.completedStars == 22 && stage.form == Form::Small && stage.extraLives == 7);
        if (route.name == "whirlpool-run") {
            CHECK(skipped == (prepare ? 14033u : 0u));
            CHECK(stage.room().whirlpoolCourse() && stage.coins == 79 && stage.starCoinMask == 7);
            CHECK(stage.transfers == 5 && stage.sideExits == 1 && stage.goal.timeBonus == 12550);
        } else {
            CHECK(skipped == (prepare ? 13391u : 0u));
            CHECK(stage.room().lavaArena() && stage.coins == 61 && !stage.starCoinMask);
            CHECK(stage.doors == 1 && stage.stomps == 5 && stage.goal.timeBonus == 18100);
        }
    } else if (route.name == "firebars-run") {
        CHECK(skipped == (prepare ? 12769u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().firebarCourse() && stage.atCheckpoint());
        CHECK(stage.coins == 52 && stage.completedStars == 22 && !stage.starCoinMask && stage.transfers == 2);
        CHECK(stage.form == Form::Super && stage.extraLives == 7 && stage.goal.timeBonus == 10750 &&
              !stage.remainingFixed());
    } else if (route.name == "forest-run") {
        CHECK(skipped == (prepare ? 12498u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().pipeForest() && stage.atCheckpoint());
        CHECK(stage.coins == 34 && stage.completedStars == 22 && !stage.starCoinMask && stage.transfers == 4);
        CHECK(stage.form == Form::Super && stage.extraLives == 7 && stage.goal.timeBonus == 17550 &&
              !stage.remainingFixed());
    } else if (route.name == "tower6-run") {
        CHECK(skipped == (prepare ? 11963u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().tiltPlatform && stage.atCheckpoint());
        CHECK(stage.coins == 5 && stage.completedStars == 22 && !stage.starCoinMask && stage.doors == 3);
        CHECK(stage.form == Form::Super && stage.extraLives == 7 && stage.goal.timeBonus == 21350 &&
              !stage.remainingFixed());
    } else if (route.name == "tide-run") {
        CHECK(skipped == (prepare ? 11490u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().tideCourse() && stage.atCheckpoint());
        CHECK(stage.coins == 90 && stage.completedStars == 22 && !stage.starCoinMask && stage.transfers == 2);
        CHECK(stage.form == Form::Super && stage.extraLives == 6 && stage.goal.timeBonus == 20750 &&
              !stage.remainingFixed());
    } else if (route.name == "cliff-run") {
        CHECK(skipped == (prepare ? 11166u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().cliffCourse() && stage.atCheckpoint());
        CHECK(stage.coins == 74 && stage.completedStars == 22 && !stage.starCoinMask && stage.stomps == 3);
        CHECK(stage.form == Form::Super && stage.extraLives == 6 && stage.goal.timeBonus == 12950 &&
              !stage.remainingFixed());
    } else if (route.name == "petey-run") {
        CHECK(skipped == (prepare ? 11091u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().peteyRoom() && stage.atCheckpoint());
        CHECK(stage.coins == 59 && stage.completedStars == 21 && stage.starCoinMask == 1 && stage.stomps == 13);
        CHECK(stage.form == Form::Super && stage.extraLives == 6 && stage.goal.timeBonus == 20150);
        CHECK(stage.petey.damage == 90 && stage.doors == 1 && !stage.remainingFixed());
    } else if (route.name == "caps-run") {
        CHECK(skipped == (prepare ? 10194u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().mushroomRun() && stage.atCheckpoint());
        CHECK(stage.coins == 36 && stage.completedStars == 20 && stage.starCoinMask == 4 && stage.stomps == 6);
        CHECK(stage.form == Form::Super && stage.extraLives == 6 && stage.goal.timeBonus == 10600);
    } else if (route.name == "manor-run") {
        CHECK(skipped == (prepare ? 9805u : 0u));
        CHECK(stage.cleared() && !stage.canAdvance() && stage.room().winterHouse() && stage.room().ghostExit());
        CHECK(stage.coins == 22 && stage.completedStars == 20 && stage.doors == 1 && stage.stomps == 1);
        CHECK(stage.form == Form::Super && stage.extraLives == 6 && stage.goal.timeBonus == 15350);
    } else if (count > houseSections) {
        CHECK(stage.cleared() && stage.form == Form::Super && stage.extraLives == 5);
        CHECK(!stage.remainingFixed() && !stage.canAdvance());
        if (route.name == "skipper-run") {
            CHECK(skipped == (prepare ? 8408u : 0u));
            CHECK(stage.room().skipperRoom() && stage.skipper.phase == Skipper::Victory && stage.coins == 41);
            CHECK(stage.doors == 1 && stage.completedStars == 18 && stage.starCoinMask == 0);
        } else if (route.name == "snow-run") {
            CHECK(skipped == (prepare ? 8518u : 0u));
            CHECK(stage.room().snowCourse() && stage.atCheckpoint() && stage.coins == 53);
            CHECK(stage.stomps == 8 && stage.completedStars == 18 && stage.starCoinMask == 0);
        } else if (route.name == "frost-run") {
            CHECK(skipped == (prepare ? 8884u : 0u));
            CHECK(stage.room().frostCourse() && stage.atCheckpoint() && stage.coins == 56);
            CHECK(stage.transfers == 2 && stage.completedStars == 18 && stage.starCoinMask == 0);
        } else if (route.name == "tower5-run") {
            CHECK(skipped == (prepare ? 9444u : 0u));
            CHECK(stage.room().liftArena() && stage.boss.phase == TowerBoss::Gone && stage.coins == 71);
            CHECK(stage.doors == 1 && stage.completedStars == 18 && stage.starCoinMask == 2);
        } else {
            CHECK(route.name == "glide-run" && skipped == (prepare ? 9551u : 0u));
            CHECK(stage.room().iceHills() && stage.atCheckpoint() && stage.coins == 84);
            CHECK(stage.slideHits == 6 && stage.completedStars == 19 && stage.starCoinMask == 1);
        }
    } else if (route.name == "shortcut-run") {
        CHECK(skipped == (prepare ? 7706u : 0u));
        CHECK(stage.room().ghostExit() && stage.cleared() && !stage.transfers && stage.doors == 5);
        CHECK(stage.room().viewId == 1 && stage.room().goal && stage.room().goal->secret);
        CHECK(stage.goal.points == 200 && !stage.goal.oneUp && stage.goal.timeBonus == 14950);
        CHECK(stage.player.x == 744 * Body::unit && stage.player.y == 224 * Body::unit);
        CHECK(stage.form == Form::Super && stage.ticks == 4950 && !stage.remainingFixed());
        CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.extraLives == 4 && stage.starCoinMask == 3);
    } else if (route.name == "haunt-run") {
        CHECK(skipped == (prepare ? 7774u : 0u));
        CHECK(stage.room().ghostExit() && stage.cleared() && !stage.transfers && stage.doors == 6);
        CHECK(stage.ticks == 5642 && !stage.remainingFixed() && stage.stomps == 4);
        CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.extraLives == 5 && stage.starCoinMask == 3);
        CHECK(stage.goal.oneUp && stage.goal.timeBonus == 14200);
    } else if (route.name == "stairwell-run") {
        CHECK(skipped == (prepare ? 7600u : 0u));
        CHECK(stage.room().ghostStairwell() && !stage.cleared() && !stage.transfers && stage.doors == 5);
        CHECK(stage.form == Form::Super && stage.player.x == 216 * Body::unit && stage.player.y == 960 * Body::unit);
        CHECK(stage.ticks == 4415 && stage.remainingFixed() == 1228816 && stage.stomps == 4);
        CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.extraLives == 4 && stage.starCoinMask == 3);
    } else if (route.name == "gallery-run") {
        CHECK(skipped == (prepare ? 7237u : 0u));
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 4);
        CHECK(stage.form == Form::Super && stage.player.x == 1608 * Body::unit && stage.player.y == 960 * Body::unit);
        CHECK(stage.ticks == 3037 && stage.remainingFixed() == 1355500 && stage.stomps == 4);
        CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.extraLives == 4 && stage.starCoinMask == 3);
    } else if (route.name == "pumpkin-run") {
        CHECK(skipped == (prepare ? 7038u : 0u));
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 4);
        CHECK(stage.form == Form::Super && stage.player.x == 1920 * Body::unit && stage.player.y == 1264 * Body::unit);
        CHECK(stage.ticks == 2037 && stage.remainingFixed() == 1447500 && stage.stomps == 4);
        CHECK(stage.coins == 27 && stage.completedStars == 16 && stage.extraLives == 4 && stage.starCoinMask == 1);
    } else if (route.name == "parlor-run") {
        CHECK(skipped == (prepare ? 6684u : 0u));
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.transfers && stage.doors == 2);
        CHECK(stage.form == Form::Super && stage.player.x == 7433181 && stage.player.y == 1264 * Body::unit);
        CHECK(stage.ticks == 1427 && stage.remainingFixed() == 1503436);
        CHECK(stage.coins == 19 && stage.completedStars == 16 && stage.extraLives == 4 && !stage.starCoinMask);
    } else if (route.name == "stairs-run") {
        CHECK(skipped == (prepare ? 6393u : 0u));
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.atCheckpoint() && !stage.transfers);
        CHECK(stage.player.x == 5837002 && stage.player.y == 1200 * Body::unit && stage.ticks == 1046);
        CHECK(stage.coins == 19 && stage.completedStars == 16 && stage.extraLives == 4 && !stage.starCoinMask);
        CHECK(!stage.stairs.raised && stage.stairs.step == 3);
    } else if (route.name == "foyer-run") {
        CHECK(skipped == (prepare ? 6363u : 0u));
        CHECK(stage.room().ghostHouse() && !stage.cleared() && !stage.atCheckpoint() && !stage.transfers);
        CHECK(stage.player.x == 1691600 && stage.player.y == 1216 * Body::unit && stage.ticks == 407);
        CHECK(stage.coins == 9 && stage.completedStars == 16 && stage.extraLives == 4 && !stage.starCoinMask);
        CHECK(stage.sandButtons.front().remaining == 364);
    } else if (route.name == "lagoon-run") {
        CHECK(skipped == (prepare ? 6355u : 0u));
        CHECK(stage.cleared() && stage.room().reefCourse() && stage.atCheckpoint() && stage.transfers == 2);
        CHECK(stage.coins == 9 && stage.completedStars == 15 && stage.extraLives == 4 && stage.starCoinMask == 1);
        CHECK(stage.goal.points == 200 && stage.goal.timeBonus == 20700 && !stage.goal.oneUp);
    } else if (route.name == "surge-run") {
        CHECK(skipped == (prepare ? 6182u : 0u));
        CHECK(stage.room().reefCourse() && stage.room().underwater && stage.atCheckpoint() && stage.transfers == 1);
        CHECK(stage.player.x == 7015104 && stage.player.y == 142400 && stage.swimming);
        CHECK(!stage.coins && stage.completedStars == 15 && stage.extraLives == 4 && stage.starCoinMask == 1);
    } else if (route.name == "coral-run") {
        CHECK(skipped == (prepare ? 6182u : 0u));
        CHECK(stage.room().reefCourse() && stage.room().underwater && stage.transfers == 1);
        CHECK(stage.player.x == 1224 * Body::unit && stage.player.y == 496 * Body::unit && stage.player.grounded);
        CHECK(stage.coins == 97 && stage.completedStars == 15 && stage.extraLives == 3 && stage.starCoinMask == 1);
    } else if (route.name == "reef-run") {
        // The simultaneous camera and room change saves one otherwise
        // redundant frame during the blackout (6,080 before 3-3, 108 here).
        CHECK(skipped == (prepare ? 6182u : 0u));
        CHECK(stage.room().reefCourse() && stage.room().underwater && stage.transfers == 1);
        CHECK(stage.player.x == 1222320 && stage.player.y == 700256 && stage.swimming && stage.ticks == 359);
        CHECK(stage.coins == 94 && stage.completedStars == 15 && stage.extraLives == 3 && !stage.starCoinMask);
    } else if (route.name == "tower3-run") {
        CHECK(skipped == (prepare ? 6074u : 0u));
        CHECK(stage.cleared() && stage.room().netArena() && stage.boss.phase == TowerBoss::Gone);
        CHECK(stage.doors == 3 && stage.ticks == 3328 && stage.goal.timeBonus == 22050);
        CHECK(stage.coins == 93 && stage.stomps == 2 && stage.completedStars == 15 && stage.extraLives == 3);
        CHECK(stage.player.x == 1579936 && stage.player.y == 448 * Body::unit && stage.player.grounded);
    } else if (route.name == "loft-run") {
        CHECK(skipped == (prepare ? 5579u : 0u));
        CHECK(!stage.cleared() && stage.room().netTower() && !stage.atCheckpoint());
        CHECK(stage.room().viewId == 3 && stage.doors == 2 && stage.ticks == 1856 && stage.seconds() == 459);
        CHECK(stage.coins == 93 && !stage.stomps && stage.completedStars == 15 && stage.extraLives == 3);
        CHECK(stage.player.grounded && !stage.net.active && !stage.net.behind);
        CHECK(stage.player.x == 1064 * Body::unit && stage.player.y == 1120 * Body::unit);
    } else if (route.name == "doorway-run") {
        CHECK(skipped == (prepare ? 5553u : 0u));
        CHECK(!stage.cleared() && stage.room().netTower() && !stage.atCheckpoint());
        CHECK(stage.room().viewId == 2 && stage.doors == 1 && stage.ticks == 1361 && stage.seconds() == 470);
        CHECK(stage.coins == 93 && !stage.stomps && stage.completedStars == 15 && stage.extraLives == 3);
        CHECK(stage.net.active && stage.net.behind && !stage.net.flipped && !stage.net.turning);
        CHECK(stage.player.x == 202640 && stage.player.y == 1864 * Body::unit);
    } else if (route.name == "fence-run" || route.name == "dodge-run") {
        bool dodge = route.name == "dodge-run";
        CHECK(skipped == (prepare ? 5501u : 0u));
        CHECK(!stage.cleared() && stage.room().netTower() && !stage.atCheckpoint());
        CHECK(stage.ticks + 1 == (dodge ? Controls::dodgeTicks : Controls::fenceTicks));
        CHECK(stage.coins == 93 && !stage.stomps && stage.completedStars == 15 && stage.extraLives == 3);
        CHECK(stage.net.active && stage.net.flipped && stage.net.behind && !stage.net.turning);
        int x = dodge ? 1382 * Body::unit + Body::unit / 2 : 1360 * Body::unit;
        CHECK(stage.player.x == x && stage.player.y == (dodge ? 2088 : 2248) * Body::unit);
    } else if (route.name == "skyway-run") {
        CHECK(skipped == (prepare ? 5465u : 0u));
        CHECK(!stage.deaths);
        CHECK(stage.cleared() && stage.room().treetopsCourse() && stage.atCheckpoint());
        CHECK(stage.ticks == 2898 && stage.coins == 93 && stage.stomps == 2 && stage.completedStars == 14);
        CHECK(stage.starCoinMask == 2 && stage.goal.timeBonus == 17250 && stage.extraLives == 3);
        CHECK(stage.player.x == 21790720 && stage.player.y == 1966080);
    } else if (route.name == "treetops-run") {
        CHECK(skipped == (prepare ? 5390u : 0u));
        CHECK(!stage.cleared() && stage.room().treetopsCourse() && stage.atCheckpoint());
        CHECK(stage.ticks == 739 && stage.coins == 85 && stage.stomps == 1 && stage.completedStars == 14);
        CHECK(stage.player.x == 7750009 && stage.player.y == 1966080);
    } else if (route.name == "coast-run") {
        CHECK(skipped == (prepare ? 5390u : 0u));
        CHECK(stage.cleared() && stage.atCheckpoint() && stage.ticks == 4351 && stage.transfers == 2);
        CHECK(stage.player.x == 1998848 && stage.player.y == 917504 && stage.completedStars == 14 &&
              stage.coins == 82 && stage.extraLives == 3 && stage.goal.timeBonus == 10650);
    } else if (route.name == "jets-run") {
        CHECK(skipped == (prepare ? 5218u : 0u));
        CHECK(stage.atCheckpoint() && !stage.cleared() && stage.room().underwater && stage.swimming &&
              stage.ticks == 2756 && stage.transfers == 1);
        CHECK(stage.player.x == 10784128 && stage.player.y == 2008384 && stage.completedStars == 14 &&
              stage.coins == 80);
    } else if (route.name == "shoal-run") {
        CHECK(skipped == (prepare ? 5218u : 0u));
        CHECK(stage.atCheckpoint() && !stage.cleared() && stage.room().underwater && stage.swimming &&
              stage.ticks == 1556 && stage.transfers == 1);
        CHECK(stage.player.x == 5407264 && stage.player.y == 1607488 && stage.completedStars == 14 &&
              stage.coins == 79);
    } else if (route.name == "shore-run") {
        CHECK(skipped == (prepare ? 5218u : 0u));
        CHECK(!stage.cleared() && stage.room().underwater && stage.swimming && stage.ticks == 356 &&
              stage.transfers == 1);
        CHECK(stage.player.x == 1345984 && stage.player.y == 1805456 && stage.completedStars == 14 &&
              stage.coins == 78);
    } else if (route.name == "mummy-run") {
        CHECK(skipped == (prepare ? 5108u : 0u));
        CHECK(stage.cleared() && stage.room().mummyRoom() && stage.atCheckpoint() && stage.stomps == 2 &&
              stage.completedStars == 14 && stage.coins == 78 && stage.ticks == 4728 && stage.doors == 2 &&
              stage.goal.timeBonus == 21200 && stage.player.column() == 1012);
    } else if (route.name == "tomb-run") {
        CHECK(skipped == (prepare ? 4376u : 0u));
        CHECK(!stage.cleared() && stage.room().mummyRoom() && stage.atCheckpoint() && stage.stomps == 1 &&
              stage.completedStars == 14 && stage.coins == 78 && stage.ticks == 3137 && stage.doors == 2 &&
              stage.player.x == 2457424);
    } else if (route.name == "barrage-run") {
        CHECK(skipped == (prepare ? 4244u : 0u));
        CHECK(!stage.cleared() && stage.room().batteryHall() && stage.atCheckpoint() && stage.stomps == 1 &&
              stage.completedStars == 14 && stage.coins == 75 && stage.ticks == 2044 && stage.player.x == 3911024);
    } else if (route.name == "iron-run") {
        CHECK(skipped == (prepare ? 4233u : 0u));
        CHECK(!stage.cleared() && stage.room().address.area == 2 && stage.atCheckpoint() &&
              stage.completedStars == 14 && stage.coins == 75 && stage.doors == 1 && stage.ticks == 1366);
    } else if (route.name == "drift-run") {
        CHECK(skipped == (prepare ? 4116u : 0u));
        CHECK(stage.cleared() && stage.room().skyLiftCourse() && stage.completedStars == 14 && stage.coins == 61 &&
              !stage.doors && stage.transfers == 2 && stage.goal.timeBonus == 6200);
    } else if (route.name == "blocks-run") {
        CHECK(skipped == (prepare ? 3578u : 0u));
        CHECK(stage.cleared() && stage.room().blockCourse() && stage.completedStars == 14 && stage.coins == 48 &&
              !stage.doors && stage.transfers == 1 && stage.goal.timeBonus == 18200);
    } else if (route.name == "wheels-run") {
        CHECK(skipped == (prepare ? 3369u : 0u));
        CHECK(stage.cleared() && stage.room().secondTower() && stage.completedStars == 14 && stage.coins == 31 &&
              stage.doors == 1 && stage.transfers == 2 && stage.goal.timeBonus == 11200);
    } else if (route.name == "castle") {
        CHECK(skipped == (prepare ? 1619u : 0u));
        CHECK(!stage.cleared() && stage.atCheckpoint() && stage.completedStars == 12 && stage.starCoinMask == 2 &&
              stage.coins == 57 && stage.stomps == 2 && stage.seconds() == 456 && stage.player.column() == 4280 &&
              stage.player.row() == 432);
    } else {
        CHECK(skipped == (prepare ? 1481u : 0u));
        CHECK(stage.cleared() && stage.coins == 17 && stage.starCoinMask == 7 && stage.doors == 3 &&
              stage.goal.timeBonus == 19600);
    }
    return sample;
}

static void benchmarkCore(const Cartridge &cart, CpuRoute route) {
    constexpr unsigned runs = 11;
    std::array<CpuSample, runs> simulation{}, prepared{};
    cpuSample<false>(cart, route);
    cpuSample<true>(cart, route);
    for (unsigned i = 0; i < runs; ++i) {
        if (i % 2) {
            prepared[i] = cpuSample<true>(cart, route);
            simulation[i] = cpuSample<false>(cart, route);
        } else {
            simulation[i] = cpuSample<false>(cart, route);
            prepared[i] = cpuSample<true>(cart, route);
        }
    }
    auto report = [&](unsigned first, unsigned last) {
        unsigned ticks = route.end(last) - boundaries[first];
        auto median = [&](const auto &samples) {
            std::array<std::clock_t, runs> elapsed;
            for (unsigned i = 0; i < runs; ++i) {
                elapsed[i] = samples[i][last] - samples[i][first];
            }
            std::ranges::sort(elapsed);
            return 1e9 * double(elapsed[runs / 2]) / CLOCKS_PER_SEC / ticks;
        };
        std::cout << "route=" << route.name;
        if (last == first + 1) {
            std::cout << " section="
                      << (last == route.count && !route.lastSection.empty() ? route.lastSection : sections[first]);
        }
        std::cout << " ticks=" << ticks << " runs=" << runs << " median_simulation_ns=" << median(simulation)
                  << " median_simulation_and_scene_ns=" << median(prepared) << '\n';
    };
    if (route.name != "duel") {
        for (unsigned i = 0; i < route.count; ++i) {
            report(i, i + 1);
        }
    }
    report(0, route.count);
}

// Compare two ways of maintaining a shared image's history. Both use
// the current draw comparison, damage calculation and repaint planner.
static void benchmarkHistory() {
    constexpr unsigned ticks = 32768, pairs = 9;
    g3::Vertex mesh[] = {{{0, 0}}, {{8, 0}}, {{0, -8}}, {{8, -8}}};
    g3::Index indices[] = {0, 1, 2, 1, 2, 3};
    g3::ActorCoverage bounds(mesh, indices, {});
    std::array<g3::Actor, 17> a{};
    for (unsigned i = 0; i < 16; ++i) {
        a[i] = {0, 6, {float(16 + 24 * (i % 8)), float(64 + 16 * (i / 8)), 1, .5f}};
    }
    a.back() = {0, 6, {16, 16, 1, .5f}};
    struct Sample {
        double ns = 0;
        unsigned writes = 0, reused = 0, replayed = 0;
        std::uint64_t damage = 0;
    };
    for (std::string_view scenario : {"palette", "move", "pan"}) {
        auto b = a;
        if (scenario == "palette") {
            b.back().paletteShift = 1;
        } else if (scenario == "move") {
            b.back().anchor[0] += 8;
        } else {
            for (auto &actor : b) {
                actor.anchor[0] += 1;
            }
        }
        auto measure = [&](bool incremental) {
            g3::ActorHistory history;
            g3::ActorEdits edits;
            g3::ActorCoverage::Projection scratch;
            g3::ActorRepaint plan;
            g3::Actor::Clip region{};
            Sample result;
            auto frame = [&](std::span<const g3::Actor> draws) {
                edits.compare(history.draws, draws);
                bool cached = incremental && edits.repaintOnly();
                auto &next = cached ? history.projection : scratch;
                g3::TerrainDamage covered, damage;
                if (cached) {
                    covered = history.covered;
                    ++result.reused;
                } else {
                    auto lookup = [&](unsigned i) {
                        return edits.lookup(history.projection, i, unsigned(draws.size()));
                    };
                    region = bounds.project(covered.tiles, draws, [](const auto &, bool) {}, lookup, &next);
                }
                edits.include(damage, history, draws, next, covered);
                auto mode =
                    edits.canRetain() ? plan.select(covered, damage, region, draws, next) : g3::ActorRepaint::Full;
                result.replayed += mode == g3::ActorRepaint::Full ? draws.size() : plan.draws.size();
                result.damage += std::uint64_t(damage.tiles[2]) + damage.tiles[8] + damage.tiles[10];
                result.writes += history.replace(draws, covered, next, incremental ? &edits : nullptr);
            };
            frame(a);
            frame(b);
            frame(a);
            result = {};
            auto start = std::clock();
            for (unsigned i = 0; i < ticks / 2; ++i) {
                frame(b);
                frame(a);
            }
            auto elapsed = std::clock() - start;
            CHECK(elapsed > 0 && std::ranges::equal(history.draws, a));
            result.ns = 1e9 * double(elapsed) / CLOCKS_PER_SEC / ticks;
            return result;
        };
        std::array<double, pairs> copy{}, update{}, savings{};
        unsigned faster = 0;
        for (unsigned i = 0; i < pairs; ++i) {
            auto first = measure(i % 2 != 0);
            auto second = measure(i % 2 == 0);
            const auto &control = i % 2 ? second : first;
            const auto &changed = i % 2 ? first : second;
            CHECK(control.damage == changed.damage && control.replayed == changed.replayed);
            CHECK(control.writes == ticks * a.size() && control.reused == 0);
            CHECK(changed.writes == ticks * (scenario == "pan" ? a.size() : 1));
            CHECK(changed.replayed == changed.writes && changed.reused == (scenario == "palette" ? ticks : 0u));
            copy[i] = control.ns;
            update[i] = changed.ns;
            savings[i] = 100 * (1 - changed.ns / control.ns);
            faster += changed.ns < control.ns;
        }
        auto median = [](auto data) {
            std::ranges::sort(data);
            return data[pairs / 2];
        };
        std::cout << "history=" << scenario << " ticks=" << ticks << " pairs=" << pairs << " copy_ns=" << median(copy)
                  << " update_ns=" << median(update) << " paired_cpu_saved_pct=" << median(savings)
                  << " faster_pairs=" << faster << '\n';
    }
}

int main(int argc, char **argv) {
    std::string_view option = argc > 1 ? argv[1] : "";
    std::string_view path = argc >= 3 ? argv[2] : "";
    bool haveRom = !path.empty() && !path.starts_with("--") && path != "-h";
    if (argc == 2 && option == "--course-order") {
        for (auto stop : normalCourseOrder()) {
            std::cout << "course=" << unsigned(stop.world) << '-' << unsigned(stop.course)
                      << " node=" << unsigned(stop.node) << '\n';
        }
        return std::cout ? 0 : 1;
    }
    if (argc == 2 && option == "--benchmark-history") {
        benchmarkHistory();
        return 0;
    }
    if (argc == 3 && haveRom) {
        if (option == "--coverage") {
            courseCoverage(Cartridge(argv[2]));
            return 0;
        }
        if (option == "--benchmark-models") {
            benchmarkModels(Cartridge(argv[2]));
            return 0;
        }
        auto it = std::ranges::find(cpuBenchmarks, option, &CpuBenchmark::option);
        if (it != std::end(cpuBenchmarks)) {
            benchmarkCore(Cartridge(argv[2]), it->route);
            return 0;
        }
    }
    bool help = argc == 2 && (option == "--help" || option == "-h");
    if (help || argc > 2 || option.starts_with("--")) {
        auto &out = help ? std::cout : std::cerr;
        out << "g3_course_core_tests [ROM]\n"
               "g3_course_core_tests --course-order\n"
               "g3_course_core_tests --coverage ROM\n"
               "g3_course_core_tests --benchmark-models ROM\n"
               "g3_course_core_tests --benchmark-history\n"
               "g3_course_core_tests OPTION ROM\n\n"
               "CPU replay options and the routes they measure\n";
        for (const auto &entry : cpuBenchmarks) {
            out << "  " << entry.option << "  " << entry.route.name << '\n';
        }
        return help ? 0 : 2;
    }
    cloudSurfaces();
    pulseSurfaces();
    courseDestinations();
    const auto progression = normalCourseOrder();
    CHECK(progression.size() == 49);
    for (auto stop : progression) {
        CHECK(Address::areaCount(stop.world, stop.course));
    }
    // Map nodes 2, 4 and 6 are junctions. Slot 9 is the Tower.
    constexpr MapCourse world5[] = {{5, 1, 1}, {5, 2, 3}, {5, 9, 5}, {5, 3, 7}, {5, 8, 8}, {5, 4, 10}, {5, 10, 11}};
    CHECK(std::ranges::equal(progression.subspan(21, std::size(world5)), world5, [](MapCourse a, MapCourse b) {
        return a.world == b.world && a.course == b.course && a.node == b.node;
    }));
    CHECK(progression[28].world == 6 && progression[28].course == 1 && progression[28].node == 2);
    CHECK(progression[29].world == 6 && progression[29].course == 2 && progression[29].node == 4);
    CHECK(progression[30].world == 6 && progression[30].course == 9 && progression[30].node == 5);
    CHECK(progression[31].world == 6 && progression[31].course == 3 && progression[31].node == 6);
    CHECK(progression[32].world == 6 && progression[32].course == 4 && progression[32].node == 7);
    CHECK(progression[33].world == 6 && progression[33].course == 10 && progression[33].node == 8);
    CHECK(progression[34].world == 6 && progression[34].course == 5 && progression[34].node == 10);
    CHECK(progression[35].world == 6 && progression[35].course == 6 && progression[35].node == 11);
    CHECK(progression[36].world == 6 && progression[36].course == 11 && progression[36].node == 12);
    CHECK(progression[37].world == 8 && progression[37].course == 1 && progression[37].node == 1);
    CHECK(progression[38].world == 8 && progression[38].course == 2 && progression[38].node == 2);
    CHECK(progression[39].world == 8 && progression[39].course == 9 && progression[39].node == 3);
    CHECK(progression[40].world == 8 && progression[40].course == 3 && progression[40].node == 4);
    CHECK(progression[41].world == 8 && progression[41].course == 4 && progression[41].node == 5);
    CHECK(progression[42].world == 8 && progression[42].course == 11 && progression[42].node == 6);
    CHECK(progression[43].world == 8 && progression[43].course == 5 && progression[43].node == 7);
    CHECK(progression[44].world == 8 && progression[44].course == 6 && progression[44].node == 8);
    CHECK(progression[45].world == 8 && progression[45].course == 7 && progression[45].node == 9);
    CHECK(progression[46].world == 8 && progression[46].course == 8 && progression[46].node == 10);
    CHECK(progression[47].world == 8 && progression[47].course == 10 && progression[47].node == 11);
    CHECK(progression.back().world == 8 && progression.back().course == 12 && progression.back().node == 12);
    pacing();
    actorVertexTable();
    packedTiles();
    atlasBatches();
    coverage();
    actorEdges();
    movingActorBounds();
    retainedProjections();
    clearRectangles();
    overlayRuns();
    actorHistory();
    boardCoverage();
    curvedCoverage();
    conveyorContacts();
    bulletGenerators();
    heightMotion();
    broozerMotion();
    shaftMotion();
    snowMechanics();
    blockCycles();
    mushrooms();
    travelingCaps();
    risingStomps();
    pulleys();
    skyLiftMechanics();
    desertContacts();
    blockContacts();
    cloudContacts();
    roomContactGroups();
    walkerActivation();
    underwaterContacts();
    sharkContacts();
    riverContacts();
    surfaceFishContacts();
    underwaterUpdates();
    booEncounters();
    bombBlastContacts();
    reefActors();
    deepWaterSpawns();
    movingCoinTrails();
    currentBubbles();
    waterlineDeath();
    currentContacts();
    fishGenerators();
    chuteContacts();
    towerPlatforms();
    boardPickup();
    springWindowAndRing();
    launchers();
    movingStones();
    stoneKicks();
    bridgeFight();
    shortDrop();
    zeroPanelContact();
    runningTurn();
    surfaceColors();
    stoneColors();
    boards();
    overhang();
    paratroopas();
    shells();
    attackChains();
    stompChains();
    carryShell();
    shellChains();
    starContacts();
    rememberedStarContacts();
    hangingStarContacts();
    groundPound();
    counters();
    panelDamage();
    cameraOrigin();
    cameraSteps();
    zeroCharacterPan();
    opaquePan();
    horizontalForeground();
    roomClassifications();
    hiddenBackground();
    parallaxSteps();
    verticalSeams();
    verticalParallax();
    parallaxStrips();
    parallaxOffsets();
    scrollOffsets();
    nearCoverage();
    wrappedPanColumns();
    foregroundPanWindow();
    repeatedBackgroundRows();
    consecutivePans();
    verticalPanCoverage();
    uniformPanOcclusion();
    hiddenPanOffsets();
    nearFootprints();
    plantAndLiftVisibility();
    roomSpriteSources();
    trackedActors();
    actorProjection();
    cachedScrollBands();
    fractionalScroll();
    retainedBackdrop();
    retainedBackdrop(true);
    stationaryParallax();
    coveredScroll();
    wipeDamage();
    irisDamage();
    animationEdges();
    stationaryAfterPan();
    counterDamage();
    floorProbes();
    pickupAreas();
    coinContacts();
    coinProbeOrder();
    fireThrows();
    waveFloorChecks();
    reserveItems();
    castlePlatforms();
    chainChompMotion();
    whirlpoolMotion();
    firebarMotion();
    burnerCycle();
    swimmerMotion();
    logMotion();
    skewerMotion();
    whompMotion();
    patrolMotion();
    musicClock();
    coinBrickTimers();
    contactSeams();
    slope();
    goals();
    if (argc == 2) {
        Cartridge cart(argv[1]);
        slopeRoutes(cart);
        damageRoute(cart);
        route(cart, false);
        route(cart, true);
        relay(cart);
        thirdCourse(cart, false);
        thirdCourse(cart, true);
        tower(cart);
        desert(cart);
        cloudRun(cart);
        chuteRun(cart);
        oasisRun(cart);
        wheelsRun(cart);
        blocksRun(cart);
        revisitCourses(cart);
        liveCampaign(cart);
        courseCoverage(cart);
        // Exercise the benchmark replays once in the ROM suite. This
        // checks the state and frame counts without comparing timings.
        for (const auto &entry : cpuBenchmarks) {
            cpuSample<false>(cart, entry.route);
            cpuSample<true>(cart, entry.route);
        }
    }
}
