#pragma once
#include <cstdint>

namespace g3 {
// Logical GPU state, after VRAM bank routing. This layout is shared with
// the C++17 trace producer and the std430 block in compose.comp.
struct Line {
    std::uint32_t control;
    std::uint32_t bg[4], scroll[4]; // BGxCNT and packed horizontal/vertical offsets
    struct Affine {
        std::int32_t x, y, dx, dy; // 8 fractional bits, origin at the start of this scanline
    } affine[2];
    std::uint32_t windows[2]; // left, right, top, bottom in ascending byte order
    std::uint32_t masks, blend, alpha, brightness, master;
};
struct Engine {
    Line line[192];
    std::uint16_t palette[512]; // BG then OBJ
    std::uint16_t oam[128][4];
    std::uint8_t bgExt[32768], objExt[8192];
};
struct Display {
    Engine engine[2]; // main, sub
    std::uint8_t bgA[512 * 1024], bgB[128 * 1024], objA[256 * 1024], objB[128 * 1024];
    std::uint32_t mainOnTop;
};
static_assert(sizeof(Line) == 96 && sizeof(Engine) == 61440 && sizeof(Display) == 1171460);
} // namespace g3
