// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>

namespace native {
// WCannon plays a mechanical sequence, then the launch animation.
// Index by scene tick so a retained frame never changes the mechanics.
struct WorldCannon {
    enum Phase { Free, Center, Lower, Carry, Flight, Hidden } phase = Free;
    unsigned age = 0;

    // The first increment happens on the tick a delay reaches zero.
    static constexpr unsigned extendEnd = 15 + 38;
    static constexpr unsigned spinEnd = extendEnd + 15 + 110;
    static constexpr unsigned aimEnd = spinEnd + 15 + 32;
    static constexpr unsigned launch = aimEnd + 16;
    static constexpr unsigned fade = 2 + 30 + 90;
    static constexpr unsigned raised = 38, spun = raised + 110, aimed = spun + 32;
    static constexpr unsigned frames = aimed + 30;
    static constexpr unsigned poseAt(unsigned t) {
        if (t <= extendEnd) {
            return t > 15 ? t - 15 : 0;
        }
        if (t <= spinEnd) {
            return std::max(raised, raised + t - extendEnd - 15);
        }
        if (t <= aimEnd) {
            return std::max(spun, spun + t - spinEnd - 15);
        }
        return aimed + (t < launch ? 0 : std::min(t - launch + 1, 29u));
    }
    unsigned pose() const {
        if (phase == Hidden) {
            return frames - 1;
        }
        return poseAt(phase == Flight ? launch + age : phase == Carry ? age : 0);
    }
    // Joint 2 supplies extension and pitch. Joint 4 tilts the barrel.
    static constexpr int extension(unsigned i) {
        return 10 + std::min(i, raised);
    }
    static constexpr int pitch(unsigned i) {
        return 0x4000 + int(std::clamp(i, raised, spun) - raised) * 0x200;
    }
    static constexpr int tilt(unsigned i) {
        return -int(std::clamp(i, raised, raised + 64) - raised) * 0x100 +
               int(std::clamp(i, spun, aimed) - spun) * 0x100;
    }
};
} // namespace native
