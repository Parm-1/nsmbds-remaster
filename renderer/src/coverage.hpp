#pragma once
#include "g3/display.hpp"
#include <cstdint>
#include <algorithm>
#include <cstring>

namespace g3 {
// A pixel intersects two 128-bit masks to avoid walking every OBJ in the shader.
struct Coverage {
    std::uint32_t x[256][4], y[192][4];
    void build(const Engine &screen) {
        *this = {};
        for (unsigned i = 0; i < 128; ++i) {
            unsigned bit = 1u << (i % 32);
            spriteSpan(
                screen.oam[i], [&](unsigned px) { x[px][i / 32] |= bit; }, [&](unsigned py) { y[py][i / 32] |= bit; });
        }
    }
    // Sprite coordinates wrap independently at 512 and 256, even for
    // affine double-size objects. Use the same footprint for invalidation.
    template <class X, class Y> static void spriteSpan(const std::uint16_t *a, X markX, Y markY) {
        constexpr unsigned widths[] = {8, 16, 32, 64, 16, 32, 32, 64, 8, 8, 16, 32};
        constexpr unsigned heights[] = {8, 16, 32, 64, 8, 8, 16, 32, 16, 32, 32, 64};
        unsigned size = (a[0] >> 14) * 4 + (a[1] >> 14);
        if (size >= 12 || (a[0] & 768) == 512) {
            return;
        }
        unsigned factor = (a[0] & 512) ? 2 : 1;
        for (unsigned dx = 0; dx < widths[size] * factor; ++dx) {
            unsigned px = (a[1] + dx) & 511;
            if (px < 256) {
                markX(px);
            }
        }
        for (unsigned dy = 0; dy < heights[size] * factor; ++dy) {
            unsigned py = (a[0] + dy) & 255;
            if (py < 192) {
                markY(py);
            }
        }
    }
};

struct SpriteDamage {
    unsigned left = 256, top = 192, right = 0, bottom = 0;
    void include(const std::uint16_t *a) {
        Coverage::spriteSpan(
            a,
            [&](unsigned x) {
                left = std::min(left, x);
                right = std::max(right, x + 1);
            },
            [&](unsigned y) {
                top = std::min(top, y);
                bottom = std::max(bottom, y + 1);
            });
    }
    static SpriteDamage between(const decltype(Engine::oam) &old, const decltype(Engine::oam) &next) {
        SpriteDamage bounds;
        if (std::memcmp(old, next, sizeof(next)) == 0) {
            return bounds;
        }
        for (unsigned i = 0; i < 128; ++i) {
            // Matrix coefficients are shared by objects at unrelated positions.
            if (old[i][3] != next[i][3]) {
                return {0, 0, 256, 192};
            }
            if (std::memcmp(old[i], next[i], sizeof(old[i])) != 0) {
                bounds.include(old[i]);
                bounds.include(next[i]);
            }
        }
        return bounds;
    }
};
} // namespace g3
