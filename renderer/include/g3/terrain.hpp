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
};
static_assert(sizeof(Terrain) == 0x6a820);
struct Camera {
    std::uint32_t x, y;
    std::uint32_t frame, options; // collision tint, then 3 two-bit animation indices
};
} // namespace g3
