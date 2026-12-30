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
    static constexpr unsigned base = 0x70000, waterBase = 0x76000, coastBase = 0x7e000;
    // Opaque water occupies the free range between the player and enemies.
    static constexpr unsigned tideBase = 0x9000, poisonBase = 0xb000;
    // The sand and rotating hub textures sit on either side of this bank.
    static constexpr unsigned towerBase = 0x7a000;
    static constexpr unsigned coastShift = (coastBase - waterBase) / 8;
    static constexpr unsigned towerShift = (towerBase - waterBase) / 8;
    static constexpr unsigned material = 0x4000;
    static constexpr unsigned frames = 8, texels = 16 * 16;
    static constexpr unsigned stride = texels * sizeof(g3::Word) / 8;
    std::array<g3::Word, frames * texels> pixels;

    bool flatBottom() const {
        for (unsigned i = 0; i < frames; ++i) {
            for (unsigned j = 1; j <= 16; ++j) {
                if (pixels[(i + 1) * texels - j] != pixels.back()) {
                    return false;
                }
            }
        }
        return true;
    }

    // The DS 3D engine sets the low bit of each nonzero RGB666 channel.
    // A3I5 uses its upper three bits for alpha, even at palette index zero.
    static constexpr g3::Word rgba5(unsigned rgb, unsigned five) {
        auto channel = [](unsigned value) {
            value &= 31;
            unsigned six = (value << 1) | (value != 0);
            return (six << 2) | (six >> 4);
        };
        unsigned opacity = (five << 3) | (five >> 2);
        return channel(rgb) | (channel(rgb >> 5) << 8) | (channel(rgb >> 10) << 16) | (opacity << 24);
    }

    static constexpr g3::Word rgba(unsigned rgb, unsigned alpha) {
        return rgba5(rgb, (alpha << 2) | (alpha >> 1));
    }

    // A5I3 water uses an eight-color palette. Modulate the five-bit
    // alpha by the polygon opacity once, before uploading the frames.
    WaveTexture(std::span<const std::uint8_t> image, std::span<const std::uint8_t> palette, unsigned opacity = 31) {
        bool water = palette.size() == 16;
        if (image.size() != pixels.size() || (!water && palette.size() != 64) || opacity > 31) {
            throw std::runtime_error("Unexpected surface texture size");
        }
        std::array<g3::Word, 256> colors;
        for (unsigned i = 0; i < colors.size(); ++i) {
            unsigned p = (i & (water ? 7 : 31)) * 2;
            unsigned rgb = palette[p] | (palette[p + 1] << 8);
            // Poison uses A3I5 like lava, with a translucent polygon.
            unsigned source = water ? i >> 3 : ((i >> 5) << 2) | (i >> 6);
            unsigned alpha = ((source + 1) * (opacity + 1) - 1) >> 5;
            colors[i] = rgba5(rgb, alpha);
        }
        for (unsigned i = 0; i < pixels.size(); ++i) {
            pixels[i] = colors[image[i]];
        }
    }
};
static_assert(WaveTexture::tideBase + sizeof(WaveTexture) <= WaveTexture::poisonBase);
static_assert(WaveTexture::towerBase + sizeof(WaveTexture) <= 0x7c000);
static_assert(sizeof(WaveTexture) == 8192 && WaveTexture::coastBase + sizeof(WaveTexture) <= 0x80000);
} // namespace native
