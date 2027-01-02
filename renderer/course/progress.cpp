// SPDX-License-Identifier: GPL-3.0-or-later
#include "progress.hpp"
#include "gates.hpp"
#include "selector.hpp"
#include <bit>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace native {
namespace {
namespace fs = std::filesystem;
using Record = CourseProgress::Record;
constexpr std::uint8_t header[]{'G', '3', 'C', 'P', 'A', '2', 'D', 'E'};
constexpr size_t checksum = 120;
constexpr Form forms[]{Form::Small, Form::Super, Form::Fire, Form::Mini, Form::Shell};
constexpr Reward reserves[]{Reward::None, Reward::Mushroom, Reward::Flower, Reward::Mini, Reward::Shell};

template <class T, size_t N> std::uint8_t code(const T (&supported)[N], T value) {
    auto it = std::find(std::begin(supported), std::end(supported), value);
    if (it == std::end(supported)) {
        throw std::runtime_error("Unsupported player state in native progress");
    }
    return std::uint8_t(it - supported);
}

void put(Record &bytes, size_t pos, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        bytes[pos + i] = std::uint8_t(value >> (8 * i));
    }
}

std::uint32_t get(const Record &bytes, size_t pos) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= std::uint32_t(bytes[pos + i]) << (8 * i);
    }
    return value;
}

// CRC-32/ISO-HDLC over the fixed header, counters and course flags.
std::uint32_t crc(const Record &bytes) {
    std::uint32_t result = 0xffffffffu;
    for (size_t i = 0; i < checksum; ++i) {
        result ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            result = (result >> 1) ^ (result & 1 ? 0xedb88320u : 0u);
        }
    }
    return ~result;
}

std::optional<Record> readRecord(const fs::path &path) {
    auto status = fs::symlink_status(path);
    if (!fs::exists(status)) {
        return {};
    }
    if (!fs::is_regular_file(status)) {
        throw std::runtime_error("Native progress requires a regular file");
    }
    std::ifstream file(path, std::ios::binary);
    Record bytes;
    if (!file.read(reinterpret_cast<char *>(bytes.data()), bytes.size()) ||
        file.peek() != std::char_traits<char>::eof() || file.bad()) {
        throw std::runtime_error("Cannot read native progress or wrong file size");
    }
    return bytes;
}

void replace(const fs::path &path, const std::optional<Record> &expected, const Record &bytes) {
    // Exclusive creation serializes writers. Never truncate a previous
    // save, an unrelated file or a pending write from another player.
    auto temp = path;
    temp += ".tmp";
#ifdef _WIN32
    auto *file = _wfopen(temp.c_str(), L"wbx");
#else
    auto *file = std::fopen(temp.c_str(), "wbx");
#endif
    if (!file) {
        throw std::runtime_error("Cannot create native progress .tmp file. Check the directory and other sessions");
    }
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    const bool closed = std::fclose(file) == 0;
    try {
        if (!written || !closed) {
            throw std::runtime_error("Failed to write native progress");
        }
        if (readRecord(path) != expected) {
            throw std::runtime_error("Native progress changed in another session. Existing file preserved");
        }
        fs::rename(temp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}
} // namespace

unsigned CourseProgress::earned() const {
    unsigned total = 0;
    for (auto flags : courses) {
        total += std::popcount(flags & 7u);
    }
    return total;
}

unsigned CourseProgress::spent() const {
    unsigned total = 0;
    for (unsigned i = 0; i < std::size(gates); ++i) {
        if (paidPaths & (1u << i)) {
            total += gates[i].cost;
        }
    }
    return total;
}

unsigned CourseProgress::balance() const {
    auto total = earned(), used = spent();
    return total > used ? total - used : 0;
}

void CourseProgress::clear(const Stage &s) {
    const auto &a = s.home->address;
    if (!s.cleared() || !Address::areaCount(a.world, a.course)) {
        throw std::logic_error("Native progress requires a cleared course");
    }
    // The last castle has no outgoing path. Resume at its entrance.
    next = s.nextAddress().value_or(Address{a.world, a.course, 1});
    form = s.form;
    reserve = s.storedPower();
    coins = s.coins;
    extraLives = s.extraLives;
    deaths = s.deaths;
    auto &flags = courses[(a.world - 1) * 12 + a.course - 1];
    flags |= (s.starCoinMask & 7) | (s.alternateExit() ? secret : normal);
}

void CourseProgress::enter(Stage &s, const Level &nextLevel) const {
    // As in Stage::advance, restart must still be able to undo changes
    // in the previous room before its owning Level is released.
    s.level = &nextLevel;
    s.home = &nextLevel.start();
    s.reserveRoomStorage();
    restore(s);
}

void CourseProgress::restore(Stage &s) const {
    static_assert(sizeof(s.clearedStars) == std::tuple_size_v<decltype(courses)>);
    s.completedStars = 0;
    size_t index = 0;
    for (auto &world : s.clearedStars) {
        for (auto &stars : world) {
            stars = courses[index++] & 7;
            s.completedStars += std::popcount(stars);
        }
    }
    s.entrance = {form, coins, extraLives, reserve};
    s.deaths = deaths;
    s.restart();
}

CourseProgress::Record CourseProgress::encode() const {
    Record bytes{};
    std::copy(std::begin(header), std::end(header), bytes.begin());
    // Preserve version 1 byte for byte until the first purchase.
    bytes[8] = paidPaths ? 2 : 1;
    bytes[14] = paidPaths;
    bytes[9] = next.world;
    bytes[10] = next.course;
    bytes[11] = coins;
    bytes[12] = code(forms, form);
    bytes[13] = code(reserves, reserve);
    put(bytes, 16, extraLives);
    put(bytes, 20, deaths);
    std::copy(courses.begin(), courses.end(), bytes.begin() + 24);
    put(bytes, checksum, crc(bytes));
    return bytes;
}

CourseProgress CourseProgress::decode(const Record &bytes) {
    if (!std::equal(std::begin(header), std::end(header), bytes.begin()) || bytes[8] != (bytes[14] ? 2 : 1)) {
        throw std::runtime_error("Expected native A2DE progress version 1 or 2. DS saves are separate");
    }
    if (get(bytes, checksum) != crc(bytes) || !Address::areaCount(bytes[9], bytes[10]) || bytes[11] >= 100 ||
        bytes[12] >= std::size(forms) || bytes[13] >= std::size(reserves) || (bytes[14] >> std::size(gates)) ||
        bytes[15]) {
        throw std::runtime_error("Invalid native progress data");
    }
    CourseProgress state;
    state.next = {bytes[9], bytes[10], 1};
    state.coins = bytes[11];
    state.form = forms[bytes[12]];
    state.reserve = reserves[bytes[13]];
    state.extraLives = get(bytes, 16);
    state.deaths = get(bytes, 20);
    for (unsigned i = 0; i < state.courses.size(); ++i) {
        auto flags = bytes[24 + i];
        if (flags && ((flags & ~31u) || !(flags & (normal | secret)) || !Address::areaCount(i / 12 + 1, i % 12 + 1))) {
            throw std::runtime_error("Invalid native course flags");
        }
        state.courses[i] = flags;
    }
    state.paidPaths = bytes[14];
    if (state.spent() > state.earned()) {
        throw std::runtime_error("Native progress spends more Star Coins than earned");
    }
    return state;
}

ProgressFile::ProgressFile(fs::path file) : path(std::move(file)) {
    if (auto bytes = readRecord(path)) {
        progress = CourseProgress::decode(*bytes);
        original = progress;
    }
}

void ProgressFile::save(const Stage &stage) {
    progress.clear(stage);
    write(progress);
}

void ProgressFile::purchase(const CourseSelector &menu) {
    // A clear is retained in memory on failure. A paid unlock is optional
    // and only becomes visible once the replacement succeeds.
    auto next = menu.purchase(progress);
    write(next);
    progress = next;
}

void ProgressFile::write(const CourseProgress &snapshot) {
    auto bytes = snapshot.encode();
    std::optional<Record> expected;
    if (original) {
        expected = original->encode();
        if (expected == bytes && readRecord(path) == expected) {
            return;
        }
    }
    replace(path, expected, bytes);
    original = snapshot;
}
} // namespace native
