// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.hpp"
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
    CHECK(menu.selected().course == 5 && menu.move(1) && menu.selected().course == 6);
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
    if (argc == 2) {
        Cartridge cart(argv[1]);
        cartridge(cart);
        buyAfterRidge(cart);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
