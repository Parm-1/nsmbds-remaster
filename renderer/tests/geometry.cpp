#include "g3/geometry.hpp"
#include "g3_ports.hpp"
#include "g3_state.h"
#include "check.hpp"

#include <algorithm>

int main() {
    g3::Geometry g;
    expectError<std::logic_error>([] { reg_G3_COLOR = 0; });
    g3::Capture scope(g);
    WriteG3PolygonAttr(0, 0, 3, 5, 31, 0);
    WriteG3MtxTrans(1024, -1024, 0);
    reg_G3_MTX_PUSH = 0;
    reg_G3_MTX_SCALE = 2048;
    reg_G3_MTX_SCALE = 2048;
    reg_G3_MTX_SCALE = 2048;
    reg_G3_BEGIN_VTXS = 0;
    reg_G3_VTX_16 = 0x1000f000;
    expectError<std::logic_error>([&] { g.frame(); });
    reg_G3_VTX_16 = 4096;
    reg_G3_VTX_XY = 0;
    reg_G3_MTX_POP = 1;
    reg_G3_VTX_XY = 0x1000;
    reg_G3_END_VTXS = 0;
    auto f = g.frame();
    CHECK(f.vertices[0].position == (g3::Vec{-.25f, .25f, .5f, 1}));
    CHECK(f.vertices[1].position == (g3::Vec{.25f, -.25f, .5f, 1}));
    CHECK(f.vertices[2].position == (g3::Vec{1.25f, -.25f, 1, 1}));
    CHECK(f.indices.size() == 3);
    g.nextFrame();

    // Packed commands cross chunk boundaries and include zero-argument commands and padding.
    g.fifo(std::array{0x40201511u, 0x1fu});
    expectError<std::logic_error>([&] { g.frame(); });
    g.fifo(std::array{2u, 0x28262524u, 0x3c0u, 0x1000u, 0x10000000u, 0x3ffu, 0x00501241u, 1u, 3u});
    f = g.frame();
    CHECK(f.vertices.size() == 4 && f.vertices[0].position[0] == -1.f);
    CHECK(f.vertices[3].position[0] == -1.f / 4096);
    CHECK(f.vertices[3].rgba == 0xff0000ff);
    CHECK(std::ranges::equal(f.indices, std::array{0, 1, 2, 2, 1, 3}));
    expectError<std::logic_error>([&] { reg_G3_COLOR = 0; });
    g.nextFrame();

    for (unsigned i = 0; i < 4; ++i) {
        reg_G3_POLYGON_ATTR = i == 2 ? 0x1000c0 : 0x1f00c0;
        reg_G3_TEXIMAGE_PARAM = (7u << 26) | i;
        reg_G3_BEGIN_VTXS = 1;
        for (int j = 0; j < 4; ++j) {
            reg_G3_VTX_XY = j;
        }
        reg_G3_END_VTXS = 0;
    }
    f = g.frame();
    CHECK(f.batches.size() == 3 && f.batches[0].count == 12);
    CHECK(f.batches[1].blend && !f.batches[1].writeDepth && f.batches[2].first == 18);
    CHECK(f.vertices[4].texture == ((7u << 26) | 1));
    expectError<std::invalid_argument>([&] { g.write(0x04000000, 0); });
    expectError<std::invalid_argument>([&] { g.fifo(std::array{0xffu}); });

    // Exercise every split point, including a matrix transfer split across DMA chunks.
    const std::array packet{0x20401710u, 2u, 4096u, 0u, 0u,     0u,          4096u, 0u, 0u,      0u,         4096u,
                            1024u,       0u, 0u,    0u, 0x3e0u, 0x41252523u, 0u,    0u, 0x1000u, 0x10000000u};
    for (unsigned split = 0; split <= packet.size(); ++split) {
        g3::Geometry chunked;
        chunked.fifo(std::span(packet).first(split));
        chunked.fifo(std::span(packet).subspan(split));
        auto result = chunked.frame();
        CHECK(result.indices.size() == 3 && result.vertices[2].position[0] == .25f);
        CHECK(result.vertices[1].rgba == 0xff00ff00);
    }
}
