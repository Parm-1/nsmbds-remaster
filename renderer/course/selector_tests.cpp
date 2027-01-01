// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.hpp"
#include "mini_castle.hpp"
#include "../tests/check.hpp"
#include <iostream>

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
    if (argc == 2) {
        Cartridge cart(argv[1]);
        cartridge(cart);
        miniClears(cart);
        buyAfterRidge(cart);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
