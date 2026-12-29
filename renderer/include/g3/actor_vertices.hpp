#pragma once
#include "geometry.hpp"
#include <algorithm>
#include <bit>
#include <optional>
#include <span>
#include <vector>

namespace g3 {
// Poses keep their local indices and base vertices. The first three words
// hold the XYZ float bits. Word 3 holds the palette mode and a 16-bit
// table index. Fetch RGBA with the same normalized attribute as the
// direct layout to preserve the device's rounding before interpolation.
struct ActorVertexTable {
    using Attribute = std::array<Word, 4>;
    using Point = std::array<Word, 5>;
    static constexpr Word capacity = 1u << 16;
    std::vector<Attribute> attributes;
    // Keep just the indices until upload, without duplicating positions.
    std::vector<std::uint16_t> references;

    Point point(size_t i, const Vertex &v) const {
        auto p = std::bit_cast<std::array<Word, 4>>(v.position);
        return {p[0], p[1], p[2], (v.paletteMode << 16) | references[i], v.rgba};
    }

    size_t tableBytes() const {
        return attributes.size() * sizeof(Attribute);
    }

    size_t sizeBytes() const {
        return tableBytes() + references.size() * sizeof(Point);
    }

    // Each shared record saves 16 bytes per reuse after its first
    // occurrence. A bank of entirely distinct records cannot save space.
    static std::optional<ActorVertexTable> pack(std::span<const Vertex> vertices) {
        if (vertices.size() < 2) {
            return {};
        }
        const size_t limit = std::min<size_t>(capacity, vertices.size() - 1);
        ActorVertexTable out;
        out.references.reserve(vertices.size());
        std::vector<Word> slots(std::bit_ceil(2 * limit));
        const size_t mask = slots.size() - 1;
        for (const auto &v : vertices) {
            // The generic geometry path can set higher polygon mode bits.
            // Use the direct layout to preserve all of those bits.
            if (v.paletteMode >= capacity) {
                return {};
            }
            Attribute key{std::bit_cast<Word>(v.position[3]), std::bit_cast<Word>(v.s), std::bit_cast<Word>(v.t),
                          v.texture};
            Word hash = 0;
            for (auto word : key) {
                hash = (hash ^ word) * 0x9e3779b9u;
            }
            hash = (hash ^ (hash >> 16)) * 0x85ebca77u;
            size_t i = (hash ^ (hash >> 16)) & mask;
            while (slots[i] && out.attributes[slots[i] - 1] != key) {
                i = (i + 1) & mask;
            }
            if (!slots[i]) {
                if (out.attributes.size() == limit) {
                    return {};
                }
                out.attributes.push_back(key);
                slots[i] = out.attributes.size();
            }
            out.references.push_back(std::uint16_t(slots[i] - 1));
        }
        return out;
    }
};
static_assert(sizeof(ActorVertexTable::Point) == 20 && sizeof(ActorVertexTable::Attribute) == 16);
static_assert(sizeof(Vertex) == sizeof(ActorVertexTable::Point) + sizeof(ActorVertexTable::Attribute));
} // namespace g3
