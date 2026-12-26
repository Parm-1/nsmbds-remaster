#include "models.hpp"
#include "../tests/check.hpp"
#include <bit>
#include <iostream>

using namespace native;

static void coverage() {
    // Two disjoint meshes, including a much larger shape in the same bank.
    g3::Vertex vertices[] = {{{0, 0}}, {{2, 0}}, {{0, 2}}, {{0, 0}}, {{120, 0}}, {{0, 120}}};
    g3::Index indices[] = {0, 1, 2, 3, 4, 5};
    unsigned ends[] = {3, 6};
    g3::ActorCoverage coverage(vertices, indices, ends);
    g3::Actor draw[] = {{0, 3, {4, 4, 1, 0.5f}}};
    std::uint32_t rows[24]{};
    std::uint32_t ids[32 * 24]{};
    CHECK(!g3::ActorCoverage::listTiles(rows, ids));
    auto box = coverage.mask(rows, draw);
    CHECK(rows[0] == 1 && rows[1] == 0 && box.right == 8);
    draw[0].anchor = {254, 188, -1, 0.5f};
    draw[0].scaleY = -1;
    coverage.mask(rows, draw);
    CHECK(rows[23] == 0x80000000u);
    CHECK(g3::ActorCoverage::listTiles(rows, ids) == 2 && ids[0] == 0 && ids[1] == 767);
    std::fill_n(rows, 24, 0u);
    draw[0].first = 3;
    coverage.mask(rows, draw);
    CHECK(rows[23] != 0x80000000u);
    draw[0].first = 0;
    draw[0].count = 6;
    CHECK(coverage.mask(rows, draw).left == 133);
    draw[0].clip.left = 256;
    CHECK(coverage.mask(rows, draw).right == 0);
    std::fill_n(rows, 24, ~0u);
    CHECK(g3::ActorCoverage::listTiles(rows, ids) == std::size(ids));
    for (unsigned id = 0; id < std::size(ids); ++id) {
        CHECK(ids[id] == id);
    }
    ends[0] = 6;
    expectError<std::invalid_argument>([&] { g3::ActorCoverage bad(vertices, indices, ends); });
    ends[0] = 3;
    indices[0] = 99;
    expectError<std::invalid_argument>([&] { g3::ActorCoverage bad(vertices, indices, ends); });
}

// Validate the resources a graphics backend receives without creating a
// device. Keep only the data needed for visibility checks after upload.
struct Resources final : g3::ActorUpload {
    g3::ActorCoverage coverage;
    unsigned vertexCount = 0, indexCount = 0, textures = 0, palettes = 0;
    void writeTexture(unsigned offset, std::span<const std::byte> bytes) override {
        CHECK(!bytes.empty() && offset + bytes.size() <= 0x80000);
        ++textures;
    }
    void writePalette(unsigned offset, std::span<const std::byte> bytes) override {
        CHECK(!bytes.empty() && offset + bytes.size() <= 0x18000);
        ++palettes;
    }
    void loadActors(std::span<const g3::Vertex> vertices, std::span<const g3::Index> indices,
                    std::span<const unsigned> ends) override {
        CHECK(textures && palettes && !indexCount && !ends.empty());
        coverage = g3::ActorCoverage(vertices, indices, ends);
        CHECK(vertices.size() <= g3::Geometry::maxVertices);
        vertexCount = vertices.size();
        indexCount = indices.size();
    }
};

static void goals() {
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->spawnX = 32;
    room->spawnY = 144;
    room->goal = Course::Goal{112, 144, false};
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

static void route(const Cartridge &cart) {
    Level level(cart, {1, 1, 1});
    Stage stage(level);
    Resources resources;
    Models models(cart, resources, level.start());
    std::uint32_t hash = 2166136261u;
    unsigned tiles = 0, phases = 0;
    for (unsigned tick = 0; tick < Controls::finishTicks; ++tick) {
        CHECK(!stage.cleared());
        stage.step(Controls::finishRoute(tick));
        phases |= 1u << unsigned(stage.goal.phase);
        auto camera = stage.camera();
        auto actors = models.draw(stage, camera);
        for (auto &a : actors) {
            CHECK(a.count && a.first + a.count <= resources.indexCount);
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
        if (tick + 1 == Controls::pipeTicks) {
            CHECK(hash == 0x28b4892au && stage.coins == 24 && stage.transfers == 2);
        }
        stage.dirty.clear();
    }
    CHECK(phases == (2u << unsigned(Finish::Clear)) - 1);
    CHECK(hash == 0xa57d2c85u);
    CHECK(stage.cleared() && stage.goal.oneUp && !stage.goal.points && stage.extraLives == 1);
    CHECK(stage.transfers == 2 && stage.coins == 27 && stage.deaths == 0);
    CHECK(stage.stomps == 2 && stage.form == Form::Super);
    CHECK(stage.player.column() == 4248 && stage.player.row() == 480);
    std::cout << "frames=" << Controls::finishTicks << " state_hash=" << std::hex << hash << std::dec
              << " actor_tiles=" << tiles << " vertices=" << resources.vertexCount
              << " indices=" << resources.indexCount << '\n';
}

int main(int argc, char **argv) {
    coverage();
    goals();
    if (argc == 2) {
        route(Cartridge(argv[1]));
    }
}
