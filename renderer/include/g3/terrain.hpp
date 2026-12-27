#pragma once
#include <algorithm>
#include <array>
#include <bit>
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
// Native 8x8 tiles. A bit marks a tile whose old pixels cannot be reused.
// Keep this independent of internal actor scale and of the graphics API.
struct TerrainDamage {
    std::array<std::uint32_t, 24> tiles{};
    using TileIds = std::array<std::uint16_t, 32 * 24>;

    // Per-slot state for a list stored at the front of the upload buffer.
    struct TileCache {
        std::array<std::uint32_t, 24> masks{};
        std::array<std::uint16_t, 24> ends{};
    };
    struct Upload {
        unsigned first, count;
    };

    // Start at the bottom where ground often covers the same rows.
    // Keep the resident prefix up to the first changed row. No mapped
    // memory reads are needed, including on write-combined memory.
    Upload prepareUpload(TileIds &out, TileCache &slot) const {
        unsigned rows = tiles.size();
        while (rows && slot.masks[rows - 1] == tiles[rows - 1]) {
            --rows;
        }
        unsigned first = rows == tiles.size() ? 0 : slot.ends[rows];
        unsigned count = first;
        while (rows) {
            --rows;
            slot.masks[rows] = tiles[rows];
            count = packRow(out, count, rows);
            slot.ends[rows] = count;
        }
        return {first, count};
    }

    unsigned packTiles(TileIds &out) const {
        unsigned count = 0;
        for (unsigned y = 0; y < tiles.size(); ++y) {
            count = packRow(out, count, y);
        }
        return count;
    }

private:
    // Expand eight bits at a time into raster-ordered IDs.
    unsigned packRow(TileIds &out, unsigned count, unsigned y) const {
        auto bits = tiles[y];
        if (!bits) {
            return count;
        }

        static constexpr auto table = [] {
            struct Lookup {
                std::array<std::uint16_t, 8> offsets[256];
                std::uint8_t counts[256];
            } t{};
            for (unsigned mask = 0; mask < 256; ++mask) {
                for (auto bits = mask; bits; bits &= bits - 1) {
                    t.offsets[mask][t.counts[mask]++] = std::countr_zero(bits);
                }
            }
            return t;
        }();
        for (unsigned x = 0; x < 32; x += 8) {
            unsigned mask = (bits >> x) & 255;
            // Each 16-bit ID is its aligned base plus a 3-bit offset.
            // Broadcast the base to four lanes without carries.
            auto base = std::uint64_t(y * 32 + x) * 0x0001000100010001ull;
            auto ids = std::bit_cast<std::array<std::uint64_t, 2>>(table.offsets[mask]);
            ids[0] |= base;
            ids[1] |= base;
            // Even with previous rows full, all eight lanes fit
            // in the 768 IDs. The next store overwrites the unused tail.
            std::memcpy(out.data() + count, ids.data(), sizeof(ids));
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
        auto pair = [](unsigned n) { return n % 10 | (n / 10) << 4; };
        options = (options & ~(counterMask | wipeMask)) | 0x80000000u | (pair(coins % 100) << 8) |
                  (pair(seconds % 100) << 16) | (seconds / 100 % 10 << 24);
    }
};
} // namespace g3
