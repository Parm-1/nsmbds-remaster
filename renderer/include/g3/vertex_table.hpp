#pragma once

#include "geometry.hpp"
#include <bit>
#include <cstring>
#include <stdexcept>

namespace g3 {

// A display list can repeat a vertex at every strip boundary. Keep the
// first occurrence and a local index. Use position only to pick a bucket.
// Equality must include the joint and normal before posing, and the
// material and lighting afterwards. Both records have no padding.
class VertexTable {
public:
    void reset(std::size_t count) {
        slots.assign(std::bit_ceil(2 * count), 0);
    }

    template <class V> Index insert(std::vector<V> &vertices, unsigned base, const V &v) {
        Word hash = std::bit_cast<Word>(v.position[0]) * 0x9e3779b1u ^
                    std::bit_cast<Word>(v.position[1]) * 0x85ebca77u ^ std::bit_cast<Word>(v.position[2]) * 0xc2b2ae3du;
        auto mask = slots.size() - 1;
        auto slot = (hash ^ (hash >> 16)) & mask;
        while (slots[slot] && std::memcmp(&v, &vertices[slots[slot] - 1], sizeof(v))) {
            slot = (slot + 1) & mask;
        }
        if (!slots[slot]) {
            if (vertices.size() - base == Geometry::maxVertices) {
                throw std::length_error("G3 vertex limit");
            }
            vertices.push_back(v);
            slots[slot] = unsigned(vertices.size());
        }
        return Index(slots[slot] - 1 - base);
    }

private:
    std::vector<unsigned> slots;
};

} // namespace g3
