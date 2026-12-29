#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace g3 {
// Packed little-endian resident course, shared with terrain.comp. Each 16x16
// cell selects four 8x8 panels. Tile and palette data never move during a pan.
struct Terrain {
    std::uint8_t characters[0x18000];
    std::uint16_t palette[0x4000];
    std::uint16_t distant[4096], near[4096];
    std::uint16_t panels[0x600][4];
    std::uint16_t cells[256][512];
    std::uint32_t flags[0x600];
    struct Layer {
        std::int32_t left, bottomCameraY, verticalRate, offset;
        struct Row {
            std::int32_t horizontalRate, velocity;
        } rows[512];
    } layers[2];
    // Single-player top-screen counters. Four-bit OBJ tiles with a
    // 128-byte character stride, seven palettes and one lookup per column.
    struct Counters {
        std::uint8_t characters[13 * 128];
        std::uint16_t palette[7 * 16], columns[256];
    } counters;
    // Transmission of the 16x32 A3I5 vertical screen transition.
    std::uint8_t wipe[32][16];
    std::uint8_t iris[128][128];
};
static_assert(sizeof(Terrain) == 0x6f380);
// A projected row covers eight output lines. A nonzero entry is the
// common horizontal offset plus one. Zero requests per-line sampling.
struct TerrainScroll {
    std::array<std::uint32_t, 2> top{};
    std::array<std::array<std::uint16_t, 24>, 2> rows{};
    // A set bit proves all 64 near-layer samples are transparent.
    // Zero is the safe fallback for per-scanline scroll and full redraws.
    std::array<std::uint32_t, 24> emptyNear{};

    // The two map words in the camera buffer normally contain just Y.
    // When all rows have the same known X, supply the complete 512x512
    // texel address instead. Zero offsets in the table require HBlank.
    static constexpr std::uint32_t uniformOrigin = 1u << 31;
    std::uint32_t mapOrigin(unsigned layer) const {
        const auto &offsets = rows[layer];
        auto y = top[layer] & 511u;
        if (!offsets.front() || !std::equal(offsets.begin() + 1, offsets.end(), offsets.begin())) {
            return y;
        }
        return uniformOrigin | (y << 9) | ((offsets.front() - 1u) & 511u);
    }
};
static_assert(sizeof(TerrainScroll) == 200);

// Native 8x8 tiles. A bit marks a tile whose old pixels cannot be reused.
// Keep this independent of internal actor scale and of the graphics API.
struct TerrainDamage {
    std::array<std::uint32_t, 24> tiles{};
    using TileIds = std::array<std::uint16_t, 32 * 24>;

    // A band of eight rows fits exactly in a byte. Two
    // boundaries recover the high bits of all 768 bottom-up IDs.
    using BandIds = std::array<std::uint8_t, 32 * 24>;
    using BandEnds = std::array<std::uint32_t, 2>;

    // Per-slot state for a list stored at the front of the upload buffer.
    struct TileCache {
        std::array<std::uint32_t, 24> masks{};
        std::array<std::uint16_t, 24> ends{};

        BandEnds bandEnds() const {
            return {ends[16], ends[8]};
        }
    };
    struct Upload {
        unsigned first, count;
    };

    // Use a separate cache per destination. BandIds store the low
    // byte, while TileIds preserve full coordinates for CPU callers.
    // Start at the bottom where ground often covers the same rows.
    // Keep the resident prefix up to the first changed row. No mapped
    // memory reads are needed, including on write-combined memory.
    template <class Id> Upload prepareUpload(std::array<Id, 32 * 24> &out, TileCache &slot) const {
        unsigned rows = tiles.size();
        while (rows && slot.masks[rows - 1] == tiles[rows - 1]) {
            --rows;
        }
        unsigned first = rows == tiles.size() ? 0 : slot.ends[rows];
        // Keep the running index pointer-sized through the four table
        // lookups per row. The list can never exceed 768 IDs.
        std::size_t count = first;
        while (rows) {
            --rows;
            slot.masks[rows] = tiles[rows];
            count = packRow(out, count, rows);
            slot.ends[rows] = std::uint16_t(count);
        }
        return {first, unsigned(count)};
    }

    unsigned packTiles(TileIds &out) const {
        std::size_t count = 0;
        for (unsigned y = 0; y < tiles.size(); ++y) {
            count = packRow(out, count, y);
        }
        return unsigned(count);
    }

private:
    // Bake the horizontal group into each byte-mask lookup. All four
    // groups then need only the same row value to form their tile IDs.
    template <class Id> std::size_t packRow(std::array<Id, 32 * 24> &out, std::size_t count, unsigned y) const {
        auto bits = tiles[y];
        if (!bits) {
            return count;
        }

        static constexpr auto table = [] {
            struct Lookup {
                std::array<Id, 8> offsets[4][256];
                std::uint8_t counts[256];
            } t{};
            for (unsigned mask = 0; mask < 256; ++mask) {
                for (auto bits = mask; bits; bits &= bits - 1) {
                    for (unsigned group = 0; group < 4; ++group) {
                        t.offsets[group][mask][t.counts[mask]] = group * 8 + std::countr_zero(bits);
                    }
                    ++t.counts[mask];
                }
            }
            return t;
        }();
        constexpr auto repeat = std::uint64_t{0x0101010101010101};
        auto row = repeat * ((y & 7) * 32);
        for (unsigned x = 0; x < 32; x += 8) {
            unsigned mask = (bits >> x) & 255;
            // A whole group fits even with all preceding rows full.
            // The next store overwrites any unused lanes.
            auto ids = table.offsets[x >> 3][mask];
            if constexpr (sizeof(Id) == 1) {
                // Each band restarts the row index after eight rows.
                auto packed = row | std::bit_cast<std::uint64_t>(ids);
                std::memcpy(out.data() + count, &packed, sizeof(packed));
            } else {
                for (auto &id : ids) {
                    id |= y * 32;
                }
                std::memcpy(out.data() + count, ids.data(), sizeof(ids));
            }
            count += table.counts[mask];
        }
        return count;
    }

public:
    static TerrainDamage full() {
        TerrainDamage result;
        result.tiles.fill(~0u);
        return result;
    }
    void include(const TerrainDamage &other) {
        for (unsigned y = 0; y < tiles.size(); ++y) {
            tiles[y] |= other.tiles[y];
        }
    }
    // Half-open rectangle in native pixels, clipped before rounding out.
    void add(int left, int top, int right, int bottom) {
        left = std::max(0, left);
        top = std::max(0, top);
        right = std::min(256, right);
        bottom = std::min(192, bottom);
        if (left >= right || top >= bottom) {
            return;
        }
        auto mask = (~0u << (left / 8)) & (~0u >> ((256 - right) / 8));
        for (int y = top / 8; y <= (bottom - 1) / 8; ++y) {
            tiles[y] |= mask;
        }
    }
};
struct Camera {
    std::uint32_t x, y;
    std::uint32_t frame, options; // tint, three animation indices, then five decimal digits
    static constexpr std::uint32_t counterMask = 0x8fffff00u;
    // The wipe replaces the counters, so its phase shares their space.
    static constexpr std::uint32_t topWipe = 0x10000000u, bottomWipe = 0x20000000u;
    static constexpr std::uint32_t wipeMask = topWipe | bottomWipe;
    static constexpr unsigned blackPhase = 29;
    unsigned wipePhase() const {
        return (options & wipeMask) ? (options >> 8) & 255u : 0;
    }
    void setWipe(bool bottom, unsigned phase) {
        options = (options & ~(counterMask | wipeMask)) | (bottom ? bottomWipe : topWipe) | (phase << 8);
    }
    // Both direction bits select a centered door transition. Its
    // projected side length changes by twelve native pixels per step.
    void setIris(unsigned phase) {
        options = (options & ~counterMask) | wipeMask | (phase << 8);
    }
    bool iris() const {
        return (options & wipeMask) == wipeMask;
    }
    int irisRadius() const {
        return wipePhase() >= blackPhase ? 0 : 6 * int(blackPhase + 1 - wipePhase());
    }
    void setCounters(unsigned coins, unsigned seconds) {
        // Three decimal digits in the order consumed by counterPixel.
        static constexpr auto digits = [] {
            std::array<std::uint16_t, 1000> table{};
            for (unsigned n = 0; n < table.size(); ++n) {
                table[n] = (n % 10) | ((n / 10 % 10) << 4) | ((n / 100) << 8);
            }
            return table;
        }();
        if (coins >= 100) {
            coins %= 100;
        }
        if (seconds >= 1000) {
            seconds %= 1000;
        }
        options = (options & ~(counterMask | wipeMask)) | 0x80000000u | (unsigned(digits[coins]) << 8) |
                  (unsigned(digits[seconds]) << 16);
    }
};
} // namespace g3
