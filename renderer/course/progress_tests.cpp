// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.hpp"
#include "../tests/check.hpp"
#include <chrono>
#include <fstream>
#include <iostream>

using namespace native;
namespace fs = std::filesystem;

namespace {
struct Scratch {
    fs::path dir = fs::temp_directory_path() /
                   ("g3-progress-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {
        CHECK(fs::create_directory(dir));
    }
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
};

void format() {
    CourseProgress state;
    state.next = {7, 8, 1};
    state.form = Form::Fire;
    state.reserve = Reward::Mushroom;
    state.coins = 99;
    state.extraLives = 0x10203;
    state.deaths = 0x1020304;
    state.courses[0] = CourseProgress::normal | 7;
    state.courses[76] = CourseProgress::secret | 5;
    auto bytes = state.encode();
    // Fixed wire order and independently computed CRC-32 of the first 120 bytes.
    CHECK(bytes[120] == 0xd4 && bytes[121] == 0xe0 && bytes[122] == 0x18 && bytes[123] == 0x35);
    CHECK(CourseProgress::decode(bytes).encode() == bytes);
    auto shell = state;
    shell.form = Form::Shell;
    shell.reserve = Reward::Shell;
    auto stock = shell.encode();
    CHECK(stock[12] == 4 && stock[13] == 4);
    auto restored = CourseProgress::decode(stock);
    CHECK(restored.form == Form::Shell && restored.reserve == Reward::Shell);
    for (auto &byte : bytes) {
        byte ^= 1;
        expectError<std::runtime_error>([&] { CourseProgress::decode(bytes); });
        byte ^= 1;
    }
    // These records have valid checksums but impossible payloads.
    auto reject = [](CourseProgress bad) {
        expectError<std::runtime_error>([&] { CourseProgress::decode(bad.encode()); });
    };
    auto bad = state;
    bad.coins = 100;
    reject(bad);
    bad = state;
    bad.next = {1, 12, 1};
    reject(bad);
    bad = state;
    bad.courses[11] = CourseProgress::normal;
    reject(bad);
    bad = state;
    bad.courses[0] = 0x80;
    reject(bad);
    bad = state;
    bad.paidPaths = 0x80;
    reject(bad);
    bad.paidPaths = 3;
    reject(bad);
    bad = state;
    bad.reserve = Reward::Boo;
    expectError<std::runtime_error>([&] { bad.encode(); });
}

void files(const fs::path &dir) {
    auto room = std::make_unique<Course>();
    room->address = {7, 5, 1};
    room->width = 512;
    room->height = 192;
    room->starCoins = {{40, 96, 0, false}, {200, 96, 2, false}};
    Stage s(*room);
    auto path = dir / "player.g3progress";
    auto temp = dir / "player.g3progress.tmp";
    ProgressFile file(path);
    CHECK(!file.saved() && !fs::exists(path));
    expectError<std::logic_error>([&] { file.save(s); });
    CHECK(!fs::exists(path));

    room->goal = Course::Goal{400, 96, false};
    s.goal.phase = Finish::Clear;
    s.starCoinMask = 1;
    s.coins = 67;
    s.form = Form::Super;
    s.extraLives = 4;
    s.deaths = 3;
    file.save(s);
    CHECK(fs::file_size(path) == 124 && !fs::exists(temp));
    ProgressFile other(path);
    CHECK(other.saved() && other.saved()->next.course == 6);
    auto withReserve = *other.saved();
    withReserve.reserve = Reward::Flower;
    withReserve.restore(s);
    CHECK(s.storedPower() == Reward::Flower);
    s.restart();
    CHECK(s.storedPower() == Reward::Flower);
    other.saved()->restore(s);
    CHECK(s.storedPower() == Reward::None);
    CHECK(!s.cleared() && !s.starCoinMask && s.totalStars() == 1 && s.starCoins.front().remembered);
    CHECK(!s.starCoins.back().remembered && s.form == Form::Super && s.coins == 67 && s.extraLives == 4 &&
          s.deaths == 3);
    room->goal->secret = true;
    s.goal.phase = Finish::Clear;
    s.starCoinMask = 5;
    std::ofstream(temp) << "another writer";
    expectError<std::runtime_error>([&] { file.save(s); });
    CHECK(file.saved()->next.course == 6 && file.saved()->courses[76] == (CourseProgress::normal | 1));
    CHECK(fs::file_size(temp) == 14 && ProgressFile(path).saved()->next.course == 6);
    fs::remove(temp);
    file.save(s);
    CHECK(file.saved()->next.course == 8 && file.saved()->courses[76] == (8 | 16 | 5));
    CHECK(!fs::exists(temp));
    ++s.coins;
    expectError<std::runtime_error>([&] { other.save(s); });
    CHECK(!fs::exists(temp) && ProgressFile(path).saved()->coins == 67);
    std::ofstream(path, std::ios::binary | std::ios::app).put(0);
    expectError<std::runtime_error>([&] { ProgressFile invalid(path); });
    expectError<std::runtime_error>([&] { file.save(s); });
    CHECK(fs::file_size(path) == 125);
    fs::resize_file(path, 123);
    expectError<std::runtime_error>([&] { ProgressFile invalid(path); });
    expectError<std::runtime_error>([&] { ProgressFile invalid(dir); });
    CHECK(fs::file_size(path) == 123);

    room->address = {8, 12, 1};
    room->goal.reset();
    CourseProgress last;
    last.clear(s);
    CHECK(last.next.world == 8 && last.next.course == 12 && last.next.area == 1);
}

void purchases(const fs::path &dir) {
    auto path = dir / "gate.g3progress";
    auto temp = dir / "gate.g3progress.tmp";
    CourseProgress start;
    start.courses[0] = start.courses[1] = CourseProgress::normal | 7;
    start.courses[3] = CourseProgress::normal;
    start.next = {1, 5, 1};
    auto bytes = start.encode();
    CHECK(bytes[8] == 1 && !bytes[14]);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    ProgressFile file(path), stale(path);
    CourseSelector menu(file.current(), start.next, false);
    CourseSelector other(stale.current(), start.next, false);
    CHECK(menu.move(1) && other.move(1) && menu.price() == 5);
    expectError<std::logic_error>([&] { file.purchase(other); });
    std::ofstream(temp) << "busy";
    expectError<std::runtime_error>([&] { file.purchase(menu); });
    CHECK(fs::file_size(temp) == 4 && !menu.open(menu.selected()));
    CHECK(file.current().balance() == 6 && ProgressFile(path).current().encode() == bytes);
    fs::remove(temp);
    file.purchase(menu);
    CHECK(menu.open(menu.selected()) && file.current().balance() == 1 && file.saved()->balance() == 1);
    CHECK(file.current().next.course == 5 && file.current().earned() == 6 && file.current().courses == start.courses);
    CHECK(file.current().encode()[8] == 2 && file.current().encode()[14] == 1);
    expectError<std::logic_error>([&] { file.purchase(menu); });
    expectError<std::runtime_error>([&] { stale.purchase(other); });
    CHECK(!fs::exists(temp) && !other.open(other.selected()) && stale.current().balance() == 6);
    ProgressFile fresh(path);
    CHECK(fresh.current().encode() == file.current().encode() && fs::file_size(path) == 124);
    CourseSelector recovered(fresh.current(), fresh.current().next, false);
    CHECK(recovered.open({1, 6, 1}));
    auto room = std::make_unique<Course>();
    room->address = {1, 6, 1};
    room->width = 512;
    room->height = 192;
    Stage stage(*room);
    fresh.current().restore(stage);
    CHECK(stage.totalStars() == 6);
    room->goal = Course::Goal{400, 96, false};
    stage.goal.phase = Finish::Clear;
    stage.starCoinMask = 3;
    fresh.save(stage);
    ProgressFile last(path);
    CHECK(last.current().balance() == 3 && last.current().earned() == 8 && last.current().spent() == 5);
}

void resume(const fs::path &dir, const Cartridge &cart) {
    auto path = dir / "campaign.g3progress";
    Level start(cart, {1, 1, 1});
    start.preloadNext(cart, 1);
    Stage direct(start);
    for (unsigned t = 0; t < Controls::starTicks; ++t) {
        direct.step(Controls::relay(t));
        direct.dirty.clear();
    }
    CHECK(direct.cleared() && direct.starCoinMask == 7);
    ProgressFile(path).save(direct);
    CHECK(direct.advance());
    ProgressFile file(path);
    CHECK(file.saved() && file.saved()->next.world == 1 && file.saved()->next.course == 2);
    Level next(cart, file.saved()->next);
    Stage loaded(next);
    file.saved()->restore(loaded);
    CHECK(loaded.totalStars() == 3 && !loaded.atCheckpoint() && !loaded.ticks && !loaded.starCoinMask);
    for (unsigned t = Controls::starTicks; t < Controls::relayTicks; ++t) {
        auto keys = Controls::relay(t);
        direct.step(keys);
        loaded.step(keys);
        direct.dirty.clear();
        loaded.dirty.clear();
        CHECK(loaded.player.x == direct.player.x && loaded.player.y == direct.player.y);
        CHECK(loaded.form == direct.form && loaded.storedPower() == direct.storedPower());
        CHECK(loaded.coins == direct.coins && loaded.extraLives == direct.extraLives && loaded.deaths == direct.deaths);
        CHECK(loaded.totalStars() == direct.totalStars() && loaded.starCoinMask == direct.starCoinMask);
        CHECK(loaded.remainingFixed() == direct.remainingFixed() && loaded.cleared() == direct.cleared());
    }
    CHECK(loaded.cleared() && !loaded.deaths);
    file.save(loaded);
    ProgressFile reopened(path);
    CHECK(reopened.saved()->next.course == 3 && reopened.saved()->courses[0] == (CourseProgress::normal | 7));
    std::cout << "verified_resume_ticks=" << Controls::relayTicks - Controls::starTicks
              << " total_star_coins=" << loaded.totalStars() << " next_course=1-3\n";
}
} // namespace

int main(int argc, char **argv) try {
    Scratch scratch;
    format();
    files(scratch.dir);
    purchases(scratch.dir);
    if (argc == 2) {
        resume(scratch.dir, Cartridge(argv[1]));
    }
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
