#pragma once

#include "trace.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace g3 {

using Word = std::uint32_t;
using Index = std::uint16_t;
using Vec = std::array<float, 4>;
using Matrix = std::array<Vec, 4>;

// Backend-independent, in DS clip space. UVs are in texels.
struct Vertex {
    Vec position;
    float s, t;
    Word rgba, texture, paletteMode;
};

struct Batch {
    Word first, count, viewport;
    unsigned faces; // bit 0 back, bit 1 front
    bool blend, writeDepth, equalDepth;
    unsigned format = 8; // 0..7 homogeneous texture format, 8 mixed
};

struct Frame {
    std::span<const Vertex> vertices;
    std::span<const Index> indices;
    std::span<const Batch> batches;
    Word clearColor, clearDepth;
    // Replay uses polygon:point indices in place of the native vertex stream.
    std::span<const trace::Polygon> polygons{};
};

class Geometry {
public:
    static constexpr unsigned maxVertices = 65535;
    // Rigid environment-mapped models keep local-space normals for the
    // vertex shader in (s, t, position.w). Other paths keep projected UVs.
    enum class Output { Projected, ModelNormals };
    // Share identical local vertices and topology of an actor mesh across
    // poses. The pose still supplies the current joints, light and material.
    class IndexedShape {
    public:
        explicit IndexedShape(std::vector<Word> words);
        void draw(Geometry &pose) const;

    private:
        struct Corner {
            Vec position, normal;
            float s, t;
            unsigned joint;
        };
        struct Joint {
            unsigned slot;
            std::array<Word, 3> scale;
        };
        bool compile();
        Index last = 0;
        std::vector<Word> words;
        std::vector<Corner> corners;
        std::vector<Joint> joints;
        std::vector<Index> indices;
    };

    explicit Geometry(Output output = Output::Projected);
    // Write a DS MMIO address (including the FIFO ports), or stream packed FIFO words.
    void write(Word address, Word value);
    void fifo(std::span<const Word> words);
    // Borrowed until the next write/reset. A swap seals the current frame.
    Frame frame() const;
    // Pose baking reads joint transforms before submitting the next shape.
    const Matrix &modelMatrix() const {
        return model.position;
    }
    const Matrix &directionMatrix() const {
        return model.direction;
    }
    void nextFrame();

private:
    template <class Issue> bool packets(std::span<const Word> words, Issue issue);
    void feed(Word value);
    void execute(unsigned op);
    void matrix(unsigned op);
    void updateLighting();
    Word neutralColor(const Vec &normal) const;
    void normal(Word value);
    void emit();
    void begin(unsigned type);

    Output output;
    Vec localNormal{};
    std::vector<Vertex> vertices;
    std::vector<Index> indices;
    std::vector<Batch> batches;
    Word commands = 0, pending = 0, received = 0, needed = 0;
    std::array<Word, 32> args{};
    bool packed = false, sealed = false, drawing = false;
    unsigned primitive = 0, start = 0, mode = 2;
    struct Transform {
        Matrix position, direction;
    };
    Transform model;
    std::array<Transform, 32> stack;
    unsigned level = 0;
    Matrix projection, textureMatrix, savedProjection, savedTexture, clip{};
    bool dirty = true, neutralLight = false;
    Vec point{0, 0, 0, 1};
    float s = 0, t = 0, baseS = 0, baseT = 0;
    Word color = 0xffffff, attr = 0x1f00c0, activeAttr = 0, texture = 0, palette = 0;
    Word viewport = 0xbfff0000, clearColor = 0, clearDepth = 0x7fff;
    Vec diffuse{}, ambient{}, specular{}, emission{};
    Word specularEmission = 0;
    std::array<Vec, 4> lights{}, lightColors{};
    std::array<float, 128> shininess{};
};

} // namespace g3
