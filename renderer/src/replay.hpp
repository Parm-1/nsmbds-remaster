#pragma once
#include "g3/geometry.hpp"
#include "g3/trace.hpp"

namespace g3 {
// melonDS has already transformed, clipped, culled and ordered these polygons.
// Keep those records packed. Each index selects a polygon and a point within it.
class Replay {
    std::vector<Index> indices;
    std::vector<Batch> batches;

public:
    Frame decode(const trace::Record &r) {
        if (r.polygons.size() > 2048) {
            throw std::length_error("too many DS polygons");
        }
        indices.clear();
        batches.clear();
        for (unsigned id = 0; id < r.polygons.size(); ++id) {
            const auto &p = r.polygons[id];
            if (p.count < 3 || p.count > 10) {
                throw std::invalid_argument("invalid polygon point count");
            }
            auto alpha = (p.attr >> 16) & 31;
            if (!alpha) {
                continue;
            }
            auto format = (p.texture >> 26) & 7;
            bool blend = alpha < 31 || ((format == 1 || format == 6) && ((p.attr >> 4) & 3) != 1);
            bool depth = !blend || (p.attr & 0x800);
            bool equal = p.attr & 0x4000;
            if (batches.empty() || batches.back().blend != blend || batches.back().writeDepth != depth ||
                batches.back().equalDepth != equal) {
                batches.push_back({Word(indices.size()), 0, 0xbfff0000, 3, blend, depth, equal, format});
            } else if (batches.back().format != format) {
                batches.back().format = 8;
            }
            auto base = Index(id << 4);
            for (unsigned i = 2; i < p.count; ++i) {
                indices.push_back(base);
                indices.push_back(base + i - 1);
                indices.push_back(base + i);
            }
            batches.back().count += (p.count - 2) * 3;
        }
        return {{}, indices, batches, r.header.clearColor, r.header.clearDepth, r.polygons};
    }
};
} // namespace g3
