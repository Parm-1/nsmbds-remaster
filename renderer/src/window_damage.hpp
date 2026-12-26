#pragma once
#include "g3/layout.hpp"
#include "g3/vulkan.hpp"
#include <bit>

namespace g3 {
// Both dimensions must contain an integral number of output pixels per
// 8x8 native tile. Defer to the existing scissors on fractional edges.
inline bool compareWindowTiles(LCDRect rect, WindowTileMode mode) {
    return rect.w > 0 && rect.h > 0 && !(rect.w % 32) && !(rect.h % 24) &&
           (mode == WindowTileMode::On || (mode == WindowTileMode::Auto && rect.h >= 1080));
}

// A moving actor and a scrolling band near the HUD often leave most of
// the window untouched. Find the cheapest horizontal split in two linear
// scans. Limit the result to two scissors even with hundreds of tile runs.
struct WindowDamage {
    LCDRect area;
    std::array<LCDRect, 2> clips;
    unsigned count = 1;

    WindowDamage(const TerrainDamage &damage, LCDRect lcd) : area(lcd), clips{lcd} {
        struct Bounds {
            int left = 32, top = 24, right = 0, bottom = 0;
            void add(unsigned row, std::uint32_t bits) {
                if (bits) {
                    left = std::min(left, std::countr_zero(bits));
                    right = std::max(right, 32 - std::countl_zero(bits));
                    top = std::min(top, int(row));
                    bottom = std::max(bottom, int(row + 1));
                }
            }
            int size() const {
                return bottom ? (right - left) * (bottom - top) : 0;
            }
            LCDRect fit(LCDRect r) const {
                // Round each edge outward. Guard a tie on a texel
                // boundary at fractional presentation scales.
                auto start = [](int i, int extent, int steps) { return std::max(0, i * extent / steps - 1); };
                auto end = [](int i, int extent, int steps) {
                    return std::min(extent, (i * extent + steps - 1) / steps + 1);
                };
                int x = start(left, r.w, 32), y = start(top, r.h, 24);
                return {r.x + x, r.y + y, end(right, r.w, 32) - x, end(bottom, r.h, 24) - y};
            }
        };
        auto &rows = damage.tiles;
        if (std::all_of(rows.begin(), rows.end(), [](auto bits) { return bits == ~0u; })) {
            return;
        }
        std::array<Bounds, 24> lower;
        Bounds all;
        for (unsigned i = 24; i > 0; --i) {
            all.add(i - 1, rows[i - 1]);
            lower[i - 1] = all;
        }
        if (!all.size()) {
            return;
        }
        area = clips[0] = all.fit(lcd);
        // A second draw must save at least 1/16 of a screen to justify
        // preserving the gap and resubmitting the actor overlay.
        int best = all.size() - 48;
        if (best <= 0) {
            return;
        }
        Bounds upper;
        for (unsigned i = 1; i < 24; ++i) {
            upper.add(i - 1, rows[i - 1]);
            int cost = upper.size() + lower[i].size();
            if (cost < best) {
                best = cost;
                clips = {upper.fit(lcd), lower[i].fit(lcd)};
                count = 2;
            }
        }
    }
};
} // namespace g3
