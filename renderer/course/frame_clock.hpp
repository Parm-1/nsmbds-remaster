#pragma once
#include <algorithm>
#include <chrono>

namespace native {
// Keep the simulation at 60 Hz. At most two ticks can run immediately
// after a stall. Recover additional time only from later idle intervals.
class FrameClock {
    using Clock = std::chrono::steady_clock;
    using Duration = Clock::duration;

public:
    static constexpr auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(16666667));
    static constexpr auto maxCorrection = period / 16;
    static constexpr auto maxPending = period * 6;
    struct Stats {
        unsigned lateTicks = 0;
        Duration worstLate{}, recovered{}, pending{}, dropped{};
    };

    explicit FrameClock(Clock::time_point start) : target(start) {}
    const Stats &stats() const {
        return timing;
    }
    void resume(Clock::time_point now) {
        target = now;
        timing.dropped += timing.pending;
        timing.pending = {};
    }
    Clock::time_point advance(Clock::time_point now) {
        target += period;
        if (now > target) {
            ++timing.lateTicks;
            auto late = now - target;
            timing.worstLate = std::max(timing.worstLate, late);
            if (late > 2 * period) {
                // Prevent a burst of submissions. Retain up to 100 ms
                // of delay, but abandon recovery after a quarter-second
                // interruption such as a blocked window move.
                auto shift = late - 2 * period;
                target += shift;
                auto total = timing.pending + shift;
                timing.pending = late >= 15 * period ? Duration{} : std::min(total, maxPending);
                timing.dropped += total - timing.pending;
            }
        } else if (timing.pending > Duration{}) {
            // Preserve at least half the remaining sleep, even on a
            // device with barely enough time to meet the next deadline.
            auto correction = std::min({timing.pending, maxCorrection, (target - now) / 2});
            target -= correction;
            timing.pending -= correction;
            timing.recovered += correction;
        }
        return target;
    }

private:
    Clock::time_point target;
    Stats timing;
};
} // namespace native
