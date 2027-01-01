// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "progress.hpp"

namespace native {
// The host handles input and presentation. Selection, course order and
// the LCD-sized menu are shared across graphics and window backends.
class CourseSelector {
    const CourseProgress &progress;
    std::array<unsigned, 8> available{};
    unsigned world, cursor;
    void unlock(Address a);
    unsigned find(unsigned slot) const;
    unsigned price(Address a) const;

public:
    using Screen = std::array<std::uint32_t, 256 * 192>;
    CourseSelector(const CourseProgress &progress, Address current, bool cleared);
    bool open(Address a) const;
    Address selected() const;
    unsigned price() const {
        return price(selected());
    }
    bool affordable() const {
        return price() <= progress.balance();
    }
    CourseProgress purchase(const CourseProgress &buyer) const;
    bool move(int direction);
    bool changeWorld(int direction);
    void paint(Screen &screen, bool confirm = false, bool failed = false) const;
};
} // namespace native
