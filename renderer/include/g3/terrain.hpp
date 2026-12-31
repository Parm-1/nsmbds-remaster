#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#if defined(__aarch64__) && defined(__ARM_NEON)
    #include <arm_neon.h>
#endif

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

    // Each aligned quartet is either one horizontal run or at most
    // three single tiles. These two worst cases fit in the original
    // 768 bytes, with no padding in the std140 tile buffer.
    using BandIds = std::array<std::uint8_t, 32 * 24>;
    static constexpr unsigned runOffset = 24 * 24;
    static constexpr unsigned maxRuns = 8 * 24;
    using TileHeader = std::array<std::uint32_t, 2>;

    struct TileCache {
        struct End {
            std::uint16_t tiles, runs;
        };
        std::array<std::uint32_t, 24> masks{};
        // Both sequences start at row 23. The zero entry at 24
        // also handles a full rebuild after a geometry upload.
        std::array<End, 25> ends{};

        TileHeader header() const {
            return {4u * ends[0].runs, ends[16].tiles | (std::uint32_t(ends[8].tiles) << 16)};
        }
    };
    struct Upload {
        unsigned first, count, firstRun, runCount;
        unsigned groups() const {
            return count + 4 * runCount;
        }
    };

    // Keep the resident prefixes and stage the rest in a single scratch
    // buffer. Overlapping stores never touch the mapped device memory.
    Upload prepareUpload(BandIds &out, TileCache &slot) const {
        static constexpr auto table = [] {
            struct Lookup {
                std::uint64_t partial[4][256];
                struct Row {
                    std::uint64_t tile, run;
                } rows[24];
                std::uint64_t runs[256];
                std::uint8_t sizes[256];
            } t{};
            for (unsigned y = 0; y < 24; ++y) {
                // Singles use the row within an eight-row band. A run
                // ID (y * 8 + x / 4) addresses the entire screen.
                t.rows[y] = {(y & 7) * 0x2020202020202020ull, y * 0x0808080808080808ull};
            }
            for (unsigned mask = 0; mask < 256; ++mask) {
                // A row contains at most eight runs.
                for (auto m = mask; m; m &= m - 1) {
                    t.runs[mask] |= std::uint64_t(std::countr_zero(m)) << (8 * t.sizes[mask]++);
                }
                for (unsigned x = 0; x < 4; ++x) {
                    // Eight input bits yield at most six single tiles.
                    // The spare bytes hold the run mask and tile count.
                    unsigned singles = mask, runs = 0, count = 0;
                    for (unsigned j : {0u, 4u}) {
                        unsigned span = 15u << j;
                        if ((mask & span) == span) {
                            runs |= 1u << (2 * x + j / 4);
                            singles &= ~span;
                        }
                    }
                    std::uint64_t ids = 0;
                    for (auto m = singles; m; m &= m - 1) {
                        ids |= std::uint64_t(8 * x + std::countr_zero(m)) << (8 * count++);
                    }
                    t.partial[x][mask] = ids | (std::uint64_t(runs) << 48) | (std::uint64_t(count) << 56);
                }
            }
            return t;
        }();

        std::size_t rows = tiles.size();
        while (rows >= 4 && std::memcmp(tiles.data() + rows - 4, slot.masks.data() + rows - 4, 16) == 0) {
            rows -= 4;
        }
        while (rows && slot.masks[rows - 1] == tiles[rows - 1]) {
            --rows;
        }
        auto first = slot.ends[rows];
        std::size_t count = first.tiles, runs = first.runs;
        while (rows) {
            --rows;
            auto bits = tiles[rows];
            slot.masks[rows] = bits;
            if (bits == ~0u) {
                auto ids = table.runs[255] | table.rows[rows].run;
                std::memcpy(out.data() + runOffset + runs, &ids, sizeof(ids));
                runs += 8;
            } else if (bits) {
                auto base = table.rows[rows].tile;
                // Add the four packed entries to accumulate both the
                // tile count and the run mask. The run bits are disjoint
                // and each ID byte sums to at most 7 + 15 + 23 + 31,
                // so no carry can reach either field. Add row tags only
                // to the IDs written to scratch.
                std::uint64_t combined = 0;
                for (unsigned x = 0; x < 4; ++x) {
                    auto ids = table.partial[x][(bits >> (8 * x)) & 255u];
                    auto tagged = ids | base;
                    // The last store can extend two bytes into the run
                    // area only if there are no previous runs. Every
                    // earlier run frees three bytes in the single list.
                    std::memcpy(out.data() + count + (combined >> 56), &tagged, sizeof(tagged));
                    combined += ids;
                }
                count += combined >> 56;
                auto mask = std::uint8_t(combined >> 48);
                auto ids = table.runs[mask] | table.rows[rows].run;
                std::memcpy(out.data() + runOffset + runs, &ids, sizeof(ids));
                runs += table.sizes[mask];
            }
            slot.ends[rows] = {std::uint16_t(count), std::uint16_t(runs)};
        }
        return {first.tiles, unsigned(count), first.runs, unsigned(runs)};
    }

    // Count a complete 96-byte LCD mask. No byte accumulator can
    // exceed 24 * 8, even when every tile is set.
    static unsigned countTiles(const std::array<std::uint32_t, 24> &mask) {
#if defined(__aarch64__) && defined(__ARM_NEON)
        // Keep the six vectors on the SIMD side until the final sum.
        auto total = vdupq_n_u8(0);
        for (unsigned i = 0; i < mask.size(); i += 4) {
            auto bytes = vreinterpretq_u8_u32(vld1q_u32(mask.data() + i));
            total = vaddq_u8(total, vcntq_u8(bytes));
        }
        return vaddlvq_u8(total);
#elif defined(__POPCNT__)
        unsigned total = 0;
        for (unsigned i = 0; i < mask.size(); i += 2) {
            std::uint64_t pair;
            std::memcpy(&pair, mask.data() + i, sizeof(pair));
            total += std::popcount(pair);
        }
        return total;
#else
        // Count pairs, nibbles and bytes in parallel. This loop
        // vectorizes on baseline x86-64 without a popcount helper.
        std::uint32_t total = 0;
        for (auto x : mask) {
            x -= (x >> 1) & 0x55555555u;
            x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
            total += (x + (x >> 4)) & 0x0f0f0f0fu;
        }
        auto halves = (total & 0x00ff00ffu) + ((total >> 8) & 0x00ff00ffu);
        return (halves & 0xffffu) + (halves >> 16);
#endif
    }

    unsigned countInside(const std::array<std::uint32_t, 24> &mask) const {
        std::array<std::uint32_t, 24> active;
        for (unsigned i = 0; i < tiles.size(); ++i) {
            active[i] = tiles[i] & mask[i];
        }
        return countTiles(active);
    }

    // Uncompressed raster order for callers that need individual tile IDs.
    unsigned packTiles(TileIds &out) const {
        unsigned count = 0;
        for (unsigned y = 0; y < tiles.size(); ++y) {
            for (auto row = tiles[y]; row; row &= row - 1) {
                out[count++] = std::uint16_t(32 * y + std::countr_zero(row));
            }
        }
        return count;
    }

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
    // Wipes end at phase 29. Reserve 32..159 in the transition pipeline
    // for a foreground half turn, in steps of 1/256 revolution.
    static constexpr unsigned rotationBase = 31;
    unsigned rotationStep() const {
        unsigned phase = wipePhase();
        return phase > rotationBase ? phase - rotationBase : 0;
    }
    void setRotation(unsigned step) {
        setWipe(false, rotationBase + step);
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
