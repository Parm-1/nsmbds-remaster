#pragma once
#include "g3/geometry.hpp"
#include "g3/trace.hpp"

namespace g3 {
// melonDS has already transformed, clipped, culled and ordered these polygons.
// Reconstruct clip W so interpolation of UV and color remains perspective correct.
class Replay {
    std::vector<Vertex> vertices;
    std::vector<Index> indices;
    std::vector<Batch> batches;

public:
    Frame decode(const trace::Record &r) {
        vertices.clear();
        indices.clear();
        batches.clear();
        for (auto &p : r.polygons) {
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
            auto base = Index(vertices.size());
            for (unsigned i = 0; i < p.count; ++i) {
                auto &v = p.point[i];
                float w = std::max(1, v.w) / 4096.f;
                float z = std::clamp(v.z, 0, 0xffffff) / 16777215.f;
                Vec clip{(v.x / 128.f - 1) * w, (1 - v.y / 96.f) * w, (z * 2 - 1) * w, w};
                Word color = (v.rgb & 0xffffff) | (((alpha * 255 + 15) / 31) << 24);
                vertices.push_back(
                    {clip, v.s / 16.f, v.t / 16.f, color, p.texture, (p.palette & 8191) | ((p.attr & 48) << 12)});
                if (i >= 2) {
                    indices.push_back(base);
                    indices.push_back(base + i - 1);
                    indices.push_back(base + i);
                    batches.back().count += 3;
                }
            }
        }
        return {vertices, indices, batches, r.header.clearColor, r.header.clearDepth};
    }
};
} // namespace g3
