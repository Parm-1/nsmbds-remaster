#include "g3/geometry.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace g3 {
namespace {

constexpr Matrix identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// Each DS matrix is sent as consecutive rows. Use row vectors and premultiply.
Vec transform(const Vec &v, const Matrix &m) {
    Vec out;
    for (unsigned i = 0; i < 4; ++i) {
        out[i] = v[0] * m[0][i] + v[1] * m[1][i] + v[2] * m[2][i] + v[3] * m[3][i];
    }
    return out;
}

Matrix multiply(const Matrix &a, const Matrix &b) {
    return {transform(a[0], b), transform(a[1], b), transform(a[2], b), transform(a[3], b)};
}

float fixed(Word w) {
    return std::bit_cast<std::int32_t>(w) / 4096.f;
}
int sign10(Word w) {
    return int((w & 1023) ^ 512) - 512;
}
Vec vector10(Word w, float unit) {
    return {sign10(w) * unit, sign10(w >> 10) * unit, sign10(w >> 20) * unit, 0};
}

Word expand(Word w) {
    w &= 31;
    return (w << 3) | (w >> 2);
}
Word rgb(Word w) {
    return expand(w) | (expand(w >> 5) << 8) | (expand(w >> 10) << 16);
}
Vec channels(Word w) {
    return {(w & 31) / 31.f, ((w >> 5) & 31) / 31.f, ((w >> 10) & 31) / 31.f, 0};
}

constexpr unsigned parameterCount(unsigned op) {
    switch (op) {
        case 0:
        case 0x11:
        case 0x15:
        case 0x41:
            return 0;
        case 0x16:
        case 0x18:
            return 16;
        case 0x17:
        case 0x19:
            return 12;
        case 0x1a:
            return 9;
        case 0x1b:
        case 0x1c:
            return 3;
        case 0x23:
            return 2;
        case 0x34:
            return 32;
        case 0x10:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x20:
        case 0x21:
        case 0x22:
        case 0x24:
        case 0x25:
        case 0x26:
        case 0x27:
        case 0x28:
        case 0x29:
        case 0x2a:
        case 0x2b:
        case 0x30:
        case 0x31:
        case 0x32:
        case 0x33:
        case 0x40:
        case 0x50:
        case 0x60:
            return 1;
        default:
            return 255;
    }
}

unsigned parameters(unsigned op) {
    static constexpr auto counts = [] {
        std::array<unsigned char, 256> table{};
        for (unsigned i = 0; i < table.size(); ++i) {
            table[i] = parameterCount(i);
        }
        return table;
    }();
    if (counts[op] == 255) {
        throw std::invalid_argument("unsupported G3 command");
    }
    return counts[op];
}

} // namespace

Geometry::Geometry(Output output)
    : output(output), model{identity, identity}, projection(identity), textureMatrix(identity),
      savedProjection(identity), savedTexture(identity) {
    stack.fill(model);
    vertices.reserve(6144);
    indices.reserve(12288);
    batches.reserve(128);
}

Frame Geometry::frame() const {
    if (needed || commands) {
        throw std::logic_error("incomplete G3 command");
    }
    return {vertices, indices, batches, clearColor, clearDepth};
}

void Geometry::nextFrame() {
    frame();
    vertices.clear();
    indices.clear();
    batches.clear();
    sealed = drawing = false;
}

void Geometry::write(Word address, Word value) {
    if (sealed) {
        throw std::logic_error("call nextFrame after SWAP_BUFFERS");
    }
    if (address == 0x04000350) {
        clearColor = value;
        return;
    }
    if (address == 0x04000354) {
        clearDepth = value & 0x7fff;
        return;
    }
    if (address < 0x04000400 || address > 0x04000580 || (address & 3)) {
        throw std::invalid_argument("unsupported G3 register");
    }
    if (address < 0x04000440) {
        feed(value);
        return;
    }
    unsigned op = (address - 0x04000400) / 4;
    if (needed && (packed || pending != op)) {
        throw std::logic_error("interleaved G3 commands");
    }
    if (!needed) {
        pending = op;
        needed = parameters(op);
        received = 0;
        packed = false;
    }
    args[received++] = value; // Direct writes include a dummy argument for zero-parameter commands.
    if (received >= needed) {
        needed = 0;
        execute(op);
    }
}

void Geometry::fifo(std::span<const Word> words) {
    // Process complete packets directly, falling back to the incremental port
    // decoder only for a parameter list split across two DMA transfers.
    while (!words.empty()) {
        if (needed) {
            feed(words.front());
            words = words.subspan(1);
            continue;
        }
        if (sealed) {
            throw std::logic_error("FIFO data after SWAP_BUFFERS");
        }
        Word ops = words.front();
        words = words.subspan(1);
        while (ops) {
            if (sealed) {
                throw std::logic_error("commands after SWAP_BUFFERS");
            }
            unsigned op = ops & 255;
            ops >>= 8;
            unsigned count = parameters(op);
            if (count > words.size()) {
                pending = op;
                needed = count;
                commands = ops;
                received = 0;
                packed = true;
                break;
            }
            if (count == 1) {
                args[0] = words.front();
            } else if (count) {
                std::copy_n(words.data(), count, args.data());
            }
            execute(op);
            words = words.subspan(count);
        }
    }
}

void Geometry::feed(Word value) {
    if (sealed) {
        throw std::logic_error("FIFO data after SWAP_BUFFERS");
    }
    if (needed) {
        if (!packed) {
            throw std::logic_error("interleaved G3 commands");
        }
        args[received++] = value;
        if (received < needed) {
            return;
        }
        needed = 0;
        execute(pending);
    } else {
        commands = value;
    }
    while (commands) {
        if (sealed) {
            throw std::logic_error("commands after SWAP_BUFFERS");
        }
        pending = commands & 255;
        commands >>= 8;
        needed = parameters(pending);
        if (needed) {
            received = 0;
            packed = true;
            return;
        }
        execute(pending);
    }
}

void Geometry::matrix(unsigned op) {
    Word a = args[0];
    if (op == 0x10) {
        mode = a & 3;
        return;
    }
    Matrix &target = mode == 0 ? projection : mode == 3 ? textureMatrix : model.position;
    dirty |= mode != 3;
    if (op <= 0x14) {
        bool save = op == 0x11 || op == 0x13;
        if (mode == 0 || mode == 3) {
            Matrix &saved = mode == 0 ? savedProjection : savedTexture;
            if (save) {
                saved = target;
            } else {
                target = saved;
            }
        } else {
            unsigned index = a & 31;
            if (op == 0x11) {
                index = level;
                level = (level + 1) & 31;
            }
            if (op == 0x12) {
                index = level = (level - a) & 31;
            }
            if (save) {
                stack[index] = model;
            } else {
                model = stack[index];
            }
        }
        return;
    }
    if (op == 0x1b) {
        for (unsigned i = 0; i < 3; ++i) {
            float scale = fixed(args[i]);
            for (float &component : target[i]) {
                component *= scale;
            }
        }
        return;
    }
    if (op == 0x1c) {
        target[3] = transform({fixed(a), fixed(args[1]), fixed(args[2]), 1}, target);
        return;
    }
    Matrix m = identity;
    if (op != 0x15) {
        unsigned cols = op == 0x16 || op == 0x18 ? 4 : 3;
        unsigned rows = op == 0x1a ? 3 : 4;
        for (unsigned i = 0; i < rows; ++i) {
            for (unsigned j = 0; j < cols; ++j) {
                m[i][j] = fixed(args[i * cols + j]);
            }
        }
    }
    target = op >= 0x18 ? multiply(m, target) : m;
    if (mode == 2) {
        model.direction = op >= 0x18 ? multiply(m, model.direction) : m;
    }
}

// Course models normally use one white light and a grayscale diffuse
// and ambient material. Check the registers on writes, including changes
// between vertices of a primitive. The light mask latches at BEGIN.
void Geometry::updateLighting() {
    neutralLight = !specularEmission && lightColors[0] == Vec{1, 1, 1, 0} && diffuse[0] == diffuse[1] &&
                   diffuse[0] == diffuse[2] && ambient[0] == ambient[1] && ambient[0] == ambient[2];
}

void Geometry::normal(Word w) {
    Vec n = vector10(w, 1.f / 512);
    if (output == Output::ModelNormals) {
        localNormal = n;
        return;
    }
    if (texture >> 30 == 2) {
        Vec uv = transform(n, textureMatrix);
        s = baseS + uv[0] / 16;
        t = baseT + uv[1] / 16;
    }
    n = transform(n, model.direction);
    auto lightDot = [&](const Vec &l) { return n[0] * l[0] + n[1] * l[1] + n[2] * l[2]; };
    auto channel = [](float v) { return Word(std::min(1.f, v) * 255 + .5f); };
    if (neutralLight && (activeAttr & 15) == 1) {
        float brightness = ambient[0] + diffuse[0] * std::max(0.f, -lightDot(lights[0]));
        color = channel(brightness) * 0x010101u;
        return;
    }
    // Decode material channels once per register write. Visit active
    // lights in register order to preserve rounding across additions.
    Vec result = emission;
    for (Word mask = activeAttr & 15; mask; mask &= mask - 1) {
        unsigned i = std::countr_zero(mask);
        float dot = lightDot(lights[i]);
        float strength = std::max(0.f, -dot);
        float shine = 0;
        if (specularEmission & 0x7fff) {
            float halfDot = std::max(0.f, (n[2] - dot) * .5f);
            shine = std::clamp(2 * halfDot * halfDot - 1, 0.f, 1.f);
            if (specularEmission & 0x8000) {
                shine = shininess[unsigned(shine * 127)];
            }
        }
        for (int j = 0; j < 3; ++j) {
            result[j] += lightColors[i][j] * (ambient[j] + diffuse[j] * strength + specular[j] * shine);
        }
    }
    color = 0;
    for (int j = 0; j < 3; ++j) {
        color |= channel(result[j]) << (8 * j);
    }
}

void Geometry::execute(unsigned op) {
    Word w = args[0];
    float x = std::int16_t(w), y = std::int16_t(w >> 16);
    switch (op) {
        case 0:
            return;
        case 0x20:
            color = rgb(w);
            return;
        case 0x21:
            normal(w);
            return;
        case 0x22:
            baseS = s = x / 16;
            baseT = t = y / 16;
            if (texture >> 30 == 1) {
                Vec uv = transform({s, t, 1.f / 16, 1.f / 16}, textureMatrix);
                s = uv[0];
                t = uv[1];
            }
            return;
        case 0x23:
            point = {x / 4096, y / 4096, std::int16_t(args[1]) / 4096.f, 1};
            break;
        case 0x24:
            point = vector10(w, 1.f / 64);
            point[3] = 1;
            break;
        case 0x25:
            point[0] = x / 4096;
            point[1] = y / 4096;
            break;
        case 0x26:
            point[0] = x / 4096;
            point[2] = y / 4096;
            break;
        case 0x27:
            point[1] = x / 4096;
            point[2] = y / 4096;
            break;
        case 0x28: {
            auto diff = vector10(w, 1.f / 4096);
            for (int i = 0; i < 3; ++i) {
                point[i] += diff[i];
            }
            break;
        }
        case 0x29:
            attr = w;
            return;
        case 0x2a:
            if (drawing && ((texture ^ w) & (7u << 26))) {
                batches.back().format = 8;
            }
            texture = w;
            return;
        case 0x2b:
            palette = w & 0x1fff;
            return;
        case 0x30:
            diffuse = channels(w);
            ambient = channels(w >> 16);
            updateLighting();
            if (w & 0x8000) {
                color = rgb(w);
            }
            return;
        case 0x31:
            specularEmission = w;
            specular = channels(w);
            emission = channels(w >> 16);
            updateLighting();
            return;
        case 0x32:
            lights[w >> 30] = transform(vector10(w, 1.f / 512), model.direction);
            return;
        case 0x33:
            lightColors[w >> 30] = channels(w);
            updateLighting();
            return;
        case 0x34:
            for (unsigned i = 0; i < 128; ++i) {
                shininess[i] = ((args[i / 4] >> (8 * (i % 4))) & 255) / 256.f;
            }
            return;
        case 0x40:
            begin(w & 3);
            return;
        case 0x41:
            drawing = false;
            return;
        case 0x50:
            sealed = true;
            drawing = false;
            return;
        case 0x60:
            if ((w & 255) > ((w >> 16) & 255) || ((w >> 8) & 255) > (w >> 24) || (w >> 24) >= 192) {
                throw std::invalid_argument("invalid G3 viewport");
            }
            viewport = w;
            return;
        default:
            matrix(op);
            return;
    }
    if (drawing) {
        emit();
    }
}

void Geometry::begin(unsigned type) {
    activeAttr = attr;
    unsigned faces = (attr >> 6) & 3;
    unsigned alpha = (attr >> 16) & 31;
    drawing = faces && alpha;
    if (!drawing) {
        return;
    }
    primitive = type;
    start = vertices.size();
    unsigned format = (texture >> 26) & 7;
    bool blend = alpha < 31 || (((attr >> 4) & 3) != 1 && (format == 1 || format == 6));
    bool depth = !blend || (attr & (1 << 11));
    bool equal = attr & (1 << 14);
    if (!batches.empty()) {
        auto &last = batches.back();
        if (last.viewport == viewport && last.faces == faces && last.blend == blend && last.writeDepth == depth &&
            last.equalDepth == equal) {
            if (last.format != format) {
                last.format = 8;
            }
            return;
        }
        if (!last.count) {
            batches.pop_back();
        }
    }
    batches.push_back({Word(indices.size()), 0, viewport, faces, blend, depth, equal, format});
}

void Geometry::emit() {
    if (vertices.size() == maxVertices) {
        throw std::length_error("G3 vertex limit");
    }
    if (dirty) {
        clip = multiply(model.position, projection);
        dirty = false;
    }
    if (texture >> 30 == 3) {
        auto uv = transform({point[0], point[1], point[2], 0}, textureMatrix);
        s = baseS + uv[0] / 16;
        t = baseT + uv[1] / 16;
    }
    unsigned i = vertices.size(), n = i - start + 1;
    Word rgba = color | (expand(activeAttr >> 16) << 24);
    Vertex vertex{transform(point, clip), s, t, rgba, texture, palette | ((activeAttr & 0x30) << 12)};
    if (output == Output::ModelNormals) {
        vertex.s = localNormal[0];
        vertex.t = localNormal[1];
        vertex.position[3] = localNormal[2];
    }
    vertices.push_back(vertex);
    auto triangle = [&](unsigned a, unsigned b, unsigned c) {
        indices.push_back(Index(a));
        indices.push_back(Index(b));
        indices.push_back(Index(c));
        batches.back().count += 3;
    };
    switch (primitive) {
        case 0:
            if (n % 3 == 0) {
                triangle(i - 2, i - 1, i);
            }
            break;
        case 1:
            if (n % 4 == 0) {
                triangle(i - 3, i - 2, i - 1);
                triangle(i - 3, i - 1, i);
            }
            break;
        case 2:
            if (n >= 3) {
                if (n & 1) {
                    triangle(i - 2, i - 1, i);
                } else {
                    triangle(i - 1, i - 2, i);
                }
            }
            break;
        case 3:
            if (n >= 4 && !(n & 1)) {
                triangle(i - 3, i - 2, i);
                triangle(i - 3, i, i - 1);
            }
            break;
    }
}

} // namespace g3
