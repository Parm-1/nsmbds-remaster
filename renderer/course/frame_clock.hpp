#pragma once
#include <algorithm>
#include <chrono>

namespace native {
// Keep the 60 Hz schedule through transient GPU or scheduler delays.
// Limit recovery to two ticks. The host resets the clock after suspension.
class FrameClock {
    using Clock = std::chrono::steady_clock;
    Clock::time_point target;

public:
    static constexpr auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(16666667));
    explicit FrameClock(Clock::time_point start) : target(start) {}
    Clock::time_point advance(Clock::time_point now) {
        target = std::max(target + period, now - 2 * period);
        return target;
    }
};
} // namespace native
