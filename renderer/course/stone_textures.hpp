#pragma once
#include "g3/geometry.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace native {
// Nine faces and four spike strips share a single upload. Every wall
// repeats these opaque or cutout 16x16 tiles in both directions.
struct StoneTextures {
    static constexpr unsigned base = 0x72000;
    static constexpr unsigned material = 0x4001;
    static constexpr unsigned faces = 9, count = faces + 4;
    using Tile = std::array<g3::Word, 16 * 16>;
    std::array<Tile, count> tiles;

    static constexpr unsigned address(unsigned part) {
        return (base + part * sizeof(Tile)) / 8;
    }

    using Data = std::span<const std::uint8_t>;
    static unsigned color(Data palette, unsigned offset) {
        if (offset + 2 > palette.size()) {
            throw std::runtime_error("Short wall palette");
        }
        return palette[offset] | (palette[offset + 1] << 8);
    }

    // Match g3.frag's RGB555 interpolation, rounding only once when
    // the final channel becomes UNORM8. Weight is in eighths.
    static constexpr g3::Word rgba(unsigned a, unsigned b = 0, unsigned weight = 0) {
        auto channel = [&](unsigned shift) {
            unsigned value = ((a >> shift) & 31) * (8 - weight) + ((b >> shift) & 31) * weight;
            return (value * 255 + 124) / 248;
        };
        return 0xff000000u | channel(0) | (channel(5) << 8) | (channel(10) << 16);
    }

    static Tile compressed(Data blocks, Data selectors, Data palette) {
        if (blocks.size() != 64 || selectors.size() != 32) {
            throw std::runtime_error("Unexpected wall texture size");
        }
        Tile tile;
        for (unsigned block = 0; block < 16; ++block) {
            unsigned info = selectors[2 * block] | (selectors[2 * block + 1] << 8);
            unsigned mode = info >> 14, p = (info & 0x3fff) * 4;
            unsigned a = color(palette, p), b = color(palette, p + 2);
            g3::Word colors[4] = {rgba(a), rgba(b), 0, 0};
            if (mode & 1) {
                colors[2] = rgba(a, b, mode == 1 ? 4 : 3);
                if (mode == 3) {
                    colors[3] = rgba(a, b, 5);
                }
            } else {
                colors[2] = rgba(color(palette, p + 4));
                if (mode == 2) {
                    colors[3] = rgba(color(palette, p + 6));
                }
            }
            unsigned start = (block / 4) * 64 + (block % 4) * 4;
            for (unsigned y = 0; y < 4; ++y) {
                unsigned row = blocks[block * 4 + y];
                for (unsigned x = 0; x < 4; ++x) {
                    tile[start + y * 16 + x] = colors[(row >> (2 * x)) & 3];
                }
            }
        }
        return tile;
    }

    static Tile indexed(Data image, Data palette) {
        if (image.size() != 128) {
            throw std::runtime_error("Unexpected spike texture size");
        }
        Tile tile;
        for (unsigned i = 0; i < tile.size(); ++i) {
            unsigned index = (image[i / 2] >> (4 * (i & 1))) & 15;
            tile[i] = index ? rgba(color(palette, 2 * index)) : 0;
        }
        return tile;
    }
};
static_assert(sizeof(StoneTextures) == 13312 && StoneTextures::base + sizeof(StoneTextures) <= 0x80000);
} // namespace native
