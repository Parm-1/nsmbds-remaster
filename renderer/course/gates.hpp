// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace native {
// Generated from WorldMapPath and WorldMapNodeRevealPosition.
// A zero source marks the junction beside a world's entrance.
struct CourseGate {
    std::uint8_t world, target, source, exits, cost;
};
inline constexpr CourseGate gates[] = {
#include "gates.inc"
};
} // namespace native
