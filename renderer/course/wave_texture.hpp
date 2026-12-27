#pragma once
#include "g3/geometry.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace native {
// Eight resident 16x16 frames. The shader repeats X, clamps Y and reads
// a single RGBA8 word. Texture addresses use the DS eight-byte units.
struct WaveTexture {
    static constexpr unsigned base = 0x70000;
    static constexpr unsigned material = 0x4000;
    static constexpr unsigned frames = 8, texels = 16 * 16;
    static constexpr unsigned stride = texels * sizeof(g3::Word) / 8;
    std::array<g3::Word, frames * texels> pixels;

    // The DS 3D engine sets the low bit of each nonzero RGB666 channel.
    // A3I5 uses its upper three bits for alpha, even at palette index zero.
    static constexpr g3::Word rgba(unsigned rgb, unsigned alpha) {
        auto channel = [](unsigned value) {
            value &= 31;
            unsigned six = (value << 1) | (value != 0);
            return (six << 2) | (six >> 4);
        };
        unsigned five = (alpha << 2) | (alpha >> 1);
        unsigned opacity = (five << 3) | (five >> 2);
        return channel(rgb) | (channel(rgb >> 5) << 8) | (channel(rgb >> 10) << 16) | (opacity << 24);
    }

    WaveTexture(std::span<const std::uint8_t> image, std::span<const std::uint8_t> palette) {
        if (image.size() != pixels.size() || palette.size() != 64) {
            throw std::runtime_error("Unexpected surface texture size");
        }
        std::array<g3::Word, 256> colors;
        for (unsigned i = 0; i < colors.size(); ++i) {
            unsigned p = (i & 31) * 2;
            colors[i] = rgba(palette[p] | (palette[p + 1] << 8), i >> 5);
        }
        for (unsigned i = 0; i < pixels.size(); ++i) {
            pixels[i] = colors[image[i]];
        }
    }
};
static_assert(sizeof(WaveTexture) == 8192 && WaveTexture::base + sizeof(WaveTexture) <= 0x80000);
} // namespace native
