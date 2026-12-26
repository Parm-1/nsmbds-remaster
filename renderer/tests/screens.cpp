#include "g3/vulkan.hpp"
#include "check.hpp"
#include <array>
#include <cstring>
#include <iostream>

using namespace g3;
namespace {
using RGB = std::array<int, 3>;
constexpr RGB red{251, 0, 0}, blue{0, 0, 251}, green{0, 251, 0}, white{251, 251, 251}, lime3d{0, 255, 0};
void check(Vulkan &gpu, unsigned x, unsigned y, RGB expected, unsigned scale = 1) {
    auto pixels = y >= 192 ? gpu.secondaryPixels() : gpu.pixels();
    y %= 192;
    CHECK(pixels.size() == 256 * 192 * 4 * scale * scale);
    auto px = pixels.subspan(4 * (y * scale * 256 * scale + x * scale), 4);
    for (int i = 0; i < 3; ++i) {
        if (std::abs(int(px[i]) - expected[i]) > 1) {
            std::cerr << x << "," << y << " actual " << int(px[0]) << " " << int(px[1]) << " " << int(px[2])
                      << std::endl;
            throw std::runtime_error("unexpected composite color");
        }
    }
    CHECK(px[3] == std::byte{255});
}
} // namespace
int main() {
    Vulkan gpu;
    auto display = std::make_unique<Display>();
    auto &a = display->engine[0], &b = display->engine[1];
    display->mainOnTop = 1;
    Geometry g;
    auto render = [&] { gpu.submitScreens(g.frame(), *display, true); };
    for (auto &l : a.line) {
        l.control = 0x11110;
        l.bg[0] = 0x101;
    }
    for (auto &l : b.line) {
        l.control = 0x10000;
    }
    for (auto &obj : a.oam) {
        obj[0] = 512;
    }
    a.palette[0] = 0x7c00;
    a.palette[1] = 31;
    a.palette[2] = 0x3e0;
    b.palette[0] = 0x7fff;
    std::memset(display->bgA, 0x11, 32);
    display->bgA[0] = 0x21;
    display->bgA[2048 + 1] = 4; // horizontal flip
    a.line[8].scroll[0] = 1;
    render();
    check(gpu, 6, 0, green);
    check(gpu, 7, 0, red);
    check(gpu, 0, 8, green);
    check(gpu, 1, 192, white);
    // Only the indicated tile pages have changed since the initial upload.
    TilePages changes;
    changes.set(0);
    display->bgA[0] = 0x11;
    gpu.submitScreens(g.frame(), *display, true, &changes);
    check(gpu, 6, 0, red);
    display->bgA[0] = 0x21;
    gpu.submitScreens(g.frame(), *display, true, &changes);
    check(gpu, 6, 0, green);
    // Let all three slots cache the secondary plane, then invalidate it.
    for (int i = 0; i < 6; ++i) {
        render();
        check(gpu, 1, 192, white);
    }
    // Changing a secondary tile alone invalidates all cached LCD copies.
    for (auto &l : b.line) {
        l.control |= 0x100;
        l.bg[0] = 0x100;
    }
    b.palette[1] = 0x3e0;
    render();
    check(gpu, 1, 192, white);
    changes.reset();
    changes.set(sizeof(display->bgA) / tilePageSize);
    display->bgB[0] = 0x11;
    gpu.submitScreens(g.frame(), *display, true, &changes);
    check(gpu, 1, 192, green);
    changes.reset();
    for (unsigned i = 0; i < 4; ++i) {
        gpu.submitScreens(g.frame(), *display, true, &changes);
        check(gpu, 1, 192, green);
    }
    for (auto &l : b.line) {
        l.control = 0x10000;
    }
    b.palette[0] = 31;
    for (int i = 0; i < 4; ++i) {
        render();
        check(gpu, 1, 192, red);
    }
    b.palette[0] = 0x7fff;
    // Wrapped regular OBJ, mirrored tile and equal-priority OAM tie.
    a.palette[257] = 0x7c00;
    a.palette[258] = 0x3e0;
    std::memset(display->objA, 0x11, 32);
    std::memset(display->objA + 32, 0x22, 32);
    a.oam[0][0] = 254;
    a.oam[0][1] = 510;
    a.oam[0][2] = 1024;
    a.oam[1][0] = 0;
    a.oam[1][1] = 0;
    a.oam[1][2] = 1025;
    render();
    check(gpu, 0, 0, blue);
    check(gpu, 6, 1, green);
    check(gpu, 8, 1, red);
    a.oam[0][0] = 256;
    a.oam[0][1] = 16;
    a.oam[0][3] = 256;
    a.oam[3][3] = 256;
    render();
    check(gpu, 19, 3, blue);
    check(gpu, 0, 0, green);
    a.oam[1][0] = 1024;
    for (auto &l : a.line) {
        l.alpha = 0x0808;
        l.blend = 0x100;
    }
    render();
    check(gpu, 1, 3, {125, 125, 0});
    // Window 0 selects only the backdrop. Lower lines apply master brightness.
    for (auto &l : a.line) {
        l.control |= 8192;
        l.windows[0] = 0x10001000;
        l.masks = 0x3f0000;
    }
    a.line[17].master = 0x8010;
    render();
    check(gpu, 5, 5, blue);
    check(gpu, 20, 17, {0, 0, 0});
    // BG0 is the Vulkan image. BG1 remains visible through transparent pixels.
    for (auto &l : a.line) {
        l = {};
        l.control = 0x10308;
        l.bg[1] = 0x101;
        l.blend = 0x200;
    }
    g.fifo(std::array{0x402920u, 0x3e0u, 0x1f00c0u, 1u, 0x25252523u, 0x0800f800u, 0u, 0xf800f800u, 0xf8000800u,
                      0x08000800u, 0x41u});
    render();
    check(gpu, 128, 96, lime3d);
    check(gpu, 30, 20, red);
    display->mainOnTop = 0;
    render();
    check(gpu, 128, 96, white);
    check(gpu, 128, 288, lime3d);
    gpu.submit(g.frame(), true);
    expectError<std::logic_error>([&] { gpu.secondaryPixels(); });
    CHECK(gpu.pixels().size() == 256 * 192 * 4);
    Vulkan scaled(2);
    scaled.submitScreens(g.frame(), *display, true);
    check(scaled, 128, 288, lime3d, 2);
}
