#include "g3/geometry.hpp"
#include "g3_ports.hpp"
#include "g3_state.h"
#include "check.hpp"

#include <algorithm>

static void neutralLighting() {
    // Enabling an extra black light keeps the reference on the multi-light
    // path without changing any channel.
    g3::Geometry single, reference;
    auto send = [&](unsigned op, unsigned word) {
        single.write(0x04000400 + op * 4, word);
        reference.write(0x04000400 + op * 4, word);
    };
    auto vertex = [&](unsigned z) {
        send(0x21, z << 20);
        send(0x25, 0);
        auto a = single.frame().vertices.back().rgba;
        CHECK(a == reference.frame().vertices.back().rgba);
        return a;
    };
    send(0x32, 512u << 20);
    send(0x33, 0x7fff);
    send(0x30, 0x5ef75ad6);
    send(0x29, 0x1f00c1);
    reference.write(0x040004a4, 0x1f00c3);
    send(0x40, 0);
    for (unsigned z = 0; z < 1024; ++z) {
        vertex(z);
    }

    // Material and light changes take effect immediately. A new polygon
    // mask only takes effect at the next BEGIN.
    send(0x29, 0x1f00c0);
    send(0x30, 0x7fff0000);
    CHECK(vertex(0) == 0xffffffff);
    send(0x33, 31);
    CHECK(vertex(0) == 0xff0000ff);
    send(0x33, 0x7fff);
    send(0x30, 0x03e00000);
    CHECK(vertex(0) == 0xff00ff00);
    send(0x30, 0x7fff);
    CHECK(vertex(0) == 0xff000000);
    send(0x30, 0x7c00);
    CHECK(vertex(511) == 0xffff0000);
    send(0x30, 0);
    send(0x31, 0x03e00000);
    CHECK(vertex(0) == 0xff00ff00);
    send(0x31, 31);
    CHECK(vertex(511) != 0xff000000);
    send(0x31, 0);
    send(0x30, 0x7fff0000);
    CHECK(vertex(0) == 0xffffffff);
    send(0x41, 0);
    send(0x40, 0);
    CHECK(vertex(0) == 0xff000000);
    send(0x41, 0);
}

static void lighting() {
    g3::Geometry g;
    auto send = [&](unsigned op, unsigned word) { g.write(0x04000400 + op * 4, word); };
    // Two non-adjacent enabled lights. Point both along -Z and
    // change the material between vertices of the same triangle.
    send(0x32, 512u << 20);
    send(0x33, 31);
    send(0x32, (3u << 30) | (512u << 20));
    send(0x33, (3u << 30) | (31u << 10));
    for (int i = 0; i < 32; ++i) {
        send(0x34, 0x80808080u);
    }
    send(0x29, 0x1f00c9);
    send(0x40, 0);
    auto vertex = [&] {
        send(0x21, 511u << 20);
        send(0x25, 0);
    };
    send(0x30, 0x7fff);
    vertex();
    send(0x30, 31u << 16);
    send(0x31, 0x03e00000);
    vertex();
    send(0x30, 0);
    send(0x31, 0xfc00);
    vertex();
    send(0x41, 0);
    auto f = g.frame();
    CHECK(f.vertices.size() == 3);
    CHECK(f.vertices[0].rgba == 0xffff00ff);
    CHECK(f.vertices[1].rgba == 0xff00ffff);
    CHECK(f.vertices[2].rgba == 0xff800000);
}

int main() {
    lighting();
    neutralLighting();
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
