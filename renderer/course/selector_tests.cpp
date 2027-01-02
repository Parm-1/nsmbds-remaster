// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.hpp"
#include "mini_castle.hpp"
#include "moray_stars.hpp"
#include "mini_pipe.hpp"
#include "oasis_stars.hpp"
#include "mini_haunt.hpp"
#include "steer_stars.hpp"
#include "mini_maze.hpp"
#include "mini_striders.hpp"
#include "cliff_routes.hpp"
#include "mini_detours.hpp"
#include "world_three_stars.hpp"
#include "mini_sky.hpp"
#include "sky_bonus.hpp"
#include "shell_passage.hpp"
#include "../tests/check.hpp"
#include <iostream>
#include <memory>

using namespace native;
namespace {
void routes() {
    CourseProgress state;
    CourseSelector first(state, state.next, false);
    CHECK(!first.move(-1) && !first.changeWorld(1));
    CHECK(!first.open({1, 2, 1}) && !first.open({0, 1, 1}) && !first.open({1, 0, 1}));
    state.courses[0] = CourseProgress::normal | 7;
    state.next = {1, 2, 1};
    CourseSelector clear(state, {1, 1, 1}, true);
    CHECK(clear.selected().course == 2 && clear.move(-1) && clear.selected().course == 1);
    CHECK(clear.move(-1) && clear.selected().course == 2);
    state.courses[3] = CourseProgress::normal;
    state.courses[76] = CourseProgress::secret;
    state.courses[18] = CourseProgress::normal | CourseProgress::secret;
    CourseSelector branches(state, {7, 5, 1}, false);
    CHECK(branches.open({1, 5, 1}) && !branches.open({1, 6, 1}));
    CHECK(branches.open({7, 8, 1}) && !branches.open({7, 6, 1}));
    CHECK(branches.open({2, 9, 1}) && branches.open({2, 10, 1}) && !branches.open({5, 1, 1}));
    CHECK(branches.changeWorld(-1) && branches.selected().world == 2);
    state.courses[21] = CourseProgress::normal;
    state.courses[76] |= CourseProgress::normal;
    CourseSelector landed(state, state.next, false);
    CHECK(landed.open({5, 1, 1}) && landed.open({7, 6, 1}) && !landed.open({6, 12, 1}));
}
void gates() {
    // World, destination slot, required source slot. Zero starts at a
    // junction that can be reached before clearing the first course.
    constexpr unsigned boards[][3] = {{1, 6, 4}, {3, 4, 0}, {4, 7, 9}, {5, 5, 1}, {5, 6, 9}, {6, 7, 0}, {6, 8, 10}};
    for (unsigned i = 0; i < std::size(boards); ++i) {
        auto [world, target, source] = boards[i];
        CourseProgress state;
        state.next = {world, 1, 1};
        state.courses[12] = CourseProgress::normal | 7;
        state.courses[13] = CourseProgress::normal | 1;
        auto find = [&](CourseSelector &menu) {
            for (unsigned j = 0; j < 12; ++j) {
                if (menu.selected().course == target) {
                    return true;
                }
                menu.move(1);
            }
            return false;
        };
        CourseSelector before(state, state.next, false);
        CHECK(find(before) == !source);
        if (source) {
            state.courses[(world - 1) * 12 + source - 1] = CourseProgress::normal;
        }
        CourseSelector menu(state, state.next, false);
        CHECK(find(menu) && !menu.open(menu.selected()) && menu.price() == 5 && !menu.affordable());
        expectError<std::logic_error>([&] { menu.purchase(state); });
        state.courses[13] |= 2;
        CHECK(menu.affordable() && state.balance() == 5);
        state = menu.purchase(state);
        CHECK(menu.open(menu.selected()) && menu.price() == 0 && state.paidPaths == (1u << i));
        CHECK(state.earned() == 5 && state.balance() == 0 && state.spent() == 5);
        expectError<std::logic_error>([&] { menu.purchase(state); });
        state.next = {1, 1, 1};
        auto loaded = CourseProgress::decode(state.encode());
        CourseSelector reopened(loaded, loaded.next, false);
        CHECK(reopened.open({world, target, 1}) && loaded.balance() == 0);
    }
    CourseProgress state;
    state.courses[56] = CourseProgress::secret;
    CourseSelector secret(state, {5, 9, 1}, false);
    for (unsigned i = 0; i < 12; ++i) {
        CHECK(secret.selected().course != 6);
        secret.move(1);
    }
    state.courses[3] = CourseProgress::normal;
    state.courses[0] = state.courses[1] = CourseProgress::normal | 7;
    CourseSelector first(state, {1, 1, 1}, false);
    CHECK(first.move(-1) && first.selected().course == 6);
    state = first.purchase(state);
    CourseSelector next(state, {3, 1, 1}, false);
    CHECK(next.move(-1) && next.price() == 5 && !next.affordable());
    expectError<std::logic_error>([&] { next.purchase(state); });
}

using D = CourseSelector::Direction;
void mapRoutes() {
    CourseProgress state;
    CourseSelector fresh(state, state.next, false);
    CHECK(fresh.toggleMap() && fresh.inMap() && !fresh.navigate(D::Right));
    CHECK(fresh.toggleMap() && !fresh.inMap() && fresh.selected().course == 1);
    CourseSelector spare(state, {6, 12, 1}, false);
    CHECK(!spare.toggleMap() && !spare.inMap());

    state.courses[1] = CourseProgress::secret;
    CourseSelector bypass(state, {1, 2, 1}, false);
    CHECK(bypass.toggleMap() && !bypass.navigate(D::Right));
    CHECK(bypass.navigate(D::Down) && !bypass.selected().course);
    CHECK(bypass.navigate(D::Right) && !bypass.selected().course);
    CHECK(!bypass.navigate(D::Left) && !bypass.navigate(D::Pipe));
    CHECK(bypass.navigate(D::Right) && bypass.selected().course == 7);
    CHECK(bypass.navigate(D::Left) && bypass.toggleMap() && bypass.selected().course == 7);

    state.courses[18] = CourseProgress::normal;
    CourseSelector pipes(state, {2, 7, 1}, false);
    CHECK(pipes.toggleMap() && !pipes.navigate(D::Left));
    CHECK(pipes.navigate(D::Right) && !pipes.selected().course && !pipes.navigate(D::Right));
    CHECK(pipes.navigate(D::Pipe) && !pipes.selected().course);
    CHECK(pipes.navigate(D::Up) && pipes.selected().course == 9);
    CHECK(pipes.navigate(D::Down) && pipes.navigate(D::Pipe) && pipes.navigate(D::Left));
    CHECK(pipes.selected().course == 7 && pipes.toggleMap());

    state.courses[18] |= CourseProgress::secret;
    CourseSelector cannon(state, {2, 7, 1}, false);
    CHECK(cannon.toggleMap() && cannon.navigate(D::Left) && cannon.selected().course == 10);
    CHECK(!cannon.changeWorld(1) && !cannon.move(1));

    state.courses[76] = CourseProgress::secret;
    CourseSelector fork(state, {7, 5, 1}, false);
    CHECK(fork.toggleMap() && !fork.navigate(D::Down));
    CHECK(fork.navigate(D::Right) && fork.selected().course == 8 && fork.navigate(D::Left));
    CHECK(fork.selected().course == 5);
    state.courses[76] |= CourseProgress::normal;
    CourseSelector both(state, {7, 5, 1}, false);
    CHECK(both.toggleMap() && both.navigate(D::Down));
    CHECK(both.selected().course == 6 && !both.navigate(D::Left));

    state.courses[93] = CourseProgress::normal;
    CourseSelector last(state, {8, 10, 1}, false);
    CHECK(last.toggleMap() && !last.navigate(D::Right));
    CHECK(last.navigate(D::Down) && last.selected().course == 12);
    CHECK(last.navigate(D::Down) && last.selected().course == 10);
}

void mapBoards() {
    CourseProgress state;
    state.next = {3, 1, 1};
    CourseSelector menu(state, state.next, false);
    CHECK(menu.toggleMap() && menu.navigate(D::Left));
    CHECK(!menu.selected().course && menu.navigate(D::Down) && menu.selected().course == 4);
    CHECK(menu.price() == 5 && !menu.affordable() && !menu.navigate(D::Right));
    CHECK(menu.navigate(D::Left) && menu.navigate(D::Up) && menu.selected().course == 1);
    state.courses[0] = state.courses[1] = CourseProgress::normal | 7;
    CHECK(menu.navigate(D::Left) && menu.navigate(D::Down) && menu.affordable());
    state = menu.purchase(state);
    CHECK(!menu.price() && state.balance() == 1 && !menu.navigate(D::Right));
    CHECK(menu.navigate(D::Left) && menu.navigate(D::Up) && menu.selected().course == 1);
    state.courses[27] = CourseProgress::normal;
    CourseSelector reopened(state, {3, 4, 1}, false);
    CHECK(reopened.toggleMap() && reopened.navigate(D::Right) && reopened.navigate(D::Right));
    CHECK(reopened.selected().course == 2 && reopened.navigate(D::Left));
}

// The longest course-to-course shortcut has three intermediate stops.
// Do not cross a playable course to reach the expected destination.

bool reachable(CourseSelector menu, unsigned target, unsigned moves = 4) {
    if (!moves) {
        return false;
    }
    for (auto d : {D::Up, D::Down, D::Left, D::Right, D::Pipe}) {
        auto next = menu;
        if (!next.navigate(d)) {
            continue;
        }
        if (next.selected().course == target) {
            return true;
        }
        if (!next.selected().course && reachable(next, target, moves - 1)) {
            return true;
        }
    }
    return false;
}

void singleExits() {
    unsigned reached = 0;
    for (unsigned w = 1; w <= 8; ++w) {
        for (unsigned c = 1; c <= 12; ++c) {
            for (bool secret : {false, true}) {
                Address src{w, c, 1};
                auto dest = mapDestination(src, secret);
                if (!dest || dest->world != w) {
                    continue;
                }
                CourseProgress state;
                state.courses[(w - 1) * 12 + c - 1] = secret ? CourseProgress::secret : CourseProgress::normal;
                CourseSelector menu(state, src, false);
                CHECK(menu.toggleMap());
                // Five unused alternate rows have camera focus but no reveal.
                bool unused = w == 5 && secret && (c == 3 || c == 4 || c == 5 || c == 7 || c == 9);
                CHECK(reachable(menu, dest->course) == !unused);
                if (!unused) {
                    ++reached;
                }
            }
        }
    }
    CHECK(reached == 139);
}
void allRoutes() {
    // Use the actual LCD images to distinguish stops. This also catches a
    // cursor that moves logically but leaves the screen unchanged.
    CourseProgress state;
    for (unsigned i = 0; i < state.courses.size(); ++i) {
        if (Address::areaCount(i / 12 + 1, i % 12 + 1)) {
            state.courses[i] = CourseProgress::normal | CourseProgress::secret | 7;
        }
    }
    state.paidPaths = 127;
    unsigned stops = 0, edges = 0, courses = 0, pipes = 0;
    auto image = std::make_unique<CourseSelector::Screen>();
    for (unsigned world = 1; world <= 8; ++world) {
        CourseSelector start(state, {world, 1, 1}, false);
        CHECK(start.toggleMap());
        std::vector<CourseSelector> queue{start};
        std::vector<CourseSelector::Screen> images(1);
        start.paint(images.front());
        for (size_t i = 0; i < queue.size(); ++i) {
            CHECK(queue.size() < 32);
            ++stops;
            auto a = queue[i].selected();
            CHECK(a.world == world);
            if (a.course) {
                ++courses;
                CHECK(queue[i].open(a));
            }
            for (auto key : {D::Left, D::Right, D::Up, D::Down, D::Pipe}) {
                auto next = queue[i];
                if (!next.navigate(key)) {
                    continue;
                }
                ++edges;
                pipes += key == D::Pipe;
                next.paint(*image);
                CHECK(*image != images[i]);
                if (std::find(images.begin(), images.end(), *image) == images.end()) {
                    queue.push_back(next);
                    images.push_back(*image);
                }
            }
        }
    }
    CHECK(stops == 115 && courses == 85 && edges == 250 && pipes == 6);
    std::cout << "map_stops=" << stops << " mapped_courses=" << courses << " directed_exits=" << edges
              << " pipe_pairs=" << pipes / 2 << '\n';
}

void everyCourse() {
    CourseProgress state;
    for (unsigned i = 0; i < 96; ++i) {
        if (Address::areaCount(i / 12 + 1, i % 12 + 1)) {
            state.courses[i] = CourseProgress::normal;
        }
    }
    CourseSelector menu(state, state.next, false);
    auto screen = std::make_unique<CourseSelector::Screen>();
    auto confirm = std::make_unique<CourseSelector::Screen>();
    unsigned count = 0;
    for (unsigned w = 1; w <= 8; ++w) {
        unsigned mask = 0;
        do {
            auto a = menu.selected();
            CHECK(a.world == w && a.area == 1 && menu.open(a));
            unsigned bit = 1u << (a.course - 1);
            CHECK(!(mask & bit));
            mask |= bit;
            ++count;
            menu.paint(*screen);
            menu.paint(*confirm, true);
            CHECK(*screen != *confirm);
            CHECK(menu.move(1));
        } while (menu.selected().course != 1);
        CHECK(menu.changeWorld(1));
    }
    CHECK(count == 86 && menu.selected().world == 1);
}
void buyAfterRidge(const Cartridge &cart) {
    Level start(cart, {1, 1, 1});
    start.preloadNext(cart, 4);
    Stage stage(start);
    CourseProgress state;
    for (unsigned t = 0; t < Controls::ridgeTicks; ++t) {
        if (stage.cleared() && Controls::startsNextCourse(t)) {
            state.clear(stage);
            CHECK(stage.advance());
        }
        stage.step(Controls::ridge(t));
        stage.dirty.clear();
    }
    CHECK(stage.cleared() && stage.room().address.course == 4);
    state.clear(stage);
    CHECK(state.earned() == 10 && state.balance() == 10 && state.next.course == 5);
    CourseSelector menu(state, stage.room().address, true);
    CHECK(menu.selected().course == 5 && menu.toggleMap() && menu.navigate(D::Left) && menu.navigate(D::Down) &&
          menu.selected().course == 6);
    state = menu.purchase(state);
    CHECK(state.balance() == 5 && state.next.course == 5);
    Level branch(cart, menu.selected());
    state.enter(stage, branch);
    CHECK(stage.totalStars() == 10 && stage.room().address.course == 6 && stage.coins == state.coins);
    for (unsigned t = 0; t < Controls::sharkTicks; ++t) {
        stage.step(Controls::sharks(t));
        stage.dirty.clear();
    }
    CHECK(stage.cleared() && !stage.deaths && stage.totalStars() == 13 && stage.starCoinMask == 7);
    state.clear(stage);
    CHECK(state.earned() == 13 && state.balance() == 8 && state.next.world == 1 && state.next.course == 8);
    std::cout << "ridge_ticks=" << Controls::ridgeTicks << " opened=1-A shark_ticks=" << Controls::sharkTicks
              << " earned=" << state.earned() << " left=" << state.balance() << " next=1-8\n";
}

void miniBranches() {
    // Move the resume point away and change form before reopening the
    // selector. The destination must come from the saved exit bit.
    for (Address castle : {Address{2, 9, 1}, Address{5, 10, 1}}) {
        auto normal = mapDestination(castle, false);
        auto mini = mapDestination(castle, true);
        CHECK(normal && normal->world == castle.world + 1 && normal->course == 1);
        CHECK(mini && mini->world == castle.world + 2 && mini->course == 1);
        CourseProgress state;
        auto &record = state.courses[(castle.world - 1) * 12 + castle.course - 1];
        record = CourseProgress::secret;
        CourseSelector branch(state, state.next, false);
        CHECK(branch.open(*mini) && !branch.open(*normal));
        record |= CourseProgress::normal;
        CourseSelector both(state, state.next, false);
        CHECK(both.open(*normal) && both.open(*mini));
    }
}

void rouletteCycle() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 384;
    room->spawnX = 32;
    room->spawnY = 64;
    room->roulette = {104, 96, false};
    Stage s(*room);
    CHECK(s.toggles.size() == 1);
    constexpr Reward row[]{Reward::Mushroom, Reward::Flower, Reward::Star, Reward::Shell};
    for (unsigned i = 0; i < 40; ++i) {
        const auto &block = s.toggles.front();
        CHECK(block.roulette() && block.iconTick == i);
        CHECK(block.prize(false) == row[i / 10]);
        CHECK(block.prize(true) == (i >= 30 ? Reward::Mini : row[i / 10]));
        s.player = {32 * u, 64 * u};
        s.step({});
    }
    CHECK(!s.toggles.front().iconTick);
    for (bool down : {false, true}) {
        room->roulette->mini = down;
        auto &block = s.toggles.front();
        block.iconTick = 39;
        block.down = down;
        block.velocity = 2 * u;
        for (unsigned t = 1; t < 15; ++t) {
            s.step({});
            CHECK(s.toggles.size() == 1 && s.toggles.front().iconTick == 39);
            CHECK(s.items.empty() && s.liftFlags == 0);
        }
        s.step({});
        CHECK(s.toggles.empty() && room->terrain.cells[5][6] == 0x18);
        CHECK(s.items.size() == 1 && s.items.front().kind == (down ? Reward::Mini : Reward::Shell));
        s.restart();
        CHECK(room->terrain.cells[5][6] == 0 && s.toggles.size() == 1 && s.items.empty());
    }
}

void mazeContacts() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 512;
    room->height = 192;
    room->miniMaze = true;
    room->terrain.cells[5][4] = 1;
    Stage s(*room);
    CourseProgress{.form = Form::Mini}.restore(s);
    for (unsigned mask = 0; mask < 16; ++mask) {
        room->terrain.flags[1] = 0x08000000 | mask;
        for (int bit = 0; bit < 4; ++bit) {
            int floor = bit < 2 ? 80 : 88;
            int x = bit & 1 ? 76 : 68;
            s.player = {x * u, (floor - 1) * u, 0, 2 * u};
            s.step({});
            bool filled = (mask >> bit) & 1;
            CHECK(s.player.grounded == filled);
            CHECK(!filled || s.player.y == floor * u);
        }
    }
    // The top half is empty. The floor sensor must stop at y=88
    // even when one step crosses the middle of the cell.
    room->terrain.flags[1] = 0x0800000c;
    s.player = {68 * u, 87 * u, 0, 2 * u};
    s.step({});
    CHECK(s.player.grounded && s.player.y == 88 * u);
    room->terrain.flags[1] = 0x08000003;
    s.player = {68 * u, 95 * u, 0, -2 * u};
    s.step({});
    CHECK(!s.player.vy && s.player.row() == 94);
}

void miniWaterSurface() {
    constexpr int u = Body::unit;
    auto room = std::make_unique<Course>();
    room->width = 1024;
    room->height = 384;
    room->spawnX = 64;
    room->spawnY = 32;
    room->water = Course::Water{128, 0, 0, 0, 21};
    Stage s(*room);
    auto &p = s.player;
    auto drop = [&](Form form) {
        CourseProgress init;
        init.form = form;
        init.restore(s);
        p = {64 * u, 127 * u, 0, 2 * u};
    };
    // Falling in from above and standing still keeps the water contact
    // through seven stopped steps. The eighth releases the player.
    drop(Form::Mini);
    s.step({});
    CHECK(p.grounded && p.y == 128 * u && !s.swimming);
    for (int t = 1; t < 8; ++t) {
        s.step({});
        CHECK(p.grounded && p.y == 128 * u && !s.swimming);
    }
    s.step({});
    CHECK(!p.grounded && p.y > 128 * u);
    // Steering after release must not catch the surface from below.
    for (int t = 0; t < 6; ++t) {
        s.step({1, true});
    }
    CHECK(s.swimming && p.y > 132 * u);

    // Begin moving on the last supported update. Even a walk keeps
    // contact and starts a fresh countdown the next time we stop.
    drop(Form::Mini);
    for (int t = 0; t < 8; ++t) {
        s.step({});
    }
    s.step({1});
    CHECK(p.grounded && p.vx > 0 && p.y == 128 * u);
    p.vx = 0;
    for (int t = 1; t < 8; ++t) {
        s.step({});
        CHECK(p.grounded);
    }
    s.step({});
    CHECK(!p.grounded);

    // Jump from rest and land back on the surface.
    drop(Form::Mini);
    s.step({});
    s.step({0, false, true});
    CHECK(!p.grounded && p.y < 128 * u && p.vy < 0);
    for (int t = 0; !p.grounded && t < 120; ++t) {
        s.step({});
        CHECK(!s.swimming && p.y <= 128 * u);
    }
    CHECK(p.grounded && p.y == 128 * u);

    // The collision sample is fixed12, even when the wave mesh is
    // drawn at a whole-pixel origin. Test rising and falling surfaces.
    drop(Form::Mini);
    for (int t = 0; t < 64; ++t) {
        s.waterRise = (t < 32 ? t : 64 - t) * 0x240;
        s.step({1, true});
        CHECK(p.grounded && p.y == 128 * u - s.waterRise && !s.swimming);
    }
    CHECK(p.x > 128 * u);

    drop(Form::Mini);
    p.y = 32 * u;
    bool dove = false;
    for (int t = 0; !s.swimming && t < 90; ++t) {
        s.step({0, false, false, 1});
        dove |= s.pound.phase == GroundPound::Phase::Dive;
        CHECK(!p.grounded);
    }
    CHECK(dove && s.swimming);

    for (auto form : {Form::Small, Form::Super, Form::Fire, Form::Mini}) {
        drop(form);
        if (form == Form::Mini) {
            p.y = 144 * u; // An underwater entrance cannot land from below.
        }
        for (int t = 0; t < 12; ++t) {
            s.step({1, true});
            CHECK(!p.grounded);
        }
        CHECK(s.swimming);
    }
}

void miniWaterCourses(const Cartridge &cart) {
    // Both entrances use the regular save path. Only controller inputs
    // change the player's position after loading.
    constexpr int u = Body::unit;
    CourseProgress state;
    state.form = Form::Mini;
    state.next = {6, 2, 1};
    Level tide(cart, state.next);
    Stage s(tide);
    CourseProgress::decode(state.encode()).restore(s);
    auto &p = s.player;
    bool rising = false, falling = false;
    for (unsigned t = 0; t < 120; ++t) {
        int rise = s.waterRise;
        s.step({1, true});
        s.dirty.clear();
        if (t >= 65 && t < 113) {
            // At the far bank the slope is still under the surface.
            // Ground contact must not pull Mini down to the riverbed.
            CHECK(p.grounded && p.y == tide.start().water->level * u - rise && !s.swimming);
            rising |= s.waterRise > rise;
            falling |= s.waterRise < rise;
        } else if (t >= 113) {
            CHECK(p.grounded && p.y < tide.start().water->level * u - rise && !s.swimming);
        }
    }
    CHECK(rising && falling && p.column() >= 370 && !s.dying());

    state.next = {3, 1, 1};
    Level beach(cart, state.next);
    Stage entry(beach);
    for (bool jump : {false, true}) {
        CourseProgress::decode(state.encode()).restore(entry);
        const auto &feet = entry.player;
        for (unsigned t = 0; t < 151; ++t) {
            bool run = jump || t < 65;
            entry.step({run ? 1 : 0, run, jump && t >= 63 && t < 74});
            entry.dirty.clear();
            CHECK(entry.form == Form::Mini && !entry.dying());
            if (t == 62) {
                CHECK(feet.grounded && feet.y == 208 * u && !entry.swimming);
            }
            if (t == 80) {
                if (!jump) {
                    CHECK(entry.swimming && feet.y > 208 * u);
                    break;
                }
                CHECK(!feet.grounded && feet.vy < 0 && feet.y < 160 * u);
            }
        }
        if (jump) {
            CHECK(feet.grounded && feet.y == 208 * u && feet.column() > 1000 && !entry.swimming);
        }
    }
    std::cout << "mini_water=3-1,6-2 tide_contacts=48 jump=1 sink=1\n";
}

void miniPipeContacts(const Cartridge &cart) {
    // Isolate all short openings, including both directions of path 13.
    // The tile controls entry direction. In 8-4 area 2 the second type-17
    // record has a side entrance even though its exit would point down.
    struct Probe {
        Address room;
        unsigned id;
        Pipe mouth;
        unsigned area, view;
        int x, y;
    };
    constexpr Probe probes[]{
        {{1, 4, 1}, 4, Pipe::Up, 3, 1, 24, 156},      {{2, 1, 1}, 3, Pipe::Up, 3, 0, 24, 44},
        {{2, 1, 3}, 4, Pipe::Down, 1, 0, 3832, 416},  {{2, 4, 1}, 3, Pipe::Right, 1, 1, 1164, 1504},
        {{3, 4, 1}, 14, Pipe::Up, 3, 0, 52, 176},     {{4, 4, 1}, 2, Pipe::Up, 2, 0, 36, 352},
        {{4, 4, 2}, 0, Pipe::Right, 1, 0, 3208, 688}, {{5, 3, 1}, 2, Pipe::Up, 2, 0, 120, 108},
        {{5, 3, 2}, 0, Pipe::Down, 1, 0, 1880, 992},  {{6, 1, 1}, 2, Pipe::Left, 2, 0, 280, 364},
        {{7, 4, 1}, 4, Pipe::Down, 1, 2, 1400, 2256}, {{7, 5, 1}, 1, Pipe::Up, 3, 0, 36, 240},
        {{7, 8, 2}, 25, Pipe::Down, 2, 0, 184, 464},  {{7, 8, 2}, 26, Pipe::Up, 2, 0, 184, 540},
        {{8, 2, 2}, 11, Pipe::Left, 3, 0, 36, 224},   {{8, 4, 1}, 2, Pipe::Up, 2, 0, 120, 108},
        {{8, 4, 2}, 0, Pipe::Down, 1, 0, 3784, 752},  {{8, 4, 2}, 1, Pipe::Right, 1, 0, 3784, 752},
        {{8, 8, 1}, 2, Pipe::Up, 2, 0, 488, 300},     {{8, 8, 2}, 1, Pipe::Down, 1, 0, 1928, 480},
    };
    constexpr int u = Body::unit;
    for (auto probe : probes) {
        // In 2-4 the opening is in the starting view. Its record names
        // the destination view, so loading it by ID would skip the source.
        std::optional<unsigned> start = probe.id;
        if (probe.room.world == 2 && probe.room.course == 4) {
            start.reset();
        }
        Level level(cart, probe.room, start);
        auto *source = level.start().find(probe.id);
        CHECK(source && source->shortPipe());
        int dx = probe.mouth == Pipe::Left ? 1 : probe.mouth == Pipe::Right ? -1 : 0;
        int dy = probe.mouth == Pipe::Up ? 1 : probe.mouth == Pipe::Down ? -1 : 0;
        int x = source->x + (dx > 0 ? -4 : dx < 0 ? 20 : 5);
        int y = source->y + (dy > 0 ? 0 : dy < 0 ? 22 : 16);
        for (auto form : {Form::Small, Form::Mini}) {
            Stage s(level);
            CourseProgress init;
            init.form = form;
            init.restore(s);
            for (int t = 0; s.pipe() != Pipe::None && t < 250; ++t) {
                s.step({});
            }
            CHECK(s.pipe() == Pipe::None && !s.transfers);
            // Hold the probes against the tile while the side input timer runs.
            for (int t = 0; t < (dx ? 10 : 1); ++t) {
                CHECK(s.pipe() == Pipe::None);
                s.player = {x * u, y * u, 0, 0, dy >= 0};
                s.step({dx, false, false, dy});
            }
            if (form == Form::Small) {
                CHECK(s.pipe() == Pipe::None && !s.transfers);
                continue;
            }
            CHECK(s.pipe() == probe.mouth);
            bool path = false;
            for (int t = 0; s.pipe() != Pipe::None && t < 350; ++t) {
                s.step({});
                path |= s.insidePipe();
            }
            CHECK(s.pipe() == Pipe::None && s.transfers == 1 && !s.dying() && s.form == form);
            CHECK(path == (probe.room.world == 7 && probe.room.course == 8));
            CHECK(s.room().address.area == probe.area && s.room().viewId == probe.view);
            CHECK(s.player.x == probe.x * u && s.player.y == probe.y * u);
        }
    }
}

// Use a copy of the 1-4 save, so this route and 2-4 both start with
// the earned Mini Mushroom and neither depends on the other's clear.
void miniSkyCourse(const Cartridge &cart, CourseProgress saved) {
    Level climb(cart, {7, 4, 1});
    Stage s(climb);
    saved.restore(s);
    const auto &at = s.room().flyingCoin;
    CHECK(at && at->stationary && at->x == 152 && at->y == 480 && !s.room().snow);
    using Flying = Snowfield::FlyingCoin;
    int firstHeight = 0;
    for (unsigned t = 0; t < miniSkyTicks; ++t) {
        s.step(miniSky(t));
        s.dirty.clear();
        CHECK(s.form == Form::Mini && !s.dying() && !s.deaths);
        CHECK(s.cleared() == (t + 1 == miniSkyTicks));
        CHECK(s.starCoinMask == (t < 894 ? 0 : t < 1315 ? 1 : t < 2426 ? 3 : 7));
        CHECK(s.atCheckpoint() == (t >= 1837));
        CHECK(s.transfers == unsigned(t >= 3439));
        const auto &block = s.snow.flying;
        CHECK(block.rider == (t >= 2838 && t < 3024));
        if (block.rider) {
            CHECK(block.phase == Flying::Flight && !block.hold && !block.body.vx);
            CHECK(block.body.column() == at->x && s.player.grounded);
            CHECK(s.player.y == block.body.y - 15 * Body::unit);
            if (t == 2838) {
                firstHeight = block.body.y;
            } else if (t == 2902) {
                CHECK(block.body.y < firstHeight);
            } else if (t == 2966) {
                CHECK(block.body.y == firstHeight);
            }
        }
        if (t == 3134) {
            CHECK(s.player.column() == 100 && s.player.row() == 384);
        } else if (t == 3347) {
            CHECK(s.pipe() == Pipe::Down);
        } else if (t >= 3439) {
            CHECK(s.room().viewId == 2 && !s.room().flyingCoin && block.phase == Flying::Waiting);
        }
    }
    CHECK(s.alternateExit() && s.goal.points == 1000 && s.goal.timeBonus == 16050);
    CHECK(s.coins == saved.coins + 6 && !s.stomps && !s.doors && !s.sideExits);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 7 && resume.next.course == 11 && resume.next.area == 1);
    CHECK(resume.courses[6 * 12 + 3] == (CourseProgress::secret | 7));
    CHECK(resume.earned() == 5 && resume.form == Form::Mini);
    Level destination(cart, resume.next);
    resume.enter(s, destination);
    s.step({});
    CHECK(s.totalStars() == 5 && s.form == Form::Mini && !s.dying());
    std::cout << "mini_sky=7-4 secret=1 next=7-11 ticks=" << miniSkyTicks << '\n';
}

void cloudRailsProgress(const Cartridge &cart) {
    Level clouds(cart, {7, 1, 1});
    Stage s(clouds);
    CourseProgress saved;
    for (bool bonus : {false, true}) {
        saved.restore(s);
        auto input = bonus ? Controls::cloudRailsBonus : Controls::cloudRails;
        unsigned ticks = bonus ? Controls::cloudRailsBonusTicks : Controls::cloudRailsTicks;
        for (unsigned t = 0; t < ticks; ++t) {
            s.step(input(t));
            s.dirty.clear();
            CHECK(!s.deaths && !s.dying());
            if (bonus && t == 1561) {
                // Picking up coin 1 again must not credit it twice.
                CHECK(s.starCoinMask == 1 && s.totalStars() == 2);
            }
        }
        CHECK(s.cleared() && s.starCoinMask == (bonus ? 3 : 5));
        saved.clear(s);
        saved = CourseProgress::decode(saved.encode());
        CHECK(saved.earned() == (bonus ? 3 : 2));
    }
    CHECK(saved.courses[6 * 12] == (CourseProgress::normal | 7));
    std::cout << "cloud_rails_progress=7-1 clears=2 stars=3\n";
}

void steerStarsCourse(const Cartridge &cart) {
    Level shaft(cart, {7, 2, 1});
    Stage s(shaft);
    CourseProgress saved{.reserve = Reward::Shell};
    saved.restore(s);
    const auto capacity = s.koopas.capacity();
    for (unsigned t = 0; t < steerStarsTicks; ++t) {
        if (t == steerStarsRelease) {
            CHECK(s.form == Form::Small && s.useReserve());
        }
        s.step(steerStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == steerStarsTicks));
        CHECK(s.atCheckpoint() == (t >= 5349));
        CHECK(s.starCoinMask == (t < 2777 ? 0 : t < 7860 ? 1 : t < 8801 ? 3 : 7));
        if (t == 7628) {
            CHECK(s.dirty.size() == 2 && s.form == Form::Shell);
        } else if (t == 7670 || t == 7748) {
            // Both strikes reach the opposite edge of the wrapping shaft.
            CHECK(s.blueShell.active && s.dirty.size() == 1);
            CHECK(s.room().terrain.cells[82][t == 7670 ? 15 : 14] == 0);
        } else if (t == 7860) {
            CHECK(s.blueShell.active && s.player.column() == 224);
        } else if (t == 8107) {
            CHECK(s.player.grounded && s.shiftingLift.started && !s.blueShell.active);
        }
        s.dirty.clear();
    }
    CHECK(s.koopas.capacity() == capacity && s.transfers == 2 && s.coins == 15 && s.stomps == 7);
    CHECK(s.goal.points == 200 && s.goal.timeBonus == 9400 && !s.alternateExit());
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.earned() == 3 && resume.form == Form::Shell && resume.reserve == Reward::None);
    CHECK(resume.courses[6 * 12 + 1] == (CourseProgress::normal | 7));
    std::cout << "steer_stars=7-2 ticks=" << steerStarsTicks << " next=" << resume.next.world << '-'
              << resume.next.course << '\n';
}

void ghostStarsCourse(const Cartridge &cart) {
    Level house(cart, {4, 8, 1});
    Stage s(house);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    const auto blocks = s.strips.capacity();
    const auto coins = s.starCoins.capacity();
    for (unsigned t = 0; t < ghostStarsTicks; ++t) {
        if (t == ghostStarsRelease) {
            CHECK(s.form == Form::Super && s.starCoinMask == 1 && s.storedPower() == Reward::Mini);
            CHECK(s.useReserve());
        }
        s.step(ghostStars(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == ghostStarsTicks));
        CHECK(s.form == (t < 1006 ? Form::Small : t < 2423 ? Form::Super : Form::Mini));
        CHECK(s.starCoinMask == (t < 2122 ? 0 : t < 5422 ? 1 : t < 6493 ? 3 : 7));
        if (t == 925) {
            CHECK(s.strips.size() == 4 && s.strips.front().used && s.storedPower() == Reward::Mini);
        } else if (t == 1823 || t == 1824) {
            CHECK((s.room().terrain.cells[36][78] == 0) == (t == 1824));
        } else if (t == 1869) {
            CHECK(s.player.grounded && s.player.row() == 576 && s.player.column() == 1262);
        } else if (t == 2699) {
            CHECK(s.ridingTable == 3 && s.storedPower() == Reward::None);
        }
    }
    CHECK(s.alternateExit() && s.goal.oneUp && s.extraLives == 1 && !s.goal.points);
    CHECK(s.strips.capacity() == blocks && s.starCoins.capacity() == coins);
    CHECK(s.goal.timeBonus == 13500 && s.coins == 15 && s.doors == 4 && s.transfers == 1);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.earned() == 3 && resume.form == Form::Mini && resume.reserve == Reward::None);
    CHECK(resume.courses[3 * 12 + 7] == (CourseProgress::secret | 7));
    CHECK(resume.next.world == 4 && resume.next.course == 11 && resume.next.area == 1);
    Level cannon(cart, resume.next);
    resume.enter(s, cannon);
    s.step({});
    CHECK(s.totalStars() == 3 && s.form == Form::Mini && !s.dying());
    std::cout << "ghost_stars=4-8 secret=1 next=4-11 ticks=" << ghostStarsTicks << '\n';
}

void miniHauntCourse(const Cartridge &cart, CourseProgress saved) {
    Level house(cart, {4, 8, 1});
    Stage s(house);
    saved.restore(s);
    CHECK(s.form == Form::Mini && s.totalStars() == 2 && !s.starCoinMask);
    for (unsigned t = 0; t < miniHauntTicks; ++t) {
        s.step(miniHaunt(t));
        s.dirty.clear();
        CHECK(s.form == Form::Mini && !s.dying() && !s.deaths);
        CHECK(s.cleared() == (t + 1 == miniHauntTicks));
        CHECK(s.blueActive == (t >= 1768 && t < 2442));
        CHECK(s.transfers == unsigned(t >= 2042));
        CHECK(s.doors == unsigned(t >= 2816) + unsigned(t >= 4665));
        CHECK(s.starCoinMask == (t < 3337 ? 0 : t < 4408 ? 2 : 6));
        if (t == 1955) {
            CHECK(s.pipe() == Pipe::Right);
        } else if (t == 2448 || t == 3034 || t == 3673) {
            CHECK(s.redTicks == 540);
        } else if (t == 2816) {
            CHECK(s.room().address.area == 2 && s.room().viewId == 3 && !s.redTicks);
        } else if (t == 4218) {
            CHECK(!s.redTicks && s.player.column() == 591 && s.player.row() == 382);
        } else if (t == 4665) {
            CHECK(s.room().address.area == 3 && s.room().viewId == 1);
        }
    }
    CHECK(s.alternateExit() && s.goal.oneUp && !s.goal.points && s.goal.timeBonus == 15150);
    CHECK(s.extraLives == saved.extraLives + 1 && s.coins == saved.coins + 7);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 4 && resume.next.course == 11 && resume.next.area == 1);
    CHECK(resume.courses[3 * 12 + 7] == (CourseProgress::secret | 6));
    CHECK(resume.earned() == 4 && resume.form == Form::Mini && resume.extraLives == s.extraLives);
    Level cannon(cart, resume.next);
    resume.enter(s, cannon);
    s.step({});
    CHECK(s.totalStars() == 4 && s.form == Form::Mini && !s.dying());
    std::cout << "mini_haunt=4-8 secret=1 next=4-11 ticks=" << miniHauntTicks << '\n';
}

void shellPassageCourse(const Cartridge &cart) {
    Level tower(cart, {1, 7, 1});
    Stage s(tower);
    CourseProgress saved{.reserve = Reward::Shell};
    saved.restore(s);
    for (unsigned t = 0; t < shellPassageTicks; ++t) {
        if (t == shellReleaseTick) {
            CHECK(s.room().viewId == 2 && s.storedPower() == Reward::Shell);
            CHECK(s.useReserve() && !s.useReserve());
        }
        s.step(shellPassage(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == shellPassageTicks));
        CHECK(s.form == (t < 3211 ? Form::Small : Form::Shell));
        if (t == 3350) {
            CHECK(s.blueShell.active && s.crouched && s.player.vx == Stage::BlueShell::speed);
            auto release = s;
            release.step({1, false});
            CHECK(!release.blueShell.active && !release.crouched);
        } else if (t == 3361 || t == 3415 || t == 3481 || t == 3623) {
            CHECK(s.blueShell.active && s.player.vx == -Stage::BlueShell::speed);
            CHECK(s.player.column() == (t == 3361 ? 1016 : t == 3415 ? 1032 : t == 3481 ? 1048 : 1240));
        } else if (t == 3888) {
            CHECK(s.blueShell.active && s.player.grounded && s.player.row() == 1968);
        } else if (t == 3900) {
            CHECK(!s.blueShell.active && s.pipe() == Pipe::Left);
        }
    }
    CHECK(s.alternateExit() && s.goal.points == 800 && s.goal.timeBonus == 20700);
    CHECK(!s.blueShell.active && s.storedPower() == Reward::None);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 1 && resume.next.course == 9 && resume.next.area == 1);
    CHECK(resume.courses[6] == (CourseProgress::secret | 3));
    CHECK(resume.earned() == 2 && resume.form == Form::Shell && resume.reserve == Reward::None);
    Level cannon(cart, resume.next);
    resume.enter(s, cannon);
    s.step({});
    CHECK(s.totalStars() == 2 && s.form == Form::Shell && !s.dying());
    std::cout << "shell_passage=1-7 secret=1 next=1-9 ticks=" << shellPassageTicks << '\n';
}

void sharkShellCourse(const Cartridge &cart) {
    Level water(cart, {1, 6, 1});
    Stage s(water);
    CourseProgress saved;
    for (unsigned t = 0; t < sharkShellTicks; ++t) {
        s.step(sharkShell(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == sharkShellTicks));
        CHECK(s.form == (t < 3050 ? Form::Small : Form::Shell));
        CHECK(s.storedPower() == Reward::None);
        if (t == 2903) {
            CHECK(s.starCoinMask == 3 && s.toggles.size() == 1);
            const auto &block = s.toggles.front();
            CHECK(block.roulette() && block.velocity && block.prize(false) == Reward::Shell);
        } else if (t == 2918) {
            CHECK(s.toggles.empty() && s.items.size() == 1 && s.items.front().kind == Reward::Shell);
            CHECK(s.room().terrain.cells[26][151] == 0x18);
        }
    }
    CHECK(s.starCoinMask == 7 && s.transfers == 4 && s.goal.timeBonus == 9350);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 1 && resume.next.course == 8 && resume.earned() == 3);
    CHECK(resume.form == Form::Shell && resume.reserve == Reward::None);
    Level castle(cart, resume.next);
    resume.enter(s, castle);
    s.step({});
    CHECK(s.totalStars() == 3 && s.form == Form::Shell && !s.dying());
    std::cout << "shark_shell=1-6 earned=3 next=1-8 ticks=" << sharkShellTicks << '\n';
}

void iceShellCourse(const Cartridge &cart) {
    Level ice(cart, {5, 6, 1});
    Stage s(ice);
    CourseProgress saved{.reserve = Reward::Shell};
    saved.restore(s);
    for (unsigned t = 0; t < iceShellTicks; ++t) {
        if (t == iceShellReleaseTick) {
            CHECK(s.starCoinMask == 7 && s.atCheckpoint() && s.useReserve());
        }
        s.step(iceShell(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == iceShellTicks));
        CHECK(s.form == (t < 3294 ? Form::Small : Form::Shell));
        CHECK(s.room().viewId == unsigned(t >= 3806));
        if (t == 3451) {
            CHECK(s.blueShell.active && s.player.vx < 0 && s.player.vx > -Stage::BlueShell::speed);
        } else if (t == 3485 || t == 3555) {
            CHECK(s.blueShell.active && s.player.vx > 0 && s.player.column() == (t == 3485 ? 3432 : 3416));
        } else if (t == 3692) {
            CHECK(!s.blueShell.active && s.pipe() == Pipe::Right);
        }
    }
    CHECK(s.alternateExit() && s.starCoinMask == 7 && s.goal.points == 800 && s.goal.timeBonus == 15550);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 5 && resume.next.course == 10 && resume.next.area == 1);
    CHECK(resume.courses[4 * 12 + 5] == (CourseProgress::secret | 7) && resume.reserve == Reward::None);
    Level castle(cart, resume.next);
    resume.enter(s, castle);
    s.step({});
    CHECK(s.totalStars() == 3 && s.form == Form::Shell && !s.dying());
    std::cout << "ice_shell=5-6 secret=1 next=5-10 ticks=" << iceShellTicks << '\n';
}

void miniDesertPassage(const Cartridge &cart) {
    Level level(cart, {2, 1, 1});
    Stage s(level);
    CourseProgress{.reserve = Reward::Mini}.restore(s);
    // Drop beside the tall step instead of wall jumping out. The way
    // through the maze crosses the bottom row before climbing back up.
    constexpr unsigned fork = 1209;
    static constexpr Controls::Run passage[] = {
        {205, 0}, {230, 0, false, 1}, {130, 1}, {150, -1}, {110, 1},
        {32, 1, true}, {70, 1}, {32, 1, true}, {100, -1}, {25, 1}, {20, 0, true},
        {48, -1}, {20, -1, true}, {40, -1}, {18, 1, true}, {142, 1}, {35, 0, true, -1}, {211, 0},
    };
    for (unsigned t = 0; t < 2827; ++t) {
        if (t == fork) {
            CHECK(s.useReserve());
        }
        s.step(t < fork ? Controls::desert(t) : Controls::sprint<passage>(t - fork));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths);
        CHECK(s.room().miniMaze == (t >= 1516 && t < 2694));
        if (t == 1643 || t == 2033 || t == 2360) {
            CHECK(s.player.grounded && s.player.row() == (t == 1643 ? 72 : t == 2033 ? 176 : 104));
            CHECK(s.coins == (t == 1643 ? 20u : t == 2033 ? 24u : 30u));
        }
    }
    CHECK(s.transfers == 2 && s.pipe() == Pipe::None && s.room().address.area == 1);
    CHECK(s.player.column() == 3832 && s.player.row() == 416 && s.atCheckpoint());
    CHECK(s.form == Form::Mini && s.coins == 36 && s.starCoinMask == 1);
    std::cout << "mini_desert=2-1 returned=1 ticks=2827\n";
}

void miniWigglerPassage(const Cartridge &cart) {
    Level level(cart, {4, 4, 1});
    Stage s(level);
    CourseProgress{.reserve = Reward::Mini}.restore(s);
    // Release the reserve before coin three. Bounce on the Wiggler
    // and brake above the small pipe as the mushroom comes down.
    constexpr unsigned fork = 2046;
    static constexpr Controls::Run passage[] = {
        {42, -1}, {2, 0}, {10, -1}, {280, 0, false, 1},
        // Descend the narrow steps on the left, then hop between pipes.
        {56, -1}, {64, 1}, {60, -1}, {55, 1}, {62, -1}, {104, 1},
        {12, 1, true}, {126, 1}, {20, 1, true}, {74, 1}, {26, 1, true}, {119, 1},
        {22, 1, true}, {88, 1}, {24, 1, true}, {152, 1}, {36, 1, true}, {118, 1},
        {10, -1}, {34, 0, true, -1}, {210, 0},
    };
    for (unsigned t = 0; t < 3852; ++t) {
        if (t == 1955) {
            CHECK(s.starCoinMask == 3 && s.useReserve());
        }
        s.step(t < fork ? Controls::wigglerTrail(t) : Controls::sprint<passage>(t - fork));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths);
        CHECK(s.room().address.area == (t >= 2260 && t < 3729 ? 2u : 1u));
        if (t >= 2106) {
            CHECK(s.form == Form::Mini && s.starCoinMask == 7 && s.atCheckpoint());
        }
        if (t == 2676 || t == 3157 || t == 3597) {
            CHECK(s.room().miniMaze && s.player.grounded && s.player.row() == (t == 2676 ? 488 : 480));
            CHECK(s.coins == (t == 2676 ? 22u : t == 3157 ? 28u : 32u));
        }
    }
    CHECK(s.transfers == 2 && s.pipe() == Pipe::None && s.stomps == 13);
    CHECK(s.player.column() == 3440 && s.player.row() == 688 && s.coins == 32);
    std::cout << "mini_wiggler=4-4 returned=1 ticks=3852\n";
}

void megaBatteryCourse(const Cartridge &cart) {
    Level level(cart, {7, 5, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    const Course *bonus = nullptr;
    for (unsigned t = 0; t < megaBatteryTicks; ++t) {
        if (t == miniBatteryRelease) {
            CHECK(s.useReserve());
        }
        s.step(megaBattery(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && !s.atCheckpoint() && s.cleared() == (t + 1 == megaBatteryTicks));
        CHECK(s.starCoinMask == (t < 701 ? 0 : t < 2457 ? 1 : t < 4180 ? 3 : 7));
        CHECK(s.transfers == unsigned(t >= 1403) + unsigned(t >= 3335));
        CHECK(s.form == (t < 1138 ? Form::Small : t < 2207 ? Form::Mini : t < 3115 ? Form::Mega
                                                               : t < 4129 ? Form::Super : Form::Small));
        if (t == 2052) {
            bonus = &s.room();
            CHECK(bonus->address.area == 3 && s.bumps.size() == 1 && s.bumps[0].reward == Reward::Mega);
        } else if (t == 2137) {
            CHECK(s.items.size() == 1 && s.items[0].age == 70 && s.items[0].kind == Reward::Mega);
            CHECK(bonus->terrain.cells[11][23] == 0x18 && bonus->terrain.cells[14][18]);
        } else if (t == 2207) {
            CHECK(s.items.empty() && s.transform == 68 && s.megaTimer == 840 && s.verticalScale() < 1);
        } else if (t == 2275) {
            CHECK(!s.transform && s.megaTimer == 840 && s.verticalScale() == 3.5f);
        } else if (t == 2457) {
            CHECK(!bonus->terrain.cells[14][18] && !bonus->terrain.cells[11][9]);
            CHECK(s.player.column() - int(s.camera().x) >= 24 && s.player.column() - int(s.camera().x) <= 232);
            CHECK(bonus->terrain.cells[10][29] && bonus->terrain.cells[14][1]);
        } else if (t == 3115) {
            CHECK(!s.megaTimer && s.transform == 60 && s.verticalScale() == 3.5f);
        } else if (t == 3175) {
            CHECK(!s.transform && s.verticalScale() == 1 && s.protection);
        }
    }
    CHECK(s.coins == 21 && s.stomps == 9 && s.goal.points == 200 && s.goal.timeBonus == 15450);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 7 && resume.next.course == 6 && resume.form == Form::Small);
    CHECK(resume.earned() == 3 && resume.coins == 21 && resume.reserve == Reward::None);
    s.restart();
    CHECK(!s.megaTimer && s.form == Form::Small && s.storedPower() == Reward::Mini);
    CHECK(bonus->terrain.cells[11][23] == 0x4d && bonus->terrain.cells[14][18] && bonus->terrain.cells[11][9]);
    std::cout << "mega_battery=7-5 earned=3 next=7-6 ticks=" << megaBatteryTicks << '\n';
}

void miniBatteryCourse(const Cartridge &cart) {
    Level level(cart, {7, 5, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    for (unsigned t = 0; t < miniBatteryTicks; ++t) {
        if (t == miniBatteryRelease) {
            CHECK(s.form == Form::Small && s.starCoinMask == 1 && s.useReserve());
        }
        s.step(miniBattery(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && !s.atCheckpoint() && s.cleared() == (t + 1 == miniBatteryTicks));
        CHECK(s.form == (t < 1138 ? Form::Small : Form::Mini));
        CHECK(s.starCoinMask == (t < 701 ? 0 : t < 2876 ? 1 : 5));
        CHECK(s.transfers == unsigned(t >= 1403) + unsigned(t >= 2000));
        CHECK(s.room().address.area == (t >= 1403 && t < 2000 ? 3u : 1u));
        if (t == 1221 || t == 1222 || t == 2119) {
            CHECK(s.room().terrain.cells[29][131] == (t == 1221 ? 0x19 : 0));
        }
        if (t == 1296 || t == 1890) {
            CHECK(s.pipe() == (t == 1296 ? Pipe::Up : Pipe::Left));
        }
    }
    CHECK(s.coins == 18 && s.stomps == 6 && s.goal.points == 100 && s.goal.timeBonus == 16850);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 7 && resume.next.course == 6 && resume.form == Form::Mini);
    CHECK(resume.earned() == 2 && resume.coins == 18 && resume.reserve == Reward::None);
    std::cout << "mini_battery=7-5 earned=2 next=7-6 ticks=" << miniBatteryTicks << '\n';
}

void miniScuttleCourse(const Cartridge &cart) {
    Level level(cart, {8, 4, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    for (unsigned t = 0; t < miniScuttleTicks; ++t) {
        if (t == miniScuttleRelease) {
            CHECK(s.form == Form::Small && s.starCoinMask == 3 && s.useReserve());
        }
        s.step(miniScuttle(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == miniScuttleTicks));
        CHECK(s.form == (t < 1942 ? Form::Small : Form::Mini));
        CHECK(s.starCoinMask == (t < 712 ? 0 : t < 1327 ? 1 : t < 3275 ? 3 : 7));
        CHECK(s.transfers == unsigned(t >= 2296) + unsigned(t >= 3407));
        bool maze = t >= 2296 && t < 3407;
        CHECK(s.room().address.area == (maze ? 2u : 1u) && s.room().miniMaze == maze);
        if (t == 2705 || t == 2980 || t == 3111 || t == 3209) {
            CHECK(s.player.grounded && s.player.row() == (t == 2705 ? 224 : t == 2980 ? 160 : t == 3111 ? 80 : 88));
        }
        if (t == 3307) {
            CHECK(s.pipe() == Pipe::Right && s.player.row() == 112);
        }
    }
    CHECK(s.coins == 25 && s.stomps == 4 && s.goal.points == 100 && s.goal.timeBonus == 11300);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 8 && resume.next.course == 11 && resume.form == Form::Mini);
    CHECK(resume.earned() == 3 && resume.coins == 25 && resume.reserve == Reward::None);
    std::cout << "mini_scuttle=8-4 earned=3 next=8-11 ticks=" << miniScuttleTicks << '\n';
}

void miniKabombContact(const Cartridge &cart) {
    Level level(cart, {8, 8, 1});
    Stage s(level);
    constexpr int u = Body::unit;
    for (bool dive : {false, true}) {
        CourseProgress{.form = Form::Mini}.restore(s);
        auto &enemy = s.kabombs.front();
        enemy.body = {136 * u, 464 * u};
        enemy.phase = Kabomb::Stand;
        enemy.fuse = 24;
        s.player = {136 * u, 447 * u, 0, 3 * u};
        if (dive) {
            s.pound.phase = GroundPound::Phase::Dive;
        }
        s.step({});
        CHECK(!s.dying() && !s.player.grounded && s.player.vy == -0x3330);
        CHECK(s.pound.phase == GroundPound::Phase::None && s.stomps == unsigned(dive));
        CHECK(enemy.phase == (dive ? Kabomb::Defeated : Kabomb::Stand));
        CHECK(enemy.fuse == 23);
    }
}

void cisternStarClear(const Cartridge &cart) {
    Level level(cart, {8, 2, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    for (unsigned t = 0; t < cisternStarsTicks; ++t) {
        if (t == cisternStarsRelease) {
            CHECK(s.atCheckpoint() && s.useReserve());
        }
        s.step(cisternStars(t));
        CHECK(s.starCoinMask == (t < 2979 ? 0u : t < 3974 ? 1u : t < 4932 ? 3u : 7u));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == cisternStarsTicks));
        s.dirty.clear();
    }
    CHECK(s.transfers == 6 && s.form == Form::Mini && s.goal.timeBonus == 9400);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.earned() == 3 && resume.form == Form::Mini && resume.reserve == Reward::None);
    CHECK(resume.coins == 12 && resume.next.world == 8 && resume.next.course == 9);
}

void miniDetours(const Cartridge &cart) {
    for (bool ice : {true, false}) {
        Level level(cart, ice ? Address{5, 3, 1} : Address{8, 2, 1});
        Stage s(level);
        CourseProgress saved{.reserve = Reward::Mini};
        saved.restore(s);
        constexpr unsigned iceTransfers[] = {1318, 1932};
        constexpr unsigned waterTransfers[] = {199, 1131, 2191, 2509, 3093, 4059, 5753};
        const auto transfers = ice ? std::span<const unsigned>(iceTransfers) : std::span<const unsigned>(waterTransfers);
        constexpr unsigned areas[] = {1, 2, 2, 3, 2, 2, 2, 1};
        constexpr unsigned views[] = {0, 0, 1, 0, 2, 3, 4, 1};
        const unsigned ticks = ice ? miniGlideTicks : miniCisternTicks;
        unsigned n = 0;
        for (unsigned t = 0; t < ticks; ++t) {
            if (t == (ice ? miniGlideRelease : miniCisternRelease)) {
                CHECK(s.useReserve());
            }
            s.step(ice ? miniGlide(t) : miniCistern(t));
            if (n < transfers.size() && t == transfers[n]) {
                ++n;
            }
            CHECK(s.transfers == n && !s.deaths && !s.dying());
            CHECK(s.cleared() == (t + 1 == ticks));
            if (ice) {
                CHECK(s.room().address.area == (n == 1 ? 2u : 1u) && s.room().viewId == 0);
                CHECK(s.starCoinMask == (t < 730 ? 0u : t < 2819 ? 1u : 5u));
                CHECK(!s.atCheckpoint());
            } else {
                CHECK(s.room().address.area == areas[n] && s.room().viewId == views[n]);
                CHECK(s.starCoinMask == (t < 3673 ? 0u : t < 4635 ? 2u : 6u));
                CHECK(s.atCheckpoint() == (t >= 2659));
                if (t == 2059) {
                    CHECK(s.form == Form::Mini && s.player.grounded && s.player.row() == s.waterLevel());
                }
            }
            s.dirty.clear();
        }
        CHECK(n == transfers.size() && s.form == Form::Mini && !s.alternateExit());
        saved.clear(s);
        auto resume = CourseProgress::decode(saved.encode());
        auto next = s.nextAddress();
        CHECK(next && resume.next.world == next->world && resume.next.course == next->course);
        CHECK(resume.earned() == 2 && resume.form == Form::Mini && resume.reserve == Reward::None);
        CHECK(resume.coins == (ice ? 9 : 13));
    }
}

void cliffDetours(const Cartridge &cart) {
    Level level(cart, {6, 1, 1});
    Stage s(level);
    for (bool mini : {true, false}) {
        CourseProgress saved{.reserve = mini ? Reward::Mini : Reward::None};
        saved.restore(s);
        const auto count = mini ? miniCliffTicks : cliffHangTicks;
        for (unsigned t = 0; t < count; ++t) {
            if (mini && t == miniCliffRelease) {
                CHECK(s.useReserve());
            }
            s.step(mini ? miniCliff(t) : cliffHang(t));
            CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == count));
            if (mini) {
                CHECK(s.transfers == (t < 1978 ? 0u : t < 2427 ? 1u : 2u));
                CHECK(s.room().address.area == (s.transfers == 1 ? 2u : 1u));
                CHECK(!s.starCoinMask);
            } else {
                CHECK(!s.transfers && s.starCoinMask == (t < 1739 ? 0u : 4u));
                if (t == 1739) {
                    CHECK(s.ledge.below() && s.player.row() == 448);
                }
            }
            s.dirty.clear();
        }
        saved.clear(s);
        auto resume = CourseProgress::decode(saved.encode());
        auto next = s.nextAddress();
        CHECK(next && resume.next.world == 6 && resume.next.course == next->course);
        CHECK(resume.earned() == (mini ? 0u : 1u) && resume.reserve == Reward::None);
        CHECK(resume.form == (mini ? Form::Mini : Form::Small) && resume.coins == (mini ? 12 : 10));
    }
}

void miniStridersCourse(const Cartridge &cart) {
    Level level(cart, {3, 4, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    constexpr unsigned transfers[] = {1993, 2916, 3395, 3732, 4196, 4734};
    unsigned count = 0;
    for (unsigned t = 0; t < miniStridersTicks; ++t) {
        if (t == miniStridersRelease) {
            CHECK(s.useReserve());
        }
        s.step(miniStriders(t));
        if (count < std::size(transfers) && t == transfers[count]) {
            ++count;
        }
        CHECK(s.transfers == count && s.room().address.area == (count == 2 ? 3u : count == 6 ? 2u : 1u));
        CHECK(s.starCoinMask == (t < 1507 ? 0 : t < 1744 ? 1 : t < 3993 ? 3 : 7));
        CHECK(!s.deaths && !s.dying() && s.cleared() == (t + 1 == miniStridersTicks));
        if (t == 2689 || t == 2690) {
            // The second drop opens the Mini pipe but leaves its left neighbor intact.
            const auto &row = s.room().terrain.cells[78];
            CHECK(row[21] == 25 && row[22] == (t == 2689 ? 25 : 0) && row[23] == row[22]);
            CHECK(s.form == Form::Mini && s.room().viewId == 1);
        }
        s.dirty.clear();
    }
    CHECK(s.stomps == 9 && s.coins == 20 && s.atCheckpoint() && s.goal.timeBonus == 15700);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.earned() == 3 && resume.form == Form::Mini && resume.coins == 20);
    auto next = s.nextAddress();
    CHECK(resume.reserve == Reward::None && next && resume.next.world == next->world && resume.next.course == next->course);
    std::cout << "mini_striders_clear=3-4 earned=3 next=3-" << resume.next.course << " ticks=" << miniStridersTicks << '\n';
}

void oasisStarsCourse(const Cartridge &cart) {
    Level level(cart, {2, 4, 1});
    Stage s(level);
    for (unsigned t = 0; t < oasisStarsTicks; ++t) {
        s.step(oasisStars(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == oasisStarsTicks));
        CHECK(s.starCoinMask == (t < 546 ? 0 : t < 3586 ? 1 : t < 4951 ? 3 : 7));
        CHECK(s.transfers == unsigned(t >= 2358) + unsigned(t >= 3214));
        CHECK(s.room().address.area == (t >= 2358 && t < 3214 ? 2u : 1u));
        CHECK(s.room().viewId == 0 && s.atCheckpoint() == (t >= 4635));
        if (t == 2460 || t == 3333) {
            CHECK(s.pipe() == Pipe::None);
            CHECK(s.player.column() == (t == 2460 ? 32 : 2752));
            CHECK(s.player.row() == (t == 2460 ? 116 : 432));
        }
    }
    CHECK(!s.alternateExit() && s.coins == 4 && s.stomps == 4 && s.goal.timeBonus == 14550);
    CourseProgress saved;
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 2 && resume.next.course == 8 && resume.earned() == 3);
    CHECK(resume.coins == 4 && resume.form == Form::Small);
    std::cout << "oasis_stars_clear=2-4 earned=3 next=2-8 ticks=" << oasisStarsTicks << '\n';
}

void miniEruptionCourse(const Cartridge &cart) {
    Level level(cart, {8, 8, 1});
    Stage s(level);
    CourseProgress saved{.reserve = Reward::Mini};
    saved.restore(s);
    for (unsigned t = 0; t < miniEruptionTicks; ++t) {
        if (t == miniEruptionRelease) {
            CHECK(s.form == Form::Super && s.useReserve());
        }
        s.step(miniEruption(t));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == miniEruptionTicks));
        CHECK(s.starCoinMask == (t < 380 ? 0 : t < 2699 ? 1 : t < 4456 ? 3 : 7));
        CHECK(s.transfers == unsigned(t >= 1871) + unsigned(t >= 3409));
        CHECK(s.room().miniMaze == (t >= 1871 && t < 3409));
        if (t >= 1600) {
            CHECK(s.form == Form::Mini && s.stomps == 2 && s.atCheckpoint());
        }
        if (t == 2699) {
            CHECK(s.player.column() == 243 && s.player.row() == 414 && s.coins == 17);
        }
        if (t == 3883 || t == 4022 || t == 4711 || t == 4774) {
            CHECK(!s.player.grounded && s.player.vy == -0x3330);
        }
        if (t == 4375 || t == 4376) {
            CHECK(bool(s.room().terrain.cells[24][158]) == (t == 4375));
        }
    }
    CHECK(s.coins == 21 && !s.extraLives && s.goal.points == 800 && s.goal.timeBonus == 14900);
    saved.clear(s);
    auto resume = CourseProgress::decode(saved.encode());
    CHECK(resume.next.world == 8 && resume.next.course == 10 && resume.form == Form::Mini);
    CHECK(resume.earned() == 3 && resume.coins == 21 && resume.reserve == Reward::None);
    std::cout << "mini_eruption_clear=8-8 earned=3 next=8-10 ticks=" << miniEruptionTicks << '\n';
}

void miniEruptionPassage(const Cartridge &cart) {
    Level level(cart, {8, 8, 1});
    Stage s(level);
    CourseProgress{.reserve = Reward::Mini}.restore(s);
    // A falling rock opens the covered pipe. Cross the top of the
    // maze and return through the pipe on the left, before the checkpoint.
    constexpr unsigned fork = 1375;
    static constexpr Controls::Run passage[] = {
        {35, -1}, {266, 0}, {6, 1, true}, {43, 1}, {245, 0, false, 1},
        {48, -1}, {18, -1, true}, {255, -1}, {35, 0, true, -1}, {190, 0},
    };
    for (unsigned t = 0; t < 2516; ++t) {
        if (t == 1420) {
            CHECK(s.useReserve());
        }
        s.step(t < fork ? Controls::eruption(t) : Controls::sprint<passage>(t - fork));
        s.dirty.clear();
        CHECK(!s.dying() && !s.deaths);
        if (t == 1723 || t == 1724) {
            CHECK((s.room().terrain.cells[28][143] == 0) == (t == 1724));
        }
        if (t >= 1600) {
            CHECK(s.form == Form::Mini && s.starCoinMask == 1 && s.atCheckpoint());
        }
        CHECK(s.room().miniMaze == (t >= 1871 && t < 2394));
        if (t == 2138) {
            CHECK(s.player.column() == 265 && s.player.row() == 288 && s.transfers == 1);
        }
    }
    CHECK(s.transfers == 2 && s.pipe() == Pipe::None && s.room().eruptionCourse());
    CHECK(s.player.column() == 1928 && s.player.row() == 480);
    std::cout << "mini_eruption=8-8 returned=1 ticks=2516\n";
}

void morayStarsCourse(const Cartridge &cart) {
    Level level(cart, {8, 3, 1});
    Stage s(level);
    CourseProgress progress{.reserve = Reward::Mushroom};
    progress.restore(s);
    for (unsigned t = 0; t < morayStarsTicks; ++t) {
        if (t == morayStarsRelease) {
            CHECK(s.useReserve());
        }
        s.step(morayStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == morayStarsTicks));
        CHECK(s.starCoinMask == (t < 3744 ? 0u : t < 4349 ? 1u : t < 5949 ? 3u : 7u));
        if (t == 4304) {
            CHECK(s.form == Form::Super && s.transform && s.room().terrain.cells[19][185]);
        } else if (t == 4349) {
            CHECK(s.form == Form::Super && !s.transform && !s.room().terrain.cells[19][185]);
        } else if (t == 4377) {
            CHECK(s.pursuit.pause == 120 && s.form == Form::Small && s.transform);
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 2 && s.ticks == 6709 && s.goal.timeBonus == 12900);
    progress.clear(s);
    auto state = CourseProgress::decode(progress.encode());
    CHECK(state.earned() == 3 && state.form == Form::Small && state.reserve == Reward::None);
    CHECK(state.next.world == 8 && state.next.course == 4);
}

void towerStarsCourse(const Cartridge &cart) {
    Level level(cart, {3, 8, 1});
    auto *bonus = level.destination(1, 4, true);
    CHECK(bonus && bonus->viewId == 1 && bonus->redSwitch && bonus->redTiles.size() == 29);
    CHECK(bonus->redSwitch->x == 528 && bonus->redSwitch->y == 1952 && !bonus->redSwitch->inverted);
    CHECK(bonus->smallNet && bonus->netPanels.size() == 1);
    CHECK(bonus->netPanels[0].x == 640 && bonus->netPanels[0].y == 1824);
    CHECK(!level.start().smallNet && level.start().netPanels.size() == 2);

    Stage s(level);
    CourseProgress progress{.reserve = Reward::Mushroom};
    progress.restore(s);
    auto advance = [&](unsigned t) {
        if (t == towerStarsRelease) {
            CHECK(s.useReserve());
        }
        s.step(towerStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == towerStarsTicks));
    };
    auto platforms = [&](bool active) {
        for (auto at : bonus->redTiles) {
            CHECK(bonus->terrain.cells[at.row][at.column] == (active ? Course::redPanel : at.outline));
        }
    };
    for (unsigned t = 0; t < towerStarsTicks; ++t) {
        advance(t);
        CHECK(s.starCoinMask == (t < 649 ? 0u : t < 2021 ? 1u : t < 3926 ? 3u : 7u));
        CHECK(s.form == (t < 2327 ? Form::Small : Form::Super));
        CHECK((&s.room() == bonus) == (t >= 3028 && t < 4115));
        CHECK(s.redTicks == (t >= 3253 && t < 3793 ? 3793 - t : 0));
        if (t == 3253 || t == 3793) {
            CHECK(s.dirty.size() == bonus->redTiles.size());
            platforms(t == 3253);
        }
        s.dirty.clear();
    }
    CHECK(s.room().netArena() && s.doors == 3 && s.stomps == 3 && s.ticks == 5135);
    progress.clear(s);
    auto state = CourseProgress::decode(progress.encode());
    CHECK(state.earned() == 3 && state.form == Form::Super && state.reserve == Reward::None);
    CHECK(state.next.world == 3 && state.next.course == 3);

    // A short approach misses the switch ledge and lands on the spikes.
    s.restart();
    for (unsigned t = 0; t < 3150; ++t) {
        advance(t);
    }
    for (unsigned t = 0; t < 69; ++t) {
        s.step({-1, true, t < 35});
    }
    CHECK(s.player.row() == 2016 && s.form == Form::Small && !s.dying() && !s.redTicks);

    // Turn the small frame while the red platforms are solid. Its pivot,
    // angular speed and vertical motion differ from the two wide panels.
    s.restart();
    for (unsigned t = 0; t < 3325; ++t) {
        advance(t);
    }
    for (unsigned t = 0; t < 52; ++t) {
        s.step({t < 10 ? -1 : 0, true, t >= 10 && t < 45, t >= 10 ? -1 : 0});
    }
    CHECK(s.net.active && !s.net.behind && s.player.column() == 640 && s.player.row() == 1831);
    s.step({});
    for (unsigned i = 1; i <= 36; ++i) {
        s.step({0, true, false, -1});
        CHECK(s.player.row() == 1831 && s.net.behind == (i == 36));
        CHECK(bool(s.net.turning) == (i >= 14 && i < 36));
    }
    CHECK(s.net.flipped == 1 && s.redTicks == 380);
    s.restart();
    CHECK(!s.redTicks && !s.starCoinMask && s.storedPower() == Reward::Mushroom);
    platforms(false);
}

void coastStarsCourse(const Cartridge &cart) {
    Level level(cart, {3, 1, 1});
    Stage s(level);
    CourseProgress progress{.reserve = Reward::Mushroom};
    progress.restore(s);
    auto *sea = level.destination(2, 0);
    CHECK(sea && sea->kelp.size() == 6);
    auto brick = [&] { return sea->terrain.cells[23][183]; };
    for (unsigned t = 0; t < coastStarsTicks; ++t) {
        if (t == coastStarsRelease) {
            CHECK(s.useReserve());
        }
        s.step(coastStars(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == coastStarsTicks));
        CHECK(s.starCoinMask == (t < 3000 ? 0u : t < 3891 ? 1u : t < 4686 ? 3u : 7u));
        CHECK(s.form == (t < 3912 ? Form::Small : Form::Super));
        CHECK(brick() == (t < 4606 ? 0x50 : 0));
        if (t == 3000) {
            CHECK(s.room().viewId == 1 && s.room().kelp.size() == 2);
        } else if (t == 4686) {
            CHECK(&s.room() == sea && s.storedPower() == Reward::None);
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 4 && s.coins == 12 && !s.stomps);
    progress.clear(s);
    auto state = CourseProgress::decode(progress.encode());
    CHECK(state.next.world == 3 && state.next.course == 2 && state.earned() == 3);
    CHECK(state.form == Form::Super && state.reserve == Reward::None);
    s.restart();
    CHECK(brick() == 0x50 && !s.starCoinMask && s.storedPower() == Reward::Mushroom);
}

void skyBonusCourse(const Cartridge &cart) {
    Level level(cart, {7, 4, 1});
    auto room = level.destination(1, 7);
    CHECK(room && room->viewId == 3 && room->launchers.size() == 7 && room->sandSwitches.size() == 1);
    auto cap = room->sandSwitches.front();
    CHECK(cap.x == 2624 && cap.y == 416 && cap.inverted && cap.blue && cap.retracts);
    CHECK(room->blueTiles.size() == 221);
    auto tile = [&](auto at) { return room->terrain.cells[at.row][at.column]; };
    Stage s(level);
    CourseProgress progress{.form = Form::Super};
    progress.restore(s);
    for (unsigned t = 0; t < skyBonusTicks; ++t) {
        s.step(skyBonus(t));
        CHECK(!s.dying() && !s.deaths && s.cleared() == (t + 1 == skyBonusTicks));
        CHECK(s.starCoinMask == (t < 894 ? 0u : t < 1327 ? 1u : t < 2866 ? 3u : 7u));
        CHECK((&s.room() == room) == (t >= 5261 && t < 7211));
        CHECK(s.blueActive == (t >= 6445 && t < 6985));
        if (t == 4800) {
            CHECK(s.net.active && s.net.vine && s.room().viewId == 1);
        } else if (t == 6445) {
            CHECK(s.sandButtons.front().remaining == 540 && s.coins == 33 && !s.extraLives);
            CHECK(s.dirty.size() == 207);
            for (auto at : room->blueTiles) {
                // The fourteen ordinary coins above the pads are already gone.
                CHECK(tile(at) == (at.normal == 0x24 ? 0x29 : 0));
            }
        } else if (t == 6985) {
            CHECK(s.coins == 40 && s.extraLives == 2 && s.dirty.empty());
            for (auto at : room->blueTiles) {
                CHECK(!tile(at));
            }
        }
        s.dirty.clear();
    }
    CHECK(s.transfers == 3 && !s.alternateExit() && s.goal.points == 800 && s.goal.timeBonus == 12400);
    progress.clear(s);
    auto saved = CourseProgress::decode(progress.encode());
    CHECK(saved.next.world == 7 && saved.next.course == 5 && saved.earned() == 3);
    CHECK(saved.coins == 40 && saved.extraLives == 2 && saved.form == Form::Super);
    s.restart();
    for (auto at : room->blueTiles) {
        CHECK(tile(at) == at.normal);
    }

    // Let the timer expire without diving. Untouched coins must vanish
    // and the fourteen earlier pickups must stay collected.
    for (unsigned t = 0; t <= 6985; ++t) {
        s.step(t <= 6445 ? skyBonus(t) : Controls{});
        CHECK(s.blueActive == (t >= 6445 && t < 6985));
        s.dirty.clear();
    }
    CHECK(&s.room() == room && s.sandButtons.front().spent);
    for (auto at : room->blueTiles) {
        CHECK(!tile(at) || (at.normal == 0x24 && tile(at) == at.normal));
    }
}

void fingerPowerBlock(const Cartridge &cart) {
    Level level(cart, {7, 9, 1});
    auto room = level.destination(1, 4, true);
    CHECK(room && room->viewId == 3 && room->fingerTarget && room->fingerTarget->power);
    for (auto form : {Form::Small, Form::Mini, Form::Super, Form::Fire, Form::Shell}) {
        Stage s(*room);
        CourseProgress{.form = form}.restore(s);
        s.player = {332 * Body::unit, 960 * Body::unit, 0, 2 * Body::unit, true};
        s.step({});
        for (unsigned i = 0; i < 32 && s.items.empty(); ++i) {
            s.step({0, true, true});
        }
        CHECK(s.hiddenBlock().phase == Snowfield::FlyingCoin::Used && s.items.size() == 1);
        CHECK(s.items.front().kind == (largeBody(form) ? Reward::Flower : Reward::Mushroom));
        CHECK(s.sandButtons.empty() && s.fingerAngles.size() == 8);
    }
}

void miniPipeCourse(const Cartridge &cart) {
    miniDetours(cart);
    cisternStarClear(cart);
    cliffDetours(cart);
    miniStridersCourse(cart);
    oasisStarsCourse(cart);
    miniEruptionPassage(cart);
    miniEruptionCourse(cart);
    miniScuttleCourse(cart);
    miniBatteryCourse(cart);
    megaBatteryCourse(cart);
    miniDesertPassage(cart);
    miniWigglerPassage(cart);
    shellPassageCourse(cart);
    iceShellCourse(cart);
    sharkShellCourse(cart);
    Level level(cart, {1, 4, 1});
    Stage stage(level);
    CHECK(stage.form == Form::Small && stage.storedPower() == Reward::None);
    for (unsigned t = 1; t <= miniPipeTicks; ++t) {
        stage.step(miniPipe(t - 1));
        stage.dirty.clear();
        CHECK(!stage.dying() && !stage.deaths && stage.cleared() == (t == miniPipeTicks));
        if (t == 850) {
            CHECK(stage.form == Form::Mini && stage.pipe() == Pipe::Up);
            CHECK(stage.player.x == 1032 * Body::unit && stage.pipeEdge() == 464);
        } else if (t == 1040) {
            CHECK(stage.room().address.area == 3 && stage.transfers == 1 && !stage.starCoinMask);
        } else if (t == 1423) {
            CHECK(stage.room().address.area == 3 && stage.starCoinMask == 1);
        } else if (t == 2145) {
            CHECK(stage.room().address.area == 1 && stage.transfers == 2 && stage.starCoinMask == 1);
        }
    }
    CHECK(stage.form == Form::Mini && stage.starCoinMask == 5);
    CourseProgress saved;
    saved.clear(stage);
    auto resumed = CourseProgress::decode(saved.encode());
    CHECK(resumed.next.world == 1 && resumed.next.course == 5 && resumed.form == Form::Mini);
    CHECK(resumed.courses[3] == (CourseProgress::normal | 5));
    std::cout << "mini_pipe=1-4 first_star=1 returned=1 clear_mask=5 ticks=" << miniPipeTicks << '\n';

    miniHauntCourse(cart, resumed);
    ghostStarsCourse(cart);
    cloudRailsProgress(cart);
    steerStarsCourse(cart);
    miniSkyCourse(cart, resumed);

    // Select 2-4 with the Mini Mushroom earned in 1-4, as when
    // combining --course with a saved progress file.
    Level oasis(cart, {2, 4, 1});
    resumed.enter(stage, oasis);
    CHECK(stage.form == Form::Mini && !stage.starCoinMask && stage.totalStars() == 2);
    for (unsigned t = 0; t < miniOasisTicks; ++t) {
        stage.step(miniOasis(t));
        stage.dirty.clear();
        CHECK(stage.form == Form::Mini && !stage.dying() && !stage.deaths);
        CHECK(stage.cleared() == (t + 1 == miniOasisTicks));
        if (t == 930) {
            CHECK(stage.player.row() == 704 && stage.player.grounded && stage.player.vx < 0);
        } else if (t == 958) {
            CHECK(stage.pipe() == Pipe::Right && stage.room().viewId == 0);
        } else if (t == 1056) {
            CHECK(stage.pipe() == Pipe::Left && stage.room().viewId == 1 && stage.transfers == 1);
        } else if (t == 1145) {
            CHECK(stage.pipe() == Pipe::None && stage.player.column() == 1164 && stage.player.row() == 1504);
        }
    }
    CHECK(stage.alternateExit() && stage.goal.points == 800 && stage.transfers == 1);
    resumed.clear(stage);
    auto secret = CourseProgress::decode(resumed.encode());
    CHECK(secret.next.world == 2 && secret.next.course == 6 && secret.next.area == 1);
    CHECK(secret.courses[3] == (CourseProgress::normal | 5) && secret.courses[12 + 3] == CourseProgress::secret);
    CHECK(secret.coins == resumed.coins && secret.earned() == 2 && secret.form == Form::Mini);
    Level desert(cart, secret.next);
    secret.enter(stage, desert);
    stage.step({});
    CHECK(stage.form == Form::Mini && !stage.dying() && stage.totalStars() == 2);
    std::cout << "mini_oasis=2-4 secret=1 next=2-6 ticks=" << miniOasisTicks << '\n';
}

void miniClears(const Cartridge &cart) {
    for (bool stock : {false, true}) {
        Address start = stock ? Address{5, 10, 1} : Address{2, 9, 1};
        Level castle(cart, start);
        CourseProgress state;
        state.next = start;
        if (stock) {
            state.reserve = Reward::Mini;
        }
        state = CourseProgress::decode(state.encode());
        Stage stage(castle);
        state.restore(stage);
        unsigned ticks = stock ? 5911 : miniCastleTicks;
        for (unsigned t = 0; t < ticks; ++t) {
            if (stock && t == 4800) {
                CHECK(stage.useReserve());
            }
            CHECK(!stage.cleared() && !stage.dying());
            stage.step(stock ? Controls::petey(t) : miniCastle(t));
            stage.dirty.clear();
            if (!stock && t == 2999) {
                CHECK(stage.form == Form::Mini && stage.transform);
            }
        }
        CHECK(stage.cleared() && stage.alternateExit() && !stage.deaths && stage.form == Form::Mini);
        CHECK(stage.storedPower() == Reward::None);
        state.clear(stage);
        auto saved = CourseProgress::decode(state.encode());
        CHECK(saved.next.world == start.world + 2 && saved.next.course == 1 && saved.form == Form::Mini);
        CHECK((saved.courses[(start.world - 1) * 12 + start.course - 1] &
               (CourseProgress::normal | CourseProgress::secret)) == CourseProgress::secret);
        Level destination(cart, saved.next);
        saved.enter(stage, destination);
        CHECK(stage.room().address.world == saved.next.world && stage.form == Form::Mini);
        for (unsigned i = 0; i < 30; ++i) {
            stage.step({});
            stage.dirty.clear();
        }
        CHECK(stage.form == Form::Mini && !stage.dying());
        std::cout << "mini_castle=" << start.world << " ticks=" << ticks << " next=" << saved.next.world << "-1\n";
    }
}

void cartridge(const Cartridge &cart) {
    constexpr unsigned cannons[]{9, 10, 10, 11, 11, 12};
    for (unsigned w = 1; w <= 6; ++w) {
        Address a{w, cannons[w - 1], 1};
        Level cannon(cart, a);
        CHECK(cannon.start().warp);
        CourseProgress state;
        state.courses[(w - 1) * 12 + a.course - 1] = CourseProgress::normal;
        CourseSelector menu(state, a, false);
        CHECK(menu.open({cannon.start().warp->world, 1, 1}));
    }
    Level start(cart, {1, 1, 1});
    Stage stage(start);
    for (unsigned t = 0; t < Controls::starTicks; ++t) {
        stage.step(Controls::relay(t));
        stage.dirty.clear();
    }
    CHECK(stage.cleared() && stage.starCoinMask == 7);
    CourseProgress state;
    state.clear(stage);
    CourseSelector menu(state, {1, 1, 1}, true);
    CHECK(menu.selected().course == 2 && menu.move(-1) && menu.selected().course == 1);
    Level revisit(cart, menu.selected());
    state.enter(stage, revisit);
    CHECK(!stage.cleared() && !stage.ticks && stage.totalStars() == 3 && stage.coins == state.coins);
    CHECK(stage.form == state.form && stage.storedPower() == state.reserve);
    std::cout << "verified_cannons=6 revisited=1-1 total_star_coins=" << stage.totalStars() << '\n';
}
} // namespace
int main(int argc, char **argv) try {
    routes();
    gates();
    everyCourse();
    mapRoutes();
    mapBoards();
    singleExits();
    allRoutes();
    miniBranches();
    mazeContacts();
    miniWaterSurface();
    rouletteCycle();
    if (argc == 2) {
        Cartridge cart(argv[1]);
        cartridge(cart);
        miniPipeContacts(cart);
        miniKabombContact(cart);
        morayStarsCourse(cart);
        towerStarsCourse(cart);
        coastStarsCourse(cart);
        skyBonusCourse(cart);
        fingerPowerBlock(cart);
        miniPipeCourse(cart);
        miniClears(cart);
        miniWaterCourses(cart);
        buyAfterRidge(cart);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
