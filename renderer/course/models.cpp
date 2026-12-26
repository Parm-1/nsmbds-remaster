#include "models.hpp"
#include "main/file_ids.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace native {
namespace {
using g3::Word;

// The cartridge digest is checked before decoding. These readers cover the
// MDL0, TEX0 and JNT0 records used by the three selected character models.
struct Resource {
    Bytes bytes;
    Bytes range(size_t pos, size_t size) const {
        if (pos > bytes.size() || size > bytes.size() - pos) {
            throw std::runtime_error("Short model resource");
        }
        return bytes.subspan(pos, size);
    }
    Resource at(size_t pos) const {
        return {range(pos, bytes.size() - pos)};
    }
    unsigned u16(size_t pos) const {
        auto p = range(pos, 2);
        return p[0] + (p[1] << 8);
    }
    Word word(size_t pos) const {
        return u16(pos) | (u16(pos + 2) << 16);
    }
    Resource entry(unsigned i) const {
        if (i >= range(1, 1)[0]) {
            throw std::runtime_error("Bad model dictionary entry");
        }
        auto table = at(u16(6));
        return table.at(4 + table.u16(0) * i);
    }
    Resource item(unsigned i, unsigned dict = 8) const {
        return at(at(dict).entry(i).word(0));
    }
};

std::vector<std::uint8_t> unpack(Bytes bytes) {
    std::vector<std::uint8_t> out(Resource{bytes}.word(0) >> 8);
    decompress(bytes, out);
    return out;
}

// Same two rotation encodings as getRotDataByIdx_ in
// libs/itcm/src/animation_blend_and_joint_calc.c.
std::array<int, 9> rotation(Resource anim, unsigned index) {
    std::array<int, 9> m{};
    if (index & 0x8000) {
        auto data = anim.at(anim.word(12) + 6 * (index & 0x7fff));
        int flags = data.u16(0), pivot = flags & 15;
        if (pivot > 8) {
            throw std::runtime_error("Invalid rotation pivot");
        }
        int a = std::int16_t(data.u16(2)), b = std::int16_t(data.u16(4));
        int remaining[] = {a, b, flags & 32 ? -b : b, flags & 64 ? -a : a};
        m[pivot] = flags & 16 ? -4096 : 4096;
        for (int i = 0, j = 0; i < 9; ++i) {
            if (i / 3 != pivot / 3 && i % 3 != pivot % 3) {
                m[i] = remaining[j++];
            }
        }
    } else {
        auto data = anim.at(anim.word(16) + 10 * index);
        int bits = 0;
        for (int i : {4, 0, 1, 2, 3}) {
            int v = std::int16_t(data.u16(i * 2));
            m[i] = v >> 3;
            bits = (bits << 3) | (v & 7);
        }
        m[5] = ((bits & 8191) ^ 4096) - 4096;
        for (int i = 0; i < 3; ++i) {
            int j = (i + 1) % 3, k = (i + 2) % 3;
            m[6 + i] = (m[j] * m[k + 3] - m[k] * m[j + 3]) >> 12;
        }
    }
    return m;
}

struct Pose {
    g3::Geometry geometry;
    void send(unsigned op, Word w) {
        geometry.write(0x04000400 + 4 * op, w);
    }
    explicit Pose(bool enemy = false) {
        send(0x29, 0x1f00c1);
        send(0x30, 0x5ef75ad6);
        send(0x32, 260 | (Word(-310) & 1023) << 10 | (Word(-310) & 1023) << 20);
        send(0x33, 0x7fff);
        // Slightly turned towards the viewer. Authored forward is +Z.
        // gFacingAngleY for the walker, gDefaultFacingAngles for the player.
        int c = enemy ? 2896 : 1567, s = enemy ? 2896 : 3784;
        for (int v : {c, 0, -s, 0, 4096, 0, s, 0, c}) {
            send(0x1a, v);
        }
    }

    // Sample integral keyframes once. All chosen clips have the same
    // parent and matrix-stack numbering as the corresponding model.
    void animate(Resource clip, unsigned frame, std::span<const unsigned> parent) {
        if (frame >= clip.u16(4) || parent.size() != clip.u16(6)) {
            throw std::runtime_error("Invalid pose");
        }
        send(0x13, 0);
        for (unsigned i = 1; i < parent.size(); ++i) {
            send(0x14, parent[i]);
            unsigned pos = clip.u16(20 + i * 2);
            auto take = [&]() {
                auto w = clip.word(pos);
                pos += 4;
                return w;
            };
            auto flags = take();
            auto sample = [&](bool rot, bool scale = false) -> int {
                unsigned desc = take(), offset = take();
                unsigned key = frame >> (desc >> 30);
                if (scale) {
                    key *= 2;
                }
                if (rot) {
                    return clip.u16(offset + 2 * key);
                }
                if (desc & 0x20000000) {
                    return std::int16_t(clip.u16(offset + 2 * key));
                }
                return std::int32_t(clip.word(offset + 4 * key));
            };
            if (!(flags & 7)) {
                for (int j = 0; j < 3; ++j) {
                    send(0x1c, (flags & (8 << j)) ? take() : sample(false));
                }
            }
            if (!(flags & 0xc1)) {
                auto index = flags & 256 ? take() : sample(true);
                for (int v : rotation(clip, index)) {
                    send(0x1a, v);
                }
            }
            if (!(flags & 0x601)) {
                for (int j = 0; j < 3; ++j) {
                    if (flags & (0x800 << j)) {
                        send(0x1b, take());
                        take(); // inverse scale
                    } else {
                        send(0x1b, sample(false, true));
                    }
                }
            }
            send(0x13, i);
        }
    }
};

struct Model {
    Resource mdl, tex;
    unsigned base, palette;
    Model(g3::Vulkan &gpu, Bytes bytes, unsigned index, unsigned bank) {
        Resource file{bytes};
        mdl = file.at(file.word(16)).item(index);
        tex = file.at(file.word(20));
        base = bank * 0x8000;
        palette = bank * 0x2000;
        auto upload = [&](unsigned dst, unsigned src, unsigned size) {
            if (size) {
                gpu.writeTexture(dst, std::as_bytes(tex.range(src, size)));
            }
        };
        upload(base, tex.word(20), tex.u16(12) * 8);
        unsigned packed = tex.u16(28) * 8;
        upload(base, tex.word(36), packed);
        upload(0x20000 + base / 2, tex.word(40), packed / 2);
        gpu.writePalette(palette, std::as_bytes(tex.range(tex.word(56), tex.u16(48) * 8)));
    }

    void shape(Pose &p, unsigned joint, unsigned shape, unsigned texture) const {
        p.send(0x14, joint);
        for (int i = 0; i < 3; i++) {
            p.send(0x1b, mdl.word(28));
        }
        unsigned attr = tex.at(tex.u16(14)).entry(texture).word(0);
        unsigned offset = tex.at(tex.word(52)).entry(texture).u16(0) * 8;
        p.send(0x2a, (attr + base / 8) | 0x30000);
        p.send(0x2b, (palette + offset) / 16);
        auto mesh = mdl.at(mdl.word(12)).item(shape, 0);
        auto commands = mesh.range(mesh.word(8), mesh.word(12));
        std::vector<Word> words(commands.size() / 4);
        std::memcpy(words.data(), commands.data(), words.size() * 4);
        p.geometry.fifo(words);
    }
};

struct Cache {
    std::vector<g3::Vertex> vertices;
    std::vector<g3::Index> indices;

    g3::Actor append(Pose &pose, float scale) {
        auto f = pose.geometry.frame();
        if (vertices.size() + f.vertices.size() > g3::Geometry::maxVertices) {
            throw std::length_error("Actor pose cache full");
        }
        g3::Actor a{unsigned(indices.size()), unsigned(f.indices.size()), {}};
        for (auto index : f.indices) {
            indices.push_back(vertices.size() + index);
        }
        for (auto v : f.vertices) {
            for (int j = 0; j < 3; j++) {
                v.position[j] *= scale;
            }
            vertices.push_back(v);
        }
        return a;
    }
};
} // namespace

Models::Models(const Cartridge &cart, g3::Vulkan &gpu, const Course &course) {
    visible.reserve(course.walkers.size() + 1);
    auto bodyData = unpack(cart.file(0x6dc));
    auto headData = unpack(cart.file(0x6d9));
    auto motion = unpack(cart.file(FILE_PLAYER_PL_LZ_BIN));
    auto running = unpack(cart.file(FILE_PLAYER_PL_MARIO_LZ_BIN));
    Model body(gpu, bodyData, 1, 0), head(gpu, headData, 1, 1);
    Model enemy(gpu, cart.file(FILE_ENEMY_KURIBO_NSBMD), 0, 2);
    Cache cache;
    auto player = [&](Bytes data, unsigned clip, unsigned tick) {
        Pose p;
        constexpr unsigned parent[] = {0, 0, 1, 2, 3, 1, 5, 6, 1, 8, 9, 10, 8, 12, 13, 8};
        p.animate(Resource{data}.at(20).item(clip), tick, parent);
        body.shape(p, 4, 0, 0);
        head.shape(p, 15, 0, 0);
        head.shape(p, 15, 1, 4);
        return cache.append(p, 1.125f);
    };
    idle = player(motion, 35, 0);
    jump = player(motion, 36, 0);
    fall = player(motion, 36, 8);
    for (unsigned i = 0; i < run.size(); ++i) {
        run[i] = player(running, 0, 5 * i);
    }
    auto walking = Resource{cart.file(FILE_ENEMY_KURIBO_NSBCA)}.at(20).item(0);
    for (unsigned i = 0; i < walk.size(); ++i) {
        Pose p(true);
        constexpr unsigned parent[] = {0, 0, 1, 1, 1, 4, 5};
        p.animate(walking, 2 * (i * 15 / walk.size()), parent);
        enemy.shape(p, 1, 0, 0);
        enemy.shape(p, 5, 1, 1);
        walk[i] = cache.append(p, 1.f);
    }
    gpu.loadActors(cache.vertices, cache.indices);
}
std::span<const g3::Actor> Models::draw(const Stage &stage, g3::Camera view) {
    visible.clear();
    auto add = [&](g3::Actor pose, const Body &b, int sign, float depth) {
        float x = float(b.x) / Body::unit - view.x, y = float(b.y) / Body::unit - view.y;
        if (x >= -20 && x <= 276 && y >= -8 && y <= 224) {
            pose.anchor = {x, y, float(sign), depth};
            visible.push_back(pose);
        }
    };
    auto &p = stage.player;
    auto pose = stage.dying() ? idle
                : p.grounded  ? (p.vx ? run[stage.stride / (3 * Body::unit) % run.size()] : idle)
                              : (p.vy < 0 ? jump : fall);
    add(pose, p, stage.facing, 0.25f);
    for (auto &e : stage.enemies) {
        add(walk[stage.ticks / 5 % walk.size()], e, e.vx < 0 ? -1 : 1, 0.75f);
    }
    return visible;
}
} // namespace native
