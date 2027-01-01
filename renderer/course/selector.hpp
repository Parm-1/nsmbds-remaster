// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "progress.hpp"

namespace native {
// The host handles input and presentation. Selection, course order and
// the LCD-sized menu are shared across graphics and window backends.
class CourseSelector {
public:
    // The first four values follow gExitDirectionBits in the DS map.
    enum class Direction : unsigned { Down, Right, Up, Left, Pipe };

private:
    int stop = -1;
    std::uint32_t paths = 0;
    bool pathOpen(unsigned path, unsigned gate) const;
    int destination(Direction key) const;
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
    bool inMap() const {
        return stop >= 0;
    }
    bool toggleMap();
    bool navigate(Direction key);
    bool move(int direction);
    bool changeWorld(int direction);
    void paint(Screen &screen, bool confirm = false, bool failed = false) const;
};
} // namespace native
