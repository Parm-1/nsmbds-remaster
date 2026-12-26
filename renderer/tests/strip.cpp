#include "g3/vulkan.hpp"
#include "check.hpp"

void drawStrip();

int main() {
    g3::Geometry geometry;
    g3::Capture capture(geometry);
    drawStrip();
    reg_G3_SWAP_BUFFERS = 3;
    auto f = geometry.frame();
    CHECK(f.batches.size() == 1 && f.indices.size() == 12 && f.vertices.size() == 6);
    CHECK(f.vertices[0].position[0] == -.25f && f.vertices[4].position[0] == .75f);
    g3::Vulkan gpu;
    std::array<u16, 64> tile;
    for (unsigned i = 0; i < tile.size(); ++i) {
        tile[i] = i % 8 < 4 ? 0x801f : 0xfc00;
    }
    gpu.writeTexture(0, std::as_bytes(std::span(tile)));
    gpu.submit(f, true);
    auto image = gpu.pixels();
    CHECK(image[4 * (96 * 256 + 80) + 3] == std::byte{0});
    CHECK(image[4 * (96 * 256 + 120)] == std::byte{255});
    CHECK(image[4 * (96 * 256 + 200) + 2] == std::byte{255});
    CHECK(image[4 * (96 * 256 + 230) + 3] == std::byte{0});
}
