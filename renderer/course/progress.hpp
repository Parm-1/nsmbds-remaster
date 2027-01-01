// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"
#include <filesystem>

namespace native {
class CourseSelector;

// A course boundary, independent of the current level's objects, renderer
// and host ABI. One byte per cartridge slot, shared across its areas.
struct CourseProgress {
    static constexpr unsigned normal = 8, secret = 16;
    using Record = std::array<std::uint8_t, 124>;
    Address next{1, 1, 1};
    Form form = Form::Small;
    Reward reserve = Reward::None;
    unsigned coins = 0, extraLives = 0, deaths = 0;
    std::array<std::uint8_t, 8 * 12> courses{};

    std::uint8_t paidPaths = 0;
    unsigned earned() const;
    unsigned spent() const;
    unsigned balance() const;
    void clear(const Stage &stage);
    void restore(Stage &stage) const;
    void enter(Stage &stage, const Level &nextLevel) const;
    Record encode() const;
    static CourseProgress decode(const Record &bytes);
};

class ProgressFile {
    std::filesystem::path path;
    // Preserve the last successful snapshot independently of clears
    // accumulated while the destination was unavailable.
    std::optional<CourseProgress> original;
    CourseProgress progress;
    void write(const CourseProgress &snapshot);

public:
    explicit ProgressFile(std::filesystem::path file);
    const CourseProgress *saved() const {
        return original ? &*original : nullptr;
    }
    // Include clears made while a disk write was blocked.
    const CourseProgress &current() const {
        return progress;
    }
    void save(const Stage &stage);
    void purchase(const CourseSelector &menu);
};
} // namespace native
