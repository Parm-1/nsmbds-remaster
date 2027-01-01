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
    everyCourse();
    if (argc == 2) {
        cartridge(Cartridge(argv[1]));
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
