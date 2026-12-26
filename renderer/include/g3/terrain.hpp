#pragma once
#include <cstdint>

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
};
static_assert(sizeof(Terrain) == 0x6b180);
struct Camera {
    std::uint32_t x, y;
    std::uint32_t frame, options; // tint, three animation indices, then five decimal digits
    static constexpr std::uint32_t counterMask = 0x8fffff00u;
    void setCounters(unsigned coins, unsigned seconds) {
        auto pair = [](unsigned n) { return n % 10 | (n / 10) << 4; };
        options = (options & ~counterMask) | 0x80000000u | (pair(coins % 100) << 8) | (pair(seconds % 100) << 16) |
                  (seconds / 100 % 10 << 24);
    }
};
} // namespace g3
