#pragma once
#include "g3/display.hpp"
#include <cstdint>

namespace g3 {
// A pixel intersects two 128-bit masks to avoid walking every OBJ in the shader.
struct Coverage {
    std::uint32_t x[256][4], y[192][4];
    void build(const Engine &screen) {
        *this = {};
        constexpr unsigned widths[] = {8, 16, 32, 64, 16, 32, 32, 64, 8, 8, 16, 32};
        constexpr unsigned heights[] = {8, 16, 32, 64, 8, 8, 16, 32, 16, 32, 32, 64};
        for (unsigned i = 0; i < 128; ++i) {
            auto &a = screen.oam[i];
            unsigned size = (a[0] >> 14) * 4 + (a[1] >> 14);
            if (size >= 12 || (a[0] & 768) == 512) {
                continue;
            }
            unsigned factor = (a[0] & 512) ? 2 : 1;
            unsigned bit = 1u << (i % 32);
            for (unsigned dx = 0; dx < widths[size] * factor; ++dx) {
                unsigned px = (a[1] + dx) & 511;
                if (px < 256) {
                    x[px][i / 32] |= bit;
                }
            }
            for (unsigned dy = 0; dy < heights[size] * factor; ++dy) {
                unsigned py = (a[0] + dy) & 255;
                if (py < 192) {
                    y[py][i / 32] |= bit;
                }
            }
        }
    }
};
} // namespace g3
