#include "models.hpp"
#include "final_castle.hpp"
#include "g3/vertex_table.hpp"
#include "stone_textures.hpp"
#include "wave_texture.hpp"
#include "main/file_ids.h"
#include <algorithm>
#include <bit>
#include <bitset>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace native {
namespace fc = finalCastle;
namespace {
using g3::Word;
#include "koopa.inc"

// With one texel per pixel and a two-pixel trough, even the lowest
// crest samples the clamped final texture row from here down.
constexpr int waterBand = 15 + 2, waterDepth = 480;
static_assert(waterWave.scale == 4096 && waterWave.firstHeight + waterWave.secondHeight <= 2 * 4096);

// The cartridge digest is checked before decoding. These readers cover the
// MDL0, TEX0, JNT0 and VIS0 records used by the resident character models.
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

// Render meshes and gameplay contacts use the same compressed JNT0 keys.
using JointVector = std::array<int, 3>;
struct JointKey {
    std::optional<JointVector> translation, scale;
    std::optional<std::array<int, 9>> rotation;
};
JointKey sampleJoint(Resource clip, unsigned frame, unsigned i, unsigned *step = nullptr) {
    unsigned pos = clip.u16(20 + i * 2);
    auto take = [&]() {
        auto w = clip.word(pos);
        pos += 4;
        return w;
    };
    auto flags = take();
    auto sample = [&](bool rot, bool scale = false) -> int {
        unsigned desc = take(), offset = take();
        unsigned shift = desc >> 30;
        if (step) {
            *step = std::min(*step, 1u << shift);
        }
        unsigned key = frame >> shift;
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
    JointKey key;
    if (!(flags & 7)) {
        auto &v = key.translation.emplace();
        for (int j = 0; j < 3; ++j) {
            v[j] = (flags & (8 << j)) ? std::int32_t(take()) : sample(false);
        }
    }
    if (!(flags & 0xc1)) {
        key.rotation = rotation(clip, flags & 256 ? take() : sample(true));
    }
    if (!(flags & 0x601)) {
        auto &v = key.scale.emplace();
        for (int j = 0; j < 3; ++j) {
            if (flags & (0x800 << j)) {
                v[j] = std::int32_t(take());
                take(); // inverse scale
            } else {
                v[j] = sample(false, true);
            }
        }
    }
    return key;
}

// The DS truncates each matrix product to fixed12. Keep the two
// facing directions in separate columns since negation after a shift
// would round the left-facing contact in the opposite direction.
struct ContactTransform {
    JointVector origin{};
    std::array<JointVector, 3> basis{{{2896, 0, 2896}, {0, 4096, 0}, {2896, 0, -2896}}};

    JointVector project(JointVector v) const {
        JointVector out;
        for (unsigned i = 0; i < 3; ++i) {
            auto sum =
                std::int64_t(v[0]) * basis[0][i] + std::int64_t(v[1]) * basis[1][i] + std::int64_t(v[2]) * basis[2][i];
            out[i] = int(sum >> 12);
        }
        return out;
    }
    void apply(const JointKey &key) {
        if (key.translation) {
            auto offset = project(*key.translation);
            for (unsigned i = 0; i < 3; ++i) {
                origin[i] += offset[i];
            }
        }
        if (key.rotation) {
            const auto &r = *key.rotation;
            basis = {project({r[0], r[1], r[2]}), project({r[3], r[4], r[5]}), project({r[6], r[7], r[8]})};
        }
        if (key.scale) {
            for (unsigned i = 0; i < 3; ++i) {
                for (int &v : basis[i]) {
                    v = int((std::int64_t(v) * (*key.scale)[i]) >> 12);
                }
            }
        }
    }
    Course::SandArena::Point point(JointVector local = {0xa000, 0x2000, 0}) const {
        auto d = project(local);
        return {origin[0] + d[0], -(origin[1] + d[1]), origin[2] + d[2]};
    }
};

// In the USA player clips DEAD_POSE has 24 distinct keys. All 18
// animated channels of SWIM_DEAD store one key per four updates.
constexpr unsigned deathPoseKeys = 24, swimDeathStep = 4;

// The simulation and mesh loader share the same A2DE clip selection
// and sample interval. gStartAnimationTable rows 0x1c..0x1f, 0x39..0x3a.
template <class T, class Sample>
void carryClips(CarryMotion::Clips<T> &clips, Bytes motion, Bytes finishing, bool wet, Sample sample) {
    auto bake = [&](auto &out, Bytes bank, unsigned clip, unsigned start = 0) {
        for (unsigned i = 0; i < out.size(); ++i) {
            out[i] = sample(bank, clip, start + 2 * i);
        }
    };
    bake(clips.pickup, motion, 19, CarryMotion::pickupStart);
    bake(clips.wait, motion, 20);
    bake(clips.walk, motion, 21);
    bake(clips.toss, motion, 23);
    if (wet) {
        bake(clips.paddle, finishing, 65);
        bake(clips.swimToss, finishing, 64);
    }
}

constexpr int playerCos = 1567, playerSin = 3784;

struct Pose {
    g3::Geometry geometry;
    void send(unsigned op, Word w) {
        geometry.write(0x04000400 + 4 * op, w);
    }
    enum class View { Player, Walker, Flag, Front, Coin };
    explicit Pose(View view = View::Player)
        : geometry(view == View::Coin ? g3::Geometry::Output::ModelNormals : g3::Geometry::Output::Projected) {
        if (view == View::Coin) {
            // Both coin shapes use the untransformed root joint.
            send(0x13, 0);
            return;
        }
        send(0x29, 0x1f00c1);
        send(0x30, 0x5ef75ad6);
        send(0x32, 260 | (Word(-310) & 1023) << 10 | (Word(-310) & 1023) << 20);
        send(0x33, 0x7fff);
        // Slightly turned towards the viewer. Authored forward is +Z.
        // gFacingAngleY for the walker, gDefaultFacingAngles for the player.
        int c = view == View::Walker ? 2896 : view == View::Flag ? 0 : playerCos;
        int s = view == View::Walker ? 2896 : view == View::Flag ? -4096 : playerSin;
        if (view == View::Front) {
            // AdvanceFacingAngleToZero turns the player toward the camera.
            c = 4096;
            s = 0;
        }
        for (int v : {c, 0, -s, 0, 4096, 0, s, 0, c}) {
            send(0x1a, v);
        }
    }

    // NNS_G3D_SBC_ENVMAP uses the joint direction matrix without
    // translation or scale. Bake the reflected UVs alongside the pose.
    void environmentMap(int size) {
        const auto &dir = geometry.directionMatrix();
        int radius = size * 8; // half the width in 12.4 texel coordinates
        send(0x22, radius | (radius << 16));
        send(0x10, 3);
        for (unsigned i = 0; i < 3; ++i) {
            send(0x17, int(dir[i][0] * radius * 4096));
            send(0x17, int(dir[i][1] * -radius * 4096));
            send(0x17, 0);
        }
        for (unsigned i = 0; i < 3; ++i) {
            send(0x17, 0);
        }
        send(0x10, 2);
    }

    // Sample integral keyframes once. All chosen clips have the same
    // parent and matrix-stack numbering as the corresponding model.
    struct JointRoll {
        unsigned index;
        int angle;
        bool pitch = false;
    };
    void animate(Resource clip, unsigned frame, std::span<const unsigned> parent, bool animateRoot = false,
                 unsigned *step = nullptr, std::optional<JointRoll> roll = {}, std::optional<unsigned> warpPose = {}) {
        if (frame >= clip.u16(4) || parent.size() != clip.u16(6)) {
            throw std::runtime_error("Invalid pose");
        }
        send(0x13, 0);
        for (unsigned i = animateRoot ? 0 : 1; i < parent.size(); ++i) {
            send(0x14, parent[i]);
            auto key = sampleJoint(clip, frame, i, step);
            if (warpPose && i == 2) {
                key.translation = {{WorldCannon::extension(*warpPose) * Body::unit, 0, 0}};
                roll = JointRoll{2, WorldCannon::pitch(*warpPose), true};
            } else if (warpPose && i == 4) {
                roll = JointRoll{4, WorldCannon::tilt(*warpPose)};
            }
            if (roll && i == roll->index) {
                auto [cosine, sine] = fixedTurn(roll->angle);
                if (roll->pitch) {
                    key.rotation = {{4096, 0, 0, 0, cosine, sine, 0, -sine, cosine}};
                } else {
                    key.rotation = {{cosine, sine, 0, -sine, cosine, 0, 0, 0, 4096}};
                }
            }
            if (key.translation) {
                for (int v : *key.translation) {
                    send(0x1c, v);
                }
            }
            if (key.rotation) {
                for (int v : *key.rotation) {
                    send(0x1a, v);
                }
            }
            if (key.scale) {
                for (int v : *key.scale) {
                    send(0x1b, v);
                }
            }
            send(0x13, i);
        }
    }
};

// Each channel samples frame >> shift. Its interval is a power of two,
// so the shortest interval divides every other one. Shapes and materials
// must stay fixed throughout this clip.
template <class Bake>
void bakeClip(std::span<g3::Actor> out, Resource clip, Pose::View view, std::span<const unsigned> parents,
              bool animateRoot, Bake bake) {
    if (out.size() > clip.u16(4)) {
        throw std::runtime_error("Short actor clip");
    }
    unsigned step = 8;
    for (unsigned i = 0; i < out.size(); i += step) {
        Pose pose(view);
        pose.animate(clip, i, parents, animateRoot, i == 0 ? &step : nullptr);
        std::fill_n(out.begin() + i, std::min<size_t>(step, out.size() - i), bake(pose));
    }
}

constexpr unsigned wormParents[]{0, 0, 1, 2, 3, 4, 4, 6, 6, 6, 3, 2, 1};
constexpr unsigned plantParents[]{0, 0, 0, 0, 3, 4, 5, 5};

struct Material {
    Word texture = 0, palette = 0;
};

using StoneMaterials = std::array<Material, StoneTextures::count>;

StoneMaterials loadStones(g3::ActorUpload &gpu, unsigned edges, const auto &file) {
    static_assert(WaveTexture::base + sizeof(WaveTexture) <= StoneTextures::base);
    StoneTextures pages;
    auto load = [&](Bytes file, unsigned first, unsigned count) {
        auto data = unpack(file.subspan(4));
        Resource root{data};
        auto tex = root.at(root.word(16));
        auto images = tex.at(tex.u16(14)), palettes = tex.at(tex.word(52));
        Resource colors{tex.range(tex.word(56), tex.u16(48) * 8)};
        for (unsigned i = 0; i < count; ++i) {
            unsigned attr = images.entry(i).word(0);
            unsigned offset = (attr & 65535) * 8;
            bool packed = first + i < StoneTextures::faces;
            if (((attr >> 20) & 63) != 9 || ((attr >> 26) & 7) != (packed ? 5u : 3u) ||
                (!packed && !(attr & (1u << 29)))) {
                throw std::runtime_error("Expected 16x16 wall or spike texture");
            }
            auto palette = colors.at(palettes.entry(i).u16(0) * 8).bytes;
            auto &tile = pages.tiles[first + i];
            if (packed) {
                unsigned size = tex.u16(28) * 8;
                Resource blocks{tex.range(tex.word(36), size)}, selectors{tex.range(tex.word(40), size / 2)};
                tile = StoneTextures::compressed(blocks.range(offset, 64), selectors.range(offset / 2, 32), palette);
            } else {
                Resource indices{tex.range(tex.word(20), tex.u16(12) * 8)};
                tile = StoneTextures::indexed(indices.range(offset, 128), palette);
            }
        }
    };
    load(file(0x618), 0, StoneTextures::faces);
    StoneMaterials materials{};
    for (unsigned i = 0; i < StoneTextures::faces; ++i) {
        materials[i] = {StoneTextures::address(i), StoneTextures::material};
    }
    // Keep the mesh's bottom/top/left/right slots stable. Only the
    // backing tiles are packed, so unused strips need no file or upload.
    using S = Course::Stone;
    constexpr unsigned directions[] = {S::Bottom, S::Top, S::Left, S::Right};
    constexpr unsigned files[] = {0x557, 0x558, 0x555, 0x556};
    static_assert(std::size(directions) == std::size(files) &&
                  StoneTextures::faces + std::size(files) == StoneTextures::count);
    unsigned used = StoneTextures::faces;
    for (unsigned i = 0; i < std::size(files); ++i) {
        if (edges & directions[i]) {
            load(file(files[i]), used, 1);
            materials[StoneTextures::faces + i] = {StoneTextures::address(used), StoneTextures::material};
            ++used;
        }
    }
    gpu.writeTexture(StoneTextures::base, std::as_bytes(std::span(pages.tiles).first(used)));
    return materials;
}

struct TextureBank {
    Resource tex;
    unsigned base, packedBase, palette;
    TextureBank(g3::ActorUpload &gpu, Resource tex, unsigned textureOffset, unsigned paletteOffset,
                unsigned packedOffset = 0)
        : tex(tex), base(textureOffset), palette(paletteOffset) {
        auto upload = [&](unsigned dst, unsigned src, unsigned size) {
            if (size) {
                gpu.writeTexture(dst, std::as_bytes(tex.range(src, size)));
            }
        };
        upload(base, tex.word(20), tex.u16(12) * 8);
        unsigned packed = tex.u16(28) * 8;
        // TEX0 stores separate offsets for standard and 4x4 textures.
        packedBase = packedOffset ? packedOffset : base + tex.u16(12) * 8;
        upload(packedBase, tex.word(36), packed);
        // Compressed textures in slots 0 and 2 use the first and
        // second halves of slot 1 for their 4x4 palette selectors.
        upload(0x20000 + ((packedBase & 0x40000) >> 2) + ((packedBase & 0x1ffff) >> 1), tex.word(40), packed / 2);
        gpu.writePalette(palette, std::as_bytes(tex.range(tex.word(56), tex.u16(48) * 8)));
    }

    // WCannon's NSBTP selects one destination for the entire course.
    // Keep only that sign and its selectors in the resident texture bank.
    TextureBank(g3::ActorUpload &gpu, Resource tex, unsigned world)
        : tex(tex), base(0x63000), packedBase(0x42d00), palette(0x55c0) {
        if (world < 5 || world > 8 || tex.u16(12) * 8 != 0x2000 || tex.u16(28) * 8 != 0x2300 ||
            tex.u16(48) * 8 != 0x1510) {
            throw std::runtime_error("Unexpected world cannon textures");
        }
        gpu.writeTexture(base, std::as_bytes(tex.range(tex.word(20), 0x2000)));
        auto packed = [&](unsigned dst, unsigned src, unsigned length) {
            gpu.writeTexture(packedBase + dst, std::as_bytes(tex.range(tex.word(36) + src, length)));
            gpu.writeTexture(0x30000 + ((packedBase - 0x40000) + dst) / 2,
                             std::as_bytes(tex.range(tex.word(40) + src / 2, length / 2)));
        };
        packed(0, 0, 0x300);
        packed(0x300, 0x300 + (world - 5) * 0x800, 0x800);
        auto entries = tex.at(tex.word(52));
        unsigned begin = entries.entry(world - 1).u16(0) * 8;
        unsigned end = world == 8 ? 0x1510 : entries.entry(world).u16(0) * 8;
        if (begin >= end || end > 0x1510 || end - begin > 0x600) {
            throw std::runtime_error("Unexpected world cannon palette");
        }
        gpu.writePalette(palette, std::as_bytes(tex.range(tex.word(56), 0xe0)));
        gpu.writePalette(palette + 0xe0, std::as_bytes(tex.range(tex.word(56) + begin, end - begin)));
    }

    Material material(unsigned texture, Word wrap = 0x30000, unsigned paletteIndex = ~0u) const {
        unsigned attr = tex.at(tex.u16(14)).entry(texture).word(0);
        unsigned offset = tex.at(tex.word(52)).entry(paletteIndex == ~0u ? texture : paletteIndex).u16(0) * 8;
        unsigned start = ((attr >> 26) & 7) == 5 ? packedBase : base;
        return {(attr + start / 8) | wrap, (palette + offset) / 16};
    }
};

struct Model {
    const Resource mdl;
    TextureBank textures;
    std::vector<std::optional<g3::Geometry::IndexedShape>> shapes;

    static TextureBank upload(g3::ActorUpload &gpu, Bytes bytes, unsigned textureOffset, unsigned paletteOffset) {
        Resource data{bytes};
        return TextureBank(gpu, data.at(data.word(20)), textureOffset, paletteOffset);
    }

    Model(Bytes bytes, unsigned index, TextureBank bank)
        : mdl(Resource{bytes}.at(Resource{bytes}.word(16)).item(index)), textures(bank),
          shapes(mdl.at(mdl.word(12)).range(1, 1)[0]) {}

    Model(g3::ActorUpload &gpu, Bytes bytes, unsigned index, unsigned textureOffset, unsigned paletteOffset)
        : Model(bytes, index, upload(gpu, bytes, textureOffset, paletteOffset)) {}

    void bind(Pose &p, unsigned joint, unsigned texture, Word wrap, unsigned paletteIndex = ~0u) const {
        p.send(0x14, joint);
        for (int i = 0; i < 3; i++) {
            p.send(0x1b, mdl.word(28));
        }
        auto m = textures.material(texture, wrap, paletteIndex);
        p.send(0x2a, m.texture);
        p.send(0x2b, m.palette);
    }

    std::vector<Word> commands(unsigned shape) const {
        auto mesh = mdl.at(mdl.word(12)).item(shape, 0);
        auto bytes = mesh.range(mesh.word(8), mesh.word(12));
        std::vector<Word> words(bytes.size() / sizeof(Word));
        if (!words.empty()) {
            std::memcpy(words.data(), bytes.data(), words.size() * sizeof(Word));
        }
        return words;
    }

    void shape(Pose &p, unsigned joint, unsigned shape, unsigned texture, Word wrap = 0x30000,
               unsigned paletteIndex = ~0u) {
        bind(p, joint, texture, wrap, paletteIndex);
        auto &entry = shapes.at(shape);
        if (!entry) {
            entry.emplace(commands(shape));
        }
        entry->draw(p.geometry);
    }
};

struct Cache {
    std::vector<g3::Vertex> vertices;
    std::vector<g3::Index> indices;
    std::vector<g3::ActorPose> poses;
    // Poses can only share a range when their index counts agree.
    // Keep the original insertion order within each bucket. Counts
    // are usually multiples of six, so use a prime number of buckets.
    std::array<std::vector<unsigned>, 61> byCount;

    // At load time each pose appends local indices and its own vertices.
    // Fold identical topology onto an existing range. Only reuse the
    // entire pose when every vertex attribute is bit-for-bit identical.
    g3::Actor finish(g3::Actor a, unsigned base) {
        a.count = unsigned(indices.size()) - a.first;
        auto local = std::span(indices).subspan(a.first);
        unsigned first = a.first;
        auto &candidates = byCount[a.count % byCount.size()];
        for (unsigned i : candidates) {
            auto m = poses[i];
            if (m.count != a.count) {
                continue;
            }
            if (first == a.first && std::equal(local.begin(), local.end(), indices.begin() + m.first)) {
                first = m.first;
            }
            if (first != m.first) {
                continue;
            }
            auto end = i + 1 < poses.size() ? poses[i + 1].baseVertex : base;
            auto data = std::span(vertices).subspan(base);
            if (end - m.baseVertex == data.size() &&
                !std::memcmp(vertices.data() + m.baseVertex, data.data(), data.size_bytes())) {
                indices.resize(a.first);
                vertices.resize(base);
                a.first = first;
                a.pose = i;
                return a;
            }
        }
        if (first != a.first) {
            indices.resize(a.first);
            a.first = first;
        }
        a.pose = unsigned(poses.size());
        poses.push_back({a.first, a.count, base});
        candidates.push_back(a.pose);
        return a;
    }

    g3::VertexTable table;
    std::vector<g3::Index> remap;
    static constexpr unsigned flagBase = 0x1e000;

    // OBJ characters use 8x8 tiles. Convert each source region to a
    // row-major indexed texture once. Palette index zero is transparent.
    // The seesaw occupies [0x17000, 0x17400). Use the gap before the
    // old sprite start for the checkpoint route's two 32x32 glints.
    unsigned spriteBase = 0x17800;
    static constexpr unsigned paletteBase = 0x8000;
    static constexpr unsigned paletteStride = 4 * 256 * sizeof(Word);
    static constexpr unsigned switchPalette = 0x12000, sewerPalette = 0x15800;
    // Match the LCD's RGB555 -> RGB666 -> RGBA8 expansion in terrain.comp.
    static Word spriteColor(unsigned c) {
        auto channel = [](unsigned v) { return ((v & 31) << 3) | ((v & 31) >> 3); };
        return 0xff000000u | channel(c) | (channel(c >> 5) << 8) | (channel(c >> 10) << 16);
    }
    static void spritePalettes(g3::ActorUpload &gpu, const Course &course, Bytes enemyPalette) {
        std::array<Word, 4 * 256> colors{};
        Resource enemies{enemyPalette};
        for (unsigned i = 0; i < colors.size(); ++i) {
            if ((i & 255) == 0) {
                continue;
            }
            unsigned c = i < 512 ? course.terrain.palette[8192 + i] : enemies.u16((i - 512) * 2);
            colors[i] = spriteColor(c);
        }
        gpu.writePalette(paletteBase + course.paletteIndex * paletteStride, std::as_bytes(std::span(colors)));
    }

    // OBJ palette 4 is the third palette in the enemy bank. The two
    // switch banks are independent of the four ordinary room palettes.
    static void switchColors(g3::ActorUpload &gpu, Bytes enemyPalette, unsigned address = switchPalette) {
        std::array<Word, 256> colors{};
        Resource enemies{enemyPalette};
        for (unsigned i = 1; i < colors.size(); ++i) {
            colors[i] = spriteColor(enemies.u16(0x400 + i * 2));
        }
        gpu.writePalette(address, std::as_bytes(std::span(colors)));
    }
    // OBJ index zero is transparent in every palette. Bound the nonzero
    // texels once, before generating mirrored or rising variants.
    struct Sprite {
        Word texture;
        unsigned x, y, right, bottom;
        static Sprite bounds(Word texture, Bytes texels, unsigned width) {
            Sprite s{texture, width, unsigned(texels.size() / width), 0, 0};
            for (unsigned i = 0; i < texels.size(); ++i) {
                if (texels[i]) {
                    auto x = i % width, y = i / width;
                    s.x = std::min(s.x, x);
                    s.y = std::min(s.y, y);
                    s.right = std::max(s.right, x + 1);
                    s.bottom = std::max(s.bottom, y + 1);
                }
            }
            return s;
        }
    };
    Sprite sprite(g3::ActorUpload &gpu, Bytes source, unsigned offset, unsigned height = 16, unsigned width = 16,
                  bool padded = false) {
        std::array<std::uint8_t, 32 * 32> pixels;
        if (padded ? (width != height || (width != 8 && width != 16))
                   : ((width != 16 && width != 32) || (height != 16 && height != 32))) {
            throw std::invalid_argument("Unsupported OBJ size");
        }
        // Padded sprites use the centre half of a square OBJ. The 8x8
        // bubble crosses four source characters at a four-pixel inset.
        unsigned stride = padded ? width * 2 : width;
        unsigned inset = padded ? width / 2 : 0;
        auto texels = std::span(pixels).first(height * width);
        auto tiles = Resource{source}.range(offset, padded ? stride * stride : texels.size());
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                unsigned u = x + inset, v = y + inset;
                unsigned tile = (v / 8) * (stride / 8) + u / 8;
                texels[y * width + x] = tiles[tile * 64 + v % 8 * 8 + u % 8];
            }
        }
        if (spriteBase + texels.size() > flagBase) {
            throw std::length_error("Sprite texture bank full");
        }
        gpu.writeTexture(spriteBase, std::as_bytes(texels));
        auto attr = (spriteBase / 8) | ((width / 16) << 20) | ((height / 16) << 23) | (4u << 26) | (1u << 29);
        spriteBase += texels.size();
        return Sprite::bounds(attr, texels, width);
    }

    g3::Actor quad(Sprite s, unsigned palette, unsigned rows = 16, int left = -8, bool flip = false, int bottom = 0) {
        unsigned width = 8u << ((s.texture >> 20) & 7);
        int height = int(8u << ((s.texture >> 23) & 7)) - bottom;
        auto draw = spriteRect(s.texture, palette, width, rows, left, height, flip, 0, 0);
        if (s.y < rows && s.right) {
            // A rising item exposes the top rows first. OBJ flips act
            // on UVs in the mesh, independently of the instance mirror.
            auto &inset = poses[draw.pose].transparent;
            inset = {std::uint8_t(s.x), std::uint8_t(width - s.right), std::uint8_t(rows - std::min(rows, s.bottom)),
                     std::uint8_t(s.y)};
            if (flip) {
                std::swap(inset.left, inset.right);
            }
        }
        return draw;
    }

    g3::Actor spriteRect(Word texture, unsigned palette, float width, float rows, float left, float top, bool flip,
                         float x, float y) {
        // The actor pipeline reserves bit 15 for the expanded OBJ palettes.
        return texturedRect({texture, 0x8000u | (paletteBase / 16 + palette * 64)}, width, rows, left, top, flip, x, y);
    }
    g3::Actor texturedRect(Material m, float width, float rows, float left, float top, bool flip = false, float x = 0,
                           float y = 0) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        for (auto offset : {0, 1, 2, 2, 1, 3}) {
            indices.push_back(vertices.size() - base + offset);
        }
        for (float v : {0.f, rows}) {
            for (float u : {0.f, width}) {
                vertices.push_back(
                    {{u + left, top - v, 0, 1}, x + (flip ? width - u : u), y + v, 0xffffffffu, m.texture, m.palette});
            }
        }
        return finish(a, base);
    }

    // Flatten the wing, body and feet once. A pose is a single indexed
    // quad, with the same palette and horizontal mirror as a ground walker.
    unsigned wingBase = 0x60000;
    g3::Actor wingPose(g3::ActorUpload &gpu, Bytes source, const WingPiece (&pieces)[3], int origin = 16,
                       unsigned width = 32) {
        std::array<std::uint8_t, 64 * 32> pixels{};
        for (auto &part : pieces) {
            if (!part.width) {
                continue;
            }
            auto tiles = Resource{source}.range(part.offset, part.width * part.height);
            for (unsigned y = 0; y < part.height; ++y) {
                for (unsigned x = 0; x < part.width; ++x) {
                    unsigned tile = (y / 8) * (part.width / 8) + x / 8;
                    auto color = tiles[tile * 64 + y % 8 * 8 + x % 8];
                    if (color) {
                        int col = origin + part.x + int(part.flip ? part.width - 1 - x : x);
                        int row = 31 + part.y + int(y);
                        if (unsigned(col) >= width || unsigned(row) >= 32) {
                            throw std::runtime_error("Winged sprite pixel outside pose");
                        }
                        pixels[row * width + col] = color;
                    }
                }
            }
        }
        gpu.writeTexture(wingBase, std::as_bytes(std::span(pixels).first(width * 32)));
        auto texture = (wingBase / 8) | ((width == 32 ? 2u : 3u) << 20) | (2u << 23) | (4u << 26) | (1u << 29);
        wingBase += width * 32;
        return quad(Sprite::bounds(texture, std::span(pixels).first(width * 32), width), 2, 32, -origin, false, 1);
    }

    // Reuse the same material and geometry for all instances of a
    // given cap width. The shader bends the ribbon from the base up.
    static Material platformTexture(Bytes bytes, g3::ActorUpload &gpu, unsigned kind) {
        Resource root{bytes};
        auto tex = root.at(root.word(16));
        // The pink spring cap occupies two 2 KiB pages.
        unsigned dst = kind == 4 ? 0x42800 : 0x40000 + kind * 0x800, pal = 0x7000 + kind * 64;
        gpu.writeTexture(dst, std::as_bytes(tex.range(tex.word(20), tex.u16(12) * 8)));
        gpu.writePalette(pal, std::as_bytes(tex.range(tex.word(56), tex.u16(48) * 8)));
        auto attr = tex.at(tex.u16(14)).entry(0).word(0);
        // AngledCapDrawer mirrors the final cap section. CurveBand
        // clamps the stem so its shadow appears only under the cap.
        return {attr | dst / 8 | (kind >= 2 ? 0u : 0x50000u), pal / 16};
    }

    void rectangle(unsigned base, Material m, int l, int t, int r, int b, int v = 0, int u = 0) {
        for (auto offset : {0, 1, 2, 2, 1, 3}) {
            indices.push_back(g3::Index(vertices.size() - base + offset));
        }
        for (int x : {l, r}) {
            for (int y : {t, b}) {
                vertices.push_back({{float(x), float(-y), 0, 1},
                                    float(x - l + u),
                                    float(y - t + v),
                                    0xffffffffu,
                                    m.texture,
                                    m.palette});
            }
        }
    }

    g3::Actor pipe(const TextureBank &bank, int height = 48) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        // IDokan shares a single palette. Repeat each half of the
        // shaft below its rim without generating one mesh per segment.
        for (int side : {0, 1}) {
            int l = side * 16 - 16;
            rectangle(base, bank.material(19 + 2 * side, 0, 0), l, 0, l + 16, 16);
            rectangle(base, bank.material(18 + 2 * side, 0x20000, 0), l, 16, l + 16, height);
        }
        return finish(a, base);
    }

    // Bake each reachable bend once. Four eight-pixel segments share
    // their edge positions so no cracks open between them. Reflect the
    // finished actor about its base for left-facing launchers.
    g3::Actor bentPipe(const TextureBank &bank, int bend) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        // DrawSegmentChain adds a 16-pixel rim beyond the 48 pixels
        // of shaft. The last shaft section and rim share a direction.
        float x = 0, y = -64, nx = 1, ny = 0;
        for (int i = 0; i < 6; ++i) {
            auto [dx, dy] = fixedTurn(0x4000 - bend * 64 * std::min(i, 4));
            int length = i < 4 ? 8 : 16;
            float nextX = x + float(length * dx) / Body::unit;
            float nextY = y + float(length * dy) / Body::unit;
            // Both faces meet on the angle bisector.
            auto normal = fixedTurn(bend * 32 * std::min(2 * i + 1, 8));
            float nextNX = float(normal[0]) / Body::unit, nextNY = -float(normal[1]) / Body::unit;
            for (int side : {0, 1}) {
                int l = side * 16 - 16;
                auto tex = bank.material(18 + (i == 5) + 2 * side, 0, 0);
                rectangle(base, tex, l, 0, l + 16, length, i >= 4 ? 0 : 8 - (i & 1) * 8);
                for (unsigned k = 0; k < 4; ++k) {
                    auto &p = vertices[vertices.size() - 4 + k].position;
                    float u = p[0];
                    p[0] = k & 1 ? x + u * nx : nextX + u * nextNX;
                    p[1] = k & 1 ? y + u * ny : nextY + u * nextNY;
                }
            }
            x = nextX;
            y = nextY;
            nx = nextNX;
            ny = nextNY;
        }
        return finish(a, base);
    }

    static Resource waveFrames(Bytes data, bool water) {
        static_assert(StoneTextures::base + sizeof(StoneTextures) <= WaveTexture::waterBase);
        static_assert(lavaWave.scale == 0xc00 && waterWave.scale == 0x1000);
        Resource root{data};
        auto tex = root.at(root.word(16));
        auto entries = tex.at(tex.u16(14));
        for (unsigned frame = 0; frame < WaveTexture::frames; ++frame) {
            unsigned attr = entries.entry(frame).word(0);
            if (((attr >> 26) & 7) != (water ? 6 : 1) || ((attr >> 20) & 7) != 1 || ((attr >> 23) & 7) != 1 ||
                (attr & 65535) * 8 != frame * WaveTexture::texels) {
                throw std::runtime_error("Expected consecutive 16x16 surface frames");
            }
        }
        if (tex.u16(48) * 8 != (water ? 16 : 64)) {
            throw std::runtime_error("Unexpected wave palette");
        }
        return tex;
    }

    static std::optional<Word> uploadWave(g3::ActorUpload &gpu, Resource tex, unsigned alpha, unsigned address) {
        WaveTexture surface(tex.range(tex.word(20), tex.u16(12) * 8), tex.range(tex.word(56), tex.u16(48) * 8), alpha);
        gpu.writeTexture(address, std::as_bytes(std::span(surface.pixels)));
        return surface.flatBottom() ? std::optional{surface.pixels.back()} : std::nullopt;
    }

    void tint(unsigned base, Word color, int width, int top, int bottom) {
        auto first = vertices.size();
        rectangle(base, {}, 0, top, width, bottom);
        for (auto &v : std::span(vertices).subspan(first)) {
            v.rgba = color;
        }
    }

    g3::Actor submerged(Word color) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {0, 0, 1, 0.08f}};
        a.effect = g3::Actor::Effect::Water;
        tint(base, color, 256, 0, 192);
        return finish(a, base);
    }

    // One immutable strip spans the viewport plus a 16px alignment
    // margin. Each pair of vertices carries its two angular offsets.
    using Tints = std::array<std::optional<Word>, 2>;
    g3::Actor wave(const WaveParameters &params, Tints colors = {}, unsigned waterBase = WaveTexture::waterBase) {
        bool water = params.scale == 0x1000;
        int band = !water ? 32 : colors[0] || colors[1] ? waterBand : waterDepth;
        Material m{(water ? waterBase : WaveTexture::base) / 8, WaveTexture::material};
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.effect = water ? g3::Actor::Effect::Water : g3::Actor::Effect::Lava;
        if (colors[0]) {
            tint(base, *colors[0], 272, waterBand, waterDepth);
        }
        int strip = int(vertices.size() - base);
        for (int i = 0; i <= 136; ++i) {
            if (i) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(strip + i * 2 + offset));
                }
            }
            for (float y : {4.f, -float(band)}) {
                vertices.push_back(
                    {{float(i * 2), y, float((i * params.firstStep) & 65535), float((i * params.secondStep) & 65535)},
                     params.firstHeight / 4096.f,
                     params.secondHeight / 4096.f,
                     0xffffffffu,
                     m.texture,
                     m.palette});
            }
        }
        if (colors[1]) {
            tint(base, *colors[1], 272, waterBand, waterDepth);
        }
        return finish(a, base);
    }

    using Surfaces = std::array<g3::Actor, Course::Water::banks>;
    Surfaces water(g3::ActorUpload &gpu, Bytes bytes,
                   const std::array<const Course::Water *, Course::Water::banks> &pools, Surfaces &submergedViews) {
        constexpr unsigned shifts[] = {0, WaveTexture::coastShift, WaveTexture::towerShift};
        // All opacities come from the same eight frames. Decode and
        // validate them once, then bake the alpha for each resident bank.
        auto data = unpack(bytes.subspan(4));
        auto frames = waveFrames(data, true);
        Surfaces ranges{};
        // The opaque bank lives below waterBase and has its own bottom
        // tint. Keep the shared two-tint strip for the translucent banks.
        constexpr unsigned opaque = Course::Water::opaque;
        static_assert(opaque == std::size(shifts));
        if (pools[opaque]) {
            auto color = uploadWave(gpu, frames, pools[opaque]->alpha, WaveTexture::tideBase);
            if (color) {
                submergedViews[opaque] = submerged(*color);
            }
            ranges[opaque] = wave(waterWave, Tints{color, {}}, WaveTexture::tideBase);
            if (std::none_of(pools.begin(), pools.begin() + opaque, [](auto p) { return p; })) {
                return ranges;
            }
        }
        Tints colors{};
        std::array<g3::Actor, 2> tints{};
        bool flat = true;
        std::array<unsigned, Course::Water::banks> tintIndex{};
        for (unsigned i = 0; i < opaque; ++i) {
            if (!pools[i]) {
                continue;
            }
            auto color = uploadWave(gpu, frames, pools[i]->alpha, WaveTexture::waterBase + 8 * shifts[i]);
            if (!color) {
                flat = false;
                continue;
            }
            // Five-bit modulation maps the tower and sewer bottom rows
            // to one color even though their animated crests differ.
            unsigned slot = colors[0] && colors[0] != color;
            if (colors[slot] && colors[slot] != color) {
                flat = false;
                continue;
            }
            if (!colors[slot]) {
                colors[slot] = color;
                tints[slot] = submerged(*color);
            }
            tintIndex[i] = slot;
            submergedViews[i] = tints[slot];
        }
        // [tint A][animated strip][tint B]. Each draw uses only its
        // six tint indices. A non-flat bank needs the full-height strip.
        auto pose = wave(waterWave, flat ? colors : Tints{});
        for (unsigned i = 0; i < opaque; ++i) {
            ranges[i] = pose;
            ranges[i].paletteShift = shifts[i];
            if (flat && colors[1]) {
                ranges[i].first += 6 * tintIndex[i];
                ranges[i].count -= 6;
            }
        }
        return ranges;
    }

    // SunaSurface draws two strips with shared endpoints. Store the
    // normalized rise in position.w for the same vertex displacement
    // as a spring. Only the height, in pixels, changes at runtime.
    std::array<g3::Actor, 4> dune(g3::ActorUpload &gpu, Bytes data, unsigned variants) {
        Resource root{data};
        TextureBank bank(gpu, root.at(root.word(16)), 0x78000, 0x15c00);

        // Both meshes share resident textures. A dormant dune needs
        // only two quads, with no per-vertex displacement.
        auto bake = [&](bool deform, bool trough) {
            auto profile = Stage::Dune::profile(trough);
            float bottom = Stage::Dune::bottom(trough) / float(Body::unit);
            unsigned base = vertices.size();
            g3::Actor draw{unsigned(indices.size()), 0, {}};
            draw.spring = deform;
            for (bool crest : {true, false}) {
                auto m = bank.material(crest ? 1 : 0, crest ? 0x10000 : 0x30000, 0);
                for (int i = -1; i <= int(profile.size()); i += deform ? 1 : int(profile.size()) + 1) {
                    auto at = profile[std::clamp(i, 0, int(profile.size()) - 1)];
                    float x = at.x / float(Body::unit) + (i < 0 ? -2 : i == int(profile.size()) ? 2 : 0);
                    float weight = at.rise / float(96 * Body::unit);
                    if (i >= 0) {
                        for (int index : {-2, -1, 0, 0, -1, 1}) {
                            indices.push_back(g3::Index(int(vertices.size() - base) + index));
                        }
                    }
                    float top = crest ? 0.f : -16.f;
                    vertices.push_back({{x, top, 0, weight}, x, 0, 0xffffffffu, m.texture, m.palette});
                    vertices.push_back({{x, crest ? -16.f : -bottom, 0, crest ? weight : 0.f},
                                        x,
                                        crest ? 16.f : bottom - 16.f,
                                        0xffffffffu,
                                        m.texture,
                                        m.palette});
                }
            }
            return finish(draw, base);
        };
        std::array<g3::Actor, 4> result{};
        for (unsigned i = 0; i < 2; ++i) {
            if (variants & (1u << i)) {
                result[2 * i] = bake(false, i);
                result[2 * i + 1] = bake(true, i);
            }
        }
        return result;
    }

    // WaveSurface::DrawObject emits a single quad strip. Bake the
    // mirrored edge weights and sample selectors into its top row.
    g3::Actor waveFloor() {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.translucent = a.curved = true;
        a.effect = g3::Actor::Effect::Rope;
        for (int i = 0; i <= 32; ++i) {
            if (i) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(2 * i + offset));
                }
            }
            float x = float(i * 8);
            float weight = float(std::clamp(std::min(i, 32 - i) - 1, 0, 4));
            int sample = (i + 7) & 7;
            vertices.push_back({{x, 48, 0, float(sample & 3)}, 48 - 4 * weight, (sample < 4 ? weight : -weight) / 1024,
                                WaveTexture::rgba5(0x3ff, 16), 0, 1});
            vertices.push_back({{x, 0, 0, 0}, 0, 0, WaveTexture::rgba5(0x210, 16), 0, 1});
        }
        return finish(a, base);
    }

    // DrawVertexStrip uses duplicate control points at every boundary.
    // Bake the two half curves once. The vertex shader needs only the
    // two depths meeting here, including the fixed zero at either wall.
    g3::Actor dipStrip(unsigned depth, int first, int last, bool flat = false) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.translucent = true;
        if (!flat) {
            a.curved = true;
            a.effect = g3::Actor::Effect::Rope;
        }
        for (int i = first; i <= last; ++i) {
            if (i != first) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(2 * (i - first) + offset));
                }
            }
            float t = (i < 0 ? 4 + i : i) * 0.25f, u = 1 - t;
            float x = flat ? float(i) : i * std::abs(i) * 0.5f;
            vertices.push_back({{x, 0, 0, 0.5f * t * t}, 0.5f * u * u, 0.5f + u * t,
                                WaveTexture::rgba5(0x3ff, 16), 0, 0});
            vertices.push_back({{x, -float(depth), 0, 1}, 0, 0, WaveTexture::rgba5(0x210, 16), 0, 0});
        }
        return finish(a, base);
    }

    g3::Actor surfaceStrip(Material material, unsigned length, bool bend = false, bool cloud = false) {
        unsigned base = vertices.size();
        g3::Actor actor{unsigned(indices.size()), 0, {}};
        unsigned steps = bend ? 4 : 1;
        for (unsigned i = 0; i <= steps; ++i) {
            if (i) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(2 * i + offset));
                }
            }
            float x = float(i * length) / steps;
            // The surface shader samples eight local units. A cloud
            // spans sixteen pixels, with matching texture coordinates.
            for (float v : {0.f, cloud ? 32.f : 35.f}) {
                vertices.push_back(
                    {{x, 16 - v, 0, 1}, cloud ? 2 * x : x, v, 0xffffffffu, material.texture, material.palette});
            }
        }
        return finish(actor, base);
    }

    // The curve shader expands a single resident strip. Each visible
    // span needs only its two endpoint offsets and texture interval.
    g3::Actor swing(Material m, bool foliage = false, float vOffset = 0) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.effect = g3::Actor::Effect::Rope;
        a.rotateZ = true;
        for (int i = 0; i <= 8; ++i) {
            if (i) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(i * 2 + offset));
                }
            }
            for (float v : {0.f, 8.f}) {
                float y = (4 - v) * (foliage ? 4 : 1);
                vertices.push_back(
                    {{i / 8.f, y, 0, 1}, 0, vOffset + v * (foliage ? 8 : 1), 0xffffffffu, m.texture, m.palette});
            }
        }
        return finish(a, base);
    }

    // The unloaded rope follows a quadratic curve. With one rider
    // the segment on each side runs toward the same moving bend.
    g3::Actor rope(Material m, Course::Rope r, bool loaded) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.effect = g3::Actor::Effect::Rope;
        for (int i = 0; i <= 8; ++i) {
            if (i) {
                for (int offset : {-2, -1, 0, 0, -1, 1}) {
                    indices.push_back(g3::Index(i * 2 + offset));
                }
            }
            float t = i / 8.f;
            float w = loaded ? 1.f - std::abs(2 * t - 1) : 2 * t * (1 - t);
            for (float v : {0.f, 8.f}) {
                vertices.push_back({{t * r.length, t * r.rise - v * .5f, 0, w},
                                    2 * t * r.length,
                                    v,
                                    0xffffffffu,
                                    m.texture,
                                    m.palette});
            }
        }
        return finish(a, base);
    }

    // NinePartQuad repeats texels over the centre and edges. Even a
    // room-wide wall needs at most nine quads plus two spike strips.
    g3::Actor stone(const Course::Stone &s, const StoneMaterials &materials) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        auto quad = [&](unsigned part, int l, int t, int r, int b) {
            if (l >= r || t >= b) {
                return;
            }
            rectangle(base, materials[part], l, t, r, b, part < 3 ? 8 : 0);
        };
        using S = Course::Stone;
        int l = (s.spikes & S::Left) ? 16 : 0, r = s.width - ((s.spikes & S::Right) ? 16 : 0);
        int t = (s.spikes & S::Top) ? 16 : 0, b = s.height - ((s.spikes & S::Bottom) ? 16 : 0);
        int cols[] = {l, l + 16, r - 16, r}, rows[] = {t, t + 8, b - 8, b};
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < 3; ++i) {
                quad(j * 3 + i, cols[i], rows[j], cols[i + 1], rows[j + 1]);
            }
        }
        quad(9, l, b, r, s.height);
        quad(10, l, 0, r, t);
        quad(11, 0, t, l, b);
        quad(12, r, t, s.width, b);
        return finish(a, base);
    }

    g3::Actor heightMushroom(const RideHeightMushroom &m, Material cap, Material stem) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        // The cap and neck move rigidly. Only the stalk stretches.
        // One weighted draw for all three parts, with a fixed UV span.
        a.spring = true;
        auto quad = [&](Material surface, float x, float top, float bottom, float u, float v, float depth,
                        float weight) {
            for (auto offset : {0, 1, 2, 2, 1, 3}) {
                indices.push_back(g3::Index(vertices.size() - base + offset));
            }
            for (float dx : {0.f, 16.f}) {
                vertices.push_back({{x + dx, top, depth, 1}, u + dx, 0, 0xffffffffu, surface.texture, surface.palette});
                vertices.push_back(
                    {{x + dx, bottom, depth, weight}, u + dx, v, 0xffffffffu, surface.texture, surface.palette});
            }
        };
        int width = m.width();
        for (int i = 0; i < width + 2; ++i) {
            float u = !i ? 0.f : i == width + 1 ? 112.f : 16.f;
            quad(cap, 16.f * (i - 1) - 8.f * width, 33, 9, u, 24, 0, 1);
        }
        quad(stem, -8, 16, 0, 0, 16, -0.25f, 1);
        // RideHeightStalkBodyDrawer repeats the second 16x16 tile.
        stem.texture = ((stem.texture & ~0x3800000u) + 32) | 0x820000;
        quad(stem, -8, 0, 0, 0, std::max(m.start, m.ridden) / float(Body::unit), -0.25f, 0);
        return finish(a, base);
    }

    g3::Actor pulse(const PulseFrame &frame, Material cap, Material stem) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        auto strip = [&] {
            for (auto offset : {0, 1, 2, 2, 1, 3}) {
                indices.push_back(g3::Index(vertices.size() - base + offset));
            }
        };
        // PulsingCapDrawer keeps both end sections sixteen pixels wide.
        // Match its signed 1/64-pixel vertex truncation on each edge.
        float left = (-frame.drawExtra >> 7) / 64.f;
        float right = (frame.drawExtra >> 7) / 64.f;
        float bottom = (-frame.thickness >> 6) / 64.f;
        auto panel = [&](float x1, float x2, float u) {
            strip();
            for (float x : {x1, x2}) {
                for (float v : {0.f, 16.f}) {
                    vertices.push_back({{x, v ? bottom : 0, 0, 1}, u, v, 0xffffffffu, cap.texture, cap.palette});
                }
                u += 16;
            }
        };
        panel(left - 16, left, 0);
        if (left != right) {
            panel(left, right, 16);
        }
        panel(right, right + 16, 48);
        strip();
        for (float y : {bottom + 8, -144.f}) {
            for (float x : {-8.f, 8.f}) {
                vertices.push_back({{x, y, -0.25f, 1}, bottom + 8 - y, 8 - x, 0xffffffffu, stem.texture, stem.palette});
            }
        }
        return finish(a, base);
    }

    g3::Actor spring(unsigned height, Material cap, Material stem) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.spring = true;
        auto strip = [&] {
            for (auto offset : {0, 1, 2, 2, 1, 3}) {
                indices.push_back(g3::Index(vertices.size() - base + offset));
            }
        };
        // SpringCapDrawer samples four sine steps. The sine
        // value is constant per column,
        // so store its weight once and deform the strip on the GPU.
        for (unsigned i = 0; i <= 4; ++i) {
            if (i < 4) {
                strip();
            }
            float s = 24.f * i, weight = fixedTurn(i * 0x2000)[1] / 4096.f;
            for (float v : {0.f, 24.f}) {
                vertices.push_back(
                    {{s - 48, -v, 0, v ? -weight : weight}, s, v, 0xffffffffu, cap.texture, cap.palette});
            }
        }
        strip();
        for (float s : {0.f, float(height)}) {
            for (float x : {-8.f, 8.f}) {
                vertices.push_back({{x, -12 - s, -0.25f, 0}, s, 8 - x, 0xffffffffu, stem.texture, stem.palette});
            }
        }
        return finish(a, base);
    }

    g3::Actor platform(unsigned width, Material cap, Material stem) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.rotateZ = a.curved = true;
        auto quadIndices = [&] {
            for (auto offset : {0, 1, 2, 2, 1, 3}) {
                indices.push_back(g3::Index(vertices.size() - base + offset));
            }
        };
        for (unsigned i = 0; i < width + 2; ++i) {
            quadIndices();
            float left = 32.f * i - (32.f + 16.f * width);
            float start = i == 0 ? 0.f : i == width + 1 ? 96.f : 32.f;
            for (float v : {0.f, 24.f}) {
                for (float u : {0.f, 32.f}) {
                    vertices.push_back({{left + u, 12 - v, 0, 1}, start + u, v, 0xffffffffu, cap.texture, cap.palette});
                }
            }
        }
        for (int i = 0; i <= 8; ++i) {
            if (i < 8) {
                quadIndices();
            }
            for (float x : {-16.f, 16.f}) {
                vertices.push_back({{x, 0, -1, i / 8.f}, 0, 16 - x, 0xffffffffu, stem.texture, stem.palette});
            }
        }
        return finish(a, base);
    }

    // Preselect the opposite faces of the inner and outer shells in
    // projected space. Their winding is invariant under gameplay scaling.
    // Keep the back shell behind the front within the actor depth band.
    g3::Actor funnel(Pose &pose) {
        unsigned base = vertices.size();
        g3::Actor a{unsigned(indices.size()), 0, {}};
        a.translucent = true;
        auto frame = pose.geometry.frame();
        table.reset(frame.vertices.size());
        for (auto batch : frame.batches) {
            for (unsigned i = batch.first; i < batch.first + batch.count; i += 3) {
                auto tri = frame.indices.subspan(i, 3);
                auto p = frame.vertices[tri[0]].position, q = frame.vertices[tri[1]].position,
                     r = frame.vertices[tri[2]].position;
                float area = (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]);
                if (!area || !(batch.faces & (area > 0 ? 2 : 1))) {
                    continue;
                }
                for (auto index : tri) {
                    auto v = frame.vertices[index];
                    v.position[2] *= 1.f / 16;
                    indices.push_back(table.insert(vertices, base, v));
                }
            }
        }
        return finish(a, base);
    }

    template <bool fixedUV = false>
    g3::Actor append(Pose &pose, float scale, size_t fixedVertices = 0) {
        unsigned base = vertices.size();
        auto f = pose.geometry.frame();
        // DS strips often repeat vertices at seams. Reuse only identical
        // attributes within this pose so UV, lighting and material splits
        // survive. Build the compact indices once, never during gameplay.
        static_assert(sizeof(g3::Vertex) == 9 * sizeof(Word));
        table.reset(f.vertices.size());
        // Keep the scratch table sized for the largest pose seen.
        // Every referenced entry is overwritten before reading it.
        if (remap.size() < f.vertices.size()) {
            remap.resize(f.vertices.size());
        }
        for (size_t i = 0; i < f.vertices.size(); ++i) {
            auto v = f.vertices[i];
            for (unsigned j = 0; j < 3; ++j) {
                v.position[j] *= scale;
            }
            if (fixedVertices) {
                v.position[3] = i < fixedVertices ? 0.f : 1.f;
            }
            remap[i] = fixedUV ? table.insertTextured(vertices, base, v) : table.insert(vertices, base, v);
        }
        g3::Actor a{unsigned(indices.size()), unsigned(f.indices.size()), {}};
        indices.resize(indices.size() + f.indices.size());
        std::transform(f.indices.begin(), f.indices.end(), indices.begin() + a.first,
                       [&](auto index) { return remap[index]; });
        return finish(a, base);
    }
};
} // namespace

namespace {
constexpr unsigned peteyParents[] = {0, 0, 0, 0, 0, 4, 5, 5, 0, 8, 0, 10};
constexpr int peteyScale = 0x1200;
constexpr unsigned skipperParents[] = {0, 0, 1, 2, 2, 1, 0, 6, 6, 0, 0, 0, 0};
constexpr int skipperScale = 0x14cc;
} // namespace

namespace {
constexpr unsigned spikeParents[] = {0, 0, 0, 0, 0, 0, 0, 0};
}

// BalloonTeresa::DrawObject reads node zero for the next collision
// pass. Cache the unscaled track so the CPU never has to render it.
void Cartridge::sampleBalloonHeights(Course &room) const {
    auto clips = Resource{file(FILE_ENEMY_BALLOON_TERESA_NSBCA)}.at(20);
    for (unsigned i = 0; i < std::size(Course::Balloon::lengths); ++i) {
        auto clip = clips.item(i);
        if (clip.u16(4) != Course::Balloon::lengths[i] || clip.u16(6) != (i == 1 ? 6 : 5)) {
            throw std::runtime_error("Invalid Balloon Boo clip");
        }
        for (unsigned t = 0; t < clip.u16(4); ++t) {
            auto key = sampleJoint(clip, t, 0);
            if (!key.translation) {
                throw std::runtime_error("Missing Balloon Boo height");
            }
            room.balloonHeights.push_back((*key.translation)[1]);
        }
    }
}

// Gabon normally reads its hand and mouth after drawing. Sample
// the animated joints once so release ticks work headless too.
void Cartridge::readSnowSpike(Course::Snowfield &field) const {
    auto clips = Resource{file(FILE_ENEMY_GABON_NSBCA)}.at(20);
    constexpr unsigned lengths[] = {20, 25, 20, 20};
    for (unsigned i = 0; i < field.clips.size(); ++i) {
        auto clip = clips.item(i);
        if (clip.u16(4) != lengths[i] || clip.u16(6) != std::size(spikeParents)) {
            throw std::runtime_error("Invalid Snow Spike joint track");
        }
        auto &track = field.clips[i];
        track.resize(lengths[i]);
        for (unsigned t = 0; t < track.size(); ++t) {
            ContactTransform root;
            root.basis = {{{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}};
            root.apply(sampleJoint(clip, t, 0));
            auto joint = [&](unsigned index, int x) {
                auto m = root;
                m.apply(sampleJoint(clip, t, index));
                auto v = m.project({x, 0, 0});
                // ±90 degree yaw projects local Z onto the travel axis.
                return Course::Snowfield::Joint{m.origin[2] + v[2], -m.origin[1] - v[1]};
            };
            track[t] = {joint(7, 0), joint(2, 16 * Body::unit), joint(1, 16 * Body::unit)};
        }
    }
}

void Cartridge::readPlayerMotion() {
    playerMotion = unpack(file(FILE_PLAYER_PL_LZ_BIN));
    playerFinishing = unpack(file(FILE_PLAYER_PLNOVS_LZ_BIN));
    auto hands = std::make_shared<PlayerHands>();
    // CharacterModel::RefreshNodeMatrices records joints 14 and 11.
    auto sample = [](Resource clip, unsigned frame, unsigned index) {
        if (frame >= clip.u16(4) || clip.u16(6) != 16) {
            throw std::runtime_error("Invalid player hand clip");
        }
        ContactTransform root;
        root.basis = {{{playerCos, 0, -playerSin}, {0, 4096, 0}, {playerSin, 0, playerCos}}};
        auto offset = root.project({0, handHeight, handDepth});
        root.apply(sampleJoint(clip, frame, 1));
        root.apply(sampleJoint(clip, frame, 8));
        auto wrist = [&](unsigned last) {
            auto arm = root;
            for (unsigned joint = last - 2; joint <= last; ++joint) {
                arm.apply(sampleJoint(clip, frame, joint));
            }
            return arm.origin;
        };
        if (index == fireClip) {
            // AdvanceAddProjectile reads node matrix 1 directly.
            auto hand = wrist(11);
            return PlayerHands::Offset{hand[0], hand[1]};
        }
        auto grip = wrist(14);
        if (index != 19 && index != 23) {
            auto other = wrist(11);
            grip[0] += (other[0] - grip[0]) >> 1;
            grip[1] += (other[1] - grip[1]) >> 1;
        }
        return PlayerHands::Offset{grip[0] + offset[0], grip[1] + offset[1]};
    };
    // GetAttachPosition uses one hand for pickup and land throws.
    carryClips(hands->clips, playerMotion, playerFinishing, true, [&](Bytes bank, unsigned index, unsigned frame) {
        return sample(Resource{bank}.at(20).item(index), frame, index);
    });
    auto fire = Resource{playerMotion}.at(20).item(fireClip);
    if (fire.u16(4) != FireAttack::frames) {
        throw std::runtime_error("Invalid FIRE_AT length");
    }
    hands->fire = sample(fire, fireLaunchFrame, fireClip);
    playerHands = std::move(hands);
}

// SlotPlayer uses joint 5 instead of the standing collider offset during
// hanging clips. Decode just the path from the root at room load time.
void Cartridge::readHangTracks(Course::HangTracks &tracks) const {
    auto clips = Resource{playerFinishing}.at(20);
    auto read = [&](auto &track, unsigned index, unsigned rate = 1) {
        auto clip = clips.item(index);
        for (unsigned i = 0; i < track.size(); ++i) {
            ContactTransform m;
            m.basis = {{{-4096, 0, 0}, {0, 4096, 0}, {0, 0, -4096}}};
            m.apply(sampleJoint(clip, i * rate, 1));
            m.apply(sampleJoint(clip, i * rate, 5));
            track[i] = {m.origin[0], -m.origin[1]};
        }
    };
    read(tracks.lower, 21);
    read(tracks.up, 22, 3);
    read(tracks.wait, 23);
    read(tracks.left, 24);
    read(tracks.right, 25);
    read(tracks.grab, 42);
}

// Dossy::UpdateAngleLineFromNode uses node 4 after drawing. Sample
// the root, neck and head in model space once, then apply the current
// yaw in the simulation. The CPU-only player needs no draw callbacks.
void Cartridge::sampleSwimmer(Course::SwampPath &path) const {
    const int scale = path.scale;
    auto clips = Resource{file(FILE_ENEMY_DOSSY_NSBCA)}.at(20);
    for (unsigned i = 0; i < path.head.size(); ++i) {
        auto clip = clips.item(i);
        if (clip.u16(4) != path.frames || clip.u16(6) != 9) {
            throw std::runtime_error("Invalid Dorrie animation");
        }
        for (unsigned t = 0; t < path.frames; ++t) {
            ContactTransform m;
            m.basis = {{{scale, 0, 0}, {0, scale, 0}, {0, 0, scale}}};
            for (unsigned joint : {0, 3, 4}) {
                m.apply(sampleJoint(clip, t, joint));
            }
            path.head[i][t] = {m.origin[0], m.origin[1], m.origin[2]};
        }
    }
}

// Kuribo::RefreshNodePositionsAfterDraw reads joint 6. Cache the two
// contact tracks once so gameplay also works without rendering.
void Cartridge::readThunder(Course::ThunderArena &room) const {
    auto clip = Resource{file(FILE_ENEMY_THUNDER_JUGEM_NSBCA)}.at(20).item(3);
    if (clip.u16(4) != Thunder::lengths[3] || clip.u16(6) != 12) {
        throw std::runtime_error("Invalid Thunder Jugem throw track");
    }
    // RefreshNodePositionsAfterDraw samples node 5 and lowers it four pixels.
    // Follow the same front-facing basis as the baked clip, without a draw.
    for (unsigned i = 0; i < room.hand.size(); ++i) {
        ContactTransform pose;
        pose.basis = {{{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}};
        for (unsigned joint : {0, 3, 4, 5}) {
            pose.apply(sampleJoint(clip, i, joint));
        }
        room.hand[i] = {pose.origin[0], 4 * Body::unit - pose.origin[1]};
    }
}

void Cartridge::readKuribo(Course::KuriboArena &room) const {
    auto clips = Resource{file(FILE_ENEMY_KURIBO_NSBCA)}.at(20);
    auto sample = [&](unsigned index, auto &out) {
        auto clip = clips.item(index);
        if (clip.u16(4) != out.size() || clip.u16(6) != 7) {
            throw std::runtime_error("Invalid Kuribo joint track");
        }
        for (unsigned i = 0; i < out.size(); ++i) {
            ContactTransform pose;
            for (unsigned joint : {1, 4, 5, 6}) {
                pose.apply(sampleJoint(clip, i, joint));
            }
            auto offset = [&](unsigned axis) { return int((std::int64_t(pose.origin[axis]) * room.fullScale) >> 12); };
            out[i] = {offset(0), -offset(1), offset(2)};
        }
    };
    sample(0, room.walk);
    sample(1, room.carry);
}

// Keep BossPackun joint contacts independent of draw frequency. The root
// and joint 4 are the only intermediate transforms on these two paths.
void Cartridge::readPetey(Course::PeteyArena &room) const {
    auto clips = Resource{file(FILE_ENEMY_BOSS_PACKUN_NSBCA)}.at(20);
    for (unsigned i = 0; i < room.clips.size(); ++i) {
        if (i == 9) {
            continue; // alternate intro
        }
        auto clip = clips.item(i);
        if (clip.u16(4) != room.lengths[i] || clip.u16(6) != std::size(peteyParents)) {
            throw std::runtime_error("Invalid Petey Piranha joint track");
        }
        auto &track = room.clips[i];
        track.resize(room.lengths[i]);
        for (unsigned t = 0; t < track.size(); ++t) {
            ContactTransform root;
            root.basis = {{{peteyScale, 0, 0}, {0, peteyScale, 0}, {0, 0, peteyScale}}};
            root.apply(sampleJoint(clip, t, 0));
            auto body = root;
            body.apply(sampleJoint(clip, t, 3));
            root.apply(sampleJoint(clip, t, 4));
            root.apply(sampleJoint(clip, t, 5));
            auto v = root.project({24 * Body::unit, 0, 0});
            track[t] = {{body.origin[0], -body.origin[1], body.origin[2]},
                        {root.origin[0] + v[0], -root.origin[1] - v[1], root.origin[2] + v[2]}};
        }
    }
}

// Bosspuku refreshes its body from joint 1 after drawing. Bake the
// offset independently so skipped frames cannot affect collisions.
void Cartridge::readSkipper(Course::SkipperArena &room) const {
    auto clips = Resource{file(FILE_ENEMY_BOSSPUKU_NSBCA)}.at(20);
    constexpr unsigned lengths[] = {19, 47, 33, 21, 11};
    for (unsigned i = 0; i < room.clips.size(); ++i) {
        auto clip = clips.item(i);
        if (clip.u16(4) != lengths[i] || clip.u16(6) != std::size(skipperParents)) {
            throw std::runtime_error("Invalid Cheepskipper joint track");
        }
        auto &track = room.clips[i];
        track.resize(lengths[i]);
        for (unsigned t = 0; t < track.size(); ++t) {
            ContactTransform m;
            m.basis = {{{skipperScale, 0, 0}, {0, skipperScale, 0}, {0, 0, skipperScale}}};
            m.apply(sampleJoint(clip, t, 0));
            m.apply(sampleJoint(clip, t, 1));
            auto offset = m.project({0, -4 * Body::unit, 0});
            track[t] = {m.origin[0] + offset[0], -m.origin[1] - offset[1], m.origin[2] + offset[2]};
        }
    }
}

// SandWorm::RefreshNodePositionsAfterDraw samples joints 1-4, 6
// and 8. Keep these small tracks in the portable core so collision
// never depends on rendering, resolution or a GPU readback.
void Cartridge::readSandWorm(Course::SandArena &room) const {
    auto clips = Resource{file(FILE_ENEMY_SAND_WORM_NSBCA)}.at(20);
    // Joints 1-4, 6 and 8 form one chain. Skip the mesh-only branches
    // and the damage clips, which have no active collision tests.
    using W = SandWorm;
    auto sample = [&](Resource clip, unsigned frame, Course::SandArena::Joints &parts, bool launch) {
        if (frame >= clip.u16(4) || clip.u16(6) != std::size(wormParents)) {
            throw std::runtime_error("Invalid sand worm joint track");
        }
        ContactTransform transform;
        transform.apply(sampleJoint(clip, frame, 0));
        for (unsigned i = 0; i < parts.parts.size(); ++i) {
            transform.apply(sampleJoint(clip, frame, i + 1));
            parts.parts[i] = transform.point();
        }
        transform.apply(sampleJoint(clip, frame, 6));
        parts.head = transform.point();
        if (launch) {
            transform.apply(sampleJoint(clip, frame, 8));
            room.mouth = transform.point({});
        }
    };
    for (auto index : {W::Idle, W::Attack, W::Appear, W::Hide}) {
        auto clip = clips.item(index);
        auto &track = room.clips[index];
        track.resize(clip.u16(4));
        for (unsigned i = 0; i < track.size(); ++i) {
            sample(clip, i, track[i], index == W::Attack && i == 11);
        }
    }
    auto dead = clips.item(W::Dead);
    Course::SandArena::Joints final;
    sample(dead, dead.u16(4) - 1, final, false);
    room.keyStart = final.head;
}

// Bakubaku checks the root joint from the preceding draw. Decode that
// track here so a headless Stage never needs a model or GPU readback.
void Cartridge::readBitePath(Course &room) const {
    auto clip = Resource{file(FILE_ENEMY_BAKUBAKU_NSBCA)}.at(20).item(1);
    if (clip.u16(4) != 80 || clip.u16(6) != 6) {
        throw std::runtime_error("Invalid bite animation");
    }
    auto &path = room.bitePath;
    path.resize(clip.u16(4) * 2);
    for (unsigned frame = 0; frame < clip.u16(4); ++frame) {
        auto key = sampleJoint(clip, frame, 0);
        if (!key.translation) {
            throw std::runtime_error("Missing bite translation");
        }
        path[frame * 2] = *key.translation;
    }
    for (unsigned i = 1; i < path.size(); i += 2) {
        const auto &next = path[std::min(i + 1, unsigned(path.size()) - 2)];
        for (unsigned axis = 0; axis < 3; ++axis) {
            path[i][axis] = (path[i - 1][axis] + next[axis]) >> 1;
        }
    }
}

// PakkunWithBubble::RefreshNodeOffsetPosition attaches the bite to
// joint six. Bake the local offsets once, including for CPU-only play.
void Cartridge::readPlantHeads(Course &room) const {
    auto clips = Resource{file(FILE_ENEMY_PAKKUN_NSBCA)}.at(20);
    auto sample = [](Pose &p, int y, int z) {
        p.send(0x14, 6);
        for (auto v : {0, y, z}) {
            p.send(0x1c, v);
        }
        auto at = p.geometry.modelMatrix()[3];
        return Course::HeadPosition{int(at[0] * 0x1200), int(at[1] * 0x1200), int(at[2] * 0x1200)};
    };
    room.plantHeads.resize(90);
    auto attack = clips.item(0);
    for (unsigned i = 0; i < room.plantHeads.size(); ++i) {
        Pose p(Pose::View::Front);
        p.animate(attack, i, plantParents, true);
        room.plantHeads[i] = sample(p, 0x7000, 0);
    }
    if (std::ranges::any_of(room.groundPlants, &Course::PlantSpawn::shooting)) {
        // Both offsets use the same animated joint. Resolve it once per
        // frame and store the two contact points together for simulation.
        room.shootingPoses.resize(GroundPlant::cycleFrames);
        for (unsigned i = 0; i < room.shootingPoses.size(); ++i) {
            Pose p(Pose::View::Front);
            bool attacking = i < GroundPlant::attackFrames;
            p.animate(clips.item(attacking ? 2 : 3), attacking ? i : i - GroundPlant::attackFrames, plantParents, true);
            room.shootingPoses[i] = {sample(p, 0x7000, 0), sample(p, 0xc000, -0x4000)};
        }
    }
}

// Decode the A3I5 transition masks once. The shader samples transmission
// directly, with no cartridge decoding or image upload during a transition.
void Cartridge::readWipe() {
    auto data = unpack(file(0x614));
    Resource model{data};
    auto texture = model.at(model.word(20));
    auto decode = [&](unsigned index, unsigned format, std::span<std::uint8_t> destination) {
        auto param = texture.at(texture.u16(14)).entry(index).word(0);
        if (((param >> 20) & 511u) != format) {
            throw std::runtime_error("Unexpected transition texture format");
        }
        auto pixels = texture.range(texture.word(20) + 8u * (param & 65535u), destination.size());
        std::transform(pixels.begin(), pixels.end(), destination.begin(), [](unsigned pixel) {
            unsigned a = pixel >> 5;
            unsigned alpha = (a << 2) | (a >> 1);
            return std::uint8_t(((31u - alpha) * 255u + 15u) / 31u);
        });
    };
    decode(8, 0x51, wipe);
    decode(3, 0x64, iris);
}

namespace {
// Select from placements at load time. A patrol can reverse without
// changing clips, but an ambush can lunge either way as the player moves.
using MorayClips = std::bitset<Stage::Moray::Chase + 1>;
MorayClips morayClips(const Course::MorayRoom &room) {
    using E = Stage::Moray;
    MorayClips clips;
    clips.set(E::Chase, room.zone.right > room.zone.left);
    for (const auto &eel : room.eels) {
        if (eel.giant) {
            clips.set(E::Chase);
        } else if (eel.ambush) {
            clips.set(E::Idle).set(E::Left).set(E::Right);
        } else {
            clips.set(E::Swim);
        }
    }
    return clips;
}

// Parents follow the two MDL0 node streams. The giant swims towards
// positive X, while View::Flag projects a model towards negative X.
void poseMoray(Pose &pose, Resource clip, unsigned frame, bool giant) {
    constexpr unsigned small[] = {0, 0, 1, 2, 3, 0, 5};
    constexpr unsigned big[] = {0, 0, 1, 2, 3, 4, 5, 1, 7, 8, 9, 7, 11, 12};
    pose.send(0x1b, giant ? 0x400 : 0xd80);
    pose.send(0x1b, giant ? 0x3f00 : 0xd80);
    pose.send(0x1b, giant ? 0x29a0 : 0x900);
    pose.animate(clip, frame, giant ? std::span<const unsigned>(big) : std::span<const unsigned>(small), true);
}
} // namespace

void Cartridge::sampleMorays(Course::MorayRoom &room) const {
    auto chase = Resource{file(FILE_ENEMY_MORAY_BIG_NSBCA)}.at(20).item(0);
    // RefreshNodePositionsAfterDraw supplies six head contacts and
    // five tapered segments from the same skeleton as the visible mesh.
    constexpr unsigned head[] = {8, 10, 9, 11, 13, 12}, spine[] = {7, 2, 3, 4, 5, 6};
    auto used = morayClips(room);
    for (unsigned i = 0; used[Stage::Moray::Chase] && i < room.chase.size(); ++i) {
        Pose p(Pose::View::Flag);
        poseMoray(p, chase, i, true);
        auto point = [&](unsigned joint) {
            p.send(0x14, joint);
            auto &at = p.geometry.modelMatrix()[3];
            return Course::Spawn{int(std::lround(-at[0] * Body::unit)), int(std::lround(-at[1] * Body::unit))};
        };
        auto &key = room.chase[i];
        for (unsigned j = 0; j < key.head.size(); ++j) {
            key.head[j] = point(head[j]);
            key.spine[j] = point(spine[j]);
        }
    }
    if (!used[Stage::Moray::Idle]) {
        return;
    }
    auto clips = Resource{file(FILE_ENEMY_MORAY_NSBCA)}.at(20);
    for (unsigned side = 0; side < 2; ++side) {
        auto &track = room.lunge[side];
        for (unsigned i = 0; i < track.size(); ++i) {
            Pose p(Pose::View::Front);
            poseMoray(p, clips.item(3 + side), i, false);
            p.send(0x14, 5);
            track[i] = int(std::lround(p.geometry.modelMatrix()[3][0] * Body::unit));
        }
    }
}

Models::Models(const Cartridge &cart, g3::ActorUpload &gpu, const Level &level, bool replayable, bool withShell) {
    bool hasStarCoins = false;
    unsigned palettes = 0;
    bool hasBurners = false, crouch = false, icy = false;
    bool roulette = false, shellPrize = false;
    bool launches = false, bones = false, largeBones = false, checkpoints = false, cannons = false, doors = false,
         fight = false, maskedFight = false;
    bool rollingShots = false;
    int maxBend = 0;
    unsigned batteryHeights = 0;
    bool magnum = false, hasCrows = false, hasBroozers = false, hasPumpkins = false, paragoombas = false,
         columns = false, ledges = false, missiles = false, nets = false, frames = false, strips = false,
         climbers = false, vines = false;
    bool thunderFight = false;
    bool kuriboFight = false, wormFight = false, peteyFight = false, tankFight = false, waterFight = false,
         hasSkewers = false, hasTilt = false, hasIslets = false, hasFirebars = false, hasLogs = false,
         hasPoison = false, hasWhomps = false;
    bool winged = false, pulleys = false, rings = false, bridgeFight = false, dryFight = false, firstBridge = false,
         railHall = false;
    bool carry = false, swimCarry = false;
    bool swimming = false, hasRightSign = false, hasAngledCoins = false, hasCurrents = false;
    bool hasChomp = false, hasBarrels = false, hasGrowingBlocks = false;
    bool hasBloopers = false, hasKelp = false, hasBoos = false, hasWhirlpools = false, hasTornadoes = false,
         hasPosts = false, hasBlueSwitch = false, hasStrips = false;
    bool hasMega = false, hasBombs = false, hasCeilingSpinies = false, hasDrawbridge = false;
    MorayClips usedMorays;
    bool hasBumper = false, hasShark = false, hasWeb = false, hasWiggler = false, hasRide = false;
    int swimmerScale = 0;
    bool hasSpinyFish = false;
    std::array<bool, 2> fishPresent{};
    std::array<const Course::Water *, Course::Water::banks> surfaces{};
    const Course *hall = nullptr, *waterSwitch = nullptr, *redRoom = nullptr, *sandRoom = nullptr;
    bool hasPokeys = false, hasSpinies = false, cloudActors = false, pipeActors = false, chute = false, stairs = false,
         groundPlants = false;
    unsigned warpWorld = 0;
    unsigned dunes = 0, dipDepth = 0, stoneEdges = 0;
    bool hasWaveFloor = false;
    unsigned liftWidths = 0, platformWidths = 0, stackHeights = 0;
    bool railFrames = false;
    bool hasFlyingCoin = false, hasFingers = false, hasTurntables = false, hasBalloons = false;
    bool hasSnails = false, hasBeetles = false, hasBuzzy = false, hasBats = false, winterRoom = false,
         hasHammer = false, hasThrower = false, hasBrothers = false, hasVolcano = false, hasSnake = false,
         hasThwomps = false, hasSpikeBalls = false, hasSparks = false, hasBellows = false, shootingPlants = false;
    bool riverLifts = false, hasStriders = false, rolling = false, foliage = false;
    bool wheels = false, boardPresent = false, hasShaft = false, shifting = false, squares = false, balls = false,
         pendulum = false, bossDoor = false;
    size_t capacity = 0;
    size_t linkedCourses = 0;
    for (auto *at = &level; at; at = at->nextCourse()) {
        linkedCourses += at != &level;
        for (auto &room : at->areas()) {
            hasStarCoins |= !room->starCoins.empty();
            if (room->roulette) {
                roulette = true;
                shellPrize |= !room->roulette->mini;
            }
            launches |= !room->launchers.empty();
            // The same stone bank serves every room in the linked route.
            for (const auto &stone : room->stones) {
                stoneEdges |= stone.spikes;
            }
            if (room->warp) {
                warpWorld = room->warp->world;
            }
            cannons |= !room->cannons.empty();
            for (const auto &pipe : room->cannons) {
                maxBend = std::max(maxBend, std::abs(pipe.bend()));
            }
            nets |= room->climbingTower();
            frames |= room->smallNet;
            climbers |= !room->netKoopas.empty();
            strips |= !room->smallNet && !room->netPanels.empty();
            vines |= room->hasVine() || room->vineBlock;
            hasBellows |= room->bellows.has_value();
            chute |= room->sewerRoom();
            hasBarrels |= !room->barrelCenters.empty();
            hasGrowingBlocks |= !room->growingBlocks.empty();
            hasBats |= !room->swoopers.empty();
            hasSnails |= !room->snails.empty();
            hasBeetles |= !room->beetles.empty();
            hasBuzzy |= std::ranges::any_of(room->koopas, &Course::KoopaSpawn::buzzy);
            stairs |= !room->stairs.cells.empty();
            groundPlants |= !room->groundPlants.empty();
            shootingPlants |= !room->shootingPoses.empty();
            if (!room->dunes.empty()) {
                dunes |= 1u << room->batteryHall();
            }
            if (room->kuriboArena || !room->sandSwitches.empty()) {
                sandRoom = room.get();
                hasBlueSwitch |= !room->blueTiles.empty();
                hasStrips |= !room->stripBlocks.empty();
            }
            if (room->redSwitch) {
                redRoom = room.get();
            }
            hasRightSign |= !room->rightSigns.empty();
            hasAngledCoins |= !room->angledCoins.empty();
            hasCurrents |= !room->currents.empty();
            hasChomp |= !room->chomps.empty();
            hasBloopers |= !room->bloopers.empty();
            hasBoos |= !room->boos.empty() || room->ghostSideRoom();
            hasPosts |= !room->posts.empty();
            hasKelp |= !room->kelp.empty();
            hasWhirlpools |= !room->whirlpools.empty();
            hasTornadoes |= !room->tornadoes.empty();
            hasBumper |= !room->bumpers.empty();
            hasShark |= room->sharkCapacity() != 0;
            if (room->morays) {
                // One pose cache serves every linked course and side room.
                usedMorays |= morayClips(*room->morays);
            }
            hasWeb |= bool(room->webs);
            hasBombs |= room->hasBombs();
            hasMega |= room->bombBattery() && room->address.area == 3;
            hasWaveFloor |= room->waveFloor.has_value();
            if (room->dippingSurface) {
                dipDepth = room->dippingSurface->depth;
            }
            hasCeilingSpinies |= !room->ceilingSpinies.empty();
            hasDrawbridge |= !room->drawbridges.empty();
            hasRide |= !room->wavePath.empty();
            hasWiggler |= !room->wigglers.empty();
            if (room->swamp) {
                swimmerScale = room->swamp->scale;
            }
            hasSpinyFish |= !room->spinyFishZones.empty();
            fishPresent[0] |= !room->surfaceJumpers.empty() || !room->fishZones.empty() || !room->chaseZones.empty() ||
                              room->skipperRoom();
            for (auto at : room->fish) {
                fishPresent[at.large] = true;
            }
            bool wet = room->underwater || room->water.has_value();
            swimming |= wet;
            if (!room->koopas.empty() || room->jumpBoard || room->maskedArena()) {
                carry = true;
                swimCarry |= wet;
            }
            if (room->water) {
                surfaces[room->water->bank()] = &*room->water;
            }
            if (room->waterSwitch) {
                waterSwitch = room.get();
            }
            if (room->towerBoss) {
                if (room->maskedArena()) {
                    maskedFight = true;
                } else {
                    fight = true;
                }
            }
            wormFight |= room->sandArena.has_value();
            bossDoor |= room->batteryHall() || room->skewerHall();
            thunderFight |= bool(room->thunderArena);
            kuriboFight |= bool(room->kuriboArena);
            peteyFight |= bool(room->peteyArena);
            tankFight |= room->tankArena.has_value();
            bossDoor |= room->tankHall();
            waterFight |= room->skipperArena.has_value();
            if (room->bridge) {
                if (!bridgeFight) {
                    Cache::switchColors(gpu, unpack(cart.file(room->enemyPalette)));
                }
                if (room->bridge->paired()) {
                    reunion = std::make_unique<Reunion>();
                    fight = true;
                }
                bridgeFight = true;
                dryFight |= room->bridge->dry;
                firstBridge |= !room->bridge->dry && !room->bridge->paired();
            }
            doors |= std::ranges::any_of(room->passages, [&](auto index) {
                const auto &e = room->entrances[index];
                return e.door() &&
                       (e.targetArea == room->address.area || room->wheelBonusDoor(e) || room->ironHall() ||
                        room->swingHall() ||
                        room->snakeHall() || room->ghostHouse() || room->ghostStairwell() || room->ghostSideRoom() ||
                        room->winterHouse() || room->fingerHouse() || room->turntableHouse());
            });
            hasBroozers |= !room->broozers.empty();
            hasCrows |= !room->crows.empty();
            hasPumpkins |= !room->pumpkins.empty();
            bones |= !room->dryBones.empty();
            largeBones |= std::ranges::any_of(room->dryBones, &Course::BoneSpawn::large);
            winged |= std::ranges::any_of(room->koopas, &Course::KoopaSpawn::winged);
            paragoombas |= std::ranges::any_of(room->walkers, &Course::WalkerSpawn::winged);
            pulleys |= !room->pulleys.empty();
            balls |= !room->ironBalls.empty();
            hasWhomps |= !room->whomps.empty() || room->whompPatrol.has_value();
            hasSkewers |= !room->skewers.empty();
            hasTilt |= room->tiltPlatform.has_value();
            for (auto pivot : room->islets) {
                hasTilt |= pivot.wide;
                hasIslets |= !pivot.wide;
            }
            hasLogs |= !room->rollingLogs.empty();
            unsigned flames = 0;
            for (auto bar : room->firebars) {
                flames += bar.flames();
            }
            hasFirebars |= flames != 0;
            hasBurners |= !room->burners.empty();
            crouch |= room->canCrouch();
            icy |= room->icy();
            hasPoison |= room->poison.has_value();
            ledges |= bool(room->hangTracks);
            size_t batteryActors = 0;
            for (const auto &mount : room->batteries) {
                columns |= mount.segments != 0;
                magnum |= mount.magnum;
                if (!mount.magnum && !mount.segments) {
                    batteryHeights |= 1u << mount.extensions;
                }
                batteryActors += mount.segments ? mount.segments : 3;
            }
            missiles |= room->bulletCapacity() != 0;
            rollingShots |= std::ranges::any_of(room->bulletZones, &Course::BulletZone::aimAtPlayer);
            pendulum |= room->pendulum.has_value();
            foliage |= !room->vines.empty();
            rolling |= !room->wheels.empty() && (room->vineSwamp() || room->switchbackCourse());
            wheels |=
                !room->wheels.empty() && !room->striderCourse() && !room->vineSwamp() && !room->switchbackCourse();
            riverLifts |= !room->wheels.empty() && room->striderCourse();
            hasStriders |= !room->striders.empty();
            boardPresent |= room->jumpBoard.has_value();
            hasShaft |= room->shaftLift.has_value();
            shifting |= room->shiftingShaft();
            squares |= !room->squares.empty();
            if (room->rails) {
                railHall = true;
                liftWidths |= 1u << 4;
            }
            // One draw per segment. Spinies use their own animated mesh,
            // while Pokeys share the head and body across all heights.
            unsigned spikedParts = 0;
            for (const auto &enemy : room->spiked) {
                spikedParts += enemy.segments;
                hasSpinies |= enemy.segments == 1;
                hasPokeys |= enemy.segments > 1;
            }
            hasSpikeBalls |= !room->spikeBalls.empty();
            hasThwomps |= !room->thwomps.empty();
            hasSparks |= !room->sparks.empty() || room->thunderRoom();
            hasSnake |= !room->snake.cells.empty();
            hasVolcano |= !room->kabombs.empty();
            hasBrothers |= !room->brothers.empty();
            hasThrower |= room->boomerangBro.has_value() || !room->brothers.empty();
            winterRoom |= room->snow.has_value();
            hasFlyingCoin |= room->flyingCoin.has_value() || !room->flyingRow.empty();
            hasTurntables |= !room->turntables.empty();
            hasBalloons |= !room->balloons.empty();
            hasFingers |= !room->fingers.empty();
            hasHammer |= room->snow && room->snow->hammerHere;
            for (auto &hopper : room->hoppers) {
                stackHeights |= 1u << hopper.heads;
            }
            cloudActors |= !room->cloudZones.empty();
            pipeActors |= !room->pipePlants.empty();
            for (auto &platform : room->platforms) {
                platformWidths |= 1u << (platform.halfWidth / 8);
            }
            for (auto &lift : room->lifts) {
                if (lift.axis == Course::Lift::Frame) {
                    railFrames = true;
                } else {
                    liftWidths |= 1u << (lift.width / 16);
                }
            }
            rings |= room->ring.has_value();
            if (room->lava && (!hall || !room->ropes.empty())) {
                hall = room.get();
            }
            checkpoints |= room->checkpoint.has_value();
            if (!(palettes & (1u << room->paletteIndex))) {
                Cache::spritePalettes(gpu, *room, unpack(cart.file(room->enemyPalette)));
                palettes |= 1u << room->paletteIndex;
            }
            size_t cloudPieces = 0;
            for (auto &at : room->cloudSpans) {
                cloudPieces += at.spans;
            }
            capacity = std::max(
                capacity,
                cloudPieces + (10 + Thunder::capacity) * bool(room->thunderArena) + 4 * bool(room->kuriboArena) +
                    4 * room->skipperArena.has_value() + 2 * bool(room->peteyArena) + room->rightSigns.size() +
                    room->surfaceJumpers.size() + room->spinyFishZones.size() + !room->chomps.empty() +
                    room->sharkCapacity() + room->bumpers.size() + room->fishCapacity() + room->bloopers.size() +
                    (room->morays ? room->morays->eels.size() : 0) + room->pumpkins.size() + room->broozers.size() +
                    room->boos.size() + room->ghostSideRoom() + room->kelp.size() + room->ceilingSpinies.size() +
                    2 * room->drawbridges.size() + 2 * room->bobOmbs.size() + (room->bombPipes.empty() ? 0 : 16) +
                    room->whirlpools.size() + 9 * !room->wavePath.empty() + 5 * room->wigglers.size() +
                    room->walkers.size() + (room->walkerPipe || !room->ceilingPipes.empty() ? 8 : 0) +
                    room->koopas.size() + (room->maskedArena() ? 12 : 0) + room->snake.length +
                    (room->snake.second ? room->snake.second->length : 0) + room->mushrooms.size() +
                    room->heightMushrooms.size() + room->pulses.size() + room->launchers.size() +
                    12 * room->posts.size() + room->springs.size() + room->seesaws.size() +
                    (room->webs ? 2 * (room->webs->nests.size() + 6) : 0) + room->stones.size() + room->decks.size() +
                    room->spikeBalls.size() + room->thwomps.size() + room->dryBones.size() +
                    4 * room->growingBlocks.size() + room->barrelCenters.size() + room->crows.size() + batteryActors +
                    room->bulletCapacity() + 3 * room->pendulum.has_value() + 5 * room->vines.size() + flames +
                    2 * room->burners.size() + room->skewers.size() + 2 * room->tiltPlatform.has_value() +
                    2 * room->islets.size() + room->rollingLogs.size() + bool(room->poison) + bool(room->swamp) +
                    5 * (room->whomps.size() + room->whompPatrol.has_value()) + room->ironBalls.size() +
                    2 * room->striders.size() + 5 * room->wheels.size() + room->jumpBoard.has_value() +
                    (room->rails ? room->rails->starts.size() : 0) + 7 * room->dryBridge() + 2 * room->shiftingShaft() +
                    room->shaftLift.has_value() + room->squares.size() + room->netKoopas.size() +
                    (room->smallNet ? 2 : 1) * room->netPanels.size() + 2 * room->sparks.size() +
                    room->toggles.size() + 2 * room->roulette.has_value() + room->cannons.size() +
                    2 * room->swings.size() + 7 * room->pulleys.size() +
                    (room->ring ? 9 : 0) + 3 * room->ropes.size() + 4 * room->bubbles.size() + bool(room->lava) +
                    spikedParts + 2 * room->hoppers.size() + room->kabombs.size() +
                    (room->kabombs.empty() ? 0 : 10) + 3 * (room->boomerangBro.has_value() + room->brothers.size()) +
                    3 * room->lifts.size() + room->platforms.size() + room->pipePlants.size() +
                    room->cloudZones.size() * 7 + room->tornadoes.size() + room->arrows.size() + room->manholes.size() +
                    room->gates.size() + room->swoopers.size() + room->beetles.size() + room->snails.size() +
                    room->groundPlants.size() + (room->hasPlantShots() ? Stage::maxPlantShots : 0) +
                    3 * room->bellows.has_value() + room->placedCoins.size() + 2 * room->movingCoinCapacity() +
                    room->turntables.size() + room->balloons.size() + room->fingers.size() + bool(room->fingerTarget || room->flyingCoin) +
                    std::min<std::size_t>(room->flyingRow.size(), 23) +
                    3 * room->currents.size() + room->dunes.size() + room->sandSwitches.size() +
                    2 * room->stripBlocks.size() + bool(room->water) +
                    (room->dippingSurface ? room->dippingSurface->count + 1 : 0) +
                    bool(room->waterSwitch || room->redSwitch) + bool(room->upperWaterSwitch));
        }
    }
    if (winterRoom) {
        winter = std::make_unique<Winter>();
        capacity = std::max<size_t>(capacity, 96);
    }
    visible.reserve(capacity + 16);
    auto bodyData = unpack(cart.file(0x6dc));
    auto headData = unpack(cart.file(0x6d9));
    const auto &motion = cart.playerMotion;
    auto running = unpack(cart.file(FILE_PLAYER_PL_MARIO_LZ_BIN));
    const auto &finishing = cart.playerFinishing;
    auto bodyBank = Model::upload(gpu, bodyData, 0, 0);
    auto headBank = Model::upload(gpu, headData, 0x8000, 0x2000);
    Model enemy(gpu, cart.file(FILE_ENEMY_KURIBO_NSBMD), 0, 0x10000, 0x4000);
    Cache cache;
    if (hasWaveFloor) {
        waveFloor = cache.waveFloor();
    }
    if (dipDepth) {
        dipArt = std::make_unique<DipArt>(DipArt{
            cache.dipStrip(dipDepth, 0, 1, true), cache.dipStrip(dipDepth, 0, 4),
            cache.dipStrip(dipDepth, -4, 4), cache.dipStrip(dipDepth, -4, 0)});
    }
    // The seesaw ends at 0x17400. Use at most two 16x16 textures
    // from the gap so long linked runs still fit below the flags.
    if (roulette) {
        cache.spriteBase -= shellPrize ? 512 : 256;
    }
    // Each joint key adds about 1,020 vertices across both player sizes.
    // Reserve in units of 1,024 vertices, rounding up the larger banks
    // (88 carry keys, 28 swimming carry keys). Allow for shared props
    // plus a smaller increment per linked course. These are hints only.
    size_t vertexBlocks = 64 + (carry ? 96 : 0) + (swimming ? 48 : 0) + (swimCarry ? 32 : 0);
    vertexBlocks += (ledges ? 64 : 0) + (warpWorld ? 96 : 0) + 32 * linkedCourses;
    cache.vertices.reserve(1024 * vertexBlocks);
    std::vector<std::uint8_t> shellData;
    std::optional<Model> shellModel;
    if (withShell || shellPrize) {
        // ShellModel::TryInitModelRenderObject uses the player's own shell
        // bank. Leave it and the extra joint keys out of ordinary loads.
        shellData = unpack(cart.file(0x6dd));
        shellModel.emplace(gpu, shellData, 0, 0x4c00, 0x1d00);
        shell = std::make_unique<ShellArt>();
    }
    // The two models share their TEX0 banks. Only the larger body
    // uses joint 8 as the initial matrix for its display list.
    auto poses = [&](Character &character, bool big, bool squatOnly = false) {
        Model body(bodyData, !big, bodyBank), head(headData, !big, headBank);
        auto player = [&](Bytes data, unsigned clip, unsigned tick, Pose::View view = Pose::View::Player) {
            Pose p(view);
            constexpr unsigned parent[] = {0, 0, 1, 2, 3, 1, 5, 6, 1, 8, 9, 10, 8, 12, 13, 8};
            p.animate(Resource{data}.at(20).item(clip), tick, parent);
            body.shape(p, big ? 8 : 4, 0, 0);
            // The large mesh stores the eye shape second.
            head.shape(p, 15, big, 0);
            head.shape(p, 15, !big, 4);
            // Body and head keep the same texture coordinates across poses.
            auto actor = cache.append<true>(p, big ? 2.f : 1.125f);
            if (big && shell) {
                // CharacterModel saves joint 8 in matrix slot 30 for the
                // shell. Keep the attachment separate for changes of power.
                Pose back(view);
                back.animate(Resource{data}.at(20).item(clip), tick, parent);
                // The shell material mirrors both axes. Plain wrapping
                // would repeat the belly across the top of the shell.
                shellModel->shape(back, 8, 0, 0, 0xf0000);
                if (shell->attachments.size() <= actor.pose) {
                    shell->attachments.resize(actor.pose + 1);
                }
                shell->attachments[actor.pose] = cache.append(back, 2.f);
            }
            return actor;
        };
        if (big && shell && !squatOnly) {
            // gStartAnimationTable[PLAYER_ANIMATION_SHELL_IN].
            auto bank = unpack(cart.file(FILE_PLAYER_PL2_LZ_BIN));
            auto clip = Resource{bank}.at(20).item(30);
            shell->slide = player(bank, 30, clip.u16(4) - 1, Pose::View::Front);
            // Reuse the retracted shell without the player for the
            // reserve and dropped item. The rim faces the camera.
            shell->item = shell->attachments.at(shell->slide.pose);
            shell->item.yaw = true;
            shell->item.turn = fixedTurn(0x4000);
            shell->item.scaleY = 0.75f;
        }
        if (squatOnly) {
            character.stoop = player(motion, 14, 0);
            return;
        }
        character.idle = big ? player(running, 1, 0) : player(motion, 35, 0);
        character.jump = player(motion, big ? 11 : 36, 0);
        character.fall = player(motion, big ? 11 : 36, 8);
        character.wall = player(motion, 26, 0);
        if (big) {
            for (unsigned i = 0; i < fireAttack.size(); ++i) {
                fireAttack[i] = player(motion, fireClip, i * FireAttack::step);
            }
        }
        if (carry) {
            character.carry = std::make_unique<Character::CarryPoses>();
            carryClips(*character.carry, motion, finishing, swimCarry, player);
        }
        if (pendulum || foliage || level.start().swingCourse() || level.start().railClouds()) {
            // PLAYER_ANIMATION_ROPE_SWING spans one 128-frame cycle.
            for (unsigned i = 0; i < character.swing.size(); ++i) {
                character.swing[i] = player(finishing, 26, 16 * i);
            }
        }
        if (ledges) {
            character.ledge = std::make_unique<Character::LedgePoses>();
            auto &clips = *character.ledge;
            auto key = [&](unsigned clip, unsigned frame = 0) {
                auto actor = player(finishing, clip, frame, Pose::View::Front);
                actor.yaw = true;
                actor.turn = fixedTurn(clip < 21 ? 0 : 0x8000);
                return actor;
            };
            clips.stand = key(18);
            clips.hang = key(23);
            for (unsigned i = 0; i < clips.grab.size(); ++i) {
                clips.grab[i] = key(42, i);
            }
            for (unsigned i = 0; i < clips.lower.size(); ++i) {
                clips.lower[i] = key(21, i);
                clips.up[i] = key(22, 3 * i);
            }
            for (unsigned i = 0; i < clips.steps.size(); ++i) {
                for (unsigned j = 0; j < clips.steps[i].size(); ++j) {
                    clips.steps[i][j] = key((i < 2 ? 19 : 24) + i % 2, j * 5);
                }
            }
        }
        if (wheels) {
            character.grip = player(finishing, 10, 0);
            for (unsigned i = 0; i < character.traverse.size(); ++i) {
                character.traverse[i] = player(finishing, 12 + i / 4, 5 * (i % 4));
            }
        }
        if (swimming) {
            // StartDeath clears the power state and faces the camera.
            // Only water levels need these poses, and only the small mesh.
            if (!big) {
                auto hit = unpack(cart.file(FILE_PLAYER_PL2_LZ_BIN));
                swimDeath.reserve(deathPoseKeys + 1 + Stage::deathFlight / swimDeathStep);
                for (unsigned i = 0; i < deathPoseKeys; ++i) {
                    swimDeath.push_back(player(hit, 21, i, Pose::View::Front));
                }
                for (unsigned i = 0; i <= Stage::deathFlight; i += swimDeathStep) {
                    swimDeath.push_back(player(finishing, 68, i, Pose::View::Front));
                }
            }
            // SWIM_WAIT, SWIM and PADDLE_TWO share the player skeleton.
            character.floatPose = player(finishing, 58, 0);
            for (unsigned i = 0; i < character.swim.size(); ++i) {
                character.swim[i] = player(finishing, 60, 2 * i);
            }
            for (unsigned i = 0; i < character.paddle.size(); ++i) {
                character.paddle[i] = player(finishing, 61, 2 * i);
            }
        }
        if (vines) {
            // gStartAnimationTable rows 0x90 through 0x92.
            character.plant = std::make_unique<Character::PlantPoses>();
            auto &plant = *character.plant;
            plant.wait = player(finishing, 74, 0, Pose::View::Front);
            for (unsigned i = 0; i < plant.grab.size(); ++i) {
                plant.grab[i] = player(finishing, 73, 3 * i, Pose::View::Front);
            }
            for (unsigned i = 0; i < plant.climb.size(); ++i) {
                plant.climb[i] = player(finishing, 72, 5 * i, Pose::View::Front);
            }
        }
        if (nets) {
            // gStartAnimationTable rows 0x70, 0x71, 0x74 and 0x75.
            // A single set of poses serves both faces of the net.
            character.netWait = player(finishing, 34, 0, Pose::View::Front);
            for (unsigned i = 0; i < character.climb.size(); ++i) {
                character.climb[i] = player(finishing, 33, 5 * i, Pose::View::Front);
                character.across[i] = player(finishing, 38, 5 * i, Pose::View::Front);
            }
            for (unsigned i = 0; i < character.punch.size(); ++i) {
                character.punch[i] = player(finishing, 37, 3 * i, Pose::View::Front);
            }
        }
        if (cannons || warpWorld) {
            character.shoot = player(motion, 34, 0, Pose::View::Front);
        }
        if (launches || hasTornadoes) {
            character.spin = player(motion, 29, 0, Pose::View::Front);
            character.spin.yaw = true;
        }
        for (unsigned i = 0; i < character.run.size(); ++i) {
            character.run[i] = player(running, 0, 5 * i);
        }
        // HIPSR, HIPAT and HIPED in gStartAnimationTable.
        auto sequence = [&](auto &out, unsigned clip) {
            for (unsigned i = 0; i < out.size(); ++i) {
                out[i] = player(motion, clip, i);
            }
        };
        sequence(character.flip, 8);
        sequence(character.dive, 6);
        sequence(character.impact, 7);
        // gStartAnimationTable rows for the non-giant goal sequence.
        for (unsigned i = 0; i < character.grab.size(); ++i) {
            character.grab[i] = player(finishing, 5, 6 * i);
            character.leap[i] = player(finishing, 27, 8 * i);
        }
        if (chute || stairs || hasSnails || icy) {
            // PLAYER_ANIMATION_SLIP in gStartAnimationTable.
            character.slip = player(finishing, 0, 0);
        }
        character.slide = player(finishing, 8, 0);
        character.wait = player(finishing, 6, 0);
        character.land = {player(finishing, 69, 0), player(finishing, 69, 16)};
        constexpr unsigned salute[] = {0, 30, 60, 90, 125};
        for (unsigned i = 0; i < character.celebrate.size(); ++i) {
            character.celebrate[i] = player(finishing, 28, salute[i], Pose::View::Front);
        }
    };
    poses(small, false);
    poses(large, true);
    if (warpWorld) {
        auto bytes = cart.file(FILE_ENEMY_W_CANNON_NSBMD);
        Resource data{bytes};
        Model model(bytes, 0, TextureBank(gpu, data.at(data.word(20)), warpWorld));
        auto clip = Resource{cart.file(FILE_ENEMY_W_CANNON_NSBCA)}.at(20).item(0);
        constexpr unsigned parent[] = {0, 0, 1, 2, 2, 4, 4, 6, 6, 1};
        warpPoses.reserve(WorldCannon::frames);
        for (unsigned i = 0; i < WorldCannon::frames; ++i) {
            Pose p(Pose::View::Front);
            p.animate(clip, i > WorldCannon::aimed ? i - WorldCannon::aimed : 0, parent, true, nullptr, {}, i);
            // The sign clamps outside its UV rectangle. The metal bands
            // reflect the environment map in each joint's orientation.
            p.send(0x14, 3);
            p.environmentMap(32);
            model.shape(p, 3, 2, 3, 0x80030000, 1);
            model.shape(p, 3, 0, 1, 0xf0000, 0);
            p.send(0x14, 3);
            p.environmentMap(32);
            model.shape(p, 3, 1, 2, 0x80030000, 3);
            model.shape(p, 5, 3, 1, 0xf0000, 0);
            p.send(0x14, 5);
            p.environmentMap(32);
            model.shape(p, 5, 5, 4, 0x80030000, 2);
            p.send(0x14, 5);
            p.environmentMap(32);
            model.shape(p, 5, 4, 2, 0x80030000, 3);
            model.shape(p, 7, 8, 0, 0xf0000, 0);
            p.send(0x14, 7);
            p.environmentMap(32);
            model.shape(p, 7, 7, 3, 0x80030000, 1);
            model.shape(p, 7, 6, 1, 0xf0000, 0);
            model.shape(p, 9, 10, 5, 0, 4);
            model.shape(p, 9, 9, 1, 0xf0000, 0);
            warpPoses.push_back(cache.append(p, 1.f));
        }
    }
    auto walking = Resource{cart.file(FILE_ENEMY_KURIBO_NSBCA)}.at(20).item(0);
    for (unsigned i = 0; i < walk.size(); ++i) {
        Pose p(Pose::View::Walker);
        constexpr unsigned parent[] = {0, 0, 1, 1, 1, 4, 5};
        p.animate(walking, 2 * (i * 15 / walk.size()), parent);
        enemy.shape(p, 1, 0, 0);
        enemy.shape(p, 5, 1, 1);
        walk[i] = cache.append(p, 1.f);
    }
    if (hasBroozers) {
        Model model(gpu, cart.file(FILE_ENEMY_CRASHER_NSBMD), 0, 0x5fa00, 0x13b00);
        auto clips = Resource{cart.file(FILE_ENEMY_CRASHER_NSBCA)}.at(20);
        constexpr unsigned parents[]{0, 0, 1, 0, 3, 0, 0};
        for (unsigned i = 0; i < broozer.size(); ++i) {
            broozer[i].resize(Broozer::length[i]);
            bakeClip(broozer[i], clips.item(i), Pose::View::Front, parents, true, [&](Pose &p) {
                model.shape(p, 0, 1, 0);
                model.shape(p, 0, 0, 1);
                auto draw = cache.append(p, Broozer::scale / float(Body::unit));
                draw.yaw = true;
                return draw;
            });
        }
    }
    if (hasPumpkins) {
        Model model(gpu, cart.file(FILE_ENEMY_KABOCHAN_NSBMD), 0, 0x46600, 0x4600);
        auto clip = Resource{cart.file(FILE_ENEMY_KABOCHAN_NSBCA)}.at(20).item(0);
        constexpr unsigned parents[]{0, 0, 0};
        pumpkin = std::make_unique<Pumpkins>();
        for (unsigned cracked : {0u, 1u}) {
            bakeClip((*pumpkin)[cracked], clip, Pose::View::Front, parents, true, [&](Pose &p) {
                model.shape(p, 0, 1, 1 + cracked, 0xf0000);
                model.shape(p, 1, 0, 0, 0xf0000);
                auto draw = cache.append(p, 0x1200 / 4096.f);
                draw.yaw = true;
                draw.paletteShift = cracked * 0x20;
                return draw;
            });
        }
    }
    if (hasRightSign) {
        Model sign(gpu, cart.file(FILE_ENEMY_YAJIRUSI_R_NSBMD), 0, 0x46400, 0x17d00);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        sign.shape(pose, 0, 0, 0, 0xb0000); // The sign mirrors only the vertical texture coordinate.
        rightSign = cache.append(pose, 0x1200 / 4096.f);
    }
    if (hasChomp) {
        // The body and eyes share a six-joint rig. Keep the indexed
        // poses resident and rotate them with per-instance angles.
        Model model(gpu, cart.file(FILE_ENEMY_BAKUBAKU_NSBMD), 0, 0x6a400, 0x16100);
        auto clips = Resource{cart.file(FILE_ENEMY_BAKUBAKU_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0, 0, 0, 0};
        for (unsigned bite : {0u, 1u}) {
            auto clip = clips.item(bite);
            auto &frames = chomp[bite];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Flag, parents, true, [&](Pose &pose) {
                model.shape(pose, 3, 2, 1);
                model.shape(pose, 3, 1, 0, 0xf0000);
                model.shape(pose, 2, 0, 1, 0xf0000);
                auto draw = cache.append(pose, 1.25f);
                draw.rotateZ = true;
                return draw;
            });
        }
    }
    if (hasPosts) {
        chainChomp = std::make_unique<ChompPoses>();
        // WPileQuad crops the texture from the bottom as the post sinks.
        Resource post{cart.file(FILE_ENEMY_W_PILE_NSBTX)};
        auto wood = TextureBank(gpu, post.at(post.word(16)), 0xd400, 0x2900).material(0, 0);
        for (unsigned i = 0; i < chainChomp->posts.size(); ++i) {
            int height = 49 - 2 * int(i);
            chainChomp->posts[i] = cache.texturedRect(wood, 16, height, -8, height);
        }
        Model chain(gpu, cart.file(FILE_ENEMY_WANWAN_CHAIN_NSBMD), 0, 0xd200, 0x2800);
        Pose link(Pose::View::Front);
        link.send(0x13, 0);
        chain.shape(link, 0, 0, 0);
        chainChomp->link = cache.append(link, 1.f);
        Model head(gpu, cart.file(FILE_ENEMY_WANWAN_NSBMD), 0, 0xd000, 0x2700);
        auto clips = Resource{cart.file(FILE_ENEMY_WANWAN_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0};
        for (unsigned i = 0; i < 2; ++i) {
            auto &frames = chainChomp->jaws[i];
            frames.resize(i ? 15 : 18);
            bakeClip(frames, clips.item(i), Pose::View::Flag, parents, true, [&](Pose &pose) {
                head.shape(pose, 2, 2, 1);
                head.shape(pose, 2, 1, 2);
                head.shape(pose, 1, 0, 0);
                auto mesh = cache.append(pose, 1.f);
                mesh.rotateZ = mesh.yaw = true;
                return mesh;
            });
        }
    }
    if (hasKelp) {
        Model plant(gpu, cart.file(FILE_ENEMY_OBJ_WAKAME_NSBMD), 0, 0x6a900, 0x16640);
        auto clip = Resource{cart.file(FILE_ENEMY_OBJ_WAKAME_NSBCA)}.at(20).item(0);
        constexpr unsigned parents[] = {0, 0, 1, 0, 3, 0, 5};
        kelp.resize(Stage::Kelp::frames);
        bakeClip(kelp, clip, Pose::View::Front, parents, true, [&](Pose &pose) {
            plant.shape(pose, 0, 0, 0, 0xf0000);
            return cache.append(pose, 2.25f);
        });
    }
    if (hasBloopers) {
        Model model(gpu, cart.file(FILE_ENEMY_GESSO_NSBMD), 0, 0x6a800, 0x15e00);
        auto clips = Resource{cart.file(FILE_ENEMY_GESSO_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0};
        for (unsigned i = 0; i < blooper.size(); ++i) {
            blooper[i].resize(Blooper::frames[i]);
            bakeClip(blooper[i], clips.item(i), Pose::View::Front, parents, true, [&](Pose &pose) {
                model.shape(pose, 0, 0, 0, 0xf0000);
                return cache.append(pose, 1.f);
            });
        }
    }
    // Both funnels have two translucent shells and one animated joint.
    // Bake the joint and UV tracks together once, outside the draw loop.
    auto funnel = [&](std::vector<g3::Actor> &poses, unsigned mesh, unsigned motion, unsigned pattern, unsigned texture,
                      unsigned palette, bool sand) {
        Model model(gpu, cart.file(mesh), 0, texture, palette);
        auto clip = Resource{cart.file(motion)}.at(20).item(0);
        auto scroll = Resource{cart.file(pattern)}.at(20).item(0);
        if (clip.u16(4) != (sand ? 40 : 30) || scroll.u16(4) != clip.u16(4)) {
            throw std::runtime_error("Invalid funnel animation");
        }
        poses.reserve(clip.u16(4));
        constexpr unsigned parents[] = {0};
        auto [c, s] = fixedTurn(sand ? 0 : 0x800);
        for (unsigned t = 0; t < clip.u16(4); ++t) {
            Pose pose(Pose::View::Front);
            for (int v : {4096, 0, 0, 0, int(c), int(s), 0, -int(s), int(c)}) {
                pose.send(0x1a, v);
            }
            pose.animate(clip, t, parents, true);
            // Both surfaces use the same 64x64 repeating texture. The
            // NSBTA tracks hold a constant scale and signed S translation.
            for (unsigned i : {1u, 0u}) {
                // The sand clip lists the outer material first.
                auto transform = scroll.at(8).entry(sand ? 1 - i : i);
                int offset = std::int16_t(scroll.u16(transform.word(28) + 2 * t));
                int scale = int(transform.word(4));
                pose.send(0x10, 3);
                for (int value : {scale, 0, 0, 0, 0, int(transform.word(12)), 0, 0, 0, 0, 4096, 0,
                                  int(-std::int64_t(offset) * scale / 4), 0, 0, 4096}) {
                    pose.send(0x16, value);
                }
                pose.send(0x10, 2);
                auto material = model.mdl.at(model.mdl.word(8)).item(i, 4);
                pose.send(0x29, material.word(12) | 1);
                model.shape(pose, 0, i, 0, 0x40030000);
            }
            poses.push_back(cache.funnel(pose));
        }
    };
    if (hasWhirlpools) {
        funnel(whirlpool, FILE_ENEMY_WATERLAND_UZU_NSBMD, FILE_ENEMY_WATERLAND_UZU_NSBCA,
               FILE_ENEMY_WATERLAND_UZU_NSBTA, 0x79000, 0x16330, false);
    }
    if (hasTornadoes) {
        funnel(tornado, FILE_ENEMY_SAND_TORNADO_NSBMD, FILE_ENEMY_SAND_TORNADO_NSBCA, FILE_ENEMY_SAND_TORNADO_NSBTA,
               0x7a000, 0x16360, true);
    }
    // Both Cheep Cheeps animate at half speed. Sample the four joints
    // at load time, so each visible fish only selects a resident pose.
    if (swimmerScale) {
        using Path = Course::SwampPath;
        Model dossy(gpu, cart.file(FILE_ENEMY_DOSSY_NSBMD), 0, 0x70000, 0x15000);
        auto clips = Resource{cart.file(FILE_ENEMY_DOSSY_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0, 0, 3, 4, 0, 0, 0};
        swimPoses.reserve(4 * Path::frames);
        for (unsigned i = 0; i < 4; ++i) {
            auto clip = clips.item(i);
            for (unsigned t = 0; t < Path::frames; ++t) {
                Pose pose(Pose::View::Front);
                pose.animate(clip, t, parents, true);
                // mat_dossy mirrors both axes. Repeating the base
                // texture without the flips hides the eyes.
                dossy.shape(pose, 4, 0, 0, 0xf0000);
                auto mesh = cache.append(pose, float(swimmerScale) / Body::unit);
                mesh.yaw = true;
                swimPoses.push_back(mesh);
            }
        }
    }
    if (hasDrawbridge) {
        Resource data{cart.file(FILE_ENEMY_D_BRIDGE_NSBTX)};
        TextureBank bank(gpu, data.at(data.word(16)), 0x5b000, 0x14800);
        // ThreePartQuad draws both leaves from the same three textures.
        // The actor's horizontal scale mirrors the right leaf after rotation.
        constexpr int width = Stage::Drawbridge::length;
        unsigned base = cache.vertices.size(), first = cache.indices.size();
        cache.rectangle(base, bank.material(0, 0), 0, 0, 16, 16);
        cache.rectangle(base, bank.material(1, 0x10000), 16, 0, width - 16, 16);
        cache.rectangle(base, bank.material(2, 0), width - 16, 0, width, 16);
        bridgeLeaf = cache.finish({first, 0, {}}, base);
        bridgeLeaf.rotateZ = true;
    }
    if (hasCeilingSpinies) {
        auto data = unpack(cart.file(0x5eb).subspan(4));
        auto motion = unpack(cart.file(0x5ea).subspan(4));
        Model spiny(gpu, data, 0, 0x5ac00, 0x14500);
        auto clip = Resource{motion}.at(20).item(0);
        constexpr unsigned parents[]{0, 0, 0, 0, 0};
        ceilingWalk.resize(29);
        bakeClip(ceilingWalk, clip, Pose::View::Front, parents, true, [&](Pose &p) {
            spiny.shape(p, 0, 0, 0, 0xf0000);
            auto actor = cache.append(p, 1.f);
            actor.yaw = true;
            return actor;
        });
        auto shellData = unpack(cart.file(0x5ec).subspan(4));
        Model shell(gpu, shellData, 0, 0x5ae00, 0x14a00);
        Pose p(Pose::View::Front);
        p.send(0x13, 0);
        shell.shape(p, 0, 0, 0, 0xf0000);
        ceilingShell = cache.append(p, 1.f);
        ceilingShell.yaw = true;
    }
    if (hasMega) {
        // ContentObject shares one texture between the reveal and idle clips.
        auto data = unpack(cart.file(0x5a2).subspan(4));
        auto motion = unpack(cart.file(0x5a1).subspan(4));
        Model model(gpu, data, 0, 0x4c000, 0x15600);
        constexpr unsigned parents[]{0, 0, 1, 2, 3, 4};
        for (unsigned i = 0; i < megaMushroom.size(); ++i) {
            auto clip = Resource{motion}.at(20).item(i);
            auto &frames = megaMushroom[i];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Front, parents, true, [&](Pose &p) {
                model.shape(p, 3, 0, 0, 0xf0000);
                return cache.append(p, 0x700 / 4096.f);
            });
        }
    }
    if (hasBombs) {
        // LoadBombheiFiles uses compressed models. All three clips share a
        // single texture bank and the four matrix slots for the feet and key.
        auto data = unpack(cart.file(0x4d1).subspan(4));
        auto motion = unpack(cart.file(0x4d0).subspan(4));
        Model model(gpu, data, 0, 0x48000, 0x15000);
        constexpr unsigned parents[]{0, 0, 0, 0, 0, 0};
        // The model marks joint 1 as a billboard (SBC_BB). Bake one
        // camera-facing quad for the body. The eyes, fuse, key and
        // feet rotate with yaw. All materials use mirrored UV repeat.
        bombs = std::make_unique<BombPoses>();
        Pose body(Pose::View::Front);
        body.send(0x13, 0);
        model.shape(body, 0, 2, 0, 0xf0000);
        bombs->body = cache.append(body, 1.f);
        for (unsigned i = 0; i < bombs->parts.size(); ++i) {
            auto clip = Resource{motion}.at(20).item(i);
            auto &poses = bombs->parts[i];
            poses.resize(clip.u16(4));
            bakeClip(poses, clip, Pose::View::Front, parents, true, [&](Pose &p) {
                p.send(0x14, 1);
                auto centre = p.geometry.modelMatrix()[3];
                model.shape(p, 0, 1, 0, 0xf0000);
                for (unsigned slot = 1; slot < 4; ++slot) {
                    p.send(0x14, slot + 2);
                    p.send(0x13, slot);
                }
                model.shape(p, 0, 0, 0, 0xf0000);
                auto mesh = cache.append(p, 1.f);
                // Store the body offset with its corresponding pose.
                mesh.anchor = centre;
                mesh.yaw = true;
                return mesh;
            });
        }
        // Bombhei::DrawObject pitches about a pivot six pixels up.
        // Defeated flight has a fixed side view. Reorient one pose at load
        // time and reuse its indices with the ordinary rotating actor path.
        auto &flight = bombs->flight;
        flight = bombs->parts[1].front();
        auto mesh = cache.poses[flight.pose];
        unsigned base = cache.vertices.size();
        unsigned end = flight.pose + 1 == cache.poses.size() ? base : cache.poses[flight.pose + 1].baseVertex;
        for (unsigned i = mesh.baseVertex; i < end; ++i) {
            auto v = cache.vertices[i];
            auto &p = v.position;
            p = {p[2], p[1] - 6, -p[0], p[3]};
            cache.vertices.push_back(v);
        }
        mesh.baseVertex = base;
        flight.pose = cache.poses.size();
        cache.poses.push_back(mesh);
        flight.yaw = false;
        flight.rotateZ = true;
    }
    if (hasRide) {
        // The 45-degree facing is fixed. Bake it before fitting the
        // entire Wiggler behind the riders in the actor depth buffer.
        size_t firstVertex = cache.vertices.size();
        pathWiggler = std::make_unique<PathWigglerPoses>();
        Model head(gpu, cart.file(FILE_ENEMY_T_HEAD_NSBMD), 0, 0x52000, 0x17000);
        constexpr unsigned parents[]{0, 0};
        auto clip = Resource{cart.file(FILE_ENEMY_T_HANACHAN_HEAD_NSBCA)}.at(20).item(0);
        for (unsigned blink = 0; blink < 2; ++blink) {
            bakeClip(pathWiggler->head[blink], clip, Pose::View::Walker, parents, true, [&](Pose &p) {
                head.shape(p, 0, 0, 6);
                head.shape(p, 0, 1, blink ? 4 : 1);
                head.shape(p, 1, 3, 9);
                head.shape(p, 1, 2, 5);
                head.shape(p, 0, 4, 0);
                return cache.append(p, 1.25f);
            });
        }
        // The four body files share their TEX0 bank. Their billboards face
        // the camera while the body and markings use the actor's 45° turn.
        auto bank = Model::upload(gpu, cart.file(FILE_ENEMY_T_BODY01_NSBMD), 0x53000, 0x17400);
        constexpr unsigned ids[]{FILE_ENEMY_T_BODY01_NSBMD, FILE_ENEMY_T_BODY02_NSBMD, FILE_ENEMY_T_BODY03_NSBMD,
                                 FILE_ENEMY_T_BODY04_NSBMD};
        for (unsigned i = 0; i < 4; ++i) {
            Model model(cart.file(ids[i]), 0, bank);
            Pose p(Pose::View::Walker);
            p.send(0x13, 0);
            auto billboard = model.mdl.at(64).item(1, 0);
            p.send(0x1c, 0);
            p.send(0x1c, billboard.word(8));
            p.send(0x1c, billboard.word(12));
            for (int v : {2896, 0, 2896, 0, 4096, 0, -2896, 0, 2896}) {
                p.send(0x1a, v);
            }
            p.send(0x13, 1);
            model.shape(p, 1, 0, 0, 0x30000, 1);
            model.shape(p, 0, 2, 3);
            model.shape(p, 0, 1, 2);
            pathWiggler->body[i] = cache.append(p, i % 2 ? 1.f : 1.1875f);
        }
        for (auto &v : std::span(cache.vertices).subspan(firstVertex)) {
            v.position[2] *= 1.f / 16;
        }
    }
    if (hasWiggler) {
        // All four body models use identical TEX0 banks, with separate
        // joints and walking animations. Keep one copy of their packed
        // texture data, selectors and palettes across the whole course.
        wiggler = std::make_unique<WigglerPoses>();
        Model head(gpu, cart.file(FILE_ENEMY_HEAD_NSBMD), 0, 0x48000, 0x15000);
        auto body = Model::upload(gpu, cart.file(FILE_ENEMY_BODY01_NSBMD), 0x48800, 0x15300);
        constexpr unsigned headParents[]{0, 0};
        constexpr unsigned bodyParents[]{0, 0, 0, 2, 0, 4};
        constexpr unsigned bodyIds[]{FILE_ENEMY_BODY01_NSBMD, FILE_ENEMY_BODY02_NSBMD, FILE_ENEMY_BODY03_NSBMD,
                                     FILE_ENEMY_BODY04_NSBMD};
        constexpr unsigned clips[]{FILE_ENEMY_HANACHAN_NSBCA, FILE_ENEMY_HANACHAN_B1_NSBCA,
                                   FILE_ENEMY_HANACHAN_B2_NSBCA, FILE_ENEMY_HANACHAN_B3_NSBCA,
                                   FILE_ENEMY_HANACHAN_B4_NSBCA};
        for (unsigned part = 0; part < 5; ++part) {
            auto motions = Resource{cart.file(clips[part])}.at(20);
            std::optional<Model> segment;
            if (part) {
                segment.emplace(cart.file(bodyIds[part - 1]), 0, body);
            }
            for (unsigned state = 0; state < 3; ++state) {
                // Angry walking reuses the body walk with NSBTP frame 2.
                auto motion = motions.item(part && state == 2 ? 0 : state);
                auto &frames = wiggler->parts[part][state];
                frames.resize(state == 1 ? 8 : 20);
                if (part) {
                    bakeClip(frames, motion, Pose::View::Front, bodyParents, true, [&](Pose &p) {
                        segment->shape(p, 0, 1, state ? 4 : 3);
                        segment->shape(p, 1, 2, state ? 1 : 0, 0x30000, state ? 0 : 1);
                        segment->shape(p, 2, 0, 2);
                        auto mesh = cache.append(p, 1.f);
                        mesh.yaw = true;
                        return mesh;
                    });
                } else {
                    bakeClip(frames, motion, Pose::View::Front, headParents, true, [&](Pose &p) {
                        head.shape(p, 0, 0, state ? 7 : 5);
                        head.shape(p, 0, 1, state ? 3 : 1);
                        head.shape(p, 1, 3, 8);
                        head.shape(p, 1, 2, 4);
                        head.shape(p, 0, 4, 0);
                        auto mesh = cache.append(p, 1.f);
                        mesh.yaw = true;
                        return mesh;
                    });
                }
            }
        }
    }
    if (hasWeb) {
        web = std::make_unique<ScuttlePoses>();
        web->thread = cache.texturedRect({0, 0}, 1, 1, -0.5f, 0);
        web->thread.rotateZ = true;
        Model spider(gpu, cart.file(FILE_ENEMY_GASAGOSO_NSBMD), 0, 0x47800, 0x3800);
        auto clips = Resource{cart.file(FILE_ENEMY_GASAGOSO_NSBCA)}.at(20);
        constexpr unsigned parent[] = {0, 0, 0, 2, 0, 4, 0, 6, 0, 8};
        for (unsigned i = 0; i < 2; ++i) {
            auto clip = clips.item(i);
            auto &frames = web->clips[i];
            frames.reserve(clip.u16(4));
            for (unsigned t = 0; t < clip.u16(4); ++t) {
                Pose p(i ? Pose::View::Front : Pose::View::Walker);
                if (i) {
                    auto [c, s] = fixedTurn(0x3c00);
                    for (int v : {4096, 0, 0, 0, int(c), int(s), 0, -int(s), int(c)}) {
                        p.send(0x1a, v);
                    }
                }
                // WriteGasagosoNodeRotationX overrides the head joint after sampling.
                p.animate(clip, t, parent, true, nullptr, Pose::JointRoll{1, i ? -0x3000 : 0, true});
                spider.shape(p, 1, 0, 0);
                frames.push_back(cache.append(p, 2.f));
            }
        }
    }
    if (usedMorays.any() || hasBumper || hasShark) {
        sea = std::make_unique<SeaModels>();
    }
    if (hasBumper) {
        Model bubble(gpu, cart.file(FILE_ENEMY_W_AWA_NSBMD), 0, 0x7c800, 0x3600);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        bubble.shape(pose, 0, 0, 0);
        sea->bumper = cache.append(pose, 1.f);
    }
    if (hasShark) {
        Model shark(gpu, cart.file(FILE_ENEMY_HOJIRO_NSBMD), 0, 0x71000, 0x12500);
        auto clip = Resource{cart.file(FILE_ENEMY_HOJIRO_NSBCA)}.at(20).item(0);
        constexpr unsigned joints[] = {0, 0, 1, 0, 3, 4};
        sea->shark.resize(Stage::Shark::frames);
        bakeClip(sea->shark, clip, Pose::View::Flag, joints, true, [&](Pose &pose) {
            shark.shape(pose, 0, 1, 1);
            shark.shape(pose, 0, 0, 2);
            shark.shape(pose, 5, 2, 0);
            auto actor = cache.append(pose, 0x1666 / 4096.f);
            actor.rotateZ = true;
            return actor;
        });
    }
    if (usedMorays.any()) {
        // Both models reference the same TEX0 bank. Keep one copy of
        // the textures, compression selectors and palettes in VRAM.
        auto small = cart.file(FILE_ENEMY_MORAY_NSBMD);
        auto big = cart.file(FILE_ENEMY_MORAY_BIG_NSBMD);
        auto bank = Model::upload(gpu, small, 0x4f800, 0x3400);
        Model swimmer(small, 0, bank), giant(big, 0, bank);
        auto clips = Resource{cart.file(FILE_ENEMY_MORAY_NSBCA)}.at(20);
        auto chase = Resource{cart.file(FILE_ENEMY_MORAY_BIG_NSBCA)}.at(20).item(0);
        constexpr unsigned ids[] = {1, 5, 3, 4, 0};
        for (unsigned i = 0; i < std::size(ids); ++i) {
            if (!usedMorays[i]) {
                continue;
            }
            bool large = i == Stage::Moray::Chase;
            auto clip = large ? chase : clips.item(ids[i]);
            auto &mesh = large ? giant : swimmer;
            auto &frames = sea->clips[i];
            frames.reserve(clip.u16(4));
            for (unsigned t = 0; t < clip.u16(4); ++t) {
                Pose p(large || i == Stage::Moray::Swim ? Pose::View::Flag : Pose::View::Front);
                poseMoray(p, clip, t, large);
                mesh.shape(p, large ? 8 : 5, 1, 1);
                mesh.shape(p, large ? 11 : 5, 0, 0);
                frames.push_back(cache.append(p, 1.f));
            }
        }
    }
    if (hasSpinyFish) {
        Model model(gpu, cart.file(FILE_ENEMY_TOGEPUKU_NSBMD), 0, 0x6f000, 0x17000);
        auto clip = Resource{cart.file(FILE_ENEMY_TOGEPUKU_NSBCA)}.at(20).item(0);
        constexpr unsigned parent[] = {0, 0};
        spinyFish.resize(clip.u16(4));
        bakeClip(spinyFish, clip, Pose::View::Flag, parent, true, [&](Pose &pose) {
            model.shape(pose, 0, 2, 0, 0xf0000);
            model.shape(pose, 1, 1, 1, 0xf0000);
            model.shape(pose, 0, 0, 2, 0xf0000);
            auto draw = cache.append(pose, 2.f);
            draw.rotateZ = true;
            return draw;
        });
    }
    for (unsigned big : {0u, 1u}) {
        if (!fishPresent[big]) {
            continue;
        }
        auto id = big ? FILE_ENEMY_BIG_PUKUPUKU_NSBMD : FILE_ENEMY_PUKUPUKU_NSBMD;
        auto motionId = big ? FILE_ENEMY_BIG_PUKUPUKU_NSBCA : FILE_ENEMY_PUKUPUKU_NSBCA;
        Model model(gpu, cart.file(id), 0, big ? 0x68000 : 0x6a000, big ? 0x17800 : 0x17c00);
        auto clip = Resource{cart.file(motionId)}.at(20).item(0);
        auto &frames = fish[big];
        frames.resize(clip.u16(4));
        constexpr unsigned parent[] = {0, 0, 0, 0};
        bakeClip(frames, clip, Pose::View::Flag, parent, true, [&](Pose &pose) {
            if (!big) {
                model.shape(pose, 0, 1, 0, 0xf0000);
            }
            model.shape(pose, 0, 0, 0, 0xf0000);
            auto draw = cache.append(pose, big ? 0x4330 / 4096.f : 1.f);
            draw.rotateZ = big;
            return draw;
        });
    }
    if (bones) {
        Model skeleton(gpu, cart.file(FILE_ENEMY_KARON_BODY_NSBMD), 0, 0x46000, 0x7800);
        auto animation = Resource{cart.file(FILE_ENEMY_KARON_NSBCA)}.at(20);
        auto pose = [&](unsigned clip, unsigned frame, std::optional<Pose::JointRoll> roll = {}) {
            Pose p(Pose::View::Walker);
            constexpr unsigned parent[] = {0, 0, 0, 0, 3, 0, 5, 0, 7};
            p.animate(animation.item(clip), frame, parent, true, nullptr, roll);
            skeleton.shape(p, 4, 1, 0);
            skeleton.shape(p, 4, 0, 0);
            return cache.append(p, 0x1e00 / 4096.f);
        };
        for (unsigned i = 0; i < boneWalk.size(); ++i) {
            boneWalk[i] = pose(2, i * 30 / boneWalk.size());
        }
        for (unsigned i = 0; i < boneFall.size(); ++i) {
            boneFall[i] = pose(0, 6 + 14 * i);
        }
        if (largeBones) {
            // WriteKaronNodeRotationZ replaces only joint 3. Walk and
            // collapse reuse the regular ranges with instance scaling.
            boneShake.resize(DryBones::shakePoses);
            // Only bake reachable angles. A restomp starts the first
            // downswing at the current angle. Once it reaches its limit
            // it rejoins the normal sequence, even on repeated stomps.
            DryBones cycle;
            cycle.mNodeAngleIndex = 0;
            while (cycle.shaking()) {
                auto restart = cycle;
                restart.mNodeAngleIndex = 0;
                do {
                    auto &mesh = boneShake.at(restart.shakePose());
                    if (!mesh.count) {
                        mesh = pose(2, 0, Pose::JointRoll{3, restart.mNodeAngle});
                    }
                    restart.advanceShake();
                } while (!restart.mNodeAngleIndex);
                cycle.advanceShake();
            }
        }
    }
    auto wave = Resource{cart.file(FILE_ENEMY_OBJ_GOAL_FLAG_NSBCA)}.at(20).item(0);
    for (unsigned kind = 0; kind < 2; ++kind) {
        auto file = kind ? FILE_ENEMY_OBJ_GOAL_FLAGR_NSBMD : FILE_ENEMY_OBJ_GOAL_FLAG_NSBMD;
        Model banner(gpu, cart.file(file), 0, Cache::flagBase + kind * 0x800, 0x6800 + kind * 0x200);
        for (unsigned i = 0; i < flag[kind].size(); ++i) {
            Pose p(Pose::View::Flag);
            constexpr unsigned parent[] = {0, 0, 1, 2, 3, 4};
            p.animate(wave, 4 * i, parent);
            banner.shape(p, 1, 0, 0, 0);
            flag[kind][i] = cache.append(p, 0xb30 / 4096.f);
        }
    }
    if (frames) {
        // KaitenWaku draws the stationary backing separately. The two
        // faces share a texture and our projected quad is double sided.
        auto plane = [&](unsigned file, unsigned texture, unsigned palette) {
            Model model(gpu, cart.file(file), 0, texture, palette);
            Pose p(Pose::View::Front);
            p.send(0x13, 0);
            model.shape(p, 0, 0, 0);
            return cache.append(p, 1.f);
        };
        // In World 3 both sizes and the climbers are resident. Fit the
        // two 512-byte quads after the spark arcs and their palettes
        // after the climbers, leaving the linked reef textures intact.
        bool shared = strips || climbers;
        netFrame = plane(FILE_ENEMY_I_WAKU_S_NSBMD, shared ? 0x6d400 : 0x6b000, shared ? 0x17f40 : 0x17e00);
        netFrame.yaw = true;
        netBacking = plane(FILE_ENEMY_I_KUROWAKU_NSBMD, shared ? 0x6d600 : 0x6e000, shared ? 0x17f60 : 0x17f00);
    }
    if (strips) {
        // One resident strip, split at the pivot to match the two DS
        // quads. Vulkan projects its six vertices from the turn alone.
        Resource image{cart.file(FILE_ENEMY_I_KAITEN_AMI_NSBTX)};
        TextureBank wire(gpu, image.at(image.word(16)), 0x6b000, 0x17e00);
        auto m = wire.material(0, 0);
        unsigned base = cache.vertices.size();
        panel.first = cache.indices.size();
        for (int x : {-96, 0, 96}) {
            for (int y : {32, -32}) {
                cache.vertices.push_back(
                    {{float(x), float(y), 0, 1}, float(96 + x), float(32 - y), 0xffffffffu, m.texture, m.palette});
            }
        }
        for (auto i : {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5}) {
            cache.indices.push_back(g3::Index(i));
        }
        panel = cache.finish(panel, base);
        panel.yaw = panel.curved = true;
    }
    if (climbers) {
        // Both colours and both sides share the four patrol clips.
        // Upload one indexed texture. Vulkan rotates each instance and
        // selects its 16-colour bank without a second set of vertices.
        Model climber(gpu, cart.file(FILE_ENEMY_NET_NOKONOKO_NSBMD), 0, 0x6e000, 0x17f00);
        auto clips = Resource{cart.file(FILE_ENEMY_NET_NOKONOKO_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0, 0, 3, 4, 5, 3, 7, 8, 3, 3, 11, 12, 13, 11, 15, 16, 11, 18};
        constexpr unsigned joints[] = {4, 3, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19};
        constexpr unsigned animations[] = {1, 0, 2, 3}; // Traverse, Climb, Windup, Jump
        static_assert(std::size(animations) == std::size(Stage::NetKoopa::frames));
        for (unsigned m = 0; m < netKoopa.size(); ++m) {
            auto &poses = netKoopa[m];
            poses.resize(Stage::NetKoopa::frames[m]);
            auto clip = clips.item(animations[m]);
            bakeClip(poses, clip, Pose::View::Front, parents, false, [&](Pose &p) {
                // The UVs extend outside the image. Mirrored repetition
                // keeps the cutout texels at the tips of the limbs transparent.
                climber.shape(p, 10, 1, 0, 0xf0000);
                // The articulated body restores the model's compact matrix
                // slots. Each destination precedes the joint it copies.
                for (unsigned j = 0; j < std::size(joints); ++j) {
                    p.send(0x14, joints[j]);
                    p.send(0x13, j);
                }
                climber.shape(p, 19, 0, 0, 0xf0000);
                auto draw = cache.append(p, 1.f);
                draw.yaw = true;
                return draw;
            });
        }
    }
    if (hasSparks) {
        Model ball(gpu, cart.file(FILE_ENEMY_BILIKYU_NSBMD), 0, 0x6d000, 0x17e20);
        Pose pose(Pose::View::Front);
        constexpr unsigned bones[] = {0, 0, 1, 1, 1};
        pose.animate(Resource{cart.file(FILE_ENEMY_BILIKYU_NSBCA)}.at(20).item(0), 0, bones);
        ball.shape(pose, 1, 0, 0, 0);
        ball.shape(pose, 1, 1, 0, 0);
        spark = cache.append(pose, 1.f);
        Resource discharge{cart.file(FILE_ENEMY_ELEC_NSBMD)};
        TextureBank arcs(gpu, discharge.at(discharge.word(20)), 0x6d200, 0x17ea0);
        for (unsigned i = 0; i < electricity.size(); ++i) {
            unsigned base = cache.vertices.size();
            g3::Actor a{unsigned(cache.indices.size()), 0, {}};
            cache.rectangle(base, arcs.material(i, 0), -16, -16, 16, 16);
            electricity[i] = cache.finish(a, base);
        }
    }
    if (cannons || hasBellows) {
        Resource root{cart.file(0x6f9)};
        TextureBank bank(gpu, root.at(root.word(16)), 0x4d000, 0xc000);
        if (hasBellows) {
            cannon = cache.pipe(bank);
        }
        if (cannons) {
            bentPipes.reserve(maxBend + 1);
            bentPipes.push_back(cache.pipe(bank, 64));
            for (int i = 1; i <= maxBend; ++i) {
                bentPipes.push_back(cache.bentPipe(bank, i));
            }
        }
    }
    if (hasBellows) {
        // Reuse the spring vertex path. The end plates translate while
        // the six folds compress, all in one resident draw.
        Model bellows(gpu, cart.file(FILE_ENEMY_OBJ_BELLOWS_NSBMD), 0, 0x12500, 0x7700);
        Pose p(Pose::View::Front);
        for (int joint = 0; joint < 5; ++joint) {
            p.send(0x13, joint);
        }
        // The joint weights below depend on the original vertex order.
        bellows.bind(p, 0, 0, 0xf0000);
        p.geometry.fifo(bellows.commands(0));
        auto mesh = p.geometry.frame();
        if (mesh.vertices.size() != 32) {
            throw std::runtime_error("Unexpected bellows joint layout");
        }
        unsigned base = cache.vertices.size(), first = cache.indices.size();
        for (unsigned i = 0; i < mesh.vertices.size(); ++i) {
            auto v = mesh.vertices[i];
            auto [x, y, z, w] = v.position;
            float weight = i < 4 ? 1.f : i >= 28 ? 0.f : x / 24.f;
            float height = i < 4 ? 28 + x : i >= 28 ? (i < 30 ? 0.f : 4.f) : x + 4.f;
            v.position = {-y, height, z, weight};
            cache.vertices.push_back(v);
        }
        cache.indices.insert(cache.indices.end(), mesh.indices.begin(), mesh.indices.end());
        pump = cache.finish({first, 0, {}}, base);
        pump.spring = true;
        Model stopper(gpu, cart.file(FILE_ENEMY_OBJ_CORK_NSBMD), 0, 0x12600, 0x7760);
        Pose cap(Pose::View::Front);
        cap.send(0x13, 0);
        stopper.shape(cap, 0, 0, 0, 0xf0000);
        cork = cache.append(cap, 1.f);
        cork.rotateZ = true;
    }
    if (doors) {
        auto data = unpack(cart.file(FILE_ENEMY_W_TOBIRA_NSBMD).subspan(4));
        Model panel(gpu, data, 0, 0x4c000, 0x7e00);
        auto motionData = unpack(cart.file(0x600).subspan(4));
        auto animation = Resource{motionData}.at(20);
        for (unsigned j : {0, 1}) {
            auto clip = animation.item(j);
            auto &frames = j ? doorClose : doorOpen;
            for (unsigned i = 0; i < frames.size(); ++i) {
                Pose p(Pose::View::Front);
                constexpr unsigned parent[] = {0, 0, 1};
                p.animate(clip, i, parent);
                // The jamb uses the root. The display list restores
                // matrix 1 for the panel, animated by joint 2.
                p.send(0x14, 2);
                p.send(0x13, 1);
                panel.shape(p, 0, 0, 0, 0xf0000);
                frames[i] = cache.append(p, 1.f);
            }
        }
    }
    if (fight || maskedFight || bridgeFight || bossDoor || thunderFight || kuriboFight || wormFight || waterFight ||
        peteyFight || tankFight) {
        arena = std::make_unique<Arena>();
        auto data = unpack(cart.file(FILE_ENEMY_W_TOBIRA_B_NSBMD).subspan(4));
        Model panel(gpu, data, 0, 0x50000, 0xd000);
        auto motionData = unpack(cart.file(FILE_ENEMY_W_TOBIRA_B_NSBCA).subspan(4));
        for (unsigned j : {0, 1}) {
            auto clip = Resource{motionData}.at(20).item(j);
            auto &frames = j ? arena->close : arena->open;
            for (unsigned i = 0; i < frames.size(); ++i) {
                Pose p(Pose::View::Front);
                constexpr unsigned parent[] = {0, 0, 1, 2, 1, 4};
                p.animate(clip, i, parent);
                // The jamb restores joint 1 via slot 0. The leaves
                // start on joint 5 and restore joint 3 via slot 1.
                p.send(0x14, 1);
                p.send(0x13, 0);
                p.send(0x14, 3);
                p.send(0x13, 1);
                panel.shape(p, 5, 0, 0, 0xf0000);
                frames[i] = cache.append(p, 1.f);
            }
        }
    }
    if (fight || maskedFight || bridgeFight || thunderFight || kuriboFight || wormFight || waterFight || peteyFight ||
        tankFight) {
        Model rival(gpu, cart.file(FILE_ENEMY_KOOPA_JR_NSBMD), 0, 0x51000, 0xe000);
        auto clips = Resource{cart.file(FILE_ENEMY_KOOPAJR_NSBCA)}.at(20);
        bool mask = false;
        auto sample = [&](unsigned clip, unsigned key) {
            Pose p(Pose::View::Walker);
            constexpr unsigned parent[] = {0, 0, 1, 2, 0, 4, 5, 0, 7, 7, 0, 10, 11, 0, 13, 14, 0, 0};
            p.animate(clips.item(clip), key, parent, true);
            rival.shape(p, 12, 0, 0);
            // Visibility frames 0 and 1 select the bib and mask
            // respectively. Frame 2 hides both inside the shell.
            if (clip != 19 || key < 6) {
                rival.shape(p, mask ? 8 : 17, mask ? 1 : 2, 0);
            }
            return cache.append(p, 1.f);
        };
        auto bake = [&](auto &frames, unsigned clip) {
            unsigned last = clips.item(clip).u16(4) - 1;
            for (unsigned i = 0; i < frames.size(); ++i) {
                frames[i] = sample(clip, (i * last + (frames.size() - 1) / 2) / (frames.size() - 1));
            }
        };
        auto prepare = [&](BossPoses &poses) {
            bake(poses.run, 7);
            bake(poses.intro, 14);
            bake(poses.hurt, 8);
            bake(poses.guard, 19);
            bake(poses.defeat, 12);
            bake(poses.recover, 13);
            bake(poses.launch, 15);
            poses.flight = sample(16, 12);
        };
        if (fight) {
            prepare(*arena);
        } else if (bridgeFight || thunderFight || kuriboFight || wormFight || waterFight || peteyFight || tankFight) {
            bake(arena->run, 7);
        }
        if (maskedFight) {
            mask = true;
            maskedBoss = std::make_unique<MaskedBoss>();
            prepare(*maskedBoss);
            bake(maskedBoss->windup, 5);
            bake(maskedBoss->hold, 6);
            bake(maskedBoss->toss, 4);
        }
        if (reunion) {
            clips = Resource{cart.file(FILE_ENEMY_KOOPAJR_DEMO_LAST_NSBCA)}.at(20);
            for (unsigned k = 0; k < reunion->junior.size(); ++k) {
                if (clips.item(k).u16(4) != fc::juniorFrames[k]) {
                    throw std::runtime_error("Unexpected pot scene");
                }
                auto &frames = reunion->junior[k];
                for (unsigned i = 0; i < fc::juniorFrames[k]; i += 3) {
                    mask = k == 4 && i >= 9;
                    frames.push_back(sample(k, i));
                }
            }
        }
    }
    if (wormFight) {
        mummy = std::make_unique<Mummy>();
        auto clips = Resource{cart.file(FILE_ENEMY_SAND_WORM_NSBCA)}.at(20);
        Model worm(gpu, cart.file(FILE_ENEMY_SAND_WORM_NSBMD), 0, 0x5c400, 0x16c00);
        // Use the model's stored joint slots. A pose combines all visible
        // shapes into one indexed actor. The attack and damage clips can
        // reuse the same compressed selectors, textures and palettes.
        for (auto index :
             {SandWorm::Idle, SandWorm::Attack, SandWorm::Appear, SandWorm::Damage, SandWorm::Hide, SandWorm::Dead}) {
            auto clip = clips.item(index);
            auto &poses = mummy->poses[index];
            unsigned length = clip.u16(4);
            poses.reserve(length);
            for (unsigned i = 0; i < length; ++i) {
                Pose p(Pose::View::Walker);
                p.animate(clip, i, wormParents, true);
                worm.shape(p, 6, 0, 3, 0, 2);
                worm.shape(p, 6, 1, 2, 0, 0);
                // Put the trailing segments last so VIS0 can trim the
                // final pose without a second mesh or another draw.
                constexpr unsigned joints[]{5, 10, 11, 12};
                std::array<unsigned, 5> ends;
                bool finalPose = index == SandWorm::Dead && i + 1 == length;
                if (finalPose) {
                    ends[0] = p.geometry.frame().indices.size();
                }
                for (unsigned j = 0; j < std::size(joints); ++j) {
                    unsigned joint = joints[j];
                    unsigned shape = j == 0 ? 2 : j * 2 + 3;
                    worm.shape(p, joint, shape, 0, 0x30000, 1);
                    p.environmentMap(16);
                    worm.shape(p, joint, shape + 1, 1, 0x80030000, 3);
                    if (!j) {
                        worm.shape(p, 5, 4, 3, 0, 2);
                    }
                    if (finalPose) {
                        ends[j + 1] = p.geometry.frame().indices.size();
                    }
                }
                if (finalPose) {
                    auto vis = Resource{cart.file(FILE_ENEMY_SAND_WORM_NSBVA)}.at(20).item(0);
                    if (vis.u16(4) != 6 || vis.u16(6) != std::size(wormParents)) {
                        throw std::runtime_error("Invalid sand worm visibility track");
                    }
                    for (unsigned f = 1; f <= mummy->defeatCounts.size(); ++f) {
                        auto visible = [&](unsigned joint) {
                            unsigned bit = f * vis.u16(6) + joint;
                            return vis.range(12 + bit / 8, 1)[0] & (1u << (bit % 8));
                        };
                        unsigned parts = 0;
                        for (unsigned joint : joints) {
                            parts += bool(visible(joint));
                        }
                        mummy->defeatCounts[f - 1] = ends[parts];
                    }
                }
                poses.push_back(cache.append(p, 1.f));
            }
        }
    }
    if (thunderFight || kuriboFight || wormFight || waterFight || peteyFight || tankFight) {
        Model key(gpu, cart.file(FILE_ENEMY_KOOPA_KEY_NSBMD), 0, 0x5ce00, 0x17600);
        Pose drop(Pose::View::Front);
        drop.send(0x13, 0);
        key.shape(drop, 0, 0, 0);
        castleKey = cache.append(drop, 4.5f);
        castleKey.yaw = true;
    }
    if (wormFight) {
        Model rock(gpu, cart.file(FILE_ENEMY_I_SANDOBOSS_ISHI_NSBMD), 0, 0x5cf00, 0x17700);
        Pose shot(Pose::View::Front);
        shot.send(0x13, 0);
        rock.shape(shot, 0, 0, 0);
        mummy->rock = cache.append(shot, 1.f);
    }
    if (bridgeFight) {
        bridge = std::make_unique<Bridge>();
        // Compressed material and selectors stay in the second DS bank.
        // Only bake the samples used by this variant, once at level load.
        constexpr unsigned parent[] = {0, 0, 1, 2, 0, 4, 5, 0, 7, 8, 9, 7, 11, 12, 7, 14, 0, 16};
        std::optional<Model> skeleton;
        if (firstBridge || dryFight) {
            skeleton.emplace(gpu, cart.file(FILE_ENEMY_BONEKOOPA_NSBMD), 0, 0x58000, 0x12400);
        }
        auto skeletalPose = [&](Resource clip, unsigned frame) {
            Pose p;
            p.animate(clip, frame, parent, true);
            skeleton->shape(p, 14, 1, 1);
            skeleton->shape(p, 15, 0, 0);
            skeleton->shape(p, 7, 2, 0);
            return cache.append(p, 1.25f);
        };
        if (firstBridge || reunion) {
            Model body(gpu, cart.file(FILE_ENEMY_KOOPA_NEW_NSBMD), 0, 0x54000, 0x10000);
            auto clips = Resource{cart.file(FILE_ENEMY_KOOPA_NEW_NSBCA)}.at(20);
            auto sample = [&](unsigned index, unsigned frame) {
                Pose p;
                p.animate(clips.item(index), frame, parent, true);
                body.shape(p, 9, 0, 0);
                body.shape(p, 14, 1, 1);
                return cache.append(p, 1.25f);
            };
            auto bake = [&](auto &frames, unsigned index) {
                unsigned last = clips.item(index).u16(4) - 1;
                for (unsigned i = 0; i < frames.size(); ++i) {
                    frames[i] = sample(index, i * last / (frames.size() - 1));
                }
            };
            bridge->idle = sample(0, 0);
            bake(bridge->walk, 1);
            if (firstBridge) {
                bake(bridge->roar, 15);
            }
            if (reunion) {
                bake(reunion->roar, 16);
            }
            bake(bridge->breathe, 6);
            bake(bridge->jump, 8);
            bake(bridge->defeat, 11);
            if (firstBridge) {
                bake(bridge->rise, 12);
                // Both models share the skeleton. The second one separates
                // the eyes and the last body strip into their own shapes.
                auto finalClip = Resource{cart.file(FILE_ENEMY_BONEKOOPA2_NSBCA)}.at(20).item(0);
                for (unsigned i = 0; i < bridge->bones.size(); ++i) {
                    bridge->bones[i] = skeletalPose(finalClip, i * (finalClip.u16(4) - 1) / (bridge->bones.size() - 1));
                }
            }
        }
        if (reunion) {
            Model pot(gpu, cart.file(FILE_ENEMY_POT_NSBMD), 0, 0x4a200, 0x14e30);
            auto clips = Resource{cart.file(FILE_ENEMY_POT_NSBCA)}.at(20);
            constexpr unsigned potParents[] = {0, 0, 1};
            for (unsigned i = 0; i < reunion->pot.size(); ++i) {
                auto clip = clips.item(i);
                if (clip.u16(4) != fc::potFrames[i]) {
                    throw std::runtime_error("Unexpected pot animation");
                }
                auto &poses = reunion->pot[i];
                poses.resize(fc::potFrames[i]);
                bakeClip(poses, clip, Pose::View::Front, potParents, true, [&](Pose &p) {
                    pot.shape(p, 2, 0, 0);
                    return cache.append(p, 1.f);
                });
            }
            // The face and compressed costume need separate free ranges
            // when all 49 courses are resident. Selectors start at 0x34100.
            auto data = cart.file(FILE_ENEMY_PEACH_NSBMD);
            Resource file{data};
            Model peach(data, 0, TextureBank(gpu, file.at(file.word(20)), 0x2d000, 0xf510, 0x48200));
            auto scenes = Resource{cart.file(FILE_ENEMY_PEACH_NSBCA)}.at(20);
            constexpr unsigned parents[] = {0, 0, 1, 2, 3, 1, 5, 6, 1, 8, 9, 1, 11, 12, 13, 11, 15, 16, 11, 18, 19};
            for (unsigned k : {0, 1, 2, 3, 6, 7, 8, 9, 10, 11}) {
                auto clip = scenes.item(k);
                for (unsigned i = 0; i < clip.u16(4); i += 4) {
                    Pose p(Pose::View::Walker);
                    p.animate(clip, i, parents, true);
                    peach.shape(p, 11, 0, 0);
                    peach.shape(p, 18, 1, 1, 0x30000, 0);
                    reunion->peach[k].push_back(cache.append(p, 1.f));
                }
            }
        }
        if (dryFight) {
            dry = std::make_unique<Dry>();
            auto clips = Resource{cart.file(FILE_ENEMY_BONEKOOPA_NSBCA)}.at(20);
            auto bake = [&](auto &frames, unsigned index) {
                auto clip = clips.item(index);
                for (unsigned i = 0; i < frames.size(); ++i) {
                    frames[i] = skeletalPose(clip, i * (clip.u16(4) - 1) / (frames.size() - 1));
                }
            };
            bake(dry->walk, 1);
            bake(dry->roar, 15);
            bake(dry->breathe, 6);
            bake(dry->jump, 7);
            bake(dry->defeat, 10);
            bake(dry->toss, 16);
        }
        if (dry || reunion) {
            // Both encounters reference bone1 through bone4. A linked
            // run keeps one texture and one pose per distinct piece.
            constexpr unsigned bases[] = {0x4200, 0x4300, 0x4400, 0x5200, 0x5800, 0x4aa00};
            for (unsigned i = dry ? 0 : 1; i < (reunion ? 6u : 5u); ++i) {
                Model piece(gpu, cart.file(FILE_ENEMY_BONE0_NSBMD + i), 0, bases[i], 0xd100 + i * 0x40);
                Pose pose(Pose::View::Front);
                pose.send(0x13, 0);
                piece.shape(pose, 0, 0, 0);
                if (i == 3) {
                    piece.shape(pose, 0, 1, 1);
                }
                auto mesh = cache.append(pose, 1.f);
                mesh.rotateZ = true;
                if (dry && i < 5) {
                    dry->pieces[i] = mesh;
                }
                if (reunion && i > 0) {
                    reunion->pieces[i - 1] = mesh;
                }
            }
        }
        Model flame(gpu, cart.file(FILE_ENEMY_KOOPAFIRE1_NSBMD), 0, 0x57000, 0x11800);
        Pose fire(Pose::View::Front);
        fire.send(0x13, 0);
        flame.shape(fire, 0, 0, 0);
        bridge->flame = cache.append(fire, 1.f);

        // TileClearSwitch draws entries 9, 10 and 11 from the cartridge
        // OBJ bank. The three states are 32x32, 32x16 and 16x16.
        auto buttons = unpack(cart.file(0x6b9));
        auto button = [&](unsigned first, unsigned width, unsigned height) {
            auto attr = cache.sprite(gpu, buttons, first * 128, height, width);
            return cache.quad(attr, (Cache::switchPalette - Cache::paletteBase) / 1024, height, -int(width) / 2);
        };
        bridge->button = {button(21, 32, 32), button(29, 32, 16), button(33, 16, 16)};
    }
    if (checkpoints) {
        Model marker(gpu, cart.file(FILE_ENEMY_S_FLAG_NSBMD), 0, 0x4a000, 0x7c00);
        auto clip = Resource{cart.file(FILE_ENEMY_S_FLAG_NSBCA)}.at(20).item(0);
        for (unsigned i = 0; i < checkpoint.size(); ++i) {
            Pose p(Pose::View::Front);
            constexpr unsigned parent[] = {0, 0, 1, 2};
            p.animate(clip, i, parent);
            // The S_FLAG display list numbers the three non-root
            // joints from zero. Remap the stack before reading it.
            for (unsigned j = 0; j < 3; ++j) {
                p.send(0x14, j + 1);
                p.send(0x13, j);
            }
            marker.shape(p, 3, 0, 0, 0xf0000);
            checkpoint[i] = cache.append(p, 1.f);
        }
    }
    if (chute) {
        // Four covers share the same textured mesh. Rotate the authored
        // face onto the floor at load time. Texture and palette orders
        // differ for the two sides of this model.
        Model lid(gpu, cart.file(FILE_ENEMY_M_HOLE_NSBMD), 0, 0x5e000, 0x15000);
        Pose p(Pose::View::Front);
        for (int v : {4096, 0, 0, 0, 0, -4096, 0, 4096, 0}) {
            p.send(0x1a, v);
        }
        p.send(0x13, 0);
        lid.shape(p, 0, 0, 0, 0x80030000);
        lid.shape(p, 0, 1, 1, 0x80030000, 2);
        lid.shape(p, 0, 2, 3);
        lid.shape(p, 0, 3, 2, 0x80030000, 1);
        manhole = cache.append(p, 1.f);
        // Centre the top edge at the hinge for actor.vert.
        Model flap(gpu, cart.file(FILE_ENEMY_W_BEN_NSBMD), 0, 0x5e400, 0x15200);
        Pose q(Pose::View::Front);
        q.send(0x13, 0);
        flap.shape(q, 0, 0, 0);
        auto base = cache.vertices.size();
        gate = cache.append(q, 1.f);
        gate.rotateZ = true;
        for (auto &v : std::span(cache.vertices).subspan(base)) {
            v.position[0] = -v.position[0];
            v.position[1] -= 24;
        }
    }
    bool hasWater = std::ranges::any_of(surfaces, [](auto pool) { return pool; });
    if (chute || hasBats || dunes || groundPlants || hasWater || waterSwitch || sandRoom || redRoom) {
        sewer = std::make_unique<Sewer>();
        if (dunes) {
            sewer->dune = cache.dune(gpu, cart.file(FILE_ENEMY_I_SUNA_NSBTX), dunes);
        }
        if (hasBarrels) {
            // Spin the cylinder around its local Y axis and lay it on
            // its side in actor.vert. All five share the same mesh.
            Model model(gpu, cart.file(FILE_ENEMY_BARREL_NSBMD), 0, 0x4000, 0x1a00);
            Pose pose(Pose::View::Front);
            pose.send(0x13, 0);
            model.shape(pose, 0, 0, 0, 0xf0000);
            sewer->barrel = cache.append(pose, 1.f);
            sewer->barrel.yaw = sewer->barrel.swapAxes = true;
        }
        if (hasWater) {
            sewer->surface = cache.water(gpu, cart.file(FILE_ENEMY_SUIMEN_TEXANIM1_NSBTX), surfaces, sewer->submerged);
        }
        // The castle can load on its own without a water room.
        if (auto *switchRoom = waterSwitch ? waterSwitch : sandRoom ? sandRoom : redRoom) {
            Cache::switchColors(gpu, unpack(cart.file(switchRoom->enemyPalette)), Cache::sewerPalette);
            // Block::DrawObject uses entries 6..8. The last state occupies
            // only the upper half of its 16x16 source tile.
            auto buttons = unpack(cart.file(0x6b9));
            constexpr auto palette = (Cache::sewerPalette - Cache::paletteBase) / 1024;
            auto bake = [&](auto &frames, unsigned first) {
                frames = {cache.quad(cache.sprite(gpu, buttons, first * 128, 32), palette, 32),
                          cache.quad(cache.sprite(gpu, buttons, (first + 4) * 128), palette),
                          cache.quad(cache.sprite(gpu, buttons, (first + 6) * 128), palette, 8, -8, false, 8)};
            };
            if (waterSwitch || sandRoom) {
                bake(sewer->button, 14);
            }
            if (hasBlueSwitch) {
                // The linked run fills the shared sprite bank. Keep the
                // three P Switch images beside the post texture in slot 0.
                auto next = cache.spriteBase;
                cache.spriteBase = 0xd800;
                bake(sewer->blueButton, 0);
                cache.spriteBase = next;
            }
            if (redRoom) {
                bake(sewer->redButton, 7);
            }
        }
    }
    if (hasBats) {
        // The hanging and flying meshes use different skeletons. Bake a
        // small set of poses once. Yaw stays in the instance for actor.vert.
        Model perch(gpu, cart.file(FILE_ENEMY_BASABASA_WAIT_NSBMD), 0, 0x5e800, 0x15400);
        Model flight(gpu, cart.file(FILE_ENEMY_BASABASA_NSBMD), 0, 0x5e900, 0x15500);
        auto rest = Resource{cart.file(FILE_ENEMY_BASABASA2_NSBCA)}.at(20).item(0);
        auto flapClip = Resource{cart.file(FILE_ENEMY_BASABASA_NSBCA)}.at(20).item(0);
        auto bat = [&](bool hanging, int pitch, unsigned frame) {
            Pose pose(Pose::View::Front);
            auto [c, sn] = fixedTurn(pitch);
            for (int v : {0, 8 * Body::unit, 0}) {
                pose.send(0x1c, v);
            }
            for (int v : {4096, 0, 0, 0, int(c), int(sn), 0, -int(sn), int(c)}) {
                pose.send(0x1a, v);
            }
            for (int v : {0, -8 * Body::unit, 0}) {
                pose.send(0x1c, v);
            }
            if (hanging) {
                constexpr unsigned parent[] = {0, 0, 1, 1, 3, 3};
                pose.animate(rest, frame, parent, true);
                perch.shape(pose, 2, 0, 0);
                perch.shape(pose, 1, 3, 0);
                perch.shape(pose, 4, 1, 0);
                perch.shape(pose, 5, 2, 0);
            } else {
                constexpr unsigned parent[] = {0, 0, 0, 0, 0, 0};
                pose.animate(flapClip, frame, parent, true);
                flight.shape(pose, 0, 3, 0);
                for (unsigned i = 0; i < 3; ++i) {
                    flight.shape(pose, 3 + i, i, 0);
                }
            }
            auto mesh = cache.append(pose, 1.f);
            mesh.yaw = true;
            return mesh;
        };
        for (unsigned i = 0; i < sewer->perch.size(); ++i) {
            sewer->perch[i] = bat(true, 0x8000, i * 10);
        }
        for (unsigned i = 0; i < sewer->bank.size(); ++i) {
            sewer->bank[i] = bat(false, (i + 1) * 0x1000, (8 - i) * 3 / 2);
        }
        for (unsigned i = 0; i < sewer->flight.size(); ++i) {
            sewer->flight[i] = bat(false, 0, i * 3);
        }
    }
    if (groundPlants) {
        Model jaw(gpu, cart.file(FILE_ENEMY_PAKKUN_NSBMD), 0, 0x5ec00, 0x15600);
        auto clips = Resource{cart.file(FILE_ENEMY_PAKKUN_NSBCA)}.at(20);
        auto bake = [&](Resource clip, unsigned frame) {
            Pose pose(Pose::View::Front);
            pose.animate(clip, frame, plantParents, true);
            // The single display list restores joints from the matrix
            // stack. Its two mouth joints follow a blended neck envelope.
            for (unsigned slot : {8u, 7u}) {
                pose.send(0x14, slot - 1);
                pose.send(0x13, slot);
            }
            // NODEMIX slot 6 uses 3/4 joint 5 and 1/4 joint 4, each
            // transformed by its inverse bind matrix (12 + 9 words).
            auto bind = jaw.mdl.at(jaw.mdl.word(16));
            std::array<float, 12> stem{};
            for (unsigned joint : {5u, 4u}) {
                pose.send(0x14, joint);
                for (unsigned k = 0; k < stem.size(); ++k) {
                    pose.send(0x19, bind.word(4 * (21 * joint + k)));
                }
                const auto &transform = pose.geometry.modelMatrix();
                for (unsigned k = 0; k < stem.size(); ++k) {
                    stem[k] += transform[k / 3][k % 3] * (joint == 5 ? 0.75f : 0.25f);
                }
            }
            for (float v : stem) {
                pose.send(0x17, int(v * Body::unit));
            }
            pose.send(0x13, 6);
            jaw.shape(pose, 7, 0, 0);
            auto mesh = cache.append(pose, 1.125f);
            mesh.yaw = true;
            return mesh;
        };
        for (unsigned i = 0; i < sewer->plant.size(); ++i) {
            sewer->plant[i] = bake(clips.item(0), i * 3);
        }
        if (shootingPlants) {
            sewer->shooting.reserve((GroundPlant::cycleFrames + 2) / 3);
            for (unsigned i = 0; i < GroundPlant::cycleFrames; i += 3) {
                bool attacking = i < GroundPlant::attackFrames;
                sewer->shooting.push_back(
                    bake(clips.item(attacking ? 2 : 3), attacking ? i : i - GroundPlant::attackFrames));
            }
        }
    }
    if (chute) {
        // The vertical, horizontal and diagonal signs share OBJ palette 3.
        auto signs = unpack(cart.file(0x69c));
        for (unsigned i = 0; i < arrows.size(); ++i) {
            arrows[i] = cache.quad(cache.sprite(gpu, signs, i * 1024, 32, 32), 3, 32, -16, false, 16);
            arrows[i].rotateZ = true;
        }
    }
    // One mesh and texture for all platform angles and instances.
    {
        Model seesaw(gpu, cart.file(FILE_ENEMY_SEESAW_NSBMD), 0, 0x17000, 0x6000);
        Pose p(Pose::View::Front);
        // The one static node has identity translation and rotation.
        // Apply its nonuniform scale before baking the display list.
        auto node = seesaw.mdl.at(64).item(0, 0);
        for (unsigned offset : {4, 8, 12}) {
            p.send(0x1b, node.word(offset));
        }
        p.send(0x13, 0);
        seesaw.shape(p, 0, 0, 0);
        board = cache.append(p, 1.f);
        board.rotateZ = true;
    }
    if (thunderFight) {
        Model model(gpu, cart.file(FILE_ENEMY_THUNDER_JUGEM_NSBMD), 0, 0x58000, 0x15000);
        auto clips = Resource{cart.file(FILE_ENEMY_THUNDER_JUGEM_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 1, 0, 3, 4, 0, 0, 0, 0, 0, 0};
        for (unsigned i = 0; i < thunderClips.size(); ++i) {
            auto &poses = thunderClips[i];
            poses.resize(Thunder::lengths[i]);
            bakeClip(poses, clips.item(i), Pose::View::Front, parents, true, [&](Pose &p) {
                model.shape(p, 7, 0, 1, 0x30000, 0);
                model.shape(p, 7, 1, 2, 0x30000, 2);
                model.shape(p, 6, 4, 2, 0x30000, 2);
                model.shape(p, 11, 2, 0, 0x30000, 1);
                model.shape(p, 11, 3, 2, 0x30000, 2);
                return cache.append(p, 1.f);
            });
        }
    }
    if (hasSpikeBalls) {
        Model ball(gpu, cart.file(FILE_ENEMY_I_TEKKYU_NSBMD), 0, 0x54000, 0x14000);
        Pose pose(Pose::View::Front);
        constexpr unsigned parents[] = {0, 0};
        pose.animate(Resource{cart.file(FILE_ENEMY_I_TEKKYU_NSBCA)}.at(20).item(0), 0, parents, true);
        ball.shape(pose, 0, 2, 1, 0x30000, 0);
        ball.shape(pose, 1, 4, 0, 0x30000, 1);
        ball.shape(pose, 1, 3, 2, 0x30000, 2);
        spikeBall = cache.append(pose, 1.f);
        spikeBall.rotateZ = true;
    }
    if (hasThwomps) {
        Model block(gpu, cart.file(FILE_ENEMY_DOSSUN_NSBMD), 0, 0x68000, 0x16000);
        for (unsigned i = 0; i < thwomp.size(); ++i) {
            Pose p(Pose::View::Front);
            p.send(0x13, 0);
            block.shape(p, 0, 0, i, 0x30000, i);
            thwomp[i] = cache.append(p, 1.f);
        }
    }
    if (hall) {
        castle = std::make_unique<Castle>();
        auto lava = unpack(cart.file(FILE_ENEMY_YOGAN_TEXANIM1_NSBTX).subspan(4));
        Cache::uploadWave(gpu, Cache::waveFrames(lava, false), 31, WaveTexture::base);
        castle->surface = cache.wave(lavaWave);
        if (kuriboFight) {
            // Reuse the resident Goomba texture bank and mesh commands.
            // Only the boss room needs the full animation set.
            auto clips = Resource{cart.file(FILE_ENEMY_KURIBO_NSBCA)}.at(20);
            constexpr unsigned parents[] = {0, 0, 1, 1, 1, 4, 5};
            for (unsigned i = 0; i < castle->kuribo.size(); ++i) {
                auto &poses = castle->kuribo[i];
                poses.resize(Kuribo::frames[i]);
                bakeClip(poses, clips.item(i), Pose::View::Walker, parents, false, [&](Pose &p) {
                    enemy.shape(p, 1, 0, 0);
                    enemy.shape(p, 5, 1, 1);
                    return cache.append(p, 1.f);
                });
            }
        }
        if (!hall->decks.empty()) {
            Model board(gpu, cart.file(FILE_ENEMY_SWING_NSBMD), 0, 0x62000, 0x15400);
            Pose p(Pose::View::Front);
            p.send(0x13, 0);
            board.shape(p, 0, 0, 0, 0xf0000);
            castle->deck = cache.append(p, 1.f);
            castle->deck.rotateZ = true;
        }
        if (!hall->ropes.empty()) {
            Resource cord{cart.file(FILE_ENEMY_ROPE_NSBTX)};
            TextureBank rope(gpu, cord.at(cord.word(16)), 0x5d800, 0x6640);
            Model end(gpu, cart.file(FILE_ENEMY_ROPE_END_NSBMD), 0, 0x5d840, 0x6660);
            Pose pin(Pose::View::Front);
            pin.send(0x13, 0);
            end.shape(pin, 0, 0, 0, 0);
            castle->pin = cache.append(pin, 1.f);
            auto m = rope.material(0, 0x10000);
            for (auto r : hall->ropes) {
                castle->ropes.push_back({cache.rope(m, r, false), cache.rope(m, r, true)});
            }
        }
    }
    if (rings) {
        // ObjE3Ring holds the texture animation at frame one.
        Model model(gpu, cart.file(FILE_ENEMY_OBJ_E3_RING_NSBMD), 0, 0x5c200, 0x65c0);
        Pose p(Pose::View::Front);
        p.send(0x13, 0);
        model.shape(p, 0, 0, 1);
        ring = cache.append(p, 2.f);
        ring.yaw = true;
    }
    if (hasPokeys || hasSpinies || cloudActors || thunderFight || liftWidths || platformWidths || stackHeights ||
        hasThrower || railFrames) {
        desert = std::make_unique<Desert>();
    }
    std::optional<Model> winterBro;
    auto bakeBro = [&](Model &bro, auto &frames) {
        auto clip = Resource{cart.file(FILE_ENEMY_HAMMER_BROS_NSBCA)}.at(20).item(0);
        constexpr unsigned parent[] = {0, 0, 0, 2, 0, 0, 5, 0, 7};
        for (unsigned i = 0; i < frames.size(); ++i) {
            Pose p(Pose::View::Walker);
            p.animate(clip, clip.u16(4) * i / frames.size(), parent, true);
            bro.shape(p, 4, 0, 0, 0xf0000);
            frames[i] = cache.append(p, 1.f);
        }
    };
    if (hasVolcano) {
        volcano = std::make_unique<Volcano>();
        Model bomb(gpu, cart.file(FILE_ENEMY_HANABI_NSBMD), 0, 0x39000, 0xda00);
        auto clips = Resource{cart.file(FILE_ENEMY_HANABI_NSBCA)}.at(20);
        auto bind = bomb.mdl.at(bomb.mdl.word(16));
        constexpr unsigned parents[]{0, 0, 0, 0, 3, 0, 0};
        for (unsigned color = 0; color < 2; ++color) {
            for (unsigned kind = 0; kind < 3; ++kind) {
                auto sequence = clips.item(kind);
                auto &frames = volcano->bombs[color][kind];
                for (unsigned i = 0; i < frames.size(); ++i) {
                    Pose pose(Pose::View::Walker);
                    pose.animate(sequence, i * sequence.u16(4) / frames.size(), parents, true);
                    // The parts use joint 1. The bill restores an envelope
                    // from SBC NODEMIX slot 7 with five inverse binds.
                    constexpr unsigned weights[]{3, 0, 0, 105, 102, 44, 3};
                    std::array<float, 12> matrix{};
                    for (unsigned j : {3u, 4u, 5u, 0u, 6u}) {
                        pose.send(0x14, j);
                        for (unsigned n = 0; n < matrix.size(); ++n) {
                            pose.send(0x19, bind.word(4 * (21 * j + n)));
                        }
                        const auto &m = pose.geometry.modelMatrix();
                        for (unsigned n = 0; n < matrix.size(); ++n) {
                            matrix[n] += m[n / 3][n % 3] * (weights[j] / 256.f);
                        }
                    }
                    for (float v : matrix) {
                        pose.send(0x17, int(v * Body::unit));
                    }
                    pose.send(0x13, 7);
                    bomb.shape(pose, 1, 1, color);
                    bomb.shape(pose, 0, 0, color);
                    frames[i] = cache.append(pose, 1.f);
                }
            }
        }
        Model rock(gpu, cart.file(FILE_ENEMY_W_YOUGAN_NSBMD), 0, 0x42c00, 0xdc00);
        Pose p(Pose::View::Front);
        p.send(0x13, 0);
        rock.shape(p, 0, 0, 0);
        rock.shape(p, 0, 1, 0);
        volcano->rock = cache.append(p, 1.f);
        volcano->rock.rotateZ = true;
    }
    if (hasThrower || hasHammer) {
        winterBro.emplace(gpu, cart.file(FILE_ENEMY_HAMMER_BROS_NSBMD), 0, 0x11a00, 0x7620);
        auto &bro = *winterBro;
        if (hasThrower) {
            // Bake the two ThrowingBros::NotifyBeforeDraw palettes into
            // the shared material once, without a per-vertex variant test.
            if (hasBrothers) {
                bro.textures.palette += 2 * 16;
                bakeBro(bro, desert->fireBro);
                bro.textures.palette -= 2 * 16;
                Model heavy(gpu, cart.file(FILE_ENEMY_HIMAN_NSBMD), 0, 0x2c000, 0xd800);
                auto clip = Resource{cart.file(FILE_ENEMY_HIMAN_NSBCA)}.at(20).item(0);
                constexpr unsigned parents[]{0, 0, 1, 0, 3, 0, 0, 0};
                auto &frames = desert->sledge;
                for (unsigned i = 0; i < frames.size(); ++i) {
                    Pose p(Pose::View::Walker);
                    p.animate(clip, clip.u16(4) * i / frames.size(), parents, true);
                    heavy.shape(p, 0, 0, 0, 0xf0000);
                    frames[i] = cache.append(p, 1.f);
                }
                if (!hasHammer) {
                    Model hammer(gpu, cart.file(FILE_ENEMY_M_HAMMER_NSBMD), 0, 0x2400, 0xa00);
                    Pose p(Pose::View::Flag);
                    p.send(0x13, 0);
                    hammer.shape(p, 0, 0, 0, 0x70000);
                    desert->hammer = cache.append(p, 1.f);
                    desert->hammer.rotateZ = true;
                }
            }
            bro.textures.palette += 4 * 16;
            bakeBro(bro, desert->thrower);
            bro.textures.palette -= 4 * 16;
            Model blade(gpu, cart.file(FILE_ENEMY_BOOMERANG_NSBMD), 0, 0x12200, 0x7680);
            Pose p(Pose::View::Flag);
            p.send(0x13, 0);
            blade.shape(p, 0, 0, 0);
            desert->boomerang = cache.append(p, 1.f);
        }
    }
    if (stackHeights) {
        // Gorem's head and body share both 16x16 block faces. Bake one
        // indexed strip per used height, independent of the spawn count.
        Model hopper(gpu, cart.file(FILE_ENEMY_GOREM_BODY_NSBMD), 0, 0x11000, 0x7500);
        while (stackHeights) {
            int heads = std::countr_zero(stackHeights);
            unsigned base = cache.vertices.size();
            g3::Actor stack{unsigned(cache.indices.size()), 0, {}};
            for (int i = 0; i <= heads; ++i) {
                int bottom = -16 * i;
                cache.rectangle(base, hopper.textures.material(i ? 1 : 0, 0), -8, bottom - 16, 8, bottom, 8, 8);
            }
            desert->stacks[heads] = cache.finish(stack, base);
            stackHeights &= stackHeights - 1;
        }
        Pose p(Pose::View::Front);
        auto leap = Resource{cart.file(FILE_ENEMY_GOREM_NSBCA)}.at(20).item(4);
        constexpr unsigned parent[] = {0, 0, 1, 0, 3, 0};
        p.animate(leap, leap.u16(4) / 2, parent, true);
        hopper.shape(p, 3, 0, 2, 0);
        desert->feet = cache.append(p, 1.f);
    }
    if (hasPokeys) {
        // Store just two meshes for every size and sway phase. Instance
        // yaw is applied by the actor vertex shader.
        Model head(gpu, cart.file(FILE_ENEMY_SANBO_HEAD_NSBMD), 0, 0x5a800, 0x14000);
        Model body(gpu, cart.file(FILE_ENEMY_SANBO_BODY_NSBMD), 0, 0x5aa00, 0x14200);
        for (bool top : {false, true}) {
            Pose p(Pose::View::Front);
            p.send(0x13, 0);
            p.send(0x13, 1);
            if (top) {
                head.shape(p, 0, 1, 0);
                head.shape(p, 0, 0, 1);
                head.shape(p, 1, 2, 1);
            } else {
                body.shape(p, 0, 0, 1);
                body.shape(p, 1, 1, 0);
            }
            auto &part = top ? desert->head : desert->body;
            part = cache.append(p, 0x1200 / 4096.f);
            part.yaw = true;
        }
    }
    if (hasSpinies || cloudActors || thunderFight) {
        auto data = unpack(cart.file(0x5eb).subspan(4));
        auto motionData = unpack(cart.file(0x5ea).subspan(4));
        Model spiny(gpu, data, 0, 0x5ac00, 0x14500);
        auto clip = Resource{motionData}.at(20).item(0);
        constexpr unsigned parent[] = {0, 0, 0, 0, 0};
        for (unsigned i = 0; i < desert->spiny.size(); ++i) {
            Pose p(Pose::View::Walker);
            p.animate(clip, 29 * i / desert->spiny.size(), parent);
            spiny.shape(p, 0, 0, 0);
            desert->spiny[i] = cache.append(p, 1.f);
        }
    }
    if (cloudActors || pipeActors || thunderFight) {
        sky = std::make_unique<CloudModels>();
        auto animate = [&](auto &poses, Bytes motion, unsigned index, auto draw) {
            auto clip = Resource{motion}.at(20).item(index);
            for (unsigned i = 0; i < poses.size(); ++i) {
                Pose p(Pose::View::Front);
                unsigned frame = i * clip.u16(4) / poses.size();
                poses[i] = draw(p, clip, frame);
                poses[i].yaw = true;
            }
        };
        // Pipe plants share the pose builder with Lakitu. Only rooms
        // with a cloud zone need the rider, egg and Spiny banks.
        if (cloudActors || thunderFight) {
            auto data = unpack(cart.file(0x5b0).subspan(4));
            Model egg(gpu, data, 0, 0x5bea0, 0x14cc0);
            Pose ball(Pose::View::Front);
            ball.send(0x13, 0);
            egg.shape(ball, 0, 0, 0);
            sky->egg = cache.append(ball, 0x1b00 / 4096.f);
        }
        if (cloudActors) {
            Model rider(gpu, cart.file(FILE_ENEMY_JUGEM_BODY_NSBMD), 0, 0x5b280, 0x148a0);
            Model cloud(gpu, cart.file(FILE_ENEMY_JUGEM_CLOUD_NSBMD), 0, 0x5b6a0, 0x14a40);
            auto driver = [&](Pose &p, Resource clip, unsigned frame) {
                constexpr unsigned parent[]{0, 0, 1, 0, 3, 0};
                p.animate(clip, frame, parent, true);
                rider.shape(p, 0, 1, 1);
                rider.shape(p, 0, 0, 0);
                return cache.append(p, 1.f);
            };
            animate(sky->idle, cart.file(FILE_ENEMY_JUGEM_NSBCA), 0, driver);
            animate(sky->throwing, cart.file(FILE_ENEMY_JUGEM_NSBCA), 1, driver);
            animate(sky->falling, cart.file(FILE_ENEMY_JUGEM_NSBCA), 2, driver);
            animate(sky->cloud, cart.file(FILE_ENEMY_JUGEM_CLOUD_NSBCA), 0,
                    [&](Pose &p, Resource clip, unsigned frame) {
                        constexpr unsigned parent[]{0};
                        p.animate(clip, frame, parent, true);
                        cloud.shape(p, 0, 0, 0);
                        return cache.append(p, 1.f);
                    });
        }
        if (pipeActors) {
            auto plantModel = unpack(cart.file(0x5f1).subspan(4));
            Model plant(gpu, plantModel, 0, 0x5baa0, 0x14bc0);
            auto motion = unpack(cart.file(0x5f0).subspan(4));
            auto vertical = [&](Pose &p, Resource clip, unsigned frame) {
                constexpr unsigned parent[]{0, 0, 1, 1, 1, 4, 5, 6, 6};
                p.animate(clip, frame, parent, true);
                plant.shape(p, 5, 0, 0);
                return cache.append(p, 1.f);
            };
            animate(sky->plant, motion, 0, vertical);
            animate(sky->emerge, motion, 1, vertical);
        }
    }
    if (platformWidths) {
        // ThreePartHeightBand. The middle repeats between the two 16px caps.
        // Keep one mesh per distinct width across all preloaded areas.
        auto material = [&](unsigned file, unsigned offset) {
            Resource root{cart.file(file)};
            return TextureBank(gpu, root.at(root.word(16)), 0x5b000 + offset, 0x14800 + offset / 4)
                .material(0, 0x10000);
        };
        auto left = material(FILE_ENEMY_I_M_YUKA_HIDARI_NSBTX, 0);
        auto right = material(FILE_ENEMY_I_M_YUKA_MIGI_NSBTX, 256);
        auto middle = material(FILE_ENEMY_I_M_YUKA_NSBTX, 512);
        while (platformWidths) {
            int tiles = std::countr_zero(platformWidths);
            int half = tiles * 8;
            unsigned base = cache.vertices.size();
            unsigned first = cache.indices.size();
            cache.rectangle(base, left, -half, -1, 16 - half, 15);
            if (tiles > 2) {
                cache.rectangle(base, middle, 16 - half, -1, half - 16, 15);
            }
            if (tiles > 1) {
                cache.rectangle(base, right, half - 16, -1, half, 15);
            }
            desert->platforms[tiles] = cache.finish({first, 0, {}}, base);
            platformWidths &= platformWidths - 1;
        }
    }
    if (boardPresent) {
        // The two rigid plates and the folding links share one compressed
        // material. Encode each vertex's joint weight once. The spring
        // path in actor.vert then needs just the displacement per step.
        auto data = unpack(cart.file(FILE_ENEMY_JUMP_STEP_NSBMD).subspan(4));
        Model boardModel(gpu, data, 0, 0x5f200, 0x160e0);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        // The joint weights below depend on the original vertex order.
        boardModel.bind(pose, 0, 0, 0xf0000);
        pose.geometry.fifo(boardModel.commands(0));
        auto mesh = pose.geometry.frame();
        if (mesh.vertices.size() != 30) {
            throw std::runtime_error("Unexpected JumpStep joint layout");
        }
        unsigned base = cache.vertices.size();
        unsigned first = cache.indices.size();
        for (unsigned i = 0; i < mesh.vertices.size(); ++i) {
            auto v = mesh.vertices[i];
            auto [x, y, z, w] = v.position;
            bool top = i >= 20 && i < 24;
            float weight = top ? 1.f : i >= 16 && i < 20 ? 0.f : x / 12.f;
            v.position = {-y, x + (top ? 14.f : 2.f), z, weight};
            v.rgba = 0xffcfcfcfu;
            cache.vertices.push_back(v);
        }
        cache.indices.insert(cache.indices.end(), mesh.indices.begin(), mesh.indices.end());
        jumpBoard = cache.finish({first, 0, {}}, base);
        jumpBoard.spring = true;
    }
    if (missiles) {
        battery = std::make_unique<BatterySet>();
    }
    if (hasCrows) {
        auto &poses = *(crow = std::make_unique<CrowPoses>());
        Model model(gpu, cart.file(FILE_ENEMY_CROW_NSBMD), 0, 0x7000, 0xf000);
        auto clips = Resource{cart.file(FILE_ENEMY_CROW_NSBCA)}.at(20);
        // The combined display list restores both pairs of wing joints.
        constexpr unsigned parents[]{0, 0, 1, 0, 3};
        for (unsigned i : {0u, 2u, 3u}) {
            auto clip = clips.item(i);
            auto &frames = poses[i];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Player, parents, true, [&](Pose &pose) {
                model.shape(pose, 0, 0, 0);
                return cache.append(pose, 0.75f);
            });
        }
    }
    if (magnum) {
        // Neither the base nor the missile needs a separate pose for recoil.
        Model foot(gpu, cart.file(FILE_ENEMY_MAGNUM_BATTERY2_NSBMD), 0, 0x2b000, 0xf040);
        Model gun(gpu, cart.file(FILE_ENEMY_MAGNUM_BATTERY_NSBMD), 0, 0x2b800, 0xf080);
        Model bill(gpu, cart.file(FILE_ENEMY_MAG_KILLER_NSBMD), 0, 0x46c00, 0xf100);
        Pose stand(Pose::View::Front);
        stand.send(0x13, 0);
        foot.shape(stand, 0, 0, 0);
        battery->largeStand = cache.append(stand, 1.f);
        constexpr unsigned parents[]{0};
        auto clip = Resource{cart.file(FILE_ENEMY_MAGNUM_BATTERY_NSBCA)}.at(20).item(0);
        battery->largeBarrel.resize(clip.u16(4));
        bakeClip(battery->largeBarrel, clip, Pose::View::Front, parents, true, [&](Pose &pose) {
            gun.shape(pose, 0, 0, 0);
            return cache.append(pose, 1.f);
        });
        Pose missile(Pose::View::Flag);
        missile.send(0x13, 0);
        bill.shape(missile, 0, 1, 1);
        bill.shape(missile, 0, 0, 0);
        battery->largeBullet = cache.append(missile, 5.f);
    }
    if (batteryHeights) {
        // Keep the barrel in the same indexed draw as the stand except
        // during recoil, when its scale changes independently.
        auto footData = unpack(cart.file(0x52f).subspan(4));
        auto bodyData = unpack(cart.file(0x530).subspan(4));
        auto barrelData = unpack(cart.file(0x531).subspan(4));
        Model foot(gpu, footData, 0, 0x14500, 0x16b00);
        Model body(gpu, bodyData, 0, 0x14600, 0x16b20);
        Model barrel(gpu, barrelData, 0, 0x14680, 0x16b40);
        for (unsigned height = 0; height < battery->idle.size(); ++height) {
            // Keep the taller 8-1 stands out of the castle-only pose bank.
            if (!(batteryHeights & (1u << height))) {
                continue;
            }
            Pose mount(Pose::View::Front);
            mount.send(0x13, 0);
            auto place = [&](Model &part, int y) {
                mount.send(0x14, 0);
                for (int component : {0, y * Body::unit, 0}) {
                    mount.send(0x1c, component);
                }
                mount.send(0x13, 1);
                part.shape(mount, 1, 0, 0);
            };
            for (unsigned i = 0; i < height; ++i) {
                place(body, 16 * i);
            }
            place(foot, 16 * height);
            battery->stand[height] = cache.append(mount, 1.f);
            place(barrel, 16 * (height + 1));
            battery->idle[height] = cache.append(mount, 1.f);
        }
        Pose tube(Pose::View::Front);
        tube.send(0x13, 0);
        barrel.shape(tube, 0, 0, 0);
        battery->barrel = cache.append(tube, 1.f);
    }
    if (columns) {
        // Both ObjRotCannon models reference the same TEX0 bank.
        auto barrel = cart.file(FILE_ENEMY_OBJ_ROT_CANNON_A_NSBMD);
        auto textures = Model::upload(gpu, barrel, 0x5000, 0x5500);
        for (unsigned i : {0u, 1u}) {
            Model model(i ? cart.file(FILE_ENEMY_OBJ_ROT_CANNON_B_NSBMD) : barrel, 0, textures);
            Pose pose(Pose::View::Front);
            if (i) {
                // The support mesh has a translated root joint.
                pose.send(0x1c, 0);
                pose.send(0x1c, -341);
                pose.send(0x1c, 0);
            }
            pose.send(0x13, 0);
            model.shape(pose, 0, 1, 0);
            model.shape(pose, 0, 0, 1);
            auto &draw = battery->segment[i];
            draw = cache.append(pose, 1.f);
            draw.yaw = true;
        }
    }
    // Generator-only rooms need the missile mesh without cannon assets.
    if (missiles) {
        auto data = unpack(cart.file(0x56f).subspan(4));
        Model missile(gpu, data, 0, 0x14000, 0x16800);
        auto mesh = [&](Pose::View view) {
            Pose pose(view);
            pose.send(0x13, 0);
            missile.shape(pose, 0, 0, 0);
            missile.shape(pose, 0, 1, 1);
            return cache.append(pose, 1.f);
        };
        battery->bullet = mesh(Pose::View::Flag);
        if (rollingShots) {
            // The vertex shader rolls the local XY plane before the
            // fixed left-facing yaw. Share textures with the falling pose.
            auto &draw = battery->rollingBullet;
            draw = mesh(Pose::View::Front);
            draw.rotateZ = draw.yaw = true;
            draw.scaleY = -1;
        }
    }
    if (foliage) {
        Resource root{cart.file(FILE_ENEMY_W_TUTA_NSBTX)};
        TextureBank leaves(gpu, root.at(root.word(16)), 0x58000, 0x16600);
        for (unsigned i = 0; i < 3; ++i) {
            vineSpans[i] = cache.swing(leaves.material(i, i == 1 ? 0x10000 : 0), true, i ? -16.f : 0.f);
        }
    }
    if (pendulum) {
        Resource cord{cart.file(FILE_ENEMY_ROPE_NSBTX)};
        TextureBank rope(gpu, cord.at(cord.word(16)), 0x12a00, 0x16600);
        swingSpan = cache.swing(rope.material(0, 0x10000));
    }
    if (hasBurners) {
        burners = std::make_unique<BurnerSet>();
        Model cannon(gpu, cart.file(FILE_ENEMY_FIRE_CANNON_NSBMD), 0, 0x48000, 0x7040);
        Pose barrel(Pose::View::Front);
        barrel.send(0x13, 0);
        cannon.shape(barrel, 0, 0, 0);
        burners->cannon = cache.append(barrel, 1.f);

        // The two models share their mesh and TEX0. The long version
        // stretches the root node along the nozzle's local X axis.
        Resource longModel{cart.file(FILE_ENEMY_BURNER1X6_RIGHT_NSBMD)};
        auto root = longModel.at(longModel.word(16)).item(0).at(64).item(0, 0);
        burners->stretch = root.word(4) / 4096.f;
        Model flame(gpu, cart.file(FILE_ENEMY_BURNER1X3_RIGHT_NSBMD), 0, 0x49000, 0x7ea0);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        flame.shape(pose, 0, 0, 0, 0x20000);
        auto mesh = pose.geometry.frame();
        auto clip = Resource{cart.file(FILE_ENEMY_BURNER_ALL_NSBTA)}.at(20).item(0);
        auto track = clip.at(8).entry(0);
        if (clip.u16(4) != BurnerMotion::frames || (root.u16(0) & 7) != 3) {
            throw std::runtime_error("Unexpected burner animation");
        }
        // SRT0 has three animated Q12 tracks on a 64x64 texture.
        // Share one index range and select the precomputed UVs at draw time.
        for (unsigned i = 0; i < BurnerMotion::frames; ++i) {
            auto key = [&](unsigned channel) {
                return std::int16_t(clip.u16(track.word(channel * 8 + 4) + i * 2)) / 4096.f;
            };
            float scale = key(0), ds = -64 * key(3), dt = 64 * key(4);
            unsigned base = cache.vertices.size();
            g3::Actor actor{unsigned(cache.indices.size()), 0, {}};
            for (auto v : mesh.vertices) {
                v.s = v.s * scale + ds;
                v.t += dt;
                cache.vertices.push_back(v);
            }
            cache.indices.insert(cache.indices.end(), mesh.indices.begin(), mesh.indices.end());
            burners->flames[i] = cache.finish(actor, base);
        }
    }
    if (hasFirebars || hasBombs) {
        auto data = unpack(cart.file(FILE_ENEMY_FIREBAR1_NSBMD).subspan(4));
        Model model(gpu, data, 0, 0x16000, 0x6e00);
        auto pattern = Resource{cart.file(FILE_ENEMY_FIREBAR1_NSBTP)}.at(20).item(0);
        auto track = pattern.at(12).entry(0);
        // This PAT0 indexes the model's texture and palette dictionaries in
        // matching order. Resolve all four poses once, outside frame preparation.
        if (pattern.u16(4) != 8 || track.u16(0) != firebar.size()) {
            throw std::runtime_error("Unexpected firebar animation length");
        }
        for (unsigned frame = 0; frame < firebar.size(); ++frame) {
            auto key = pattern.word(track.u16(6) + frame * 4);
            if ((key & 0xffff) != frame * 2) {
                throw std::runtime_error("Unexpected firebar key time");
            }
            Pose pose(Pose::View::Front);
            pose.send(0x13, 0);
            model.shape(pose, 0, 0, (key >> 16) & 255, 0, key >> 24);
            firebar[frame] = cache.append(pose, 1.f);
        }
    }
    if (hasLogs) {
        Model log(gpu, cart.file(FILE_ENEMY_W_MARUTA_NSBMD), 0, 0x15a00, 0x6700);
        // The root joint rotates the authored Y axis onto X. Bake a
        // quarter yaw as well so the shader can roll XY before undoing
        // the yaw. Model::bind already applies the position scale.
        Pose pose(Pose::View::Flag);
        for (int v : {0, -4096, 0, 4096, 0, 0, 0, 0, 4096}) {
            pose.send(0x1a, v);
        }
        pose.send(0x13, 0);
        log.shape(pose, 0, 0, 0, 0xf0000);
        rollingLog = cache.append(pose, 1.f);
        rollingLog.rotateZ = rollingLog.yaw = true;
    }
    if (hasPoison) {
        static_assert(poisonWave.scale == 0x1000);
        auto data = unpack(cart.file(FILE_ENEMY_DOKU_TEXANIM1_NSBTX).subspan(4));
        Cache::uploadWave(gpu, Cache::waveFrames(data, false), 24, WaveTexture::poisonBase);
        poison = cache.wave(poisonWave, {}, WaveTexture::poisonBase);
    }
    if (hasIslets) {
        Model model(gpu, cart.file(FILE_ENEMY_BALANCEA_NSBMD), 0, 0x7800, 0x1ac0);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        model.shape(pose, 0, 0, 0);
        balanceIslet = cache.append(pose, 2.f);
        balanceIslet.rotateZ = true;
    }
    if (hasTilt) {
        Model deck(gpu, cart.file(FILE_ENEMY_W_RIFT_NSBMD), 0, 0x15400, 0x6100);
        Model chain(gpu, cart.file(FILE_ENEMY_W_KUSARI_NSBMD), 0, 0x15800, 0x6360);
        Pose panel(Pose::View::Front);
        auto node = deck.mdl.at(64).item(0, 0);
        // Bake the deck's translation and scale once. Its pivot remains
        // on the collision line, while the chain below it stays upright.
        for (unsigned offset : {4, 8, 12}) {
            panel.send(0x1c, node.word(offset));
        }
        for (unsigned offset : {16, 20, 24}) {
            panel.send(0x1b, node.word(offset));
        }
        panel.send(0x13, 0);
        deck.shape(panel, 0, 0, 0, 0x70000);
        tiltDeck = cache.append(panel, 1.f);
        tiltDeck.rotateZ = true;
        Pose link(Pose::View::Front);
        link.send(0x13, 0);
        chain.shape(link, 0, 0, 0, 0xb0000);
        tiltChain = cache.append(link, 1.f);
    }
    if (hasSkewers) {
        Model model(gpu, cart.file(FILE_ENEMY_I_TEST_KUI_NSBMD), 0, 0x15000, 0x17500);
        Pose pose(Pose::View::Front);
        // Bake the root's nonuniform scale and mirrored S wrapping
        // into one resident pose for both orientations.
        auto node = model.mdl.at(64).item(0, 0);
        for (unsigned offset : {4, 8, 12}) {
            pose.send(0x1b, node.word(offset));
        }
        pose.send(0x13, 0);
        model.shape(pose, 0, 0, 0, 0x70000);
        skewer = cache.append(pose, 1.f);
    }
    if (balls) {
        // The two models have identical TEX0 blocks on the USA cartridge.
        // Use one resident texture, selector and palette bank. The spikes
        // and core have different geometry and UV rules on each mesh.
        auto bank = Model::upload(gpu, cart.file(FILE_ENEMY_IRON_BALL_NSBMD), 0x12800, 0x16400);
        for (unsigned large = 0; large < ironBalls.size(); ++large) {
            Model ball(cart.file(large ? FILE_ENEMY_BIG_IRON_BALL_NSBMD : FILE_ENEMY_IRON_BALL_NSBMD), 0, bank);
            Pose pose(Pose::View::Front);
            pose.send(0x13, 0);
            ball.shape(pose, 0, 0, 1, 0xf0000);
            // Reset the spike UV before Geometry::normal writes the
            // sphere's environment coordinates with the identity matrix.
            pose.send(0x22, 0);
            ball.shape(pose, 0, 1, 0, 0x80030000);
            ironBalls[large] = cache.append(pose, 1.f);
            ironBalls[large].rotateZ = true;
        }
    }
    if (shifting) {
        // LiftDrawer varies only the arrow and two end segments. Bake
        // one mesh for each combination, sharing a single texture bank.
        Resource root{cart.file(FILE_ENEMY_B_LIFT_NSBTX)};
        TextureBank bank(gpu, root.at(root.word(16)), 0x74000, 0x15e00);
        shiftingDecks = std::make_unique<std::array<g3::Actor, 7>>();
        for (unsigned i = 0; i < shiftingDecks->size(); ++i) {
            int side = i ? int((i - 1) % 3) - 1 : 0;
            unsigned tiles[] = {side < 0 ? 3u : 4u, 0, 0, !i ? 8u : i > 3 ? 1u : 7u, 0, 0, side > 0 ? 5u : 6u};
            unsigned base = cache.vertices.size();
            g3::Actor a{unsigned(cache.indices.size()), 0, {}};
            for (int j = 0; j < 7; ++j) {
                auto mat = bank.material(tiles[j], 0);
                for (int k : {0, 1, 2, 2, 1, 3}) {
                    cache.indices.push_back(g3::Index(j * 4 + k));
                }
                for (float v : {0.f, 16.f}) {
                    for (float u : {0.f, 16.f}) {
                        cache.vertices.push_back(
                            {{16 * j - 56 + u, 8 - v, 0, 1}, u, v, 0xffffffffu, mat.texture, mat.palette});
                    }
                }
            }
            a.rotateZ = true;
            (*shiftingDecks)[i] = cache.finish(a, base);
        }
    }
    if (hasShaft) {
        // The 0x130-byte palette fits in the free 0x14d00..0x14fff span.
        // The underwater chase already occupies 0x16100..0x1632f.
        Model lift(gpu, cart.file(FILE_ENEMY_SAVAGE_LIFT_NSBMD), 0, 0x5f800, 0x14d00);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        for (unsigned part = 0; part < 3; ++part) {
            lift.shape(pose, 0, part, part);
        }
        shaftLift = cache.append(pose, 1.f);
        shaftLift.rotateZ = true;
    }
    if (railHall) {
        auto rotating = [&](unsigned id, unsigned base, unsigned palette) {
            Model lift(gpu, cart.file(id), 0, base, palette);
            Pose pose(Pose::View::Front);
            pose.send(0x13, 0);
            lift.shape(pose, 0, 0, 0, 0xf0000);
            auto actor = cache.append(pose, 1.f);
            actor.rotateZ = true;
            return actor;
        };
        rectangleLift = rotating(FILE_ENEMY_RECT_LIFT_NSBMD, 0xeb00, 0xd300);
        triangleLift = rotating(FILE_ENEMY_TRI_LIFT_NSBMD, 0xed00, 0xd400);
    }
    if (squares) {
        Model lift(gpu, cart.file(FILE_ENEMY_SQUARE_LIFT_NSBMD), 0, 0x5f000, 0x16000);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        lift.shape(pose, 0, 0, 0, 0xf0000);
        squareLift = cache.append(pose, 1.f);
        squareLift.rotateZ = true;
    }
    if (riverLifts || rolling || hasStriders) {
        river = std::make_unique<River>();
    }
    if (riverLifts || rolling) {
        // Both Kuruma variants use the same three-part horizontal deck.
        Model hub(gpu, cart.file(rolling ? FILE_ENEMY_KURUMA4_NSBMD : FILE_ENEMY_KURUMA3_S_NSBMD), 0,
                  rolling ? 0x58400 : 0x70000, rolling ? 0x16900 : 0x12000);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        hub.shape(pose, 0, 0, 0);
        hub.shape(pose, 0, 1, 1);
        river->axle = cache.append(pose, 1.f);
        river->axle.rotateZ = true;
        Resource root{cart.file(FILE_ENEMY_KURUMA_LIFT_NSBTX)};
        TextureBank deck(gpu, root.at(root.word(16)), 0x70400, rolling ? 0x16a00 : 0x12100);
        unsigned base = cache.vertices.size();
        unsigned first = cache.indices.size();
        cache.rectangle(base, deck.material(0, 0), -16, -8, -8, 8);
        cache.rectangle(base, deck.material(1, 0x10000), -8, -8, 8, 8);
        cache.rectangle(base, deck.material(2, 0), 8, -8, 16, 8);
        river->deck = cache.finish({first, 0, {}}, base);
    }
    if (hasStriders) {
        Model skater(gpu, cart.file(FILE_ENEMY_BOMB_MENBO_NSBMD), 0, 0x70800, 0x12300);
        auto clips = Resource{cart.file(FILE_ENEMY_BOMB_MENBO_NSBCA)}.at(20);
        constexpr unsigned parent[] = {0, 0, 1, 2, 0, 4, 5, 0, 7, 8, 0, 10, 11, 0, 13, 14};
        constexpr unsigned lengths[] = {43, 8, 90};
        // The turn plays only the first eight poses of the wait clip.
        for (unsigned i = 0; i < river->skater.size(); ++i) {
            auto &frames = river->skater[i];
            frames.resize(lengths[i]);
            bakeClip(frames, clips.item(i * 2), Pose::View::Flag, parent, true, [&](Pose &p) {
                skater.shape(p, 3, 1, 0);
                skater.shape(p, 0, 0, 0);
                return cache.append(p, 0xa3c / 4096.f);
            });
        }
        Model bomb(gpu, cart.file(FILE_ENEMY_BAKUDAN_NSBMD), 0, 0x71000, 0x12500);
        constexpr unsigned joints[] = {0, 0, 0};
        river->bomb.resize(8);
        auto clip = Resource{cart.file(FILE_ENEMY_BAKUDAN_NSBCA)}.at(20).item(0);
        bakeClip(river->bomb, clip, Pose::View::Front, joints, true, [&](Pose &p) {
            bomb.shape(p, 0, 0, 2);
            bomb.shape(p, 1, 1, 0);
            bomb.shape(p, 2, 2, 2);
            return cache.append(p, 1.f);
        });
    }
    if (wheels) {
        // AJiku::FlushBufferAndDrawWithModel uses a double-size axle
        // with mirrored UVs. All five wheels share one copy of each mesh.
        Model hub(gpu, cart.file(FILE_ENEMY_A_JIKU_NSBMD), 0, 0x7c000, 0x15d00);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        hub.shape(pose, 0, 0, 0, 0xf0000);
        axle = cache.append(pose, 2.f);
        axle.rotateZ = true;
        Resource root{cart.file(FILE_ENEMY_WHEEL_LIFT_NSBTX)};
        // The deck's 4x4 blocks need a distinct selector range in
        // texture slot 1. Pack them between the square and jump board.
        TextureBank deck(gpu, root.at(root.word(16)), 0x5f100, 0x15d20);
        unsigned base = cache.vertices.size();
        unsigned first = cache.indices.size();
        cache.rectangle(base, deck.material(0, 0), -48, -8, -32, 8);
        cache.rectangle(base, deck.material(1, 0x10000), -32, -8, 32, 8);
        cache.rectangle(base, deck.material(2, 0), 32, -8, 48, 8);
        wheelPlatform = cache.finish({first, 0, {}}, base);
    }
    if (railFrames) {
        // QuadDrawer describes a single open frame with a repeating block
        // texture. Both rail followers share the geometry and rotating hub.
        Resource root{cart.file(FILE_ENEMY_OBJ_LIFT_BLOCK_NSBTX)};
        TextureBank tiles(gpu, root.at(root.word(16)), 0x7c400, 0x15780);
        auto block = tiles.material(0, 0x30000);
        unsigned base = cache.vertices.size(), first = cache.indices.size();
        cache.rectangle(base, block, -40, 8, 40, 24);
        cache.rectangle(base, block, -40, 24, -24, 120);
        cache.rectangle(base, block, 24, 24, 40, 120);
        desert->frame = cache.finish({first, 0, {}}, base);
        Model hub(gpu, cart.file(FILE_ENEMY_W_NEGI_NSBMD), 0, 0x7c300, 0x15700);
        Pose pose(Pose::View::Front);
        pose.send(0x13, 0);
        hub.shape(pose, 0, 0, 0, 0x100400);
        desert->frameHub = cache.append(pose, 1.f);
        desert->frameHub.rotateZ = true;
    }
    if (pulleys || liftWidths) {
        // The pulley and moving platforms use the same three materials.
        Resource root{cart.file(0x596)};
        TextureBank lift(gpu, root.at(root.word(16)), 0x5c080, 0x6400);
        auto platform = [&](int tiles) {
            unsigned base = cache.vertices.size();
            unsigned first = cache.indices.size();
            for (int i = 0; i < tiles; ++i) {
                int x = 16 * i - tiles * 8;
                int material = !i ? 0 : i == tiles - 1 ? 2 : 1;
                cache.rectangle(base, lift.material(material, 0), x, -8, x + 16, 8);
            }
            return cache.finish({first, 0, {}}, base);
        };
        if (pulleys) {
            pulleyLift = platform(3);
            pulleyLift.rotateZ = true;
        }
        while (liftWidths) {
            int tiles = std::countr_zero(liftWidths);
            desert->lifts[tiles] = tiles == 3 && pulleys ? pulleyLift : platform(tiles);
            desert->lifts[tiles].rotateZ = false;
            liftWidths &= liftWidths - 1;
        }
    }
    if (pulleys) {
        // Share the 0x6400 palette page with the lifts. The tower's
        // spring pad occupies 0x7200..0x74ff on a linked playthrough.
        Model wheel(gpu, cart.file(FILE_ENEMY_S_PULLEY_NSBMD), 0, 0x5c000, 0x6520);
        Pose p(Pose::View::Front);
        p.send(0x13, 0);
        // The 16x16 texture holds one quadrant of a 32x32 wheel.
        wheel.shape(p, 0, 0, 0, 0xf0000);
        pulleyWheel = cache.append(p, 1.f);
        pulleyWheel.rotateZ = true;
        Resource root{cart.file(FILE_ENEMY_N_LIFT_LINE_NSBTX)};
        auto line = TextureBank(gpu, root.at(root.word(16)), 0x5c180, 0x6560).material(0, 0);
        // Keep the 2x16 source UVs fixed as the instance length varies.
        for (bool horizontal : {false, true}) {
            unsigned first = cache.indices.size();
            unsigned base = cache.vertices.size();
            cache.rectangle(base, line, -1, 0, 1, 16);
            if (horizontal) {
                for (auto &v : std::span(cache.vertices).subspan(base)) {
                    v.position = {-v.position[1], v.position[0], 0, 1};
                }
            }
            (horizontal ? crossbar : cable) = cache.finish({first, 0, {}}, base);
        }
    }
    if (launches) {
        // Keep all three joints in one draw. Only the vertices after
        // the root receive the spring displacement in the vertex shader.
        auto data = unpack(cart.file(0x5d6).subspan(4));
        Model model(gpu, data, 0, 0x44000, 0x7200);
        Pose pad(Pose::View::Front);
        pad.send(0x13, 0);
        model.shape(pad, 0, 1, 3, 0xf0000);
        model.shape(pad, 0, 0, 2);
        model.shape(pad, 0, 2, 0);
        model.shape(pad, 0, 3, 1);
        auto fixed = pad.geometry.frame().vertices.size();
        pad.send(0x14, 0);
        pad.send(0x13, 1);
        model.shape(pad, 1, 4, 3, 0xf0000);
        pad.send(0x14, 1);
        for (int value : {0, 0x6d36, 0}) {
            pad.send(0x1c, value);
        }
        pad.send(0x13, 2);
        model.shape(pad, 2, 5, 0);
        model.shape(pad, 2, 6, 3, 0xf0000);
        launcher = cache.append(pad, 1.f, fixed);
        launcher.yaw = launcher.spring = true;
    }
    if (hasStarCoins) {
        auto pose = [&](Bytes bytes, unsigned texture, unsigned palette) {
            Model model(gpu, bytes, 0, texture, palette);
            Pose p(Pose::View::Coin);
            model.shape(p, 0, 1, 0);
            model.shape(p, 0, 0, 0);
            return cache.append(p, 1.f);
        };
        auto data = unpack(cart.file(FILE_ENEMY_COIN_NSBMD).subspan(4));
        starCoin = pose(data, 0x1f000, 0x6c00);
        // Home can replay a clear immediately. Keep the alternate model
        // alongside the original's 64 texture bytes and 48 palette bytes.
        if (replayable) {
            rememberedCoin = pose(cart.file(FILE_ENEMY_BLIE_COIN_NSBMD), 0x1f040, 0x6c30);
        }
    }
    if (hasBoos) {
        // OBJ table 22 shares six 32x32 images and mirrors a seventh
        // pose. Pack the opaque bounds into one 64x64 page between
        // the net climber and the waves. Preserve the original pivot.
        constexpr unsigned base = WaveTexture::base - 4096;
        constexpr Word texture = (base / 8) | (3u << 20) | (3u << 23) | (4u << 26) | (1u << 29);
        std::array<std::uint8_t, 64 * 64> pixels{};
        auto images = unpack(cart.file(0x6ba));
        for (unsigned i = 0; i < boo.size(); ++i) {
            auto tiles = Resource{images}.range(i * 1024, 1024);
            unsigned col = (i % 2) * 32, row = (i / 2) * 21;
            for (unsigned y = 0; y < 32; ++y) {
                for (unsigned x = 0; x < 32; ++x) {
                    unsigned tile = y / 8 * 4 + x / 8;
                    auto index = tiles[tile * 64 + y % 8 * 8 + x % 8];
                    if (!index) {
                        continue;
                    }
                    if (x < 4 || x >= 28 || y < 6 || y >= 27) {
                        throw std::runtime_error("Boo image exceeds sprite bounds");
                    }
                    pixels[(row + y - 6) * 64 + col + x - 4] = index;
                }
            }
            boo[i] = cache.spriteRect(texture, 3, 24, 21, -12, 10, i != 5, col, row);
        }
        gpu.writeTexture(base, std::as_bytes(std::span(pixels)));
    }
    // Tables 7, 5 and 1 of file_table_slot_oam_entries.cpp.
    auto contents = unpack(cart.file(0x6a3)), blocks = unpack(cart.file(0x68b)), fire = unpack(cart.file(0x6a2));
    auto cap = cache.sprite(gpu, contents, 0, 16, 16, true);
    auto rising = [&](Rising &out, Cache::Sprite tex, unsigned palette) {
        // Clip the emerging sprite to the top of the block in geometry.
        for (unsigned i = 0; i < 16; ++i) {
            out[i] = cache.quad(tex, palette, i + 1);
        }
    };
    // RouletteBlock::DrawObject uses slot 9 table 5 entry 8 for the
    // border. All but one icon already exist in the item atlas.
    if (roulette) {
        rouletteFrame = cache.quad(cache.sprite(gpu, blocks, 0x10 * 128, 16, 16, true), 1);
        if (shellPrize) {
            rising(shell->emerging, cache.sprite(gpu, contents, 0xe * 128), 0);
        }
    }
    rising(mushroom, cap, 0);
    // ContentObject kind 13 uses frame 20 in OAM table 7.
    rising(mini, cache.sprite(gpu, contents, 0x1c * 128), 1);
    rising(life, cap, 1);
    rising(flower, cache.sprite(gpu, contents, 10 * 128), 1);
    rising(star, cache.sprite(gpu, contents, 8 * 128), 1);
    for (unsigned i = 0; i < 4; ++i) {
        coin[i] = cache.quad(cache.sprite(gpu, blocks, (21 + i) * 256), 0);
        shot[i] = cache.quad(cache.sprite(gpu, fire, i * 256), 2);
        question[i] = cache.quad(cache.sprite(gpu, blocks, i * 256), 0);
    }
    if (hasCurrents) {
        // OBJ slot 18 has a transparent four-pixel border on every side.
        auto bubbles = unpack(cart.file(0x699));
        currentBubble = cache.quad(cache.sprite(gpu, bubbles, 0, 8, 8, true), 2, 8, -4, false, 4);
    }
    // Slot 9 entries 21 and 22. Centre the glint on the coin so
    // non-uniform scaling never moves its pivot.
    if (hasAngledCoins) {
        for (unsigned i = 0; i < coinGlint.size(); ++i) {
            coinGlint[i] = cache.quad(cache.sprite(gpu, blocks, (27 + i * 4) * 256, 32, 32), 1, 32, -16, false, 16);
        }
    }
    if (hasSnake) {
        // File table slot 9, OAM table 5 entry 14 uses character
        // 0x28 with palette 1 for the two moving ends.
        snakeBlock = cache.quad(cache.sprite(gpu, blocks, 20 * 256), 1);
    }
    brick = cache.quad(cache.sprite(gpu, blocks, 5 * 256), 0);
    if (squares) {
        for (unsigned i = 0; i < toggle.size(); ++i) {
            toggle[i] = cache.quad(cache.sprite(gpu, blocks, (6 + i) * 256), 0);
        }
    }
    if (hall && !hall->bubbles.empty()) {
        auto sprites = unpack(cart.file(bubbleFile));
        Cache::Sprite textures[5];
        for (unsigned i = 0; i < std::size(textures); ++i) {
            textures[i] = cache.sprite(gpu, sprites, i * 256);
        }
        for (unsigned i = 0; i < castle->bubbles.size(); ++i) {
            auto [tile, x, y] = bubbleFrames[i];
            castle->bubbles[i] = cache.quad(textures[tile], 2, 16, x, false, 8 + y);
        }
    }
    auto tiles = unpack(cart.file(koopaFile));
    static_assert(std::size(koopaFrames) == std::tuple_size_v<decltype(koopa)>);
    std::array<Cache::Sprite, std::size(koopaFrames)> textures{};
    for (unsigned i = 0; i < koopa.size(); ++i) {
        auto [offset, height, left, flip] = koopaFrames[i];
        auto first = std::find_if(koopaFrames, koopaFrames + i, [&](auto frame) { return frame.offset == offset; });
        textures[i] =
            first == koopaFrames + i ? cache.sprite(gpu, tiles, offset, height) : textures[first - koopaFrames];
        koopa[i] = cache.quad(textures[i], 2, height, left, flip);
    }
    if (winged) {
        wings = std::make_unique<std::array<g3::Actor, std::size(wingPieces)>>();
        for (unsigned i = 0; i < wings->size(); ++i) {
            (*wings)[i] = cache.wingPose(gpu, tiles, wingPieces[i]);
        }
    }
    if (paragoombas) {
        auto sprites = unpack(cart.file(goombaFile));
        flyingWalk = std::make_unique<std::array<g3::Actor, std::size(goombaPieces)>>();
        for (unsigned i = 0; i < flyingWalk->size(); ++i) {
            // The extra wing tip in the fifth pose extends beyond
            // the normal 32-pixel image. Preserve every opaque pixel.
            (*flyingWalk)[i] = cache.wingPose(gpu, sprites, goombaPieces[i], i == 4 ? 32 : 17, i == 4 ? 64 : 32);
        }
    }
    // Only load variants used in the selected rooms and normal exits.
    Material caps[2]{}, stem{};
    constexpr unsigned capFiles[] = {FILE_ENEMY_I_KINOKO_ASHIBA_NSBTX, FILE_ENEMY_I_KINOKO_ASHIBA2_NSBTX};
    Material springCap{}, springStem{}, rideStem{}, rideCaps[2]{};
    auto rideTexture = [&](unsigned file, unsigned slot) {
        Resource root{cart.file(file)};
        return TextureBank(gpu, root.at(root.word(16)), 0x6e800 + slot * 512, 0x11900 + slot * 64)
            .material(0, slot >= 2 ? 0 : 0x50000);
    };
    StoneMaterials stoneMaterials{};
    std::vector<std::pair<const Course::Stone *, g3::Actor>> meshes;
    for (auto *at = &level; at; at = at->nextCourse()) {
        for (auto &room : at->areas()) {
            if (!room->stones.empty()) {
                if (!stoneMaterials[0].texture) {
                    stoneMaterials = loadStones(gpu, stoneEdges, [&](unsigned id) { return cart.file(id); });
                }
                auto &set = stoneSets.emplace_back(room.get());
                set.poses.reserve(room->stones.size());
                for (auto &s : room->stones) {
                    auto match = std::find_if(meshes.begin(), meshes.end(), [&](const auto &m) {
                        return m.first->width == s.width && m.first->height == s.height && m.first->spikes == s.spikes;
                    });
                    if (match == meshes.end()) {
                        meshes.emplace_back(&s, cache.stone(s, stoneMaterials));
                        match = meshes.end() - 1;
                    }
                    set.poses.push_back(match->second);
                }
            }
            for (auto s : room->springs) {
                unsigned height = s.settings & 7;
                auto &pose = springs.at(height);
                if (!pose.count) {
                    if (!springCap.texture) {
                        springCap = Cache::platformTexture(cart.file(FILE_ENEMY_I_KINOKO_ASHIB_T_NSBTX), gpu, 3);
                        springStem = Cache::platformTexture(cart.file(0x53f), gpu, 4);
                    }
                    pose = cache.spring((height + 1) * 16 + 4, springCap, springStem);
                }
            }
            if (!room->pulses.empty() && pulsePoses.empty()) {
                auto cap = Cache::platformTexture(cart.file(FILE_ENEMY_I_KINOKO_ASHIB_Y_NSBTX), gpu, 3);
                auto stem = Cache::platformTexture(cart.file(0x543), gpu, 4);
                // Share indexed geometry across holds, repeated quivers and all
                // placements. No vertex uploads are needed as the width changes.
                pulseIndex.reserve(PulseFrame::count);
                std::vector<unsigned> unique;
                for (unsigned i = 0; i < PulseFrame::count; ++i) {
                    auto &f = PulseFrame::at(i);
                    auto same = std::ranges::find_if(unique, [&](unsigned j) {
                        auto &g = PulseFrame::at(j);
                        return f.drawExtra == g.drawExtra && f.thickness == g.thickness;
                    });
                    if (same == unique.end()) {
                        pulseIndex.push_back(std::uint16_t(pulsePoses.size()));
                        unique.push_back(i);
                        pulsePoses.push_back(cache.pulse(f, cap, stem));
                    } else {
                        pulseIndex.push_back(pulseIndex[*same]);
                    }
                }
            }
            if (!room->heightMushrooms.empty()) {
                if (room->kuriboArena) {
                    rideCaps[0] = rideTexture(FILE_ENEMY_I_KINOKO_ASHIB3U_NSBTX, 0);
                    rideStem = rideTexture(FILE_ENEMY_I_KINOKO_KUKI_U3_NSBTX, 8);
                } else if (!rideStem.texture) {
                    rideCaps[0] = rideTexture(FILE_ENEMY_I_KINOKO_ASHIB_U_NSBTX, 0);
                    rideCaps[1] = rideTexture(FILE_ENEMY_I_KINOKO_ASHIB2U_NSBTX, 1);
                    rideStem = rideTexture(FILE_ENEMY_I_KINOKO_KUKI_U_NSBTX, 2);
                }
                auto &poses = heightSets.emplace_back(room.get()).poses;
                auto &spawns = room->heightMushrooms;
                poses.reserve(spawns.size());
                for (auto &spawn : spawns) {
                    auto same = std::find_if(spawns.begin(), spawns.end(),
                                             [&](auto &s) { return spawn.settings == s.settings; });
                    size_t index = same - spawns.begin();
                    if (index != poses.size()) {
                        poses.push_back(poses[index]);
                        continue;
                    }
                    RideHeightMushroom platform(spawn);
                    poses.push_back(cache.heightMushroom(platform, rideCaps[!platform.rising()], rideStem));
                }
            }
            if (!room->cloudSpans.empty() && !cloudMeshes) {
                cloudMeshes = std::make_unique<CloudMeshes>();
                auto data = unpack(cart.file(FILE_ENEMY_I_KUMO_NSBTX).subspan(4));
                Resource root{data};
                // The 3-2 cloud stays resident through the linked World 3
                // underwater rooms. Leave their textures and palettes intact.
                TextureBank bank(gpu, root.at(root.word(16)), 0x75800, 0x15f80);
                unsigned longest = 0;
                for (auto &view : level.areas()) {
                    for (auto &at : view->cloudSpans) {
                        longest = std::max(longest, at.spans - 2);
                    }
                }
                for (unsigned i = 0; i < cloudMeshes->bent.size(); ++i) {
                    auto material = bank.material(i, i ? 0 : 0x10000, 0);
                    cloudMeshes->bent[i] = cache.surfaceStrip(material, 8, true, true);
                    if (!i) {
                        for (unsigned j = 1; j <= longest; ++j) {
                            cloudMeshes->flat[j] = cache.surfaceStrip(material, 8 * j, false, true);
                        }
                    }
                }
            }
            if (!room->swings.empty() && !swingMeshes) {
                swingMeshes = std::make_unique<SwingMeshes>();
                auto &meshes = *swingMeshes;
                auto cap = Cache::platformTexture(cart.file(FILE_ENEMY_I_KINOKO_ASHIB_S_NSBTX), gpu, 0);
                auto stalk = Cache::platformTexture(cart.file(0x53d), gpu, 2);
                for (auto &at : room->swings) {
                    if (at.mushroom) {
                        auto &mesh = meshes.caps[at.widthIndex()];
                        if (!mesh.count) {
                            mesh = cache.platform(at.widthIndex(), cap, stalk);
                        }
                    }
                }
                if (room->swingCourse() || room->railClouds()) {
                    // Keep the hub's 4x4 selectors clear of the rail room's sprite data.
                    Model hub(gpu, cart.file(FILE_ENEMY_W_NEGI_NSBMD), 0, room->railClouds() ? 0x7c800 : 0x7c000,
                              0x15d00);
                    Pose pose(Pose::View::Front);
                    pose.send(0x13, 0);
                    hub.shape(pose, 0, 0, 0, 0x100400);
                    meshes.hub = cache.append(pose, 1.f);
                    meshes.hub.rotateZ = true;
                    Resource root{cart.file(FILE_ENEMY_W_BOU_NSBTX)};
                    TextureBank rod(gpu, root.at(root.word(16)), room->railClouds() ? 0x76000 : 0x74000,
                                    room->railClouds() ? 0x15f00 : 0x15e00);
                    for (auto &at : room->swings) {
                        if (at.mushroom) {
                            continue;
                        }
                        auto &mesh = meshes.rods[at.settings & 7];
                        if (mesh.count) {
                            continue;
                        }
                        // WBouDrawer uses two texels per pixel along the rod.
                        unsigned base = cache.vertices.size();
                        unsigned first = cache.indices.size();
                        int length = at.length() - 8;
                        cache.rectangle(base, rod.material(0, 0x20000), -4, 0, 4, length);
                        cache.rectangle(base, rod.material(1, 0), -4, length, 4, length + 8);
                        for (unsigned i = base; i < cache.vertices.size(); ++i) {
                            cache.vertices[i].s *= 2;
                            cache.vertices[i].t *= 2;
                        }
                        mesh = cache.finish({first, 0, {}}, base);
                        mesh.rotateZ = true;
                    }
                }
            }
            for (auto spawn : room->mushrooms) {
                RockingMushroom m(spawn);
                auto &pose = platforms[m.texture][m.width];
                if (pose.count) {
                    continue;
                }
                if (!stem.texture) {
                    stem = Cache::platformTexture(cart.file(0x53b), gpu, 2);
                }
                auto &surface = caps[m.texture];
                if (!surface.texture) {
                    surface = Cache::platformTexture(cart.file(capFiles[m.texture]), gpu, m.texture);
                }
                pose = cache.platform(m.width, surface, stem);
            }
        }
    }
    if (hasWhomps) {
        // One immutable mesh per distinct joint frame and orientation.
        // Neither the hold nor the repeated half-speed frames need copies.
        whomp = std::make_unique<WhompPoses>();
        Model model(gpu, cart.file(FILE_ENEMY_BATTAN_NSBMD), 0, 0x52000, 0xc600);
        auto clips = Resource{cart.file(FILE_ENEMY_BATTAN_NSBCA)}.at(20);
        auto bake = [&](int index, unsigned track, unsigned frame, int pitch = 0, int yaw = 0) {
            Pose pose(Pose::View::Front);
            if (yaw) {
                auto [c, s] = fixedTurn(yaw);
                for (int v : {int(c), 0, -int(s), 0, 4096, 0, int(s), 0, int(c)}) {
                    pose.send(0x1a, v);
                }
            }
            if (pitch) {
                auto [c, s] = fixedTurn(pitch);
                for (int v : {4096, 0, 0, 0, int(c), int(s), 0, -int(s), int(c)}) {
                    pose.send(0x1a, v);
                }
            }
            constexpr unsigned parents[] = {0, 0, 0, 0, 0};
            pose.animate(clips.item(track), frame, parents, true);
            model.shape(pose, 0, 0, 0, 0x50000);
            (*whomp)[index] = cache.append(pose, 1.625f);
        };
        bake(0, 0, 0);
        for (int i = 0; i < Whomp::jumpFrames; ++i) {
            bake(1 + i, 1, i);
        }
        for (int i = 0; i < Whomp::tiltSteps; ++i) {
            bake(Whomp::tiltBase + i, 1, Whomp::jumpFrames - 1, (i + 1) * 0x400);
        }
        bake(Whomp::flat + 1, 1, Whomp::jumpFrames - 1, 0x4000, 0x200);
        bake(Whomp::flat + 2, 1, Whomp::jumpFrames - 1, 0x4000, -0x200);
        for (int i = 0; i < Whomp::riseSteps; ++i) {
            bake(Whomp::riseBase + i, 2, i / 2, 0x4000 - i * 0x100);
        }
        for (int i = Whomp::riseSteps / 2; i < Whomp::riseFrames; ++i) {
            bake(Whomp::riseBase + Whomp::riseSteps / 2 + i, 2, i);
        }
        for (unsigned i = 0; i < WhompPatrol::walkFrames; ++i) {
            bake(Whomp::poseCount + i, 3, i);
        }
    }
    if (tankFight) {
        auto &set = *(tankModels = std::make_unique<TankModels>());
        // All three body models have an identical TEX0. The tires use
        // its second image and palette. Share those uploads and selectors.
        constexpr unsigned files[]{FILE_ENEMY_BODY_1_NSBMD, FILE_ENEMY_BODY_2_NSBMD, FILE_ENEMY_BODY_3_NSBMD};
        auto bank = Model::upload(gpu, cart.file(files[0]), 0xdc00, 0x2b00);
        auto clips = Resource{cart.file(FILE_ENEMY_CHOROTANK_NSBCA)}.at(20);
        constexpr unsigned parents[]{0, 0, 0};
        for (unsigned i = 0; i < 3; ++i) {
            Model model(cart.file(files[i]), 0, bank);
            auto &frames = set.decks[i];
            // One idle pose, then one frame for each firing key.
            auto bake = [&](Pose &pose) {
                unsigned first = i ? 0 : 1;
                model.shape(pose, 1, first ^ 1, 1);
                pose.environmentMap(16);
                model.shape(pose, 1, first, 2, 0x80030000);
                model.shape(pose, 2, 2, 1);
                pose.environmentMap(16);
                model.shape(pose, 2, 3, 0, 0x80030000);
                return cache.append(pose, 1.f);
            };
            frames.resize(21);
            auto poses = std::span(frames);
            bakeClip(poses.first(1), clips.item(2 + i), Pose::View::Flag, parents, true, bake);
            bakeClip(poses.subspan(1), clips.item(5 + i), Pose::View::Flag, parents, true, bake);
        }
        Model tire(cart.file(FILE_ENEMY_TIRE_NSBMD), 0, bank);
        // The tire display list restores three joint slots inside one
        // strip. Fill all three before drawing. Each cached pose combines
        // the axle and wheels and shares the body texture bank.
        for (unsigned step = 0; step < set.wheels.size(); ++step) {
            Pose pose(Pose::View::Flag);
            auto root = tire.mdl.at(64).item(0, 0);
            for (unsigned offset : {4, 8, 12}) {
                pose.send(0x1c, root.word(offset));
            }
            pose.send(0x13, 0);
            auto [cosine, sine] = fixedTurn(step * 0x800);
            for (unsigned i = 1; i <= 3; ++i) {
                pose.send(0x14, 0);
                auto node = tire.mdl.at(64).item(i, 0);
                for (unsigned offset : {4, 8, 12}) {
                    pose.send(0x1c, node.word(offset));
                }
                for (int v : {4096, 0, 0, 0, int(cosine), int(sine), 0, -int(sine), int(cosine)}) {
                    pose.send(0x1a, v);
                }
                // Each wheel has an authored -90 degree Z pivot. Its
                // axle lies on local Y. Turn it onto the tank's X axis
                // before applying the drive rotation from ov019.
                for (int v : {0, -4096, 0, 4096, 0, 0, 0, 0, 4096}) {
                    pose.send(0x1a, v);
                }
                pose.send(0x13, i);
            }
            tire.shape(pose, 0, 0, 1);
            tire.shape(pose, 1, 1, 1);
            set.wheels[step] = cache.append(pose, 1.f);
        }
        Model pilot(gpu, cart.file(FILE_ENEMY_CHOROPU_NSBMD), 0, 0xe500, 0x3060);
        auto actions = Resource{cart.file(FILE_ENEMY_CHOROPU_NSBCA)}.at(20);
        constexpr unsigned joints[]{0, 0, 0, 0, 3, 4, 0};
        for (unsigned i : {0u, 1u, 4u, 6u, 7u}) {
            auto clip = actions.item(i);
            auto &frames = set.pilot[i];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Walker, joints, true, [&](Pose &p) {
                pilot.shape(p, 0, 0, 0);
                return cache.append(p, 1.f);
            });
        }
        auto raw = unpack(cart.file(0x4d1).subspan(4));
        auto motion = unpack(cart.file(0x4d0).subspan(4));
        Model bomb(gpu, raw, 0, 0xe900, 0x3230);
        constexpr unsigned feet[]{0, 0, 0, 0, 0, 0};
        bakeClip(set.bomb, Resource{motion}.at(20).item(0), Pose::View::Walker, feet, true, [&](Pose &p) {
            bomb.shape(p, 0, 0, 0);
            bomb.shape(p, 0, 1, 0);
            bomb.shape(p, 1, 2, 0);
            return cache.append(p, 1.f);
        });
    }
    if (peteyFight) {
        // 4x4 selectors occupy 0x23000..0x237ff in slot 1.
        Model model(gpu, cart.file(FILE_ENEMY_BOSS_PACKUN_NSBMD), 0, 0x6000, 0x5000);
        auto clips = Resource{cart.file(FILE_ENEMY_BOSS_PACKUN_NSBCA)}.at(20);
        for (unsigned i = 0; i < peteyClips.size(); ++i) {
            if (i == 9) {
                continue;
            }
            auto &frames = peteyClips[i];
            frames.resize(Course::PeteyArena::lengths[i]);
            bakeClip(frames, clips.item(i), Pose::View::Front, peteyParents, true, [&](Pose &p) {
                model.shape(p, 11, 0, 0, 0xf0000);
                auto draw = cache.append(p, peteyScale / 4096.f);
                draw.yaw = true;
                return draw;
            });
        }
    }
    if (waterFight) {
        Model model(gpu, cart.file(FILE_ENEMY_BOSSPUKU_NSBMD), 0, 0x1000, 0xc800);
        auto clips = Resource{cart.file(FILE_ENEMY_BOSSPUKU_NSBCA)}.at(20);
        for (unsigned i = 0; i < skipperClips.size(); ++i) {
            auto clip = clips.item(i);
            auto &frames = skipperClips[i];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Front, skipperParents, true, [&](Pose &p) {
                model.shape(p, 0, 0, 0, 0xf0000);
                auto draw = cache.append(p, skipperScale / 4096.f);
                draw.yaw = true;
                return draw;
            });
        }
    }
    if (winterRoom) {
        if (hasHammer) {
            bakeBro(*winterBro, winter->brothers);
        }
        Model model(gpu, cart.file(FILE_ENEMY_GABON_NSBMD), 0, 0x2000, 0x800);
        auto clips = Resource{cart.file(FILE_ENEMY_GABON_NSBCA)}.at(20);
        for (unsigned i = 0; i < winter->spikes.size(); ++i) {
            auto clip = clips.item(i);
            auto &frames = winter->spikes[i];
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Front, spikeParents, true, [&](Pose &p) {
                model.shape(p, 0, 0, 0, 0xf0000);
                auto draw = cache.append(p, 1.f);
                draw.yaw = true;
                return draw;
            });
        }
        auto item = [&](unsigned file, unsigned tex, unsigned pal, unsigned wrap = 0x30000) {
            Model obj(gpu, cart.file(file), 0, tex, pal);
            Pose p(Pose::View::Front);
            p.send(0x13, 0);
            obj.shape(p, 0, 0, 0, wrap);
            auto draw = cache.append(p, 1.f);
            draw.rotateZ = true;
            return draw;
        };
        if (hasHammer) {
            winter->hammer = item(FILE_ENEMY_M_HAMMER_NSBMD, 0x2400, 0xa00, 0x70000);
        }
        winter->ball = item(FILE_ENEMY_I_YUKIDAMA_NSBMD, 0x2500, 0xa80);
        winter->branches[0] = item(FILE_ENEMY_I_MOMINOKI_EDA_NSBMD, 0x2600, 0xaa0);
        winter->branches[1] = item(FILE_ENEMY_I_MOMINOKI_EDA2_NSBMD, 0x2800, 0xac0);
        winter->patch = item(FILE_ENEMY_I_MOMINOKI_YUKI2_NSBMD, 0x2a00, 0xae0);
        winter->landed = item(FILE_ENEMY_I_MOMINOKI_YUKI3_NSBMD, 0x2b00, 0xb00);
    }
    if (hasFlyingCoin) {
        // Pata block uses one model with two wing joints. Bake each
        // authored pose once. Flight and wave timing remain independent.
        Model wing(gpu, cart.file(FILE_ENEMY_PATA_BLOCK_NSBMD), 0, 0x3400, 0xb40);
        auto clip = Resource{cart.file(FILE_ENEMY_PATA_BLOCK_NSBCA)}.at(20).item(0);
        constexpr unsigned parents[] = {0, 0, 0};
        flyingBlock.resize(clip.u16(4));
        bakeClip(flyingBlock, clip, Pose::View::Front, parents, true, [&](Pose &p) {
            wing.shape(p, 0, 0, 0);
            wing.shape(p, 1, 1, 2);
            wing.shape(p, 2, 2, 2);
            return cache.append(p, 1.f);
        });
    }
    if (hasTurntables) {
        // Bake the two animated joints at their five discrete angles.
        // The long half turn uses the actor yaw in the vertex shader.
        Model table(gpu, cart.file(FILE_ENEMY_W_TURNTABLE_NSBMD), 0, 0x5e000, 0x15000);
        for (int tilt = 0; tilt <= 4; ++tilt) {
            Pose p(Pose::View::Front);
            auto joint = [&](int x, int y, int cosine, int sine, unsigned slot) {
                for (int v : {x, y, 0}) {
                    p.send(0x1c, v);
                }
                for (int v : {cosine, sine, 0, -sine, cosine, 0, 0, 0, 4096}) {
                    p.send(0x1a, v);
                }
                p.send(0x13, slot);
            };
            p.send(0x13, 0);
            joint(0, -32768, 70, 4095, 1);
            auto [c, s] = fixedTurn(tilt * 0x100 - 0x4000);
            joint(32763, 557, c, s, 2);
            auto [u, v] = fixedTurn(-std::min(tilt, 3) * 0x100);
            joint(-56 * 4096, 0, u, v, 3);
            table.shape(p, 3, 0, 0);
            turntable.push_back(cache.append(p, 1.f));
            turntable.back().yaw = true;
        }
    }
    if (hasBalloons) {
        Model ghost(gpu, cart.file(FILE_ENEMY_BALLOON_TERESA_NSBMD), 0, 0x64000, 0x17000);
        auto clips = Resource{cart.file(FILE_ENEMY_BALLOON_TERESA_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0, 0, 0, 0, 0};
        for (unsigned j = 0; j < std::size(Course::Balloon::lengths); ++j) {
            auto clip = clips.item(j);
            for (unsigned i = 0; i < clip.u16(4); ++i) {
                Pose p(Pose::View::Front);
                p.animate(clip, i, std::span(parents).first(clip.u16(6)), true);
                ghost.shape(p, 0, 0, j == 2);
                balloon.push_back(cache.append(p, 1.f));
                balloon.back().yaw = true;
            }
        }
    }
    if (hasFingers) {
        // Finger::DrawObject applies the same eighth turn about X to
        // both clips. Bake it once and share the meshes across the row.
        Model hand(gpu, cart.file(FILE_ENEMY_FINGER_NSBMD), 0, 0x5e000, 0x15000);
        auto clips = Resource{cart.file(FILE_ENEMY_FINGER_NSBCA)}.at(20);
        constexpr unsigned parents[] = {0, 0};
        for (unsigned i = 0; i < finger.size(); ++i) {
            auto clip = clips.item(i);
            auto &frames = finger[i];
            frames.resize(clip.u16(4));
            for (unsigned frame = 0; frame < frames.size(); ++frame) {
                Pose p(Pose::View::Front);
                for (int v : {4096, 0, 0, 0, 2896, 2896, 0, -2896, 2896}) {
                    p.send(0x1a, v);
                }
                p.animate(clip, frame, parents, true);
                hand.shape(p, 1, 0, 0);
                auto &mesh = frames[frame];
                mesh = cache.append(p, 1.f);
                mesh.yaw = true;
            }
        }
    }
    if (hasStrips) {
        // The straight strip is a single two-pixel-wide quad. Stretch
        // the instance in the vertex shader, leaving its vertices static.
        sewer->strip = cache.texturedRect({0, 0}, 2, 1, -1, 0);
    }
    if (hasFingers || hasFlyingCoin || hasStrips) {
        revealedBlock = cache.quad(cache.sprite(gpu, blocks, 4 * 256), 0);
    }
    if (winterRoom || hasGrowingBlocks) {
        // Slot 9, table 5 entries 19 and 20 (tile offsets 0x32 and 0x34).
        for (unsigned i = 0; i < 2; ++i) {
            growing[i] = cache.quad(cache.sprite(gpu, blocks, (25 + i) * 256), 0);
        }
    }
    if (winterRoom) {
        Resource data{cart.file(FILE_ENEMY_I_YUKI_YUKA_NSBTX)};
        TextureBank bank(gpu, data.at(data.word(16)), 0x3000, 0xb20);
        auto strip = bank.material(0, 0x10000);
        for (unsigned i = 1; i < winter->strips.size(); ++i) {
            winter->strips[i] = cache.surfaceStrip(strip, 8 * i);
        }
        winter->bend = cache.surfaceStrip(strip, 8, true);
        for (unsigned i = 0; i < 2; ++i) {
            winter->caps[i] = cache.surfaceStrip(bank.material(i + 1, 0), 16);
        }
    }
    if (crouch) {
        poses(small, false, true);
        poses(large, true, true);
    }
    auto bakeBeetle = [&](Model model, std::vector<g3::Actor> &frames) {
        auto clip = Resource{cart.file(FILE_ENEMY_MET_NSBCA)}.at(20).item(0);
        constexpr unsigned parents[]{0, 0, 1, 2, 2, 2, 2, 2};
        frames.resize(30);
        bakeClip(frames, clip, Pose::View::Walker, parents, true, [&](Pose &pose) {
            // The shell and legs restore slots 0..4, assigned to
            // joints 2..6 by the model. The head uses joint 7 directly.
            for (unsigned slot = 0; slot < 5; ++slot) {
                pose.send(0x14, slot + 2);
                pose.send(0x13, slot);
            }
            model.shape(pose, 0, 1, 1, 0xf0000);
            model.shape(pose, 7, 0, 0, 0xf0000);
            auto mesh = cache.append(pose, 1.f);
            mesh.rotateZ = true;
            return mesh;
        });
    };
    if (hasBeetles) {
        bakeBeetle(Model(gpu, cart.file(FILE_ENEMY_TOGE_MET_BODY_NSBMD), 0, 0x3900, 0xc10), beetleFrames);
    }
    if (hasBuzzy) {
        bakeBeetle(Model(gpu, cart.file(FILE_ENEMY_MET_BODY_NSBMD), 0, 0x13000, 0x1200), buzzyFrames);
        Model shell(gpu, cart.file(FILE_ENEMY_MET_SHELL_NSBMD), 0, 0x13400, 0x1600);
        Pose pose(Pose::View::Walker);
        pose.send(0x13, 0);
        shell.shape(pose, 0, 1, 1, 0xf0000);
        shell.shape(pose, 0, 0, 0, 0xf0000);
        buzzyShell = cache.append(pose, 1.f);
        buzzyShell.rotateZ = true;
    }
    if (hasSnails) {
        // Donketu's five matrix slots match its joints. The vertex shader
        // supplies yaw, including the intermediate frames of a reversal.
        Model snail(gpu, cart.file(FILE_ENEMY_DONKETU_NSBMD), 0, 0x3c00, 0xf00);
        auto clips = Resource{cart.file(FILE_ENEMY_DONKETU_NSBCA)}.at(20);
        constexpr unsigned parents[]{0, 0, 1, 0, 3};
        for (unsigned i = 0; i < snailFrames.size(); ++i) {
            auto &frames = snailFrames[i];
            auto clip = clips.item(i);
            frames.resize(clip.u16(4));
            bakeClip(frames, clip, Pose::View::Front, parents, true, [&](Pose &pose) {
                snail.shape(pose, 0, 2, 1, 0xf0000);
                snail.shape(pose, 0, 1, 0, 0xf0000);
                snail.shape(pose, 0, 0, 2, 0xf0000);
                auto mesh = cache.append(pose, 1.f);
                mesh.yaw = true;
                return mesh;
            });
        }
    }
    gpu.loadActors(cache.vertices, cache.indices, cache.poses);
}
g3::Actor Models::MaskedBoss::pose(const TowerBoss &boss) const {
    unsigned t = boss.frame;
    switch (boss.phase) {
        case TowerBoss::Charge:
            return t < 16 ? windup[t / 2] : hold[((t - 16) / 6) % hold.size()];
        case TowerBoss::Throw:
            return toss[std::min(6u, t * (boss.damage / 0x30 + 1) / 4)];
        case TowerBoss::HighJump:
            return flight;
        case TowerBoss::Stunned:
            return hurt.back();
        default:
            return BossPoses::pose(boss);
    }
}

g3::Actor Models::BossPoses::pose(const TowerBoss &boss) const {
    using B = TowerBoss;
    unsigned t = boss.frame;
    switch (boss.phase) {
        case B::Intro:
            return intro[std::min(8u, t / 15)];
        case B::Leap:
        case B::Run:
        case B::Brake:
            return run[(boss.phase == B::Leap && boss.damage >= 0x60 ? t : t / 2) % run.size()];
        case B::Hurt:
            return hurt[std::min(6u, t / 4)];
        case B::Guard:
            return guard[std::min(7u, t / 4)];
        case B::Rise:
            return guard[7 - t / 2];
        case B::Defeat: {
            auto draw = defeat[t <= 16 ? 0 : std::min(5u, (t - 16) / 8)];
            if (t < 16) {
                draw.rotateZ = true;
                draw.turn = fixedTurn(t * 0x1000);
            }
            return draw;
        }
        case B::Rest:
            return defeat.back();
        case B::Recover:
            return recover[std::min(9u, t / 12)];
        case B::Exit:
            return launch[t / 10];
        case B::Flight:
            return flight;
        default:
            return intro.back();
    }
}

g3::Actor Models::Dry::pose(const CastleBoss &boss) const {
    using B = CastleBoss;
    unsigned t = boss.frame;
    switch (boss.phase) {
        case B::Intro:
            if (t <= 282 + B::dryIntro) {
                return roar[(t > 282 ? t - 282 : 0) * (roar.size() - 1) / B::dryIntro];
            }
            t -= 282 + B::dryIntro;
            break;
        case B::Jump:
            return jump[std::min(7u, t / 5)];
        case B::Throw:
            return toss[(t % B::throwTicks) * toss.size() / B::throwTicks];
        case B::Breathe:
            return breathe[std::min(7u, t / 14)];
        case B::Collapse:
            return defeat[std::min(7u, t / 12)];
        default:
            break;
    }
    return walk[(t % B::moveIn) * walk.size() / B::moveIn];
}

g3::Actor Models::Bridge::pose(const CastleBoss &boss) const {
    using B = CastleBoss;
    unsigned t = boss.frame;
    switch (boss.phase) {
        case B::Intro:
            return t < 323 ? jump.back() : roar[std::min(13u, (t - 323) / 14)];
        case B::Walk:
            return walk[(t / 8) % walk.size()];
        case B::Jump:
            return jump[std::min(7u, t / 7)];
        case B::Breathe:
            return breathe[std::min(7u, t / 14)];
        case B::Collapse:
            if (boss.fall >= B::Bones) {
                return bones[(t / 10) % bones.size()];
            }
            if (boss.fall >= B::Rise) {
                return rise[(t / 10) % rise.size()];
            }
            return defeat[std::min(7u, t / 11)];
        default:
            return idle;
    }
}

void Models::drawGrowing(Course::Spawn at, const Snowfield::Growing &g, g3::Camera view) {
    constexpr int unit = Body::unit;
    auto draw = [&](unsigned frame, int bottom, float depth, float scale) {
        float x = float(at.x) - view.x, y = float(bottom) / unit - view.y;
        if (x >= -48 && x <= 304 && y >= -48 && y <= 256) {
            auto &a = visible.emplace_back(growing[frame]);
            a.anchor = {x, y, scale, depth};
            a.scaleY = scale;
        }
    };
    int bottom = at.y * unit - g.offset;
    for (int height = g.height; height > 0; height -= 16 * unit) {
        draw(0, bottom - height, 0.43f, 1);
    }
    draw(g.offset || g.velocity, bottom + 8 * (g.scale - unit), 0.42f, float(g.scale) / unit);
}

void Models::drawFlyingCoin(const Snowfield::FlyingCoin &f, g3::Camera view) {
    using Flying = Snowfield::FlyingCoin;
    if (f.phase == Flying::Waiting) {
        return;
    }
    float x = float(f.body.x) / Body::unit - view.x, y = float(f.body.y) / Body::unit - view.y;
    if (x < -48 || x > 304 || y < -48 || y > 256) {
        return;
    }
    const auto &mesh = f.phase == Flying::Flight ? flyingBlock[(f.animation / 2) % flyingBlock.size()]
                       : f.phase == Flying::Bump ? question[0]
                                                 : revealedBlock;
    visible.emplace_back(mesh).anchor = {x, y, 1, 0.42f};
}

void Models::drawSnow(const Stage &stage, g3::Camera view) {
    const auto &field = *stage.room().snow;
    const auto &s = stage.snow;
    const auto &art = *winter;
    constexpr int unit = Body::unit;
    auto add = [&](const g3::Actor &mesh, const Body &b, int angle, float depth, float sx = 1, float sy = 1) {
        float x = float(b.x) / unit - view.x, y = float(b.y) / unit - view.y;
        if (x < -48 || x > 304 || y < -48 || y > 256) {
            return;
        }
        auto &a = visible.emplace_back(mesh);
        a.anchor = {x, y, sx, depth};
        a.scaleY = sy;
        if (a.rotateZ || a.yaw) {
            a.turn = fixedTurn(angle);
        }
    };
    for (unsigned i = 0; i < s.branches.size(); ++i) {
        auto at = field.branches[i];
        auto &branch = s.branches[i];
        add(art.branches[at.sign < 0], {(at.x + 5 * at.sign) * unit, at.y * unit}, branch.angle, 0.72f);
        if (branch.phase != Snowfield::Branch::Empty && branch.scale) {
            bool loaded = branch.phase <= Snowfield::Branch::Loosen;
            add(branch.phase == Snowfield::Branch::Landed ? art.landed : art.patch, branch.body,
                loaded ? branch.angle : 0, 0.36f, 1, float(branch.scale) / unit);
        }
    }
    for (auto &e : s.spikes) {
        if (e.state == Snowfield::Spike::Off || e.state == Snowfield::Spike::Gone) {
            continue;
        }
        auto &clip = art.spikes[e.clip()];
        auto frame = e.age / 2;
        add(clip[e.clip() ? std::min<unsigned>(frame, clip.size() - 1) : frame % clip.size()], e.body, e.yaw, 0.46f);
        if (e.holding()) {
            add(art.ball, e.ball, 0, 0.35f, .25f, .25f);
        }
    }
    for (auto &ball : s.balls) {
        float scale = ball.size / 16384.f;
        add(art.ball, ball.body, ball.body.vx > 0 ? -int(ball.age * 0x406) : int(ball.age * 0x406), 0.37f, scale,
            scale);
    }
    if (stage.room().flyingCoin) {
        drawFlyingCoin(s.flying, view);
    }
    if (field.growing) {
        drawGrowing(*field.growing, s.growing, view);
    }
    for (auto &e : s.brothers) {
        if (e.age && !e.gone) {
            add(art.brothers[(e.age / 4) % art.brothers.size()], e.body, 0, 0.45f, e.dir);
        }
    }
    for (auto &h : s.hammers) {
        add(art.hammer, h, -((h.vy + 0x2600) / 0x1e0) * 0x800, 0.34f, h.vx > 0 ? 1.f : -1.f);
    }

    for (unsigned i = 0; i < field.drifts.size(); ++i) {
        auto at = field.drifts[i];
        int x = at.x - int(view.x), y = at.y - int(view.y), end = x + int(at.spans) * 8;
        if (end < -16 || x > 272) {
            continue;
        }
        auto surface = [&](const g3::Actor &mesh, int left) -> g3::Actor & {
            auto &a = visible.emplace_back(mesh);
            a.anchor = {float(left), float(y), 1, 0.23f};
            return a;
        };
        if (x > 0) {
            surface(art.caps[0], x - 16);
        }
        if (end < 256) {
            surface(art.caps[1], end);
        }
        const auto &d = s.drifts[i];
        if (!d.changed) {
            surface(art.strips[at.spans], x);
            continue;
        }
        // Merge adjacent flat spans. Only the compressed footprint and
        // its recovering trail need four subdivisions per span.
        unsigned mask = 0;
        for (unsigned bits = d.changed; bits; bits &= bits - 1) {
            unsigned j = std::countr_zero(bits);
            if (d.draw[j] != Snowfield::Drift::full) {
                mask |= 7u << (j - 2);
            }
        }
        for (unsigned j = 0; j < at.spans;) {
            unsigned flat = std::min(at.spans - j, unsigned(std::countr_zero(mask >> j)));
            int left = x + int(j) * 8;
            if (left >= 256) {
                break;
            }
            if (left + int(std::max(flat, 1u)) * 8 > 0) {
                auto &a = surface(flat ? art.strips[flat] : art.bend, left);
                a.curved = true;
                a.effect = g3::Actor::Effect::Rope;
                a.paletteShift = (j & 7) * 8;
                auto delta = [&](unsigned k) { return std::int16_t(Snowfield::Drift::full - d.draw[k]); };
                a.turn = flat ? std::array<std::int16_t, 2>{} : std::array<std::int16_t, 2>{delta(j), delta(j + 2)};
                a.scaleY = flat ? 0 : delta(j + 1);
            }
            j += std::max(1u, flat);
        }
    }
}

void Models::drawCave(const Stage &stage, g3::Camera view) {
    using Spiny = Stage::CeilingSpiny;
    for (const auto &s : stage.ceilingSpinies) {
        if (s.phase == Spiny::Waiting || s.phase == Spiny::Gone) {
            continue;
        }
        float x = s.body.x / float(Body::unit) - view.x, y = s.body.y / float(Body::unit) - view.y;
        if (x < -16 || x > 272 || y < -16 || y > 216) {
            continue;
        }
        bool shell = s.phase == Spiny::Drop || s.phase == Spiny::Slide;
        auto &actor = visible.emplace_back(shell ? ceilingShell : ceilingWalk[s.frame / 2]);
        actor.anchor = {x, y - 11, 1, 0.44f};
        actor.scaleY = -1;
        actor.turn = fixedTurn(0x8000 - s.yaw);
    }
    for (unsigned i = 0; i < stage.drawbridges.size(); ++i) {
        const auto &bridge = stage.drawbridges[i];
        if (!bridge.active) {
            continue;
        }
        auto [x, y] = stage.room().drawbridges[i];
        for (int side : {1, -1}) {
            int pivot = x - view.x - side * bridge.length;
            if (pivot < (side == 1 ? -bridge.length : 0) - 16 || pivot > (side == 1 ? 256 : 256 + bridge.length) + 16) {
                continue;
            }
            auto &actor = visible.emplace_back(bridgeLeaf);
            actor.anchor = {float(pivot), float(y - view.y), float(side), 0.55f};
            actor.turn = fixedTurn(bridge.angle);
        }
    }
}

void Models::drawBobOmbs(const Stage &stage, g3::Camera view) {
    for (const auto &b : stage.bobOmbs) {
        float x = b.body.x / float(Body::unit) - view.x;
        float y = b.body.y / float(Body::unit) - view.y;
        if (x < -24 || x > 280 || y < -24 || y > 216) {
            continue;
        }
        if (b.phase == Stage::BobOmb::Blast) {
            // Reuse the animated fire bank until particle emitters are ported.
            float scale = 1.f + std::min<int>(b.timer, 16 - b.timer) / 8.f;
            auto &flame = visible.emplace_back(firebar[(b.timer >> 1) & 3]);
            flame.anchor = {x, y, scale, 0.42f};
            flame.scaleY = scale;
        } else if (b.phase == Stage::BobOmb::Flight) {
            auto turn = fixedTurn(-int(b.timer) * 0x300);
            const auto &centre = bombs->flight.anchor;
            float side = b.left ? -1.f : 1.f;
            float dx = (turn[0] * centre[2] - turn[1] * (centre[1] - 6)) / Body::unit;
            float dy = (turn[1] * centre[2] + turn[0] * (centre[1] - 6)) / Body::unit;
            visible.emplace_back(bombs->body).anchor = {x + side * dx, y - 6 - dy, 1, 0.45f + centre[0] / 128.f};
            auto &parts = visible.emplace_back(bombs->flight);
            parts.anchor = {x, y - 6, side, 0.45f};
            parts.turn = turn;
        } else {
            unsigned clip = b.phase == Stage::BobOmb::Held ? 0 : b.fuse ? 2 : 1;
            const auto &parts = bombs->parts[clip][b.frame / 2];
            auto turn = fixedTurn(b.yaw);
            float c = turn[0] / 4096.f, s = turn[1] / 4096.f;
            auto centre = parts.anchor;
            float dx = c * centre[0] + s * centre[2];
            float dz = c * centre[2] - s * centre[0];
            visible.emplace_back(bombs->body).anchor = {x + dx, y - centre[1], 1, 0.45f - dz / 128.f};
            auto &actor = visible.emplace_back(parts);
            actor.anchor = {x, y, 1, 0.45f};
            actor.turn = turn;
        }
    }
}

void Models::drawWigglers(const Stage &stage, g3::Camera view) {
    for (const auto &w : stage.wigglers) {
        for (unsigned i = 0; i < 5; ++i) {
            auto p = w.point(i);
            float x = p.x / float(Body::unit) - view.x;
            float y = p.y / float(Body::unit) - view.y + 1;
            if (x < -28 || x > 284 || y < -16 || y > 230) {
                continue;
            }
            auto pose = w.pose(i);
            auto &actor = visible.emplace_back(wiggler->parts[i][pose.clip][pose.frame]);
            actor.anchor = {x, y, 1, 0.44f + 0.002f * i};
            actor.turn = fixedTurn(p.yaw);
            if (w.pulse) {
                int step = w.pulse & 7;
                actor.scaleY = 1.f + std::min(step, 8 - step) / 16.f;
            }
        }
    }
}

void Models::drawScuttlebugs(const Stage &stage, g3::Camera view) {
    using Bug = Stage::Scuttlebug;
    for (auto &a : stage.scuttlebugs) {
        float x = float(a.body.x) / Body::unit - view.x;
        float y = float(a.body.y) / Body::unit - view.y;
        if (x < -24 || x > 280 || y < -24 || y > 368) {
            continue;
        }
        bool hanging = a.phase < Bug::Falling;
        if (hanging && a.length > 0 && y > 0) {
            auto &line = visible.emplace_back(web->thread);
            line.anchor = {float(a.anchorX) / Body::unit - view.x, float(a.anchorY) / Body::unit - view.y, 1, 0.48f};
            line.scaleY = float(a.length) / Body::unit;
            int angle = a.phase == Bug::Hanging ? fixedTurn(a.age * 0x400)[1] >> 3 : 0;
            line.turn = fixedTurn(angle);
        }
        if (y > 218) {
            continue;
        }
        auto &frames = web->clips[hanging];
        auto &draw = visible.emplace_back(frames[(a.frame / 2) % frames.size()]);
        draw.anchor = {x, y + (hanging ? 8 : 0), float(a.direction), 0.44f};
        if (a.phase == Bug::Flattened) {
            draw.scaleY = 0.25f;
        }
    }
}

void Models::drawMechanisms(const Stage &stage, g3::Camera view) {
    if (stage.hasMechanisms(Stage::ChainPosts)) {
        constexpr float unit = Body::unit;
        for (const auto &h : stage.chainChomps) {
            if (!h.visible()) {
                continue;
            }
            int x = h.at.x - int(view.x), y = h.at.y - int(view.y);
            if (h.sink < 24 && x > -8 && x < 264 && y > 0 && y < 192 + h.postHeight()) {
                visible.emplace_back(chainChomp->posts[h.sink]).anchor = {float(x), float(y), 1.f, 0.54f};
            }
            for (const auto &p : h.links) {
                float lx = p.x / unit - view.x, ly = p.y / unit - view.y;
                if (lx > -8 && lx < 264 && ly > -8 && ly < 200) {
                    visible.emplace_back(chainChomp->link).anchor = {lx, ly, 1.f, 0.52f};
                }
            }
            float px = h.pivot.x / unit - view.x, py = h.pivot.y / unit - view.y;
            if (px <= -36 || px >= 292 || py <= -36 || py >= 228) {
                continue;
            }
            const auto &frames = chainChomp->jaws[h.phase == ChainChomp::Lunge];
            unsigned frame = h.phase == ChainChomp::Aim ? h.age : h.age >> 1;
            auto &draw = visible.emplace_back(frames[frame % frames.size()]);
            // Pitch the left-facing side view, then turn about world Y.
            auto [c, s] = fixedTurn(h.yaw + 0x4000);
            draw.anchor = {px, py, c / 4096.f, 0.45f};
            draw.scaleY = s / 4096.f;
            draw.turn = fixedTurn(h.pitch);
        }
    }
    if (stage.hasMechanisms(Stage::SnakeBlocks)) {
        auto drawSnake = [&](const SnakeBlock &snake, const Course::SnakePath &path) {
            for (unsigned part = 0; part < path.length; part += snake.finish ? 1 : path.length - 1) {
                if (!snake.visible(part, path.length)) {
                    continue;
                }
                auto at = snake.position(path, part);
                float x = float(at.x) / Body::unit - view.x, y = float(at.y) / Body::unit - view.y;
                if (x > -16 && x < 256 && y > -16 && y < 192) {
                    auto &draw = visible.emplace_back(snakeBlock);
                    draw.anchor = {x + 8, y + 16, 1, 0.44f};
                    draw.paletteShift += stage.room().paletteIndex * (Cache::paletteStride / 16);
                }
            }
        };
        auto &first = stage.room().snake;
        drawSnake(stage.snake, first);
        if (first.second) {
            drawSnake(stage.secondSnake, *first.second);
        }
    }
    for (size_t i = 0; i < stage.spikeBalls.size(); ++i) {
        auto &motion = stage.spikeBalls[i];
        if (!motion.active) {
            continue;
        }
        auto &at = stage.room().spikeBalls[i];
        auto &draw = visible.emplace_back(spikeBall);
        draw.anchor = {float(at.x) - view.x, float(at.y) - view.y, 1, 0.42f};
        draw.turn = fixedTurn(motion.turn);
    }
    if (stage.hasMechanisms(Stage::Burners)) {
        for (size_t i = 0; i < stage.burners.size(); ++i) {
            const auto &state = stage.burners[i];
            if (!state.active) {
                continue;
            }
            auto jet = stage.room().burners[i];
            int x = jet.x - int(view.x), y = jet.y - int(view.y);
            if (x > -8 && x < 264 && y > -8 && y < 200) {
                auto &draw = visible.emplace_back(burners->cannon);
                draw.anchor = {float(x), float(y), 1, 0.42f};
                if (jet.dy) {
                    draw.rotateZ = true;
                    draw.turn = {0, 4096};
                }
            }
            if (!state.shown) {
                continue;
            }
            x += 8 * jet.dx;
            y += 8 * jet.dy;
            int reach = jet.cycling ? 112 : 51;
            int endX = x + jet.dx * reach, endY = y + jet.dy * reach;
            if (std::max(x, endX) < -10 || std::min(x, endX) >= 266 || std::max(y, endY) < -10 ||
                std::min(y, endY) >= 202) {
                continue;
            }
            auto &draw = visible.emplace_back(burners->flames[state.frame]);
            float scale = state.scale / 4096.f;
            float length = jet.cycling ? burners->stretch * scale : scale;
            draw.anchor = {float(x), float(y), jet.dx ? length : scale, 0.41f};
            draw.scaleY = jet.dy ? length : scale;
            draw.rotateZ = true;
            draw.turn = {std::int16_t(jet.dx * 4096), std::int16_t(-jet.dy * 4096)};
        }
    }
    if (stage.hasMechanisms(Stage::Firebars)) {
        for (size_t i = 0; i < stage.firebars.size(); ++i) {
            auto motion = stage.firebars[i];
            if (!motion.active) {
                continue;
            }
            const auto &bar = stage.room().firebars[i];
            int x = bar.x - int(view.x), y = bar.y - int(view.y);
            // A rotating 16-pixel square can reach nearly 12 pixels
            // from its centre when a corner faces the viewport.
            int edge = bar.reach() + 12;
            if (x <= -edge || x >= 256 + edge || y <= -edge || y >= 192 + edge) {
                continue;
            }
            constexpr int unit = Body::unit;
            auto mesh = firebar[(motion.age >> 1) & 3];
            mesh.rotateZ = true;
            mesh.turn = fixedTurn(motion.age * 0xa3d);
            auto flame = [&](int fx, int fy, float scale) {
                if (fx <= -12 * unit || fx >= 268 * unit || fy <= -12 * unit || fy >= 204 * unit) {
                    return;
                }
                auto &draw = visible.emplace_back(mesh);
                draw.anchor = {fx / float(unit), fy / float(unit), scale, 0.42f};
                draw.scaleY = scale;
            };
            x *= unit;
            y *= unit;
            flame(x, y, 0.5625f);
            auto [dx, dy] = motion.stride(bar);
            for (int j = 1; j <= bar.count; ++j) {
                flame(x + dx * j, y + dy * j, 1.f);
                if (bar.opposite) {
                    flame(x - dx * j, y - dy * j, 1.f);
                }
            }
        }
    }
    if (stage.hasMechanisms(Stage::SnowAndLifts)) {
        if (stage.room().snow) {
            drawSnow(stage, view);
        } else if (stage.room().flyingCoin) {
            drawFlyingCoin(stage.snow.flying, view);
        } else {
            for (const auto &block : stage.flyingRow) {
                drawFlyingCoin(block, view);
            }
        }
        if (stage.boardMotion.active) {
            const auto &at = stage.boardMotion.body;
            float x = at.x / float(Body::unit) - view.x, y = at.y / float(Body::unit) - view.y;
            if (x > -8 && x < 264 && y >= 0 && y < 210) {
                auto &draw = visible.emplace_back(jumpBoard);
                draw.anchor = {x, y, 1, 0.6f};
                draw.scaleY = 12.f * (stage.jumpBoard.scale() - Body::unit) / Body::unit;
            }
        }
        if (stage.room().shiftingShaft()) {
            auto &lift = stage.shiftingLift;
            int x = lift.x >> 12, y = (lift.y >> 12) - int(view.y);
            auto place = [&](int center) {
                auto &draw = visible.emplace_back((*shiftingDecks)[lift.pose()]);
                draw.anchor = {float(center), float(y), 1, 0.65f};
                draw.turn = lift.turn;
            };
            if (y > -32 && y < 224) {
                place(x);
                if (x < 57 || x > 199) {
                    place(x < 128 ? x + 256 : x - 256);
                }
            }
        }
        if (stage.room().shaftLift) {
            const auto &lift = stage.shaftLift;
            float x = lift.x / float(Body::unit) - view.x, y = lift.y / float(Body::unit) - view.y;
            if (x > -72 && x < 256 + 72 && y > -72 && y < 192 + 72) {
                auto &draw = visible.emplace_back(shaftLift);
                draw.anchor = {x, y, 1, 0.65f};
                draw.turn = lift.turn;
            }
        }
        for (const auto &rail : stage.rails) {
            if (!rail.age) {
                continue;
            }
            int x = (rail.x >> 12) - int(view.x), y = (rail.y >> 12) - int(view.y);
            if (x > -32 && x < 288 && y > -8 && y < 200) {
                visible.emplace_back(desert->lifts[4]).anchor = {float(x), float(y), 1, 0.45f};
            }
        }
        for (const auto &lift : stage.squares) {
            if (lift.pause < 0 && lift.hub.flag) {
                continue;
            }
            int x = lift.hub.x - int(view.x), y = lift.hub.y - int(view.y);
            // Include the enlarged silhouette during the switch animation.
            const int radius =
                ((lift.hub.shape == Course::Square::Rectangle ? 36 : 34) * lift.scale + Body::unit - 1) / Body::unit;
            if (x > -radius && x < 256 + radius && y > -radius && y < 192 + radius) {
                auto &draw = visible.emplace_back(lift.hub.shape == Course::Square::Triangle    ? triangleLift
                                                  : lift.hub.shape == Course::Square::Rectangle ? rectangleLift
                                                                                                : squareLift);
                draw.scaleY = lift.scale / float(Body::unit);
                draw.anchor = {float(x), float(y), draw.scaleY, 0.65f};
                // TriLift::DrawObject adds a half-turn to align the flat
                // edge of the mesh with its initial support line.
                draw.turn = lift.turn;
                if (lift.hub.shape == Course::Square::Triangle) {
                    draw.turn[0] = -draw.turn[0];
                    draw.turn[1] = -draw.turn[1];
                }
            }
        }
        auto drawLine = [&](const Stage::Pendulum &line, bool vine) {
            int half = vine ? 16 : 4;
            // ExtendedCurveBand duplicates the anchor and extrapolates
            // the last point so the final span ends at the chain tip.
            int distance = 0;
            for (int i = 0; i < 3; ++i) {
                auto centre = line.points[i], prev = line.points[std::max(0, i - 1)], next = line.points[i + 1];
                int divisor = i == 2 ? 1 : 2;
                int start = distance;
                distance += (i ? line.lengths[i - 1] / 2 : 0) + line.lengths[i] / divisor;
                if (distance - start < 0x100) {
                    continue;
                }
                float x = centre.x / float(Body::unit) + .5f - view.x;
                float y = centre.y / float(Body::unit) - view.y;
                float ax = (prev.x - centre.x) / (2.f * Body::unit);
                float ay = (centre.y - prev.y) / (2.f * Body::unit);
                float bx = (next.x - centre.x) / float(divisor * Body::unit);
                float by = (centre.y - next.y) / float(divisor * Body::unit);
                if (x + std::max({ax, bx, 0.f}) < -half || x + std::min({ax, bx, 0.f}) > 256 + half ||
                    y - std::max({ay, by, 0.f}) > 192 + half || y - std::min({ay, by, 0.f}) < -half) {
                    continue;
                }
                auto span = [&](const g3::Actor &mesh, float cx, float cy, float left, float top, float right,
                                float bottom, int u0, int u1) {
                    auto &draw = visible.emplace_back(mesh);
                    draw.anchor = {cx, cy, left, .72f};
                    draw.scaleY = top;
                    draw.turn = {std::int16_t(std::lround(right * 128)), std::int16_t(std::lround(bottom * 128))};
                    draw.paletteShift = u0 | (u1 << 12);
                };
                if (!vine) {
                    span(swingSpan, x, y, ax, ay, bx, by, start >> 8, distance >> 8);
                    continue;
                }
                // ThreePartCurveBand addresses twice the native distance.
                // Split only at the two 16px caps. Restrict the quadratic
                // to each interval and let the existing GPU strip bend it.
                const int edges[]{0, 16 * Body::unit, line.total - 16 * Body::unit, line.total};
                int first = i ? line.lengths[i - 1] / 2 : 0;
                int last = distance - start - first;
                float lo = 0;
                for (int part = 0; part < 3; ++part) {
                    int from = std::max(start, edges[part]), to = std::min(distance, edges[part + 1]);
                    if (to <= from) {
                        continue;
                    }
                    // Invert d(t) = 2*first*t + (last-first)*t*t.
                    float d = float(to - start);
                    float hi =
                        to == distance ? 1.f : d / (first + std::sqrt(float(first) * first + (last - first) * d));
                    float u = 1 - lo, v = 1 - hi, dt = hi - lo;
                    if (to - from >= 128) {
                        span(vineSpans[part], x + u * v * ax + lo * hi * bx, y - u * v * ay - lo * hi * by,
                             dt * (u * ax - lo * bx), dt * (u * ay - lo * by), dt * (hi * bx - v * ax),
                             dt * (hi * by - v * ay), (from - edges[part]) >> 7, (to - edges[part]) >> 7);
                    }
                    lo = hi;
                }
            }
        };
        if (stage.pendulum.active && stage.vines.empty()) {
            drawLine(stage.pendulum, false);
        }
        for (unsigned i = 0; i < stage.vines.size(); ++i) {
            const auto &line = i == stage.riderVine ? stage.pendulum : stage.vines[i];
            if (line.active) {
                drawLine(line, true);
            }
        }
    }
    if (stage.hasMechanisms(Stage::CannonMounts)) {
        for (unsigned i : stage.activeBatteries) {
            const auto &state = stage.batteries[i];
            const auto &mount = stage.room().batteries[i];
            int x = mount.x - int(view.x);
            if (mount.magnum) {
                if (x >= -40 && x < 296) {
                    float y = float(mount.base - int(view.y));
                    visible.emplace_back(battery->largeStand).anchor = {float(x), y, 1, 0.64f};
                    unsigned phase = state.pulse ? battery->largeBarrel.size() - state.pulse : 0;
                    visible.emplace_back(battery->largeBarrel[phase]).anchor = {float(x), y, 1, 0.62f};
                }
                continue;
            }
            if (x < -12 || x >= 268) {
                continue;
            }
            if (mount.segments) {
                int base = mount.base - int(view.y);
                for (unsigned j = 0; j < mount.segments; ++j, base -= 16) {
                    if (base > 0 && base < 208) {
                        auto &draw = visible.emplace_back(battery->segment[(mount.followers >> j) & 1]);
                        draw.turn = fixedTurn(state.yaw(mount, j));
                        draw.anchor = {float(x), float(base), 1.f, 0.62f};
                    }
                }
                continue;
            }
            float y = float(mount.base - int(view.y) - 8);
            int age = 31 - state.pulse;
            int pulse = age < 16 ? std::min(age + 1, 15 - age) : age < 23 && (age & 1) ? 4 : 0;
            const auto &poses = pulse ? battery->stand : battery->idle;
            visible.emplace_back(poses[mount.extensions]).anchor = {float(x), y, 1, 0.64f};
            if (pulse) {
                auto &barrel = visible.emplace_back(battery->barrel);
                barrel.scaleY = 1 + pulse / 16.f;
                barrel.anchor = {float(x), y - 16 * (mount.extensions + 1), barrel.scaleY, 0.62f};
            }
        }
    }
    if (!stage.bullets.empty()) {
        for (const auto &shot : stage.bullets) {
            float x = shot.x / float(Body::unit) - view.x, y = shot.y / float(Body::unit) - view.y;
            if (shot.magnum) {
                if (x >= -40 && x < 296 && y >= -32 && y < 224) {
                    auto &draw = visible.emplace_back(battery->largeBullet);
                    draw.anchor = {x, y, float(-shot.direction), 0.6f};
                    if (shot.fall) {
                        draw.rotateZ = true;
                        draw.turn = fixedTurn(shot.fall * 0x200);
                    }
                }
                continue;
            }
            if (x >= -16 && x < 272 && y >= -16 && y < 208) {
                if (shot.rollStart && !shot.fall) {
                    auto &draw = visible.emplace_back(battery->rollingBullet);
                    draw.anchor = {x, y, 0, 0.6f};
                    draw.turn = shot.roll(stage.ticks);
                    continue;
                }
                auto &draw = visible.emplace_back(battery->bullet);
                draw.anchor = {x, y, float(-shot.direction), 0.6f};
                if (shot.fall) {
                    draw.rotateZ = true;
                    draw.turn = fixedTurn(shot.fall * 0x200);
                }
            }
        }
    }
    if (stage.hasMechanisms(Stage::Crushers)) {
        for (size_t i = 0; i < stage.thwomps.size(); ++i) {
            auto at = stage.room().thwomps[i];
            int x = at.x - int(view.x);
            if (x < -36 || x > 292) {
                continue;
            }
            auto &t = stage.thwomps[i];
            float y = t.y / float(Body::unit) - view.y;
            if (y < 0 || y > 264) {
                continue;
            }
            auto &draw = visible.emplace_back(thwomp[t.face()]);
            draw.scaleY = (at.big ? 0x1666 : 0xb33) / float(Body::unit);
            draw.anchor = {float(x + t.shake()), y, draw.scaleY, 0.36f};
        }

        for (size_t i = 0; i < stage.whomps.size(); ++i) {
            const auto &w = stage.whomps[i];
            const auto &at = stage.room().whomps[i];
            int x = at.x - int(view.x);
            if (w.phase == Whomp::Broken || x <= -40 || x >= 296) {
                continue;
            }
            auto &draw = visible.emplace_back((*whomp)[w.pose()]);
            draw.anchor = {float(x), at.y - float(view.y) + w.drawOffset() / float(Body::unit), 1, 0.62f};
        }
        if (const auto &guard = stage.guard;
            guard.state != WhompPatrol::Hidden && guard.motion.phase != Whomp::Broken) {
            float x = guard.x / float(Body::unit) - view.x;
            if (x > -112 && x < 368) {
                const auto &w = guard.motion;
                unsigned index = guard.state == WhompPatrol::Attack ? w.pose() : Whomp::poseCount + guard.walk / 2;
                auto &draw = visible.emplace_back((*whomp)[index]);
                draw.yaw = true;
                draw.turn = fixedTurn(guard.yaw);
                // Battan pitches around a pivot ten pixels above its feet
                // before yaw. Share the normal-size attack meshes and apply
                // the translated pivot in screen space.
                float y = stage.room().whompPatrol->y + w.offset / float(Body::unit) - view.y;
                if (int pitch = w.pitch()) {
                    auto [c, s] = fixedTurn(pitch);
                    x -= 10.f * s / 4096.f * draw.turn[1] / 4096.f;
                    y -= 10.f * (1.f - c / 4096.f);
                }
                constexpr float scale = 2.f / 1.625f;
                draw.anchor = {x, y, scale, 0.62f};
                draw.scaleY = scale;
            }
        }
        // DrawObject anchors the same 448-pixel mesh at its midpoint.
        // A half turn swaps the ceiling and floor variants.
        const auto &group = stage.skewers;
        for (unsigned i = 0; i < group.count; ++i) {
            const auto &spawn = stage.room().skewers[group.first + i];
            int axis = spawn.axis - int(spawn.horizontal ? view.y : view.x);
            int tip = group.tips[i] - int(spawn.horizontal ? view.x : view.y) * Body::unit;
            int extent = spawn.horizontal ? 256 : 192;
            int cross = spawn.horizontal ? 192 : 256;
            if (axis <= -32 || axis >= cross + 32 || (spawn.negative ? tip >= extent * Body::unit : tip <= 0)) {
                continue;
            }
            auto &draw = visible.emplace_back(skewer);
            float center = tip / float(Body::unit) + (spawn.negative ? 224 : -224);
            if (spawn.horizontal) {
                draw.anchor = {center, float(axis), 1, 0.62f};
                draw.rotateZ = true;
                draw.turn = fixedTurn(spawn.negative ? 0xc000 : 0x4000);
            } else {
                draw.anchor = {float(axis), center, 1, 0.62f};
                if (spawn.negative) {
                    draw.rotateZ = true;
                    draw.turn = {-4096, 0};
                }
            }
        }
        for (const auto &ball : stage.ironBalls) {
            int radius = ball.large ? 32 : 16;
            int x = ball.body.x - int(view.x) * Body::unit;
            int y = ball.body.y - int(view.y) * Body::unit - (ball.large ? 26 * Body::unit : ball.drawHeight);
            if (x > -radius * Body::unit && x < (256 + radius) * Body::unit && y > -radius * Body::unit &&
                y < (192 + radius) * Body::unit) {
                auto &draw = visible.emplace_back(ironBalls[ball.large]);
                draw.anchor = {x / float(Body::unit), y / float(Body::unit), 1, 0.62f};
                draw.turn = fixedTurn(ball.angle);
            }
        }
    }
    if (stage.hasMechanisms(Stage::WheelsAndLaunchers)) {
        for (const auto &w : stage.wheels) {
            if (!w.active) {
                continue;
            }
            int x = w.hub.x - int(view.x), y = w.hub.y - int(view.y);
            if (w.hub.river || w.hub.rolling) {
                x += w.travel >> 12;
                y += w.rise >> 12;
                if (x < -56 || x > 312 || y < -48 || y > 240) {
                    continue;
                }
                auto &draw = visible.emplace_back(river->axle);
                draw.anchor = {float(x), float(y), 1, 0.66f};
                draw.turn = w.hub.rolling ? w.turn : fixedTurn(w.angle - 0x4000);
                for (unsigned arm = 0; arm < w.arms(); ++arm) {
                    auto [dx, dy] = w.offset(arm);
                    int px = x + ((dx + (w.travel & 4095)) >> 12), py = y - ((-dy - (w.rise & 4095)) >> 12);
                    if (px > -16 && px < 272 && py > -8 && py < 200) {
                        visible.emplace_back(river->deck).anchor = {float(px), float(py), 1, 0.65f};
                    }
                }
                continue;
            }
            if (x < -144 || x > 400 || y < -104 || y > 296) {
                continue;
            }
            if (x >= -96 && x <= 352 && y >= -96 && y <= 288) {
                auto &draw = visible.emplace_back(axle);
                draw.anchor = {float(x), float(y), 1, 0.66f};
                draw.turn = w.turn;
            }
            // DrawAtFourOffsets truncates the DS coordinates before
            // projecting. Screen Y increases in the opposite direction.
            for (unsigned arm = 0; arm < 4; ++arm) {
                auto [dx, dy] = w.offset(arm);
                int px = x + (dx >> 12), py = y - (-dy >> 12);
                if (px > -48 && px < 304 && py > -8 && py < 200) {
                    visible.emplace_back(wheelPlatform).anchor = {float(px), float(py), 1, 0.65f};
                }
            }
        }
        for (auto &s : stage.seesaws) {
            if (!s.active) {
                continue;
            }
            int x = s.pivot.x - int(view.x), y = s.pivot.y - int(view.y);
            if (x >= -144 && x <= 256 + 144 && y >= -112 && y <= 192 + 112) {
                auto draw = board;
                draw.anchor = {float(x), float(y), 1, 0.65f};
                draw.turn = s.turn;
                visible.push_back(draw);
            }
        }
        if (!stage.activeStones.empty()) {
            for (const auto &set : stoneSets) {
                if (set.room != &stage.room()) {
                    continue;
                }
                for (unsigned i : stage.activeStones) {
                    auto &m = stage.stones[i];
                    auto &s = set.room->stones[i];
                    int y = ((m.y + 2047) >> 12) - int(view.y);
                    if (y >= 192 || y + s.height <= 0) {
                        continue;
                    }
                    int x = ((m.x + 2048) >> 12) - int(view.x);
                    if (x >= 256 || x + s.width <= 0) {
                        continue;
                    }
                    auto &draw = visible.emplace_back(set.poses[i]);
                    draw.anchor = {float(x), float(y), 1, 0.65f};
                }
                break;
            }
        }
        for (auto &pad : stage.launchers) {
            int x = pad.top.x - int(view.x), y = pad.top.y + 12 - int(view.y);
            if (unsigned(x + 22) > 300 || unsigned(y + 16) > 232) {
                continue;
            }
            auto draw = launcher;
            draw.anchor = {float(x), float(y), 1, 0.56f};
            draw.turn = fixedTurn(pad.returning ? pad.angle : stage.spin.idleAngle);
            draw.scaleY = -pad.depression / 4096.f;
            visible.push_back(draw);
        }
    }
}

void Models::drawMushrooms(const Stage &stage, g3::Camera view) {
    for (std::size_t i = 0; i < stage.cloudPlatforms.size(); ++i) {
        auto &at = stage.room().cloudSpans[i];
        int y = at.y + 16 - int(view.y);
        if (y <= -16 || y >= 208) {
            continue;
        }
        auto &platform = stage.cloudPlatforms[i];
        // CloudSurfaceDrawer and SurfaceDrawer use the same quadratic
        // weights. Merge level interior spans into a single repeating quad.
        auto mask = platform.changed;
        mask |= (mask >> 1) | (mask >> 2);
        for (unsigned j = 0; j < at.spans;) {
            int x = at.x + int(j * 16) - int(view.x);
            if (x >= 256) {
                break;
            }
            unsigned part = !j ? 1 : j == at.spans - 1 ? 2 : 0;
            unsigned flat = part ? 0 : std::min(at.spans - 1 - j, unsigned(std::countr_zero(mask >> j)));
            unsigned count = flat ? flat : 1;
            if (x + int(count * 16) > 0) {
                auto &a = visible.emplace_back(flat ? cloudMeshes->flat[flat] : cloudMeshes->bent[part]);
                a.anchor = {float(x), float(y), 2, 0.23f};
                if (!flat || !(j & 1)) {
                    a.curved = true;
                    a.effect = g3::Actor::Effect::Rope;
                    a.paletteShift = !part && !(j & 1) ? 16 : 0;
                    a.turn = {std::int16_t(platform.draw[j]), std::int16_t(platform.draw[j + 2])};
                    a.scaleY = platform.draw[j + 1];
                }
            }
            j += count;
        }
    }
    for (std::size_t i = 0; i < stage.swings.size(); ++i) {
        auto &s = stage.swings[i];
        if (!s.direction) {
            continue;
        }
        auto &at = stage.room().swings[i];
        float x = s.x / float(Body::unit) - view.x, y = s.y / float(Body::unit) - view.y;
        int radius = at.mushroom ? 128 : at.length() + 16;
        if (x < -radius || x > 256 + radius || y < -radius || y > 192 + radius) {
            continue;
        }
        if (at.mushroom) {
            auto &cap = visible.emplace_back(swingMeshes->caps[at.widthIndex()]);
            cap.anchor = {x, y + 50, 1, 0.68f};
            cap.scaleY = 100;
            cap.turn = fixedTurn(s.angle);
        } else {
            auto &rod = visible.emplace_back(swingMeshes->rods[at.settings & 7]);
            rod.anchor = {x, y, 1, 0.68f};
            rod.turn = fixedTurn(s.angle);
            if (x >= -16 && x <= 272 && y >= -16 && y <= 208) {
                auto &hub = visible.emplace_back(swingMeshes->hub);
                hub.anchor = {x, y, 1, 0.69f};
                hub.turn = fixedTurn(s.wheel);
            }
        }
    }
    for (auto &lift : stage.pulleys) {
        int left = lift.origin.x - int(view.x), y = lift.origin.y - int(view.y);
        int right = left + lift.origin.spacing;
        if (left >= 282 || right < -26) {
            continue;
        }
        auto link = crossbar;
        link.anchor = {float(left + 4), float(y - 8), (right - left - 8) / 16.f, 0.72f};
        visible.push_back(link);
        auto wheel = pulleyWheel;
        wheel.turn = fixedTurn(lift.angle);
        for (int side : {0, 1}) {
            int x = side ? right : left;
            if (x < -26 || x >= 282) {
                continue;
            }
            wheel.anchor = {float(x + (side ? -4 : 4)), float(y - 4), 1, 0.68f};
            visible.push_back(wheel);
            auto line = cable;
            line.anchor = {float(x), float(y - 4), 1, 0.72f};
            line.scaleY = (4 + ((lift.length(side) + 4095) >> 12)) / 16.f;
            visible.push_back(line);
            int top = ((lift.top(side) + 4095) >> 12) - int(view.y);
            if (top < 196 && top > -20) {
                auto draw = pulleyLift;
                draw.anchor = {float(x), float(top + 8), 1, 0.65f};
                draw.turn = lift.platforms[side].turn;
                visible.push_back(draw);
            }
        }
    }
    for (auto &s : stage.activeSprings()) {
        // The camera origin is unsigned. A spring can still overlap the
        // viewport after its attachment point leaves the top or left.
        int x = s.x - int(view.x), y = s.y - int(view.y);
        if (unsigned(x + 48) > 352 || y < -s.height - 12 || y > 196) {
            continue;
        }
        auto draw = springs[s.height / 16 - 1];
        draw.anchor = {float(x), float(y), 1, 0.65f};
        draw.scaleY = s.displacement / 4096.f;
        visible.push_back(draw);
    }
    if (auto &caps = stage.room().pulses; !caps.empty()) {
        auto it = std::ranges::lower_bound(caps, int(view.x) - 80, {}, &Course::Mushroom::x);
        for (; it != caps.end() && it->x < view.x + 336; ++it) {
            float x = it->x - view.x, y = it->y - view.y;
            unsigned i = PulseFrame::index(it->settings, stage.ticks);
            float radius = 16 + PulseFrame::at(i).drawExtra / 8192.f;
            if (x <= -radius || x >= 256 + radius || y <= -144 || y >= 192) {
                continue;
            }
            auto draw = pulsePoses[pulseIndex[i]];
            draw.anchor = {x, y, 1, 0.65f};
            visible.push_back(draw);
        }
    }
    if (auto active = stage.activeHeightMushrooms(); !active.empty()) {
        auto &poses = std::ranges::find(heightSets, &stage.room(), &RoomPoses::room)->poses;
        auto index = active.data() - stage.heightMushrooms.data();
        for (auto &m : active) {
            auto draw = poses[index++];
            int x = (m.x >> 12) - int(view.x), radius = 16 + 8 * m.width();
            if (x + radius <= 0 || x - radius >= 256 || (m.top >> 12) >= int(view.y) + 192) {
                continue;
            }
            draw.anchor = {float(x), (m.base >> 12) - float(view.y), 1, 0.68f};
            draw.scaleY = (m.mHeight >> 6) / 64.f;
            visible.push_back(draw);
        }
    }
    for (auto &m : stage.mushrooms) {
        if (!m.active) {
            continue;
        }
        float x = m.x / float(Body::unit) - view.x, y = m.base / float(Body::unit) - view.y;
        float h = m.height / float(Body::unit);
        float tip = x - m.turn[1] * h / 8192.f, radius = 34.f + m.width * 16;
        if (std::max(x + 16, tip + radius) < 0 || std::min(x - 16, tip - radius) > 256 || y < -radius ||
            y - h - radius > 192) {
            continue;
        }
        auto draw = platforms[m.texture][m.width];
        draw.anchor = {x, y, 1, 0.68f};
        draw.turn = m.turn;
        draw.scaleY = h;
        visible.push_back(draw);
    }
}

void Models::drawNets(const Stage &stage, g3::Camera view) {
    const auto &net = stage.net;
    for (unsigned i = 0; i < stage.room().netPanels.size(); ++i) {
        auto at = stage.room().netPanels[i];
        int x = at.x - int(view.x), y = at.y - int(view.y);
        if (x < -104 || x > 360 || y < -52 || y > 244) {
            continue;
        }
        bool small = stage.room().smallNet;
        if (small) {
            visible.emplace_back(netBacking).anchor = {float(x), float(y), 1.f, 0.49f};
        }
        auto &strip = visible.emplace_back(small ? netFrame : panel);
        // A stationary panel needs only the sign of its horizontal
        // scale. Leave turn at zero to skip vertex projection.
        unsigned bit = 1u << i;
        bool reversed = net.flipped & bit;
        strip.anchor = {float(x), float(y), reversed ? -1.f : 1.f, 0.48f};
        if (net.turning == bit) {
            strip.anchor[2] = 1.f;
            strip.turn = fixedTurn((reversed ? 0x8000 : 0) + net.angle);
        }
    }
    for (size_t i = 0; i < stage.netKoopas.size(); ++i) {
        const auto &k = stage.netKoopas[i];
        if (!k.facing || k.defeated) {
            continue;
        }
        const auto &at = stage.room().netKoopas[i];
        int y = k.y - int(view.y) * Body::unit;
        int x = k.x - int(view.x) * Body::unit;
        if (y < -16 * Body::unit || y > 224 * Body::unit || x < -20 * Body::unit || x > 276 * Body::unit) {
            continue;
        }
        auto &draw = visible.emplace_back(netKoopa[unsigned(k.motion)][k.frame / 8]);
        draw.anchor = {float(x) / Body::unit, float(y) / Body::unit, 1.f, k.farSide() ? 0.72f : 0.31f};
        draw.paletteShift = at.red ? 2 : 0;
        if (k.angle) {
            draw.turn = fixedTurn(k.angle);
        }
    }
    for (auto &enemy : stage.room().sparks) {
        int y = enemy.y - int(view.y);
        if (y < -32 || y > 224) {
            continue;
        }
        Body at = stage.sparkPosition(enemy);
        bool behind = bool(net.flipped & enemy.panel) !=
                      (net.turning && net.turning == enemy.panel && net.angle >= 0x4000 && net.angle <= 0xc000);
        float depth = behind ? 0.72f : 0.31f;
        float px = float(at.x) / Body::unit - view.x;
        float py = float(at.y) / Body::unit - view.y;
        if (px >= -20 && px <= 276 && py >= -16 && py <= 240) {
            visible.emplace_back(spark).anchor = {px, py, 1.f, depth};
            visible.emplace_back(electricity[(stage.ticks / 4) & 1]).anchor = {px, py, 1.f, depth - 0.1f};
        }
    }
}

std::span<const g3::Actor> Models::draw(const Stage &stage, g3::Camera view) {
    visible.clear();
    if (view.wipePhase() == g3::Camera::blackPhase) {
        return visible;
    }
    auto add = [this, wrap = stage.room().wrapMask != -1, originX = float(view.x),
                originY = float(view.y)](const g3::Actor &pose, const Body &b, float sign, float depth,
                                         float reach = 20, unsigned palette = 0) {
        float x = float(b.x) / Body::unit - originX;
        if (x < -reach || x > 256 + reach) {
            return;
        }
        float y = float(b.y) / Body::unit - originY;
        if (y >= -16 && y <= 240) {
            auto &draw = visible.emplace_back(pose);
            draw.anchor = {x, y, sign, depth};
            draw.paletteShift += palette;
            // Repeat only poses intersecting an edge. Keep the terrain,
            // camera, HUD and full-width lava in one screen's coordinates.
            if (wrap && (x < reach || x > 256 - reach)) {
                auto copy = draw;
                copy.anchor[0] += x < reach ? 256 : -256;
                visible.push_back(copy);
            }
        }
    };
    auto &p = stage.player;
    const auto &character = !largeBody(stage.form) ? small : large;
    auto pose = stage.dying() || stage.pipe() != Pipe::None ? character.idle
                : p.grounded
                    ? (p.vx ? character.run[stage.stride / (3 * Body::unit) % character.run.size()] : character.idle)
                    : (p.vy < 0 ? character.jump : character.fall);
    if (auto &line = stage.pendulum; line.grip && !stage.dying()) {
        // The initial grab shares the flagpole animation at half speed.
        // Once settled, the swing phase selects the pose.
        auto phase = std::uint16_t(stage.facing * line.phase);
        pose = line.heldTicks <= 36 ? character.grab[(line.heldTicks - 1) / 12] : character.swing[phase >> 13];
        pose.rotateZ = true;
        pose.turn = fixedTurn(stage.facing * line.riderAngle);
    }
    if (stage.net.vine && (stage.net.active || stage.net.entrance) && !stage.dying()) {
        const auto &plant = *character.plant;
        unsigned key = (stage.net.frame / 40) % plant.climb.size();
        if (stage.net.grab) {
            pose = plant.grab[(18 - stage.net.grab) / 3];
        } else if (stage.net.entrance || p.vx || p.vy) {
            // AdvanceNetOrPeaPlantMove runs the clip backwards on ascent.
            pose = plant.climb[stage.net.entrance || p.vy > 0 ? key : (plant.climb.size() - key) % plant.climb.size()];
        } else {
            pose = plant.wait;
        }
        pose.yaw = true;
        pose.turn = fixedTurn(0x8000);
    }
    if (stage.hasNets()) {
        const auto &net = stage.net;
        drawNets(stage, view);
        if (net.active && !stage.dying()) {
            unsigned key = (net.frame / 40) % character.climb.size();
            pose = net.punch ? character.punch[std::min(3u, net.punch / 3)]
                   : p.vy    ? character.climb[key]
                   : p.vx    ? character.across[key]
                             : character.netWait;
            pose.yaw = true;
            pose.turn = fixedTurn(net.angle + (net.behind ? 0 : 0x8000));
        }
    }
    if (auto ledge = stage.ledge; ledge.attached() && !stage.dying()) {
        const auto &clips = *character.ledge;
        switch (ledge.phase) {
            case Stage::Ledge::Catch:
                pose = clips.grab[ledge.frame];
                break;
            case Stage::Ledge::Lower:
                pose = clips.lower[ledge.frame];
                break;
            case Stage::Ledge::Up:
                pose = clips.up[ledge.frame];
                break;
            default:
                pose = p.vx            ? clips.steps[2 * ledge.below() + (p.vx > 0)][ledge.frame / 40]
                       : ledge.below() ? clips.hang
                                       : clips.stand;
                break;
        }
    }
    if (stage.hanging && !stage.dying()) {
        pose = stage.handFrame ? character.traverse[(stage.handFrame - 1) / 10] : character.grip;
    }
    if (stage.swimming && !stage.dying() && stage.pipe() == Pipe::None) {
        unsigned frame = stage.strokeTicks / 2;
        pose = stage.stroking()                  ? character.swim[frame % character.swim.size()]
               : frame < character.paddle.size() ? character.paddle[frame]
                                                 : character.floatPose;
    }
    int playerFacing = stage.facing;
    if (const auto &fire = stage.fireAttack(); fire.facing && stage.pipe() == Pipe::None && !stage.dying() &&
        stage.goal.phase == Finish::Playing) {
        pose = fireAttack[fire.key()];
        playerFacing = fire.facing;
    }
    if (const auto &motion = stage.carryMotion();
        motion.phase != CarryMotion::None && character.carry && !stage.dying() && stage.pipe() == Pipe::None &&
        stage.goal.phase == Finish::Playing && stage.pound.phase == GroundPound::Phase::None && !stage.net.active &&
        !stage.ledge.attached() && !stage.spin.active && !stage.slipping && !stage.sliding() && !stage.crouched) {
        pose = motion.key(*character.carry, stage.stride, p.vx != 0);
        if (motion.facing) {
            playerFacing = motion.facing;
        }
    }
    auto pound = stage.pound;
    switch (pound.phase) {
        case GroundPound::Phase::Flip:
            pose = character.flip[pound.frame ? pound.frame - 1 : 0];
            break;
        case GroundPound::Phase::Halt:
        case GroundPound::Phase::Dive:
            pose = character.dive[std::min(3u, pound.frame)];
            break;
        case GroundPound::Phase::Break:
            pose = pound.frame < 4 ? character.impact[pound.frame] : character.dive.back();
            break;
        case GroundPound::Phase::Land:
            pose = character.impact[std::min<unsigned>(pound.frame, character.impact.size() - 1)];
            break;
        default:
            break;
    }
    auto frame = stage.goal.frame;
    switch (stage.goal.phase) {
        case Finish::Grab:
            pose = character.grab[(std::max(frame, 3u) - 3) / 6];
            break;
        case Finish::Slide:
            pose = character.slide;
            break;
        case Finish::Wait:
        case Finish::Turn:
            pose = character.wait;
            break;
        case Finish::Leap:
            pose = character.leap[std::min(2u, frame / 16)];
            break;
        case Finish::Land:
            pose = character.land[frame >= 16];
            break;
        case Finish::Celebrate:
            pose = character.celebrate[frame / 30];
            break;
        default:
            break;
    }
    if ((stage.spin.active || (stage.spin.driven && !p.vx)) && !stage.dying() && stage.goal.phase == Finish::Playing) {
        pose = character.spin;
        pose.turn = fixedTurn(stage.spin.angle);
    }
    if (stage.crouched) {
        pose = character.stoop;
    }
    if (stage.slipping) {
        pose = character.slip;
        pose.rotateZ = true;
        pose.turn = stage.slideTurn();
    }
    if (stage.sliding()) {
        pose = character.wall;
    }
    if (stage.hasPipeModels()) {
        if (stage.cannon.phase == Stage::Cannon::Launch) {
            pose = character.shoot;
        }
        // Once the shot descends it can pass below the launch rim,
        // for example on the long diagonal to the 6-6 flagpole.
        if (stage.cannon.phase != Stage::Cannon::Free && !(stage.cannon.phase == Stage::Cannon::Launch && p.vy >= 0)) {
            pose.clip.bottom = std::clamp(stage.cannon.pipe->y - int(view.y), 0, 192);
        }
        if (auto &pipe = stage.room().bellows; pipe && pipe->pump.x < int(view.x) + 272) {
            const auto &b = stage.pump();
            float x = pipe->base.x - int(view.x);
            float y = pipe->base.y - int(view.y);
            if (x < 272) {
                auto &shaft = visible.emplace_back(cannon);
                float height = float(b.rim()) / Body::unit;
                shaft.anchor = {x, y - height, 1.f, .4f};
                shaft.scaleY = height / 48.f;
                float cap = y - 48 - float(b.corkRise) / Body::unit;
                if (cap > -24 && cap < 216) {
                    auto &stopper = visible.emplace_back(cork);
                    stopper.anchor = {x + 1, cap, 1.f, .65f};
                    stopper.scaleY = 3.f;
                    stopper.turn = fixedTurn(b.flight * 0x1000);
                }
            }
            if (b.flight < 2) {
                auto &draw = visible.emplace_back(pump);
                draw.anchor = {float(pipe->pump.x - int(view.x)), float(pipe->pump.y - int(view.y)), 1.f, .45f};
                draw.scaleY = float(b.height) / Body::unit - 32.f;
            }
        }
        for (const auto &rim : stage.room().cannons) {
            int x = rim.x - int(view.x), y = rim.y - int(view.y);
            int bend = stage.cannon.pipe == &rim ? stage.cannon.bend() : 0;
            if (bend || (x > -16 && x < 272 && y > -64 && y < 192)) {
                auto draw = bentPipes[std::abs(bend)];
                draw.anchor = {float(x), float(y), bend < 0 ? -1.f : 1.f, 0.4f};
                visible.push_back(draw);
            }
        }
    }
    auto &door = stage.door;
    bool hidden = stage.cannon.phase == Stage::Cannon::Carry || stage.chomp.hidden || stage.insidePipe();
    if (door.entering) {
        Body origin{stage.doorCenter() * Body::unit, p.y};
        bool closing = door.age >= door.closeAt;
        unsigned frame = closing ? door.age - door.closeAt : std::min(door.age, door.opening - 1);
        if (frame < door.opening) {
            auto &panels =
                (door.arena || door.drop) ? (closing ? arena->close : arena->open) : (closing ? doorClose : doorOpen);
            add(panels[frame], origin, 1, 0.52f, 48);
        }
        if (door.drop && door.age > door.opening && !closing && p.x != stage.doorCenter() * Body::unit) {
            pose = character.run[(door.age - door.opening) / 3 % character.run.size()];
        }
        hidden = closing;
    } else if (door.paired && door.exitWait) {
        // Reuse the resident door meshes on the destination side.
        auto age = door.emerge - std::min(door.exitWait, door.emerge);
        bool closing = age >= door.opening + door.fade;
        auto frame = closing ? age - door.opening - door.fade : std::min(age, door.opening - 1);
        if (frame < door.opening) {
            add((closing ? doorClose : doorOpen)[frame], p, 1, 0.52f, 48);
        }
        hidden = age < door.opening;
    }
    auto drawDeck = [&](int cx, int cy, const TiltPlatform &deck, bool wide) {
        float x = float(cx) - float(view.x);
        float y = float(cy) - float(view.y) - deck.offset / float(Body::unit);
        if (wide) {
            visible.emplace_back(tiltChain).anchor = {x, y + 4, 1, 0.66f};
        }
        auto &draw = visible.emplace_back(wide ? tiltDeck : balanceIslet);
        draw.anchor = {x, y, 1, 0.65f};
        draw.turn = deck.turn;
    };
    for (size_t i = stage.firstIslet; i < stage.lastIslet; ++i) {
        auto [x, y, wide] = stage.room().islets[i];
        const auto &deck = stage.islets[i].deck;
        int margin = wide ? 112 : 64;
        if (std::abs(x - int(view.x) - 128) <= 128 + margin && y - int(view.y) - (deck.offset >> 12) <= 192 + margin) {
            drawDeck(x, y, deck, wide);
        }
    }
    if (stage.hasEncounter()) {
        if (auto pivot = stage.room().tiltPlatform) {
            drawDeck(pivot->x, pivot->y, stage.tilt, true);
        }
        if (auto &boss = stage.boss; boss.phase != TowerBoss::Absent && boss.phase != TowerBoss::Gone) {
            auto draw = boss.masked ? maskedBoss->pose(boss) : arena->pose(boss);
            add(draw, boss.body, boss.facing, 0.46f, 32);
            if (boss.holdingShell()) {
                add(koopa[koopaSpin[0]], {boss.body.x + boss.facing * 12 * Body::unit, boss.body.y - 22 * Body::unit},
                    boss.facing, 0.4f);
            }
            if (boss.phase == TowerBoss::Rest) {
                pose = character.celebrate[std::min(4u, boss.frame / 30)];
            }
        }
        auto castleScene = [&](const auto &w, Course::Spawn marker) {
            using W = std::remove_cvref_t<decltype(w)>;
            unsigned t = w.frame;
            if (w.phase == W::Approach || (w.phase == W::Intro && t < 183)) {
                int jump = w.phase == W::Intro ? std::max(0, int(t) - 163) : 0;
                Body visitor{(marker.x + 3 * jump) * Body::unit, marker.y * Body::unit};
                visitor.y += jump * (-0x4c00 + (jump + 1) * 0x180);
                add(arena->run[(t / 6) % arena->run.size()], visitor, jump ? 1 : -1, 0.45f, 32);
            }
            if (w.phase == W::Key || (w.phase == W::Victory && t < 16)) {
                auto key = castleKey;
                key.turn = fixedTurn(t * 0x800);
                add(key, w.key, 1, 0.39f);
            } else if (w.phase == W::Victory) {
                if (t < 170) {
                    pose = character.celebrate[std::min(4u, t / 30)];
                }
            } else {
                return false;
            }
            return true;
        };
        if (const auto &room = stage.room().tankArena) {
            const auto &s = stage.tank;
            if (!castleScene(s, room->marker) && s.phase != Tank::Approach &&
                !(s.phase == Tank::Intro && s.frame < 183)) {
                const auto &set = *tankModels;
                bool defeat = s.phase == Tank::Defeat;
                if (!defeat || s.frame < 96) {
                    add(set.wheels[(s.wheel >> 11) & 31], s.body, 1, 0.52f, 40);
                    for (unsigned i = 0; i <= s.tier; ++i) {
                        int dir = i == 1 && s.phase == Tank::Sweep ? -s.shotSide : s.shotSide;
                        unsigned f = s.firing[i] ? 1 + (40 - s.firing[i]) / 2 : 0;
                        auto deck = set.decks[i][f];
                        Body pos{s.body.x, s.deck(i)};
                        if (defeat) {
                            int t = s.frame;
                            pos.x += (int(i) - 1) * t * Body::unit;
                            pos.y += t * (t * 0x100 - 0x4000);
                            deck.rotateZ = true;
                            deck.turn = fixedTurn(t * (i == 1 ? -0x300 : 0x380));
                        }
                        add(deck, pos, -dir, 0.5f, 52);
                    }
                }
                if (s.pilot != Tank::Hidden && (!defeat || s.frame < 92)) {
                    unsigned clip = s.pilot == Tank::Jump    ? 0
                                    : s.pilot == Tank::Land  ? 1
                                    : s.pilot == Tank::Aim   ? 4
                                    : s.pilot == Tank::Throw ? 6
                                                             : 7;
                    auto &frames = set.pilot[clip];
                    unsigned t = s.age / 2;
                    add(frames[clip == 4 ? t % frames.size() : std::min<size_t>(t, frames.size() - 1)], s.mole,
                        s.facing, 0.42f, 30);
                    if (s.pilot == Tank::Throw && s.age < 48) {
                        add(set.bomb[0], {s.mole.x, s.mole.y - 16 * Body::unit}, -s.facing, 0.41f);
                    }
                }
                for (const auto &b : s.bombs) {
                    if (b.fuse <= 12) {
                        for (int dir : {-1, 1}) {
                            add(shot[(b.fuse >> 1) & 3],
                                {b.x + dir * int(12 - b.fuse) * Body::unit, b.y - 8 * Body::unit}, dir, 0.4f);
                        }
                    } else {
                        add(set.bomb[(b.fuse / 2) % set.bomb.size()], b, b.vx > 0 ? -1 : 1, 0.4f);
                    }
                }
            }
        }
        if (const auto &room = stage.room().thunderArena) {
            auto &s = stage.thunder;
            if (!castleScene(s, room->marker) && s.scale()) {
                auto draw = thunderClips[s.clip()][s.pose()];
                draw.scaleY = s.scale() / float(Body::unit);
                add(draw, s.body, s.facing * draw.scaleY, 0.42f, 56);
                if (s.lightning()) {
                    for (int y = s.body.y + 16 * Body::unit; y <= room->marker.y * Body::unit; y += 18 * Body::unit) {
                        add(electricity[(s.frame >> 1) & 1], {s.strike, y}, 1, 0.38f);
                    }
                }
            }
            if (s.holding()) {
                add(sky->egg, s.egg(*room), 1, 0.4f);
            }
            for (auto &enemy : s.spinies) {
                if (enemy.phase == Thunder::Spiny::Egg) {
                    add(sky->egg, enemy.body, 1, 0.4f);
                } else {
                    auto &poses = desert->spiny;
                    add(poses[enemy.age / 5 % poses.size()], enemy.body, enemy.body.vx < 0 ? -1 : 1, 0.42f);
                }
            }
        }
        if (const auto &room = stage.room().kuriboArena) {
            auto &s = stage.kuribo;
            if (!castleScene(s, room->marker) && s.scale()) {
                auto draw = castle->kuribo[s.clip()][s.pose()];
                float scale = s.scale() / float(Body::unit);
                draw.scaleY = scale;
                if (s.squash) {
                    draw.scaleY *= 1.f - std::min(s.squash, 32 - s.squash) / 64.f;
                }
                auto pos = s.body;
                pos.y -= std::clamp(s.scale() - Body::unit, 0, 6 * Body::unit);
                add(draw, pos, s.facing * scale, 0.46f, 96);
            }
            if (s.phase < Kuribo::Key) {
                auto button = sewer->button[s.switchTicks ? 2 : 0];
                add(button, {room->button.x * Body::unit, room->button.y * Body::unit}, 1, 0.4f);
            }
        }
        if (const auto &room = stage.room().peteyArena) {
            auto &s = stage.petey;
            if (!castleScene(s, room->marker) && !(s.immune && (s.immune & 4))) {
                auto draw = peteyClips[s.clip][s.pose()];
                draw.turn = fixedTurn(s.yaw);
                add(draw, s.body, 1, 0.46f, 96);
            }
        }
        if (const auto &room = stage.room().skipperArena) {
            auto &s = stage.skipper;
            if (!castleScene(s, room->marker) && (s.phase == Skipper::Fight || s.phase == Skipper::Defeat)) {
                auto [clip, frame] = s.pose();
                auto &big = s.fish[Skipper::boss];
                auto draw = skipperClips[clip][frame];
                draw.turn = fixedTurn(big.yaw);
                add(draw, big.body, 1, 0.46f, 64);
                if (s.phase == Skipper::Fight) {
                    for (unsigned i = 0; i < s.created; ++i) {
                        auto &f = s.fish[i];
                        if (f.state != Skipper::Fish::Gone) {
                            add(fish[0][(f.age / 2) % fish[0].size()], f.body, -f.direction(), 0.44f);
                        }
                    }
                }
            }
        }
        if (const auto &room = stage.room().sandArena) {
            using W = SandWorm;
            const auto &w = stage.worm;
            unsigned t = w.frame;
            if (!castleScene(w, room->marker) && w.phase != W::Hidden && w.body.row() < room->marker.y + 81) {
                auto [clip, frame] = w.pose();
                auto &poses = mummy->poses[clip];
                auto draw = poses[std::min<size_t>(frame, poses.size() - 1)];
                if (w.phase == W::Defeat && t >= W::firstBreak) {
                    draw.count = mummy->defeatCounts[(t - W::firstBreak) / W::breakPeriod];
                }
                draw.clip.bottom = std::clamp(room->marker.y - int(view.y), 0, 192);
                add(draw, w.body, w.facing, 0.46f, 96);
            }
            if (w.fire) {
                add(mummy->rock, w.shot, 1, 0.4f);
            }
        }
        if (auto &boss = stage.castle; boss.phase != CastleBoss::Absent) {
            using B = CastleBoss;
            const auto &room = *stage.room().bridge;
            unsigned t = boss.frame;
            if (!boss.pressed() || (boss.phase == B::Collapse && t < 4)) {
                unsigned state = boss.pressed() ? 1 + t / 2 : 0;
                Body button{room.button.x * Body::unit, room.button.y * Body::unit};
                add(bridge->button[state], button, 1, 0.43f, 16);
            }
            if (room.paired()) {
                constexpr int unit = Body::unit;
                bool approach = boss.phase == B::Approach;
                bool intro = boss.phase == B::Intro;
                unsigned scene = approach ? 0 : intro ? t : fc::battle;
                auto at = [](Course::Spawn s) { return Body{s.x * unit, s.y * unit}; };
                Body pot = at(room.boss);
                if (scene < fc::release) {
                    Body jr = pot;
                    jr.x -= 80 * unit;
                    auto visitor = [&](unsigned k, unsigned age, int direction) {
                        const auto &clip = reunion->junior[k];
                        add(clip[std::min<size_t>(age / 6, clip.size() - 1)], jr, direction, 0.43f, 48);
                    };
                    if (approach) {
                        visitor(5, stage.ticks % (2 * fc::juniorFrames[5]), 1);
                    } else if (scene < fc::throwStart) {
                        visitor(0, scene, 1);
                    } else if (scene < fc::expand) {
                        visitor(1, scene - fc::throwStart, scene < fc::turn + 8 ? 1 : -1);
                    } else if (scene < fc::emerge) {
                        visitor(6, (scene - fc::expand) % (2 * fc::juniorFrames[6]), -1);
                    } else if (scene < fc::turnBack) {
                        visitor(2, scene - fc::emerge, -1);
                    } else if (scene < fc::laugh) {
                        visitor(3, scene - fc::turnBack, scene < fc::turnBack + 8 ? -1 : 1);
                    } else {
                        visitor(4, scene - fc::laugh, 1);
                    }
                    if (scene < fc::turn) {
                        // Evaluate the seven independent ParabolaSet tracks
                        // directly. Drawing twice must not advance a throw.
                        for (const auto &piece : fc::pieces) {
                            int age = std::max(0, int(scene) - int(fc::launch));
                            if (age >= piece.duration) {
                                continue;
                            }
                            auto pos = piece.position(age);
                            Body bone{pot.x + pos.x, pot.y - pos.y};
                            auto mesh = reunion->pieces[piece.mesh];
                            if (piece.spin) {
                                mesh.turn = fixedTurn(age * 0x400);
                            }
                            add(mesh, bone, 1, 0.44f, 32);
                        }
                    }
                    if (scene < fc::emerge) {
                        unsigned k = 1, frame = 0;
                        if (scene >= fc::crack) {
                            k = 2;
                            frame = (scene - fc::crack) / 2;
                        } else if (scene >= fc::resume) {
                            k = 0;
                            frame = 27 + (scene - fc::resume) / 2;
                        } else if (scene >= fc::shake) {
                            frame = ((scene - fc::shake) / 2) % fc::potFrames[1];
                        } else if (scene >= fc::expand) {
                            k = 0;
                            frame = (scene - fc::expand) / 2;
                        } else if (scene >= fc::throwStart + 80) {
                            frame = std::min(fc::potFrames[1] - 1, (scene - fc::throwStart - 80) / 2);
                        }
                        add(reunion->pot[k][frame], pot, 1, 0.42f, 48);
                    }
                }
                auto peach = at(room.captive);
                auto captive = [&](unsigned k, unsigned age, bool loop = false) {
                    const auto &clip = reunion->peach[k];
                    size_t i = loop ? (age / 4) % clip.size() : std::min<size_t>(age / 4, clip.size() - 1);
                    add(clip[i], peach, 1, 0.45f, 56);
                };
                if (approach) {
                    captive(2, stage.ticks, true);
                } else if (scene < fc::emerge) {
                    captive(3, scene);
                } else if (scene < fc::release) {
                    captive(1, scene - fc::emerge);
                } else if (!boss.pressed()) {
                    captive(0, stage.ticks, true);
                } else if (boss.phase == B::Collapse || t <= fc::ledge) {
                    captive(6, stage.ticks, true);
                } else if (t < fc::descend) {
                    captive(6, t - fc::ledge - 1);
                } else if (t < fc::land) {
                    peach.y += (t - fc::descend) * 0xc00;
                    captive(7, t - fc::descend, true);
                } else {
                    peach.y = room.floor * unit;
                    peach.x += std::clamp(int(t) - int(fc::thank) + 32, 0, 32) * 0x200;
                    if (t < fc::land + 47) {
                        captive(8, t - fc::land);
                    } else if (t < fc::kiss) {
                        captive(9, t - fc::land - 47, true);
                    } else {
                        captive(!largeBody(stage.form) ? 11 : 10, t - fc::kiss);
                    }
                }
                if (scene >= fc::emerge && boss.phase != B::Victory && boss.body.row() < room.floor + 96) {
                    auto body =
                        intro ? reunion->roar[(scene - fc::emerge) * reunion->roar.size() / (fc::battle - fc::emerge)]
                              : bridge->pose(boss);
                    // Share the walking, attack and defeat geometry. Scale
                    // from the cached 1.25 to the third kind's 0x1b00.
                    constexpr float scale = 0x1b00 / (4096.f * 1.25f);
                    body.scaleY = scale;
                    add(body, boss.body, boss.facing * scale, 0.47f, 96);
                }
            } else {
                if (boss.phase == B::Approach || (boss.phase == B::Intro && t < 282)) {
                    Body visitor{room.boss.x * Body::unit, room.floor * Body::unit};
                    int step = std::max(0, int(t) - 230);
                    visitor.y -= std::min(192, step * 4) * Body::unit;
                    add(arena->run[(t / 6) % arena->run.size()], visitor, t < 210 ? -1 : 1, 0.45f, 32);
                }
                if (boss.phase != B::Approach && boss.phase != B::Victory && boss.fall != B::Gone &&
                    boss.body.row() >= int(view.y)) {
                    add(room.dry ? dry->pose(boss) : bridge->pose(boss), boss.body, boss.facing, 0.46f, 64);
                }
            }
            if (room.dry) {
                for (const auto &bone : boss.bones) {
                    if (!bone.age) {
                        continue;
                    }
                    auto &draw = visible.emplace_back(dry->pieces[0]);
                    draw.anchor = {float(bone.body.column()) - view.x, float(bone.body.row()) - view.y, 1, 0.4f};
                    draw.turn = fixedTurn(bone.age * 0x800);
                }
                if ((boss.phase == B::Collapse && t >= B::split) || (boss.phase == B::Victory && t < 189)) {
                    int age = int(boss.phase == B::Collapse ? t - B::split : t + 11);
                    constexpr int ids[] = {0, 1, 1, 2, 2, 3, 4};
                    for (int i = 0; i < 7; ++i) {
                        int x = boss.body.column() - int(view.x) + (i - 3) * age / 2;
                        int y = int(stage.room().top) - int(view.y) + 144 - age * (26 + i % 3 * 5) / 8 + age * age / 32;
                        if (x < -48 || x > 304 || y > 240) {
                            continue;
                        }
                        auto &draw = visible.emplace_back(dry->pieces[ids[i]]);
                        draw.anchor = {float(x), float(y), 1, 0.46f};
                        draw.turn = fixedTurn((i - 3) * age * 0x240);
                    }
                }
            }
            if (boss.fire) {
                add(bridge->flame, boss.flame, boss.flame.vx < 0 ? -1 : 1, 0.4f);
            }
            if (boss.phase == B::Victory && t < 150) {
                pose = character.celebrate[t / 30];
            }
        }
    }
    if (const auto &gate = stage.room().warp) {
        using W = WorldCannon;
        auto &warp = stage.warp;
        add(warpPoses[warp.pose()], {gate->x * Body::unit, gate->y * Body::unit}, 1, 0.4f, 80);
        hidden = warp.phase == W::Carry || warp.phase == W::Hidden;
        if (warp.phase == W::Center || warp.phase == W::Lower) {
            pose.clip.bottom = std::clamp(gate->y - 24 - int(view.y), 0, 192);
        }
        if (warp.phase == W::Flight) {
            pose = character.shoot;
        }
    }
    if (stage.blueShell.active && shell) {
        pose = shell->slide;
        pose.yaw = true;
        pose.turn = fixedTurn(stage.blueShell.angle);
    }
    pose.scaleY = stage.verticalScale();
    bool fire = stage.transform ? stage.firePalette() : stage.form == Form::Fire;
    pose.paletteShift = (stage.star ? (stage.star / 4) % 2 : unsigned(fire)) * 32;
    int edge = stage.pipeEdge();
    switch (stage.pipe()) {
        case Pipe::Up:
            pose.clip.bottom = std::clamp(edge - int(view.y), 0, 192);
            break;
        case Pipe::Down:
            pose.clip.top = std::clamp(edge - int(view.y), 0, 192);
            break;
        case Pipe::Left:
            pose.clip.right = std::clamp(edge - int(view.x), 0, 256);
            break;
        case Pipe::Right:
            pose.clip.left = std::clamp(edge - int(view.x), 0, 256);
            break;
        case Pipe::None:
            break;
    }
    if (!hidden &&
        (stage.pipe() != Pipe::None || !stage.protection || stage.transform || (stage.protection & 4) == 0)) {
        if (stage.warp.phase == WorldCannon::Flight) {
            int z = -int(stage.warp.age) * p.vx;
            pose.scaleY = std::max(0, Body::unit + (z >> 8)) / float(Body::unit);
            if (pose.scaleY > 0) {
                add(pose, p, pose.scaleY, 0.25f);
            }
        } else if (auto tick = stage.swimDeathTick()) {
            unsigned key = tick <= Stage::deathPause ? std::min(tick, deathPoseKeys) - 1
                                                     : deathPoseKeys + (tick - Stage::deathPause - 1) / swimDeathStep;
            add(swimDeath.at(key), p, 1, 0.25f);
        } else {
            float sign = pose.yaw ? 1 : playerFacing;
            if (stage.blueShell.active) {
                // AdvanceBlueShellSlide sets mDrawScaleFactor to 0xf00.
                sign = pose.scaleY = 0xf00 / 4096.f;
            }
            if (stage.net.turning && stage.room().smallNet) {
                // KaitenWaku::GetPerspectiveScale uses the panel's
                // absolute angle, including any previous half turn.
                const auto &net = stage.net;
                int angle = net.angle + (net.flipped & net.turning ? 0x8000 : 0);
                int depth = (net.dx * fixedTurn(-angle)[1] + 0x800) >> 12;
                int scale = depth >> 8;
                sign = pose.scaleY = 1.f + (scale > 0 ? depth >> 7 : scale) / float(Body::unit);
            }
            float depth = stage.net.behind ? 0.65f : 0.25f;
            if (stage.form == Form::Shell && shell && pose.pose < shell->attachments.size()) {
                auto attachment = shell->attachments[pose.pose];
                if (attachment.count) {
                    attachment.turn = pose.turn;
                    attachment.yaw = pose.yaw;
                    attachment.rotateZ = pose.rotateZ;
                    attachment.clip = pose.clip;
                    attachment.scaleY = pose.scaleY;
                    add(attachment, p, sign, depth);
                }
            }
            float width = stage.form == Form::Mini ? 10.f / 18 : 1.f;
            if (stage.megaScale()) {
                width = pose.scaleY;
            }
            add(pose, p, sign * width, depth);
        }
    }
    if (auto &goal = stage.room().goal; goal && goal->x - int(view.x) < 288) {
        const auto &wave = flag[goal->secret];
        Body banner{(goal->x - 2) * Body::unit, (goal->y - 106) * Body::unit + stage.goal.drop};
        add(wave[stage.ticks / 8 % wave.size()], banner, 1, 0.6f, 32);
    }
    if (auto f = stage.flag; f.frame) {
        // CheckpointFlagFlight grows by 0xe0 per step then shrinks by
        // 0x80. TargetPath takes 64 steps over a 96-pixel parabola.
        int age = int(f.frame) - 1;
        float scale = (age < 12 ? 0x600 + age * 0xe0 : std::max(0xc00, 0x1000 - (age - 12) * 0x80)) / 4096.f;
        float t = std::max(0, int(f.frame) - int(f.follow)) / float(f.arc);
        float x = (f.x + t * (f.target - f.x)) / Body::unit;
        float y = f.y / float(Body::unit);
        y += t * (224 - y) - 384 * t * (1 - t);
        auto draw = checkpoint[age % checkpoint.size()];
        draw.anchor = {x, y, scale, 0.15f};
        draw.scaleY = scale;
        visible.push_back(draw);
    }
    // A generator alone has no model. Keep live missiles in the same
    // draw order as cannons and other moving scenery.
    if (stage.hasMechanisms() || !stage.bullets.empty()) {
        drawMechanisms(stage, view);
    }
    if (sky && stage.hasSkyActors()) {
        for (unsigned index : stage.nearbyPlants) {
            const auto &plant = stage.plants[index];
            // The four orientations share the posed model, textures
            // and yaw animation. Clip the retracting stem at the rim.
            const auto &rim = plant.rim;
            int x = rim.x - int(view.x), y = rim.y - int(view.y);
            if (x <= -32 || x >= 288 || y <= -32 || y >= 224) {
                continue;
            }
            int extent = plant.extension();
            if (!extent) {
                continue;
            }
            auto &pose = visible.emplace_back(extent == 32 ? sky->plant[(plant.cycle - 32) / 5 % sky->plant.size()]
                                                           : sky->emerge[extent / 4]);
            int sign = 1;
            if (rim.horizontal()) {
                pose.swapAxes = true;
                if (rim.direction == Pipe::Left) {
                    pose.clip.right = std::clamp(x, 0, 256);
                    sign = -1;
                } else {
                    pose.clip.left = std::clamp(x, 0, 256);
                }
                x -= sign * (32 - extent);
                pose.scaleY = -1;
            } else if (rim.direction == Pipe::Down) {
                pose.clip.top = std::clamp(y, 0, 192);
                pose.scaleY = -1;
                y -= 32 - extent;
            } else {
                pose.clip.bottom = std::clamp(y, 0, 192);
                y += 32 - extent;
            }
            pose.turn = fixedTurn(plant.yaw);
            pose.anchor = {float(x), float(y), float(sign), 0.44f};
        }
        for (const auto &r : stage.clouds) {
            auto egg = [&](Body b) {
                b.y -= 6 * Body::unit;
                add(sky->egg, b, 1, 0.39f);
            };
            if (r.phase != CloudRider::Absent) {
                float scale = r.scale() / float(Body::unit);
                auto drawPart = [&](g3::Actor pose, float depth, int px, int py, int yaw) {
                    float x = float(px) / Body::unit - view.x;
                    float y = float(py) / Body::unit - view.y;
                    if (x >= -20 && x <= 276 && y >= -16 && y <= 224) {
                        pose.anchor = {x, y, scale, depth};
                        pose.scaleY = scale;
                        pose.turn = fixedTurn(yaw);
                        visible.push_back(pose);
                    }
                };
                auto part = [&](const g3::Actor &pose, float depth) {
                    drawPart(pose, depth, r.body.x, r.body.y, r.yaw);
                };
                if (r.phase == CloudRider::Empty || r.phase == CloudRider::Carrying) {
                    if (!r.blink || ((r.blink - 1) & 2)) {
                        part(sky->cloud[r.age / 20 % sky->cloud.size()], 0.43f);
                    }
                    const auto &fall = r.fall;
                    if (fall.y < (int(view.y) + 224) * Body::unit) {
                        drawPart(sky->falling[std::min(size_t(r.animation / 5), sky->falling.size() - 1)], 0.41f,
                                 fall.x, fall.y, fall.yaw);
                    }
                } else if (r.phase == CloudRider::Falling) {
                    part(sky->falling[std::min(size_t(r.animation / 5), sky->falling.size() - 1)], 0.41f);
                } else {
                    part(sky->cloud[r.age / 20 % sky->cloud.size()], 0.43f);
                    if (r.throwing) {
                        part(sky->throwing[std::min(size_t(r.animation / 10), sky->throwing.size() - 1)], 0.41f);
                        if (r.animation < 119) {
                            egg(r.held());
                        }
                    } else {
                        part(sky->idle[r.animation / 20 % sky->idle.size()], 0.41f);
                    }
                }
            }
            for (auto &s : r.shells) {
                if (s.state == CloudRider::Shell::Thrown) {
                    egg(s.body);
                } else if (s.state == CloudRider::Shell::Walking) {
                    add(desert->spiny[s.age / 5 % desert->spiny.size()], s.body, s.body.vx < 0 ? -1 : 1, 0.42f);
                }
            }
        }
    }
    if (stage.eruption) {
        using K = Kabomb;
        for (const auto &k : stage.kabombs) {
            if (k.phase == K::Waiting || k.phase == K::Gone) {
                continue;
            }
            if (k.phase == K::Burst) {
                // Keep the whole blast visible through the last damaging tick.
                const auto &flame = shot[(k.age >> 1) & 3];
                add(flame, k.body, 1, 0.4f);
                int spread = std::min(11u, 5 + 2 * k.age) * Body::unit;
                for (int dir : {-1, 1}) {
                    add(flame, {k.body.x + dir * spread, k.body.y}, dir, 0.4f);
                    add(flame, {k.body.x, k.body.y + dir * spread}, dir, 0.4f);
                }
                continue;
            }
            bool hot = k.lit() && (k.fuse > 0xe0 ? stage.ticks & 4 : k.fuse > 0x30 ? true : bool(stage.ticks & 2));
            unsigned kind = k.phase == K::Walk || (!k.lit() && k.phase == K::Turn) ? 0
                            : k.phase == K::Run || k.phase == K::Turn              ? 1
                                                                                   : 2;
            auto &frames = volcano->bombs[hot][kind];
            unsigned frame = kind == 0 ? k.age * 3 / 8 : k.age / 2;
            float facing = k.facing;
            if (k.phase == K::Turn) {
                facing *= std::clamp((float(k.age) / (k.lit() ? 2.f : 8.f)) - 1.f, -1.f, 1.f);
            }
            add(frames[frame % frames.size()], k.body, facing, 0.42f);
        }
        const auto &e = *stage.eruption;
        bool spray = e.phase == Eruption::Spray;
        int dx = 0, dy = 0;
        if (spray) {
            auto bg = Eruption::background(stage.room(), {int(view.x), int(view.y)});
            dx = (bg.x - e.launch.x) * Body::unit;
            dy = (bg.y - e.launch.y) * Body::unit;
        }
        for (const auto &r : e.rocks) {
            if (r.active) {
                auto rock = volcano->rock;
                rock.turn = fixedTurn(r.turn);
                rock.scaleY = r.scale / 4096.f;
                add(rock, {r.body.x + dx, r.body.y + dy}, rock.scaleY, spray ? 0.85f : 0.35f);
            }
        }
    }
    if (stage.hasDesertActors()) {
        for (const auto &platform : stage.room().platforms) {
            add(desert->platforms[platform.halfWidth / 8], {platform.x * Body::unit, platform.y * Body::unit}, 1, 0.45f,
                platform.halfWidth);
        }
        for (const auto &lift : stage.lifts) {
            if (!lift.active) {
                continue;
            }
            int half = lift.origin.width / 2;
            // All platforms in a stream share their horizontal bounds.
            float x = float(lift.left() + half * Body::unit) / Body::unit - view.x;
            if (x < -half || x > 256 + half) {
                continue;
            }
            if (lift.origin.axis == Course::Lift::Frame) {
                const auto hub = lift.track->path[lift.offset];
                int y = (hub.y >> 12) - int(view.y);
                if (y >= -120 && y < 208) {
                    float column = float((hub.x >> 12) - int(view.x));
                    visible.emplace_back(desert->frame).anchor = {column, float(y), 1, 0.45f};
                    auto &gear = visible.emplace_back(desert->frameHub);
                    gear.anchor = {column, float(y), 1, 0.46f};
                    gear.turn = fixedTurn((lift.track->start - lift.offset) * 0x400);
                }
                continue;
            }
            const auto &platform = desert->lifts[lift.origin.width / 16];
            for (int j = 0; j < lift.count(); ++j) {
                float y = float(lift.top(j) + 8 * Body::unit) / Body::unit - view.y;
                if (y >= -16 && y <= 240) {
                    visible.emplace_back(platform).anchor = {x, y, 1, 0.45f};
                }
            }
        }
        auto drawBro = [&](const BoomerangBro &r, Course::BrotherSpawn::Kind kind) {
            using B = Course::BrotherSpawn;
            if (r.age <= 3) {
                return;
            }
            if (kind != B::Boomerang) {
                if (!r.defeated) {
                    auto &frames = kind == B::Sledge ? desert->sledge : desert->fireBro;
                    add(frames[(r.age % 25) * frames.size() / 25], r.body, r.facing, 0.42f);
                }
                if (kind == B::Sledge) {
                    for (auto &s : r.shots) {
                        if (!s.direction) {
                            continue;
                        }
                        auto hammer = winter && winter->hammer.count ? winter->hammer : desert->hammer;
                        hammer.turn = fixedTurn(s.angle());
                        add(hammer, s.body, s.direction, 0.34f);
                    }
                }
                return;
            }
            if (!r.defeated) {
                add(desert->thrower[(r.age % 25) * desert->thrower.size() / 25], r.body, r.facing, 0.42f);
                unsigned cycle = (r.age - 3) % 320;
                if (cycle < 160 && cycle % 80 >= 34 && cycle % 80 < 50) {
                    // The sixteen-tick wind-up precedes the live projectile.
                    Body hand{r.body.x - r.facing * 9 * Body::unit, r.body.y - 24 * Body::unit};
                    add(desert->boomerang, hand, r.facing, 0.4f);
                }
            }
            for (auto &s : r.shots) {
                if (s.direction) {
                    auto blade = desert->boomerang;
                    blade.turn = fixedTurn(s.angle());
                    add(blade, s.body, 1, 0.4f);
                }
            }
        };
        drawBro(stage.thrower, Course::BrotherSpawn::Boomerang);
        for (size_t i = 0; i < stage.brothers.size(); ++i) {
            drawBro(stage.brothers[i], stage.room().brothers[i].kind);
        }
        for (const auto &hopper : stage.hoppers) {
            if (!hopper.active || hopper.removed) {
                continue;
            }
            auto &b = hopper.body;
            float x = float(b.x) / Body::unit - view.x;
            float y = float(b.y) / Body::unit - view.y;
            int heads = hopper.origin.heads;
            if (x <= -8 || x >= 264 || y <= 0 || y >= 192 + 16 * (heads + 1)) {
                continue;
            }
            auto &stack = visible.emplace_back(desert->stacks[heads]);
            stack.anchor = {x, y, 1.f, 0.42f};
            if (!b.grounded && b.vx) {
                add(desert->feet, {b.x, b.y + 6 * Body::unit}, b.vx < 0 ? -1 : 1, 0.43f);
            }
        }
        for (const auto &enemy : stage.spiked) {
            if (!enemy.active || enemy.body.column() < int(view.x) - 16 || enemy.body.column() > int(view.x) + 272) {
                continue;
            }
            if (enemy.origin.segments == 1) {
                add(desert->spiny[enemy.age / 5 % desert->spiny.size()], enemy.body, enemy.body.vx < 0 ? -1 : 1, 0.42f);
                continue;
            }
            for (int i = 0; i < enemy.origin.segments; ++i) {
                auto part = i ? desert->body : desert->head;
                part.turn = fixedTurn(enemy.turn(i));
                add(part, {enemy.segmentX(i), enemy.segmentY(i)}, 1, 0.42f);
            }
        }
    }
    if (!stage.room().wavePath.empty()) {
        const auto &w = stage.pathWiggler;
        float head = float(w.x) / Body::unit - view.x;
        float floor = stage.room().top + stage.room().height - int(view.y);
        // Segment centers are at least 46 pixels apart. Skip all the
        // trailing segments as soon as one is beyond the left margin.
        for (int i = std::max(0, (int(head) - 320) / 47); i < PathWiggler::count; ++i) {
            float x = head - PathWiggler::offset(i);
            if (x < -64) {
                break;
            }
            if (x > 320) {
                continue;
            }
            // The blink track plays at half speed, then waits 96 ticks.
            unsigned blink = w.age % 146;
            auto &actor = visible.emplace_back(
                i ? pathWiggler->body[PathWiggler::kind(i) - 1]
                  : pathWiggler->head[(blink >= 6 && blink < 16) || (blink >= 24 && blink < 34)][w.age / 2 % 25]);
            actor.anchor = {x, floor - w.height(i) / float(Body::unit), 1, 0.85f + 0.003f * i};
        }
    }
    if (stage.hasMushroomPlatforms()) {
        drawMushrooms(stage, view);
    }
    // The inclusive X window spans at most four 128-pixel bands.
    // Rotate to wrap the two edges exactly as Stage::pickupBand does.
    if (std::rotr(stage.starCoinBands, int((view.x - 20u) >> 7)) & 15u) {
        for (auto &coin : stage.starCoins) {
            static constexpr std::array<std::int16_t, 2> turns[] = {
#include "spin.inc"
            };
            static_assert(std::size(turns) == 64);
            // The coin moves only along Y. Test its fixed X before copying a pose.
            int x = coin.spawn.x - int(view.x);
            if (x < -20 || x > 276) {
                continue;
            }
            float y = float(coin.y) / Body::unit - view.y;
            if (y >= -16 && y <= 240) {
                auto &draw = visible.emplace_back(coin.remembered ? rememberedCoin : starCoin);
                draw.anchor = {float(x), y, 1, coin.spawn.behind ? 0.7f : 0.55f};
                draw.turn = turns[coin.phase == StarCoin::Phase::Spin ? stage.spinningTurn : coin.turn];
            }
        }
    }
    // Select the preloaded bank in the same instance word as the
    // Koopa colour. A pipe or course switch needs no sprite upload.
    unsigned shift = stage.room().paletteIndex * (Cache::paletteStride / 16);
    auto sprite = [&](const g3::Actor &draw, const Body &body, int direction, float depth) {
        add(draw, body, direction, depth, 20, shift);
    };
    if (stage.hasCourseSprites()) {
        for (const auto &c : stage.scatterCoins) {
            if (c.visible()) {
                sprite(coin[((c.age + 7) >> 3) & 3], c.body, 1, 0.7f);
            }
        }
        for (size_t i = 0; i < stage.turntables.size(); ++i) {
            auto at = stage.room().turntables[i];
            int x = at.x - int(view.x), y = at.y - int(view.y);
            if (x < -96 || x > 352 || y < -36 || y > 224) {
                continue;
            }
            auto &table = stage.turntables[i];
            auto &draw = visible.emplace_back(turntable[table.tilt()]);
            draw.anchor = {float(x), float(y), 1.f, 0.68f};
            draw.turn = fixedTurn(table.yaw());
        }
        for (auto &b : stage.balloons) {
            if (!b.facing || b.defeated) {
                continue;
            }
            int x = b.body.column() - int(view.x), y = b.body.row() - int(view.y);
            if (x < -72 || x > 328 || y < -72 || y > 312) {
                continue;
            }
            float scale = b.scale / float(Body::unit);
            auto &draw = visible.emplace_back(balloon[b.pose()]);
            draw.anchor = {float(x), float(y), scale, 0.57f};
            draw.scaleY = scale;
            draw.turn = fixedTurn(b.yaw);
        }
        for (const auto &ghost : stage.boos) {
            if (ghost.state != Boo::Active) {
                continue;
            }
            int x = ghost.body.column() - int(view.x), y = (ghost.drawY() >> 12) - int(view.y);
            if (x <= -12 || x >= 268 || y <= -11 || y >= 202) {
                continue;
            }
            auto &draw = visible.emplace_back(boo[ghost.pose == 6 ? 4 : ghost.pose]);
            int sign = ghost.pose < 4 ? ghost.facing : ghost.pose == 6 ? -1 : 1;
            draw.anchor = {float(x), float(y), float(sign), 0.65f};
            draw.paletteShift += shift;
        }
        // Placed coins share the ordinary tile animation and atlas.
        // Put the near row in front of the mesh and the far row behind it.
        for (auto at : stage.room().coinsInRows((int(view.y) >> 4) - 1, (int(view.y) >> 4) + 12)) {
            if (stage.placedCoinMask[at.index]) {
                continue;
            }
            int y = at.row * 16 + 16 + at.halfY * 8;
            if (y <= int(view.y) || y >= int(view.y) + 208) {
                continue;
            }
            float depth = stage.hasNets() && !at.behind ? 0.38f : 0.7f;
            sprite(coin[(stage.ticks >> 3) & 3], {(at.column * 16 + 8 + at.halfX * 8) * Body::unit, y * Body::unit}, 1,
                   depth);
        }
        for (const auto &a : stage.snails) {
            if (a.phase == Snailicorn::Dormant || a.phase == Snailicorn::Gone) {
                continue;
            }
            auto mesh = snailFrames[a.clip][a.animation / 2];
            mesh.turn = fixedTurn(a.yaw);
            add(mesh, a.body, 1, 0.44f, 32);
        }
        if (!stage.ceilingSpinies.empty() || !stage.drawbridges.empty()) {
            drawCave(stage, view);
        }
        if (!stage.bobOmbs.empty()) {
            drawBobOmbs(stage, view);
        }
        if (!stage.wigglers.empty()) {
            drawWigglers(stage, view);
        }
        if (!stage.scuttlebugs.empty()) {
            drawScuttlebugs(stage, view);
        }
    }
    if (stage.hasSewerActors()) {
        for (const auto &a : stage.beetles) {
            auto mesh = beetleFrames[a.frame];
            mesh.turn = a.rotation;
            // The shader mirrors the local X axis after applying the turn.
            mesh.turn[1] *= a.direction;
            add(mesh, a.body, a.direction, 0.44f);
        }
        auto &room = stage.room();
        auto outside = [&](auto at, int x, int y) {
            return at.x + x <= int(view.x) || at.x >= int(view.x) + 256 + x || at.y + y <= int(view.y) ||
                   at.y >= int(view.y) + 192 + y;
        };
        for (size_t i = 0; i < stage.dunes.size(); ++i) {
            auto at = room.dunes[i];
            int x = at.x - int(view.x), y = at.y - int(view.y);
            int lift = stage.dunes[i].fraction * 96;
            if (x + 146 <= 0 || x - 130 >= 256 || y + 128 <= 0 ||
                y * Body::unit - (stage.dunes[i].trough ? 0 : lift) >= 192 * Body::unit) {
                continue;
            }
            auto &mesh = visible.emplace_back(sewer->dune[2 * stage.dunes[i].trough + (lift != 0)]);
            mesh.anchor = {float(x), float(y), 1, 0.7f};
            if (lift) {
                mesh.scaleY = lift / float(Body::unit);
            }
        }
        if (!stage.fingerAngles.empty()) {
            const auto &f = stage.hiddenBlock();
            bool tracking = f.phase == Snowfield::FlyingCoin::Flight;
            for (size_t i = 0; i < stage.fingerAngles.size(); ++i) {
                auto at = room.fingers[i];
                if (outside(at, 32, 32)) {
                    continue;
                }
                bool check = tracking && std::abs(f.body.x - at.x * Body::unit) < 32 * Body::unit;
                const auto &poses = finger[check ? 0 : 1];
                auto &mesh = visible.emplace_back(poses[stage.ticks % poses.size()]);
                mesh.turn = fixedTurn(stage.fingerAngles[i]);
                mesh.anchor = {float(at.x - int(view.x)), float(at.y - int(view.y)), 1, 0.66f};
            }
            if (f.phase == Snowfield::FlyingCoin::Used) {
                add(revealedBlock, f.body, 1, 0.42f);
            }
        }
        for (size_t i = 0; i < stage.strips.size(); ++i) {
            const auto &strip = stage.strips[i];
            auto at = room.stripBlocks[i];
            if (strip.target == Body::unit || at.x + 8 <= int(view.x) || at.x >= int(view.x) + 264) {
                continue;
            }
            auto &line = visible.emplace_back(sewer->strip);
            line.anchor = {float(at.x) - view.x, float(at.y) - view.y, 1, 0.48f};
            line.scaleY = float(strip.length()) / Body::unit;
            if (strip.broken) {
                continue;
            }
            Body block{at.x * Body::unit, (at.y + 16) * Body::unit + strip.length()};
            sprite(strip.used ? revealedBlock : question[(view.options >> 5) & 3], block, 1, 0.45f);
        }
        for (size_t i = 0; i < stage.sandButtons.size(); ++i) {
            auto at = room.sandSwitches[i];
            const auto &state = stage.sandButtons[i];
            at.x += state.shift >> 12;
            at.y += state.drop >> 12;
            if (outside(at, 24, 32) || (at.hidden && !state.revealed) || state.spent ||
                (at.retracts && (at.blue || !room.stripBlocks.empty()) && state.remaining && state.remaining <= 540 - 8)) {
                continue;
            }
            auto pressed = state.contacts;
            auto button = (at.blue ? sewer->blueButton : sewer->button)[pressed < 3 ? 0 : pressed < 5 ? 1 : 2];
            int y = at.y + 16;
            if (at.inverted) {
                button.rotateZ = true;
                button.turn = {-4096, 0};
                y = at.y;
            }
            add(button, {(at.x + 8) * Body::unit, y * Body::unit}, 1, 0.43f);
        }
        for (const auto &bat : stage.swoopers) {
            if (bat.phase == Swooper::Gone || outside(Course::Spawn{bat.body.column(), bat.body.row()}, 24, 28)) {
                continue;
            }
            auto mesh = bat.phase <= Swooper::Dive ? sewer->perch[bat.animation / 40]
                        : bat.pitch                ? sewer->bank[(bat.pitch - 1) / 0x1000]
                                                   : sewer->flight[bat.animation / 12];
            mesh.turn = fixedTurn(bat.yaw);
            add(mesh, bat.body, 1, 0.42f, 24);
        }
        for (const auto &plant : stage.groundPlants) {
            if (plant.age < 0 || plant.defeated) {
                continue;
            }
            // Both sizes share the same resident poses. Scale and turn
            // are instance attributes, including the enlarged bite.
            int scale = plant.giant ? 2 : 1;
            float x = float(plant.base.x) / Body::unit - view.x;
            if (x < -32 * scale || x > 256 + 32 * scale) {
                continue;
            }
            float y = float(plant.base.y) / Body::unit - view.y;
            if (y >= -16 && y <= 192 + 48 * scale) {
                auto pose = plant.age / 6;
                auto &mesh = visible.emplace_back(plant.shooting ? sewer->shooting[pose] : sewer->plant[pose]);
                mesh.turn = fixedTurn(plant.yaw);
                mesh.scaleY = float(scale);
                mesh.anchor = {x, y, float(scale), 0.43f};
            }
        }
        for (size_t i = 0; i < stage.growingBlocks.size(); ++i) {
            drawGrowing(room.growingBlocks[i], stage.growingBlocks[i], view);
        }
        if (room.waterSwitch || !stage.barrels.empty()) {
            for (const auto &barrel : stage.barrels) {
                int x = (barrel.x >> 12) - int(view.x), y = (barrel.y >> 12) - int(view.y);
                if (x > -32 && x < 288 && y > -24 && y < 216) {
                    auto &mesh = visible.emplace_back(sewer->barrel);
                    mesh.anchor = {float(x), float(y), -1.f, 0.6f};
                    mesh.turn = fixedTurn(barrel.turn);
                }
            }
        }
        auto drawButton = [&](const auto &at, const auto &buttons, unsigned contacts) {
            if (outside(at, 24, 32)) {
                return;
            }
            auto button = buttons[contacts < 3 ? 0 : contacts < 5 ? 1 : 2];
            if (at.inverted) {
                button.rotateZ = true;
                button.turn = {-4096, 0};
            }
            int y = at.y + (at.inverted ? 0 : 16);
            add(button, {(at.x + 8) * Body::unit, y * Body::unit}, 1, 0.43f);
        };
        if (room.redSwitch) {
            drawButton(*room.redSwitch, sewer->redButton, stage.switchContacts);
        } else if (room.waterSwitch) {
            drawButton(*room.waterSwitch, sewer->button, stage.switchContacts);
            if (stage.upperSwitchVisible()) {
                drawButton(*room.upperWaterSwitch, sewer->button, stage.upperSwitchContacts);
            }
        }
        for (auto a : room.arrows) {
            if (outside(a, 16, 16)) {
                continue;
            }
            // Directions advance clockwise in eighths from up. The
            // diagonal artwork already contains the first eighth turn.
            bool diagonal = a.direction & 1;
            auto draw = arrows[diagonal ? 2 : (a.direction & 2) ? 1 : 0];
            unsigned turns = diagonal ? a.direction - 1 : a.direction & 4;
            draw.turn = fixedTurn(-int(turns) * 0x2000);
            sprite(draw, {a.x * Body::unit, a.y * Body::unit}, 1, 0.7f);
        }
        for (size_t i = 0; i < room.manholes.size(); ++i) {
            auto at = room.manholes[i];
            if (!stage.openManholes[i] && !outside(at, 20, 12)) {
                add(manhole, {at.x * Body::unit, (at.y + 4) * Body::unit}, 1, 0.6f);
            }
        }
        for (size_t i = 0; i < room.gates.size(); ++i) {
            auto at = room.gates[i];
            if (outside(at, 56, 48)) {
                continue;
            }
            auto flap = gate;
            flap.turn = fixedTurn(Stage::gateTurn(at, stage.gateAges[i]));
            // The hinge can be above the screen with the tip still visible.
            constexpr float scales[] = {1, -1, -1, 1, -1, 1, 1, -1};
            flap.anchor = {float(at.x - int(view.x)), float(at.y - int(view.y)), scales[at.facing], 0.6f};
            visible.push_back(flap);
        }
    }
    auto wave = [&](g3::Actor surface, const WaveParameters &params, float y, unsigned tick) {
        int left = (int(view.x) - 1) & ~15;
        surface.anchor = {float(left - int(view.x)), float(y), 1, 0.08f};
        surface.turn = {std::int16_t(left * params.firstX - tick * params.firstRate),
                        std::int16_t(left * params.secondX - tick * params.secondRate)};
        surface.paletteShift += (tick / params.delay % WaveTexture::frames) * WaveTexture::stride;
        visible.push_back(surface);
    };
    if (stage.hasLavaOrSwitches()) {
        if (stage.room().lava) {
            for (auto &deck : stage.room().decks) {
                int x = deck.x - int(view.x), y = deck.y - int(view.y);
                int margin = deck.halfWidth + deck.drop;
                if (x < -margin || x > 256 + margin || y > 192 + margin || y < -margin) {
                    continue;
                }
                auto &draw = visible.emplace_back(castle->deck);
                draw.scaleY = deck.halfWidth / 64.f;
                draw.anchor = {float(x), float(y), draw.scaleY, 0.52f};
                draw.turn = fixedTurn(deck.angle(stage.ticks));
            }
            float y = stage.lavaHeight / float(Body::unit) - 2 - float(view.y);
            if (y < 196 && y >= -32) {
                wave(castle->surface, lavaWave, y, stage.ticks + 1);
            }
            for (size_t i = 0; i < stage.ropes.size(); ++i) {
                const auto &line = stage.ropes[i];
                auto r = line.origin;
                int x = r.x - int(view.x), y = r.y - int(view.y);
                if (x >= 264 || x + r.length <= -8) {
                    continue;
                }
                auto cord = castle->ropes[i][line.loaded];
                cord.anchor = {float(x), float(y + 2), 1, 0.62f};
                cord.turn = {std::int16_t((line.along >> 5) - r.length * 64),
                             std::int16_t((line.rise >> 5) - r.rise * 64)};
                visible.push_back(cord);
                for (int side : {0, 1}) {
                    auto pin = castle->pin;
                    pin.anchor = {float(x + r.length * side), float(y + 5 - r.rise * side), 1, 0.51f};
                    visible.push_back(pin);
                }
            }
            for (const auto &bubble : stage.bubbles) {
                if (!bubble.active) {
                    continue;
                }
                if (!bubble.wait) {
                    sprite(castle->bubbles[bubble.image], {bubble.origin.x * Body::unit, bubble.y}, 1, 0.32f);
                }
                for (const auto &spark : bubble.trail) {
                    if (spark.age < 12) {
                        sprite(castle->bubbles[7 + spark.age / 3], {spark.x * Body::unit, (spark.y + 8) * Body::unit},
                               1, 0.35f);
                    }
                }
            }
        }
        if (const auto &group = stage.room().ring) {
            int x = group->center.x - int(view.x);
            if (stage.ring.age <= 29 && x >= -28 && x <= 284) {
                auto draw = ring;
                int age = std::max(0, int(stage.ring.age) - 1);
                float scale = (0x2000 - 0x120 * age) / 8192.f;
                draw.anchor = {float(x), group->center.y - float(view.y), scale, 0.38f};
                draw.scaleY = scale;
                draw.turn = fixedTurn(-0x2000 + age * 0xd00);
                visible.push_back(draw);
            }
            if (stage.ring.active() && stage.ring.collected != 0xff) {
                // Slot 9 uses the normal coin frames with OBJ palette 1.
                auto red = coin[(stage.ticks >> 3) & 3];
                red.paletteShift += 64;
                for (unsigned i = 0; i < group->coins.size(); ++i) {
                    if (!(stage.ring.collected & (1u << i))) {
                        auto at = group->coins[i];
                        sprite(red, {at.x * Body::unit, at.y * Body::unit}, 1, 0.38f);
                    }
                }
            }
        }
        for (const auto &block : stage.toggles) {
            int x = block.origin.x - int(view.x), y = block.origin.y - int(view.y);
            if (x < -10 || x > 266 || y < -10 || y > 220) {
                continue;
            }
            float shiftY = (block.down ? block.offset : -block.offset) / float(Body::unit);
            if (block.roulette()) {
                auto reward = block.prize(stage.room().roulette->mini);
                auto &icon = visible.emplace_back(reward == Reward::Shell    ? shell->emerging.back()
                                                  : reward == Reward::Mini   ? mini.back()
                                                  : reward == Reward::Star   ? star.back()
                                                  : reward == Reward::Flower ? flower.back()
                                                                             : mushroom.back());
                icon.anchor = {float(x), y + shiftY, 1, 0.46f};
                icon.paletteShift += shift;
            }
            auto &draw = visible.emplace_back(block.roulette() ? rouletteFrame
                                                               : toggle[block.velocity != 0 || block.offset != 0]);
            draw.scaleY = block.scale / float(Body::unit);
            draw.anchor = {float(x), y + shiftY + 8 * (draw.scaleY - 1), draw.scaleY, 0.45f};
            draw.paletteShift += shift;
        }
    }
    for (auto &b : stage.bumps) {
        auto draw = b.brick ? brick : question[(view.options >> 5) & 3];
        if (b.orbit) {
            draw.rotateZ = true;
            draw.turn = b.turn();
        }
        sprite(draw, b.orbit ? b.pose() : b.body, 1, 0.45f);
    }
    for (auto &item : stage.items) {
        if (item.pending) {
            continue;
        }
        if (item.kind == Reward::Coin) {
            sprite(coin[(item.age / 3) % 4], item.body, 1, 0.38f);
            continue;
        }
        if (item.kind == Reward::Mega) {
            auto &intro = megaMushroom[0];
            auto &idle = megaMushroom[1];
            auto t = item.age;
            add(t < intro.size() ? intro[t] : idle[(t - intro.size()) % idle.size()], item.body, 1, 0.38f, 40);
            continue;
        }
        int rows = (16 * Body::unit - item.rise) >> 12;
        if (!rows) {
            continue;
        }
        if (item.kind == Reward::Shell && shell) {
            if (item.rise) {
                sprite(shell->emerging[rows - 1], item.body, 1, 0.5f);
                continue;
            }
            auto [sx, sy] = item.scale();
            auto draw = shell->item;
            sx *= draw.scaleY;
            draw.scaleY *= sy;
            add(draw, item.body, sx, 0.5f);
            continue;
        }
        const auto &sequence = item.kind == Reward::Mini       ? mini
                               : item.kind == Reward::Mushroom ? mushroom
                               : item.kind == Reward::Flower   ? flower
                               : item.kind == Reward::Star     ? star
                                                               : life;
        if (item.motion == Item::Motion::Standard) {
            // A downward release uncovers the bottom of the item.
            // The opaque used block in front clips the remaining rows.
            sprite(sequence[item.downward ? 15 : rows - 1], item.body, 1, 0.5f);
        } else {
            auto [sx, sy] = item.scale();
            size_t index = visible.size();
            add(sequence[rows - 1], item.body, sx, 0.5f, 20, shift);
            if (visible.size() != index) {
                visible.back().scaleY = sy;
            }
        }
    }
    // The single gameplay view places stock between the counters.
    // Reuse the full sprite and room palette, with no new texture upload.
    if (stage.storedPower() != Reward::None && stage.goal.phase == Finish::Playing && !stage.dying()) {
        bool blue = stage.storedPower() == Reward::Shell && shell;
        if (blue) {
            auto &icon = visible.emplace_back(shell->item);
            icon.anchor = {128, 16, icon.scaleY, 0.01f};
        } else {
            auto &icon = visible.emplace_back(stage.storedPower() == Reward::Mini     ? mini.back()
                                              : stage.storedPower() == Reward::Flower ? flower.back()
                                                                                      : mushroom.back());
            icon.anchor = {128, 16, 1, 0.01f};
            icon.paletteShift += shift;
        }
    }
    // Player fireballs can enter this draw group in any room.
    if (stage.hasShotSourcesOrSigns() || !stage.shots.empty()) {
        for (size_t i = 0; i < stage.brothers.size(); ++i) {
            if (stage.room().brothers[i].kind != Course::BrotherSpawn::Fire) {
                continue;
            }
            for (auto &s : stage.brothers[i].shots) {
                if (!s.direction) {
                    continue;
                }
                auto b = s.body;
                b.y += 8 * Body::unit;
                sprite(shot[(stage.ticks / 2) % 4], b, s.direction, 0.2f);
            }
        }
        for (auto b : stage.plantShots) {
            b.y += 8 * Body::unit;
            sprite(shot[(stage.ticks / 2) % 4], b, b.vx < 0 ? -1 : 1, 0.2f);
        }
        for (auto &b : stage.shots) {
            sprite(shot[(stage.ticks / 2) % 4], b, b.vx < 0 ? -1 : 1, 0.2f);
        }
        for (const auto &sign : stage.room().rightSigns) {
            int x = sign.x - int(view.x), y = sign.y - int(view.y);
            int reach = sign.small ? 16 : 32;
            if (x < -reach || x > 256 + reach || y < -16 || y > 192 + reach * 2) {
                continue;
            }
            auto &draw = visible.emplace_back(rightSign);
            draw.scaleY = sign.small ? 0.5f : 1.f;
            draw.anchor = {float(x), float(y), draw.scaleY, 0.72f};
        }
    }
    if (stage.hasAquaticActors()) {
        for (const auto &jet : stage.activeCurrents()) {
            if (jet.age < 16 || !jet.visible(jet.origin.x - int(view.x), jet.origin.y - int(view.y))) {
                continue;
            }
            for (unsigned i = 0, n = jet.count(); i < n; ++i) {
                auto bubble = jet.particle(i, stage.ticks);
                // At 1x zoom AddMainOamEntriesScrolled drops the fixed12 fraction
                // before clipping. Keep the simulation subpixel until this point.
                int px = bubble.column() - int(view.x), py = bubble.row() - int(view.y);
                if (px > -4 && px < 260 && py > -4 && py < 196) {
                    auto &draw = visible.emplace_back(currentBubble);
                    draw.anchor = {float(px), float(py), 1.f, 0.72f};
                    draw.paletteShift += shift;
                }
            }
        }
        for (const auto &c : stage.angledCoins) {
            float x = float(c.body.x) / Body::unit - view.x;
            float y = float(c.body.y) / Body::unit - view.y - 8;
            if (x <= -18 || x >= 274 || y <= -18 || y >= 210) {
                continue;
            }
            sprite(coin[((c.age + 7) >> 3) & 3], c.body, 1, 0.7f);
            // AdvanceExtraScale ramps by 16, 32, 48, then 64 fixed12
            // units. Each axis takes ten updates out and ten back.
            static constexpr int ramp[]{0, 16, 48, 96, 160, 224, 288, 352, 416, 480};
            unsigned phase = (c.age + (c.horizontalFirst ? 20 : 0)) % 40;
            int delta = ramp[phase % 10];
            float scale = 1.f + float(phase % 20 < 10 ? delta : 544 - delta) / Body::unit;
            unsigned frame = c.age & 1;
            auto &glint = visible.emplace_back(coinGlint[frame]);
            glint.anchor = {x, y, phase >= 20 ? scale : 1.f, frame ? 0.69f : 0.71f};
            glint.scaleY = phase < 20 ? scale : 1.f;
            glint.paletteShift += shift;
        }
        if (const auto &f = stage.chomp; f.phase != CheepChomp::Waiting) {
            float x = float(f.body.x) / Body::unit - view.x;
            float y = float(f.body.y) / Body::unit - view.y;
            if (x >= -48 && x <= 304 && y >= -48 && y <= 240) {
                auto &draw = visible.emplace_back(chomp[f.biting()][f.frame / 2]);
                draw.anchor = {x, y, f.yaw < 0 ? 1.f : -1.f, f.phase == CheepChomp::Bite ? 0.34f : 0.44f};
                draw.turn = fixedTurn(f.pitch);
                if (std::abs(f.yaw) != 0x4000) {
                    auto [c, s] = fixedTurn(f.yaw + 0x4000);
                    draw.yaw = true;
                    draw.anchor[2] = c / 4096.f;
                    draw.scaleY = s / 4096.f;
                }
            }
        }
        for (const auto &plant : stage.activeKelp()) {
            int x = plant.at.x - int(view.x), y = plant.at.y - int(view.y);
            if (x >= -64 && x < 320 && y >= 0 && y < 384) {
                auto &draw = visible.emplace_back(kelp[plant.frame(stage.ticks)]);
                draw.anchor = {float(x), float(y), 1.f, 0.8f};
            }
        }
        for (const auto &b : stage.bloopers) {
            float x = float(b.body.x) / Body::unit - view.x;
            float y = float(b.body.y) / Body::unit - view.y;
            if (x < -24 || x > 256 + 24 || y < -24 || y > 192 + 24) {
                continue;
            }
            auto &draw = visible.emplace_back(blooper[b.motion][b.frame()]);
            draw.anchor = {x, y, 1.f, 0.44f};
            draw.scaleY = float(b.scaleY) / Body::unit;
        }
        for (const auto &shark : stage.sharks) {
            int x = shark.body.x - int(view.x) * Body::unit;
            int y = shark.body.y - int(view.y) * Body::unit;
            if (x < -48 * Body::unit || x > 304 * Body::unit || y < -48 * Body::unit || y > 240 * Body::unit) {
                continue;
            }
            auto &draw = visible.emplace_back(sea->shark[shark.frame >> 12]);
            draw.anchor = {x / float(Body::unit), y / float(Body::unit), float(-shark.sign), 0.44f};
            draw.turn = fixedTurn(shark.angle);
        }
        if (stage.room().morays || !stage.bumpers.empty()) {
            // Preserve the submission order of the swimming eels, bubble
            // bumpers and pursuing eel when sharing the bumper pass.
            using E = Stage::Moray;
            for (auto &e : stage.morays) {
                float x = float(e.x) / Body::unit - view.x, y = float(e.y) / Body::unit - view.y;
                if (e.clip == E::Chase) {
                    if (x >= -244 && x <= 456 && y >= -100 && y <= 292) {
                        auto &draw = visible.emplace_back(sea->clips[E::Chase][e.frame()]);
                        draw.anchor = {x, y, 1, 0.41f};
                    }
                    continue;
                }
                if (x < -92 || x > 348 || y < -48 || y > 240) {
                    continue;
                }
                auto &draw = visible.emplace_back(sea->clips[e.clip][e.frame()]);
                draw.anchor = {x, y, e.clip == E::Swim && !e.left ? -1.f : 1.f, 0.44f};
            }
            auto &q = stage.pursuit;
            for (size_t i = q.first; i < q.last; ++i) {
                auto at = stage.room().bumpers[i];
                auto &b = stage.bumpers[i];
                auto &draw = visible.emplace_back(sea->bumper);
                draw.anchor = {float(at.x - int(view.x)), float(at.y - int(view.y)), b.sx / float(Body::unit), 0.40f};
                draw.scaleY = b.sy / float(Body::unit);
            }
            if (q.chasing) {
                float x = float(q.x) / Body::unit - view.x, y = float(q.y) / Body::unit - view.y;
                if (x >= -200 && x <= 500 && y >= -100 && y <= 292) {
                    auto &draw = visible.emplace_back(sea->clips[E::Chase][(q.age / 2) % 80]);
                    draw.anchor = {x, y, -1.f, 0.41f};
                }
            }
        }
        for (const auto &s : stage.striders) {
            using S = Stage::Strider;
            if (s.bombAge) {
                add(river->bomb[(s.bombAge - 1) & 7], s.bomb, 1, 0.44f);
            }
            if (s.phase == S::Waiting || s.phase == S::Gone) {
                continue;
            }
            auto &frames = river->skater[s.phase - S::Skate];
            unsigned age = s.phase == S::Turn ? s.age / 2 : s.age;
            add(frames[std::min<size_t>(age, frames.size() - 1)], s.body, -s.direction, 0.44f, 32);
        }
        for (size_t i = 0; i < stage.surfaceFish.size(); ++i) {
            const auto &f = stage.surfaceFish[i];
            if (!f.visible()) {
                continue;
            }
            bool spiny = i >= stage.room().surfaceJumpers.size();
            int reach = spiny ? 32 : 16;
            float x = float(f.body.x) / Body::unit - view.x;
            float y = float(f.body.y) / Body::unit - view.y;
            if (x < -reach || x > 256 + reach || y < -reach || y > 192 + reach) {
                continue;
            }
            const auto &frames = spiny ? spinyFish : fish[0];
            auto &draw = visible.emplace_back(frames[f.age / 2 % frames.size()]);
            draw.anchor = {x, y, f.body.vx < 0 ? 1.f : -1.f, 0.44f};
            draw.rotateZ = true;
            draw.turn = fixedTurn(f.body.vx < 0 ? f.angle : -f.angle);
        }
        for (const auto &f : stage.fish) {
            float x = float(f.body.x) / Body::unit - view.x;
            float y = float(f.body.y) / Body::unit - view.y;
            int reach = f.large ? 40 : 16;
            if (x < -reach || x > 256 + reach || y < -reach || y > 192 + reach) {
                continue;
            }
            auto &frames = fish[f.large];
            auto &draw = visible.emplace_back(frames[f.age / 2 % frames.size()]);
            bool chase = f.phase != Fish::Ordinary;
            bool left = chase ? f.left : f.body.vx < 0;
            draw.anchor = {x, y, left ? 1.f : -1.f, 0.44f};
            if (chase) {
                draw.paletteShift = f.large ? 0x20 : 2;
                draw.rotateZ = true;
            }
            if (f.large || chase) {
                draw.turn = fixedTurn(f.angle);
            }
        }
    }
    if (stage.hasHousePatrols()) {
        for (auto &enemy : stage.broozers) {
            if (!enemy.visible()) {
                continue;
            }
            float x = enemy.body.x / float(Body::unit) - view.x, y = enemy.body.y / float(Body::unit) - view.y;
            if (x < -32 || x > 288 || y < -8 || y > 240) {
                continue;
            }
            auto &draw = visible.emplace_back(broozer[enemy.clip][enemy.frame >> 12]);
            draw.anchor = {x, y, 1.f, 0.75f};
            draw.turn = fixedTurn(enemy.yaw);
        }
        for (const auto &c : stage.crows) {
            using C = Stage::Crow;
            if (c.phase == C::Dormant || c.phase == C::Gone) {
                continue;
            }
            unsigned clip = c.phase == C::Dive ? 3 : c.phase == C::Arc ? 2 : 0;
            const auto &frames = (*crow)[clip];
            unsigned time = clip ? c.age / 2 : c.phase == C::Rise ? 2 * c.age : 3 * c.age / 2;
            auto draw = frames[clip == 3 ? std::min<size_t>(time, frames.size() - 1) : time % frames.size()];
            int facing = c.direction;
            if (c.phase == C::Arc || c.phase == C::Dive) {
                if (c.body.vx) {
                    facing = c.body.vx > 0 ? 1 : -1;
                }
                draw.rotateZ = true;
                draw.turn = fixedTurn(c.phase == C::Dive ? -facing * 0x1800 : c.angle * c.direction);
            }
            add(draw, c.body, facing, 0.5f);
        }
        for (auto &p : stage.pumpkins) {
            if (!p.active()) {
                continue;
            }
            float x = p.body.x / float(Body::unit) - view.x, y = p.body.y / float(Body::unit) - view.y;
            if (x < -16 || x > 272 || y < -8 || y > 224) {
                continue;
            }
            auto &draw = visible.emplace_back((*pumpkin)[p.cracked][p.frame]);
            float scale = p.scale / float(Body::unit);
            draw.anchor = {x, y, scale, 0.75f};
            draw.scaleY = scale;
            draw.turn = fixedTurn(p.yaw);
        }
    }
    for (auto &e : stage.enemies) {
        const auto &pose =
            e.winged ? (*flyingWalk)[(e.wait ? 8 : 0) + e.animation / 4] : walk[stage.ticks / 5 % walk.size()];
        add(pose, e, e.vx < 0 ? -1 : 1, 0.75f);
    }
    for (size_t i = 0; i < stage.dryBones.size(); ++i) {
        auto &k = stage.dryBones[i];
        if (!k.direction || k.removed) {
            continue;
        }
        bool large = stage.room().dryBones[i].large;
        float reach = large ? 32 : 20;
        float x = k.body.x / float(Body::unit) - view.x;
        if (x < -reach || x > 256 + reach) {
            continue;
        }
        float y = k.body.y / float(Body::unit) - view.y;
        if (y < -16 || y > (large ? 256 : 240)) {
            continue;
        }
        const auto &pose = k.shaking() ? boneShake[k.shakePose()]
                           : k.down    ? boneFall[std::min({3u, k.age / 18, k.down / 18})]
                                       : boneWalk[(k.age / 10) % boneWalk.size()];
        auto &draw = visible.emplace_back(pose);
        float scale = large ? 0x3000 / float(0x1e00) : 1.f;
        draw.anchor = {x, y, k.direction * scale, 0.55f};
        draw.scaleY = scale;
    }
    for (auto &k : stage.koopas) {
        using Phase = Koopa::Phase;
        // Walking, flying and flipped Koopas share the same sprite
        // bounds. Reject offscreen actors before looking up their pose.
        float x = k.body.x / float(Body::unit) - view.x;
        if (x < -20 || x > 276) {
            continue;
        }
        bool flipped = k.phase == Phase::Flipped;
        int feet = k.body.y;
        if (flipped) {
            feet -= int(koopaFrames[koopaSpin[0]].height) * Body::unit;
        }
        float y = feet / float(Body::unit) - view.y;
        if (y < -16 || y > 240) {
            continue;
        }
        // The current entry is displayed before the walking timer advances.
        unsigned age = k.age ? k.age - 1 : 0;
        int shake = 0;
        if ((k.phase == Phase::Rest || k.phase == Phase::Carried) && k.age > shellWarningAge) {
            shake = ((shellWakeAge - k.age) & 2) ? -0xa00 : 0xa00;
        }
        if (k.buzzy) {
            bool ceiling = k.phase == Phase::Ceiling;
            bool shell = !ceiling && k.phase != Phase::Walk && k.phase != Phase::Turn;
            auto &draw = visible.emplace_back(shell ? buzzyShell : buzzyFrames[(age * 7 / 4) % buzzyFrames.size()]);
            int tilt = shell || ceiling ? 0x8000 : 0;
            draw.turn = fixedTurn(tilt + shake);
            // Rotate the shell about a point six pixels above its base.
            draw.anchor = {x - 6.f * k.direction * draw.turn[1] / 4096.f, y - 6.f + 6.f * draw.turn[0] / 4096.f,
                           float(k.direction), 0.75f};
            continue;
        }
        const g3::Actor *mesh;
        if (k.winged()) {
            if (!wings) {
                throw std::logic_error("Missing winged Koopa poses for this course");
            }
            auto frame = k.phase == Phase::Reverse ? koopaReverse[k.age % std::size(koopaReverse)]
                         : k.phase == Phase::Horizontal
                             ? (k.turnDirection ? koopaReverse[k.flightFrame] : koopaHop[k.flightFrame])
                             : koopaHop[age % std::size(koopaHop)];
            mesh = &(*wings)[frame];
        } else {
            auto frame = k.phase == Phase::Walk    ? koopaWalk[age % std::size(koopaWalk)]
                         : k.phase == Phase::Turn  ? koopaTurn[k.age % std::size(koopaTurn)]
                         : k.phase == Phase::Slide ? koopaSpin[(2 * k.age) % std::size(koopaSpin)]
                                                   : koopaSpin[0];
            mesh = &koopa[frame];
        }
        auto &draw = visible.emplace_back(*mesh);
        int direction = k.phase == Phase::Horizontal && k.turnDirection ? k.turnDirection : k.direction;
        draw.anchor = {x, y, float(direction), 0.75f};
        draw.paletteShift = shift + (k.red ? 64 : 0);
        if (flipped || shake) {
            draw.rotateZ = true;
            draw.turn = fixedTurn(flipped ? 0x8000 : shake);
        }
        if (stage.room().shiftingShaft() && (x < 20 || x > 236)) {
            auto copy = draw;
            copy.anchor[0] += x < 20 ? 256 : -256;
            visible.push_back(copy);
        }
    }
    if (stage.hasFunnelModels()) {
        for (const auto &at : stage.room().tornadoes) {
            int x = at.x - int(view.x), y = at.y - int(view.y);
            if (x < -96 || x > 352 || y < -16 || y > 352) {
                continue;
            }
            auto &draw = visible.emplace_back(tornado[stage.ticks / 2 % tornado.size()]);
            draw.anchor = {float(x), float(y), 1.125f, 0.12f};
            draw.scaleY = 1.125f;
        }
        for (auto &w : stage.activeWhirlpools()) {
            float scale = float(w.scale) / Body::unit;
            float x = w.at.x - int(view.x), y = w.at.y - int(view.y);
            if (!w.scale || x < -128 * scale || x > 256 + 128 * scale || y < -32 * scale || y > 192 + 224 * scale) {
                continue;
            }
            auto &draw = visible.emplace_back(whirlpool[(w.age / 2) % whirlpool.size()]);
            draw.anchor = {x, y, scale, 0.12f};
            draw.scaleY = scale;
        }
    }
    if (auto &floor = stage.room().waveFloor) {
        const auto samples = stage.waveFloor.samples();
        auto &draw = visible.emplace_back(waveFloor);
        draw.anchor = {floor->x - float(view.x), floor->y - float(view.y), 1, 0.08f};
        draw.turn = {samples[0], samples[1]};
        draw.scaleY = float(samples[2]);
        draw.paletteShift = unsigned(samples[3] + Body::unit);
    }
    // Adjacent untouched spans share one flat quad. Only the moving
    // shoulders need the curved mesh and fixed-point instance values.
    if (auto &floor = stage.room().dippingSurface) {
        const auto &segments = stage.dipFloor;
        float x = float(floor->x) - view.x, y = float(floor->y) - view.y;
        const int n = int(segments.size());
        auto depth = [&](int i) { return i < 0 || i >= n ? 0 : segments[i].depth; };
        for (int i = 0; i <= n;) {
            int left = depth(i - 1), right = depth(i);
            if (!left && !right) {
                int start = std::max(0, 16 * i - 8);
                do {
                    ++i;
                } while (i <= n && !depth(i));
                int end = std::min(16 * n, 16 * i - 8);
                visible.emplace_back(dipArt->flat).anchor = {x + start, y, float(end - start), 0.08f};
            } else {
                auto &a = visible.emplace_back(i == 0 ? dipArt->left : i == n ? dipArt->right : dipArt->middle);
                a.anchor = {x + 16 * i, y, 1, 0.08f};
                a.scaleY = float(left);
                a.paletteShift = unsigned(right);
                ++i;
            }
        }
    }
    // Blend last so the surface covers the player and submerged sprites.
    if (stage.room().water) {
        // DrawIfSetAndNotBelowBound raises the visual waterline by two
        // pixels without moving the simulation's centre sensor.
        int y = stage.waterLevel() - 2 - int(view.y);
        // Only claim a full-width tint if the quad reaches the bottom.
        unsigned bank = stage.room().water->bank();
        auto &submerged = sewer->submerged[bank];
        bool reachesBottom = submerged.count && y >= 192 - waterDepth;
        if (reachesBottom && y <= -waterBand) {
            visible.push_back(submerged);
        } else if (y < 196 && y >= -waterDepth) {
            auto surface = sewer->surface[bank];
            if (reachesBottom && y + waterBand < 192) {
                surface.flatWaterRows = (192 - y - waterBand) / 8;
            }
            wave(surface, waterWave, y, stage.waterTicks + 1);
        }
    } else if (stage.room().poison) {
        for (size_t i = 0; i < stage.rollingLogs.size(); ++i) {
            auto [x, y] = stage.room().rollingLogs[i];
            x -= int(view.x);
            if (x <= -RollingLog::half || x >= 256 + RollingLog::half) {
                continue;
            }
            auto &draw = visible.emplace_back(rollingLog);
            draw.anchor = {float(x), float(y) - view.y, 0, 0.62f};
            draw.turn = fixedTurn(stage.rollingLogs[i].angle);
        }
        if (auto &d = stage.swimmer; d.target) {
            float x = d.x / float(Body::unit) - view.x;
            float y = d.y / float(Body::unit) - view.y - 8;
            int margin = stage.room().swamp->scale == Body::unit ? 48 : 0;
            if (x >= -80 - margin && x <= 336 + margin && y >= -48 && y <= 288 + margin) {
                auto &mesh = visible.emplace_back(swimPoses[d.clip * Course::SwampPath::frames + d.frame / 2]);
                mesh.anchor = {x, y, 1, 0.66f};
                mesh.turn = fixedTurn(d.yaw);
            }
        }
        int y = *stage.room().poison - 2 - int(view.y);
        if (y < 196 && y >= -waterDepth) {
            wave(poison, poisonWave, y, stage.ticks + 1);
        }
    }
    return visible;
}
} // namespace native
