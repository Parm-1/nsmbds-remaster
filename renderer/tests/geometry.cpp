#include "g3/geometry.hpp"
#include "g3/vertex_table.hpp"
#include "g3_ports.hpp"
#include "g3_state.h"
#include "check.hpp"

#include <algorithm>
#include <cstring>

// Indexed meshes may have fewer vertices. Compare exactly what each
// triangle consumes, including winding and material changes at seams.
static void sameMesh(const g3::Geometry &a, const g3::Geometry &b) {
    auto x = a.frame(), y = b.frame();
    CHECK(x.indices.size() == y.indices.size());
    CHECK(x.batches.size() == y.batches.size());
    for (unsigned i = 0; i < x.batches.size(); ++i) {
        auto p = x.batches[i], q = y.batches[i];
        CHECK(p.first == q.first && p.count == q.count && p.viewport == q.viewport && p.faces == q.faces);
        CHECK(p.blend == q.blend && p.writeDepth == q.writeDepth && p.equalDepth == q.equalDepth &&
              p.format == q.format);
    }
    for (unsigned i = 0; i < x.indices.size(); ++i) {
        CHECK(x.indices[i] < x.vertices.size() && y.indices[i] < y.vertices.size());
        CHECK(!std::memcmp(&x.vertices[x.indices[i]], &y.vertices[y.indices[i]], sizeof(g3::Vertex)));
    }
    CHECK(a.modelMatrix() == b.modelMatrix() && a.directionMatrix() == b.directionMatrix());
}

static void indexedShapes() {
    using g3::Geometry;
    using g3::Word;
    constexpr Word front = 511u << 20, back = 512u << 20;
    // Two strips, each closing on its first vertex. The second uses a
    // restored joint, a nonuniform scale and both UV and normal seams.
    constexpr Word xy = 4353 | (8493u << 16);
    const std::vector<Word> list{
        0x23222140, 2,  front,      0,    xy,   0,    0x28272625, 4096u << 16, 4096u << 16, 0,          1,  0x4123,
        xy,         0,  0x21401b14, 31,   8192, 4096, 2048,       3,           front,       0x24222424, 64, 64u << 10,
        0x00100010, 64, 0x24222421, back, 64,   0,    64,         0x412421,    front,       64};
    const Geometry::IndexedShape shape(list);
    Geometry g, ref;
    auto send = [&](Word op, Word w) {
        g.write(0x04000400 + op * 4, w);
        ref.write(0x04000400 + op * 4, w);
    };
    send(0x32, back);
    send(0x33, 0x7fff);
    send(0x30, 0x5ef75ad6);
    send(0x29, 0x1f00c1);
    for (unsigned pose : {0u, 1u}) {
        send(0x15, 0);
        if (pose) {
            for (int x : {0, 0, 4096, 0, 4096, 0, -4096, 0, 0}) {
                send(0x1a, x);
            }
            send(0x29, 0x0f48e1);
        }
        send(0x13, 31);
        send(0x15, 0);
        // For the first point, fusing the X product instead of the Y
        // product changes the depth by one float step on ARM64.
        for (int x : {4096, 0, 2357, 0, 4096, 3213, 0, 0, 4096}) {
            send(0x1a, x);
        }
        send(0x2a, (3u << 26) | pose);
        send(0x2b, 33 + pose);
        auto before = g.frame().vertices.size();
        shape.draw(g);
        ref.fifo(list);
        CHECK(g.frame().vertices.size() == before + 10);
        sameMesh(g, ref);

        // Inherit the final colour, texels, position and scaled joint. The
        // last input corner refers back to the first vertex in the strip.
        send(0x40, 0);
        send(0x28, 1);
        send(0x25, 4096);
        send(0x26, 8192);
        send(0x41, 0);
        sameMesh(g, ref);
    }

    // Other UV modes and lighting must still execute the original list.
    for (Word mode : {1u, 2u, 3u, 0u}) {
        send(0x2a, mode << 30);
        if (!mode) {
            send(0x33, 31);
        }
        auto before = g.frame().vertices.size();
        shape.draw(g);
        ref.fifo(list);
        CHECK(g.frame().vertices.size() == before + 12);
        sameMesh(g, ref);
    }
    send(0x33, 0x7fff);
    // Lists which inherit vertex state, change a joint scale or have
    // trailing register writes must not apply a partial compilation.
    const std::vector<Word> inherited{0x28252540, 0, 0, 4096, 1, 0x41};
    auto rescaled = list;
    rescaled.insert(rescaled.end(), {0x214014, 31, 0, front, 0x41242424, 64, 0, 1});
    auto trailing = list;
    trailing.insert(trailing.end(), {0x22, 0x10001});
    for (const auto *words : std::array<const std::vector<Word> *, 3>{&inherited, &rescaled, &trailing}) {
        auto before = g.frame().vertices.size(), full = ref.frame().vertices.size();
        Geometry::IndexedShape(*words).draw(g);
        ref.fifo(*words);
        CHECK(g.frame().vertices.size() - before == ref.frame().vertices.size() - full);
        sameMesh(g, ref);
    }
    g.fifo(inherited);
    ref.fifo(inherited);
    sameMesh(g, ref);
}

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

static void texturedVertices() {
    g3::VertexTable table;
    std::vector<g3::Vertex> vertices(3);
    const unsigned base = vertices.size();
    g3::Vertex a{{1, 2, 3, 1}, 0.5f, -1, 0xff112233, 7, 9};
    // All of these share a UV bucket. Positions can converge in one
    // pose, but lighting and material boundaries must still survive.
    table.reset(6);
    auto insert = [&](g3::Vertex v) { return table.insertTextured(vertices, base, v); };
    CHECK(insert(a) == 0);
    auto b = a;
    b.position[0] = 2;
    CHECK(insert(b) == 1);
    auto c = a;
    c.rgba ^= 1;
    CHECK(insert(c) == 2);
    auto d = a;
    d.texture += 1;
    CHECK(insert(d) == 3);
    auto e = a;
    e.paletteMode += 1;
    CHECK(insert(e) == 4);
    CHECK(insert(a) == 0 && insert(b) == 1 && insert(e) == 4);
    CHECK(vertices.size() == base + 5);
    table.reset(2);
    unsigned next = vertices.size();
    CHECK(table.insertTextured(vertices, next, b) == 0);
    CHECK(table.insertTextured(vertices, next, a) == 1);
}

int main() {
    texturedVertices();
    lighting();
    indexedShapes();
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
