#include "g3/vulkan.hpp"
#include "check.hpp"
#include "../src/replay.hpp"
#include <algorithm>
#include <iostream>
#include <vector>

using namespace g3;

namespace {
using Pixel = std::array<int, 4>;
constexpr Pixel red{255, 0, 0, 255}, green{0, 255, 0, 255}, blue{0, 0, 255, 255}, empty{};

void checkPixel(Vulkan &gpu, Pixel expected, unsigned x = 128, unsigned y = 96, unsigned width = 256) {
    auto bytes = gpu.pixels().subspan(4 * (width * y + x), 4);
    for (int i = 0; i < 4; ++i) {
        int value = std::to_integer<int>(bytes[i]);
        if (std::abs(value - expected[i]) > 1) {
            throw std::runtime_error("channel " + std::to_string(i) + " expected " + std::to_string(expected[i]) +
                                     " got " + std::to_string(value));
        }
    }
}

void quad(Geometry &g, Word color = 0x7fff, Word z = 0, Word attr = 0x1f0080, Word texture = 0, Word uv = 0,
          Word palette = 0) {
    g.fifo(std::array{0x2b2a2920u, color, attr, texture, palette, 0x25232240u, 1u, uv, 0x1000f000u, z, 0xf000f000u,
                      0x00412525u, 0xf0001000u, 0x10001000u});
}

void packedPolygons(Vulkan &gpu) {
    Replay decoder;
    trace::Record record{};
    record.header.clearDepth = 32767;
    record.polygons.resize(2);
    auto &hidden = record.polygons[0];
    hidden.count = 3; // Alpha zero, so the first visible polygon has ID 1.
    auto &p = record.polygons[1];
    p.attr = 31u << 16;
    p.texture = (7u << 26) | (3u << 16); // direct color, wrap S and T
    p.count = 4;
    for (unsigned i = 0; i < 4; ++i) {
        p.point[i] = {(i == 1 || i == 2) ? 256 : 0, i < 2 ? 0 : 192, 8192, 4096, -16, -32, 0xffffff};
    }
    std::uint16_t texel = 0x83e0;
    gpu.writeTexture(2 * (6 * 8 + 7), std::as_bytes(std::span(&texel, 1)));
    auto frame = decoder.decode(record);
    CHECK(frame.vertices.empty() && frame.indices.size() == 6 && frame.indices[0] == 16);
    gpu.submit(frame, true);
    checkPixel(gpu, green, 48, 140);
    checkPixel(gpu, green, 192, 50);
    p.count = 11;
    expectError<std::invalid_argument>([&] { decoder.decode(record); });
    record.polygons.resize(2049);
    expectError<std::length_error>([&] { decoder.decode(record); });
}

void textures(Vulkan &gpu) {
    Geometry g;
    std::array<std::uint16_t, 4> colors{0x7c00, 0x1f, 0x3e0, 0x7fff};
    gpu.writePalette(16, std::as_bytes(std::span(colors)));
    auto sample = [&](Word fmt, Word texels, Pixel expected, Word flags = 0, Word uv = 0) {
        gpu.writeTexture(0, std::as_bytes(std::span(&texels, 1)));
        quad(g, 0x7fff, 0, 0x1f00c0, (fmt << 26) | flags, uv, fmt == 2 ? 2 : 1);
        gpu.submit(g.frame(), true);
        checkPixel(gpu, expected);
        g.nextFrame();
    };
    sample(1, 0xe1, red);
    sample(2, 2, green);
    sample(3, 0x10, red, 0, 16);
    sample(4, 0, blue);
    sample(4, 0, empty, 1u << 29);
    sample(5, 1, red);
    Word info = 0xc000;
    gpu.writeTexture(0x20000, std::as_bytes(std::span(&info, 1)));
    sample(5, 2, {96, 0, 159, 255});
    sample(6, 0xfa, green);
    sample(7, 0xfc00, blue);
    sample(7, 0x7fff, empty);
    sample(4, 0x0201, green, 1u << 16, 9 * 16);
    sample(4, 0x0201, red, 5u << 16, 0xfff0); // mirrored -1 maps to 0
    sample(4, 0x0201, green, 5u << 16, 14 * 16);
    expectError<std::out_of_range>([&] { gpu.writePalette(98303, std::as_bytes(std::span(colors))); });

    // Mixed formats use the generic fragment shader without splitting the batch.
    quad(g, 31);
    quad(g, 0x7fff, 0xf800, 0x1f0080, 4u << 26, 16, 1);
    CHECK(g.frame().batches.size() == 1 && g.frame().batches[0].format == 8);
    gpu.submit(g.frame(), true);
    checkPixel(gpu, green);
    g.nextFrame();

    // Change palette data between submissions without draining the queue.
    quad(g, 0x7fff, 0, 0x1f00c0, 4u << 26, 0, 1);
    for (unsigned i = 0; i < 10; ++i) {
        colors[1] = i & 1 ? 0x3e0 : 0x1f;
        gpu.writePalette(16, std::as_bytes(std::span(colors)));
        gpu.submit(g.frame(), i == 9);
    }
    checkPixel(gpu, green);
}
// Exercise every packed row in the camera uniform without a cartridge.
// The near map has gaps so both origins and both sets of offsets matter.
void projectedBackgrounds(Vulkan &gpu) {
    auto t = std::make_unique<Terrain>();
    for (unsigned i = 0; i < 4096; ++i) {
        unsigned tile = 1 + (i % 64 + 7 * (i / 64)) % 64;
        t->distant[i] = tile;
        t->near[i] = (i & 1) ? tile : 0;
    }
    for (unsigned i = 64; i < 65 * 64; ++i) {
        unsigned index = 1 + i % 255;
        t->characters[32768 + i] = index;
        t->palette[12288 + index] = index;
    }
    TerrainScroll scroll;
    scroll.top = {509, 511};
    for (unsigned i = 0; i < 2; ++i) {
        auto &layer = t->layers[i];
        layer.offset = scroll.top[i];
        for (unsigned y = 0; y < 192; ++y) {
            unsigned row = y / 8;
            unsigned x = (row * (17 + 2 * i) + 511 + i) & 511;
            unsigned line = (scroll.top[i] + y - (y != 0)) & 511;
            layer.rows[line].horizontalRate = int(x << 12);
            scroll.rows[i][row] = std::uint16_t(1 + x);
        }
    }
    gpu.loadTerrain(*t);
    // Alternate shared offsets and the per-line fallback, including
    // after a frame slot is reused with an unchanged dispatch grid.
    std::vector<std::byte> reference;
    for (unsigned step = 1; step <= 4; ++step) {
        Camera camera{step, 0, 0, 0};
        gpu.submitTerrain(camera, true);
        auto pixels = gpu.pixels();
        CHECK(!std::ranges::equal(pixels, reference));
        reference.assign(pixels.begin(), pixels.end());
        auto mixed = scroll;
        for (unsigned row = 0; row < 24; ++row) {
            for (auto &layer : mixed.rows) {
                layer[row] = std::uint16_t(1 + ((layer[row] - 1) * step & 511));
            }
            if (step > 1) {
                mixed.rows[(row + step) & 1][row] = 0;
            }
            // Even map columns are transparent. Only aligned samples
            // can skip them without touching an opaque neighbor.
            unsigned offset = mixed.rows[1][row];
            if (offset && !((offset - 1) & 7)) {
                mixed.emptyNear[row] = ((offset - 1) & 8) ? 0xaaaaaaaau : 0x55555555u;
            }
        }
        gpu.submitTerrain(camera, true, {}, TerrainDamage::full(), {}, mixed);
        CHECK(std::ranges::equal(gpu.pixels(), reference));
    }
}
} // namespace

int main() {
    Vulkan gpu(1, false, nullptr, DevicePreference::Performance, WindowTileMode::Auto, ColorBuffering::PerSlot,
               ActorBatching::Fixed, TerrainThreads::Auto, ActorClears::Bounds, NearMask::On);
    CHECK(gpu.terrainStats().nearMask);
    std::cout << gpu.deviceName() << std::endl;
    Geometry g;
    expectError<std::logic_error>([&] { gpu.pixels(); });
    g.write(0x04000350, 0x1f7c00);
    gpu.submit(g.frame(), true);
    checkPixel(gpu, blue);
    quad(g, 31);
    quad(g, 0x3e0, 2048);
    gpu.submit(g.frame(), true);
    checkPixel(gpu, red);
    quad(g, 0x7c00, 0xf800, 0x100080);
    gpu.submit(g.frame(), true);
    checkPixel(gpu, {123, 0, 132, 255});
    g.nextFrame();
    quad(g, 31, 0, 0x1f0040); // back faces only
    gpu.submit(g.frame(), true);
    checkPixel(gpu, blue);
    g.nextFrame();
    g.write(0x04000580, 0x5f7f0000);
    quad(g, 31);
    gpu.submit(g.frame(), true);
    checkPixel(gpu, blue, 64, 48);
    checkPixel(gpu, red, 64, 144);
    gpu.submit(g.frame());
    expectError<std::logic_error>([&] { gpu.pixels(); });
    packedPolygons(gpu);
    textures(gpu);
    projectedBackgrounds(gpu);

    Vulkan scaled(2);
    scaled.submit(g.frame(), true);
    CHECK(scaled.pixels().size() == 512 * 384 * 4);
    checkPixel(scaled, red, 128, 288, 512);
}
