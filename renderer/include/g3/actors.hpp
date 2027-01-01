#pragma once

#include "geometry.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>

namespace g3 {
// Each pose selects a run of local 16-bit indices. Multiple poses may
// use the same run against different regions of the vertex buffer.
struct ActorPose {
    unsigned first, count, baseVertex;
    // Empty borders in local sprite pixels, before instance mirroring.
    // Keep the mesh intact so subpixel UV interpolation stays identical.
    struct Insets {
        std::uint8_t left, right, bottom, top;
    } transparent{};
};

struct Actor {
    unsigned first, count;
    Vec anchor; // screen x, feet y, signed horizontal scale, depth
    float scaleY = 1;
    // Indexed materials shift palettes in 16-byte units. The wave
    // vertex path shifts the texture address in eight-byte units.
    Word paletteShift = 0;
    // Half-open scissor in native screen coordinates, before internal scaling.
    struct Clip {
        std::int16_t left = 0, top = 0, right = 256, bottom = 192;
        bool operator==(const Clip &) const = default;
    } clip{};
    // Fixed12 cosine and sine. Coins rotate about Y with environment
    // mapping. Pre-lit platforms rotate about Z with authored UVs.
    std::array<std::int16_t, 2> turn{};
    bool rotateZ = false;
    // Curved platforms use scaleY for stalk length in native pixels.
    // The anchor is its base and turn is the cap rotation.
    // With Rope and no rotation, a curved span uses turn and scaleY
    // for three fixed12 snow depressions and paletteShift for U.
    // With yaw alone, this bit selects a 192x64 rotating net.
    // Its pivot is the centre of the strip and projection depth is 256.
    bool curved : 1 = false;
    // Host-only flag on the last draw. A translucent mesh can use
    // the normal transform without selecting the water wave shader.
    bool translucent : 1 = false;
    // A swinging rope uses three quadratic spans. Each instance
    // anchors the control point, with local endpoints in the two
    // scales and turn (1/128 px). UV endpoints occupy paletteShift.
    bool swingSpan() const {
        return rotateZ && effect == Effect::Rope;
    }

    // With rotateZ and yaw both set, pitch the side view first, then
    // turn in depth using anchor[2] and scaleY as yaw cosine and sine.
    // Models spinning on Y retain their material coordinates. Spring
    // caps use position.w as the weight of the vertical displacement.
    bool yaw : 1 = false, spring : 1 = false;
    // Apply after yaw and before signed scale for a horizontal pipe.
    bool swapAxes : 1 = false;
    // Host hint for the last water draw. Whole 8-pixel rows from
    // the screen bottom covered edge to edge by this pose's fixed
    // tint across all phases and texture frames. Zero disables reuse.
    std::uint8_t flatWaterRows : 5 = 0;
    // The castle reuses the two signed turn components for a rope's
    // bend in 1/128 pixels or the phases of the two surface waves.
    // Water uses the same wave strip as lava and finishes the list.
    // Its presence selects premultiplied color for this actor pass.
    enum class Effect : std::uint8_t { None, Rope, Lava, Water };
    Effect effect = Effect::None;
    unsigned pose = 0;
    bool operator==(const Actor &) const = default;
};

// Startup only. An implementation must consume every span before returning.
// The simulation and per-frame draw list have no graphics API dependency.
class ActorUpload {
public:
    virtual ~ActorUpload() = default;
    virtual void writeTexture(unsigned offset, std::span<const std::byte> bytes) = 0;
    virtual void writePalette(unsigned offset, std::span<const std::byte> bytes) = 0;
    virtual void loadActors(std::span<const Vertex> vertices, std::span<const Index> indices,
                            std::span<const ActorPose> poses) = 0;
};

// Native screen coverage, independent of the graphics API and internal
// resolution. One 32-bit row covers the 32 workgroups across the LCD.
class ActorCoverage {
    struct Bounds {
        float left = std::numeric_limits<float>::max(), top = left;
        float right = -left, bottom = right;
        float depth = 0;
        // For compact wheels and rolling actors, also bound |x| + |y|.
        // An axis of zero selects the ordinary strip projection.
        float axis = 0, diagonal = 0;
        float lowWeight = 0, highWeight = 0;
        struct Range {
            float lo = std::numeric_limits<float>::max(), hi = -lo;
            void include(float x) {
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
        };
        Range diagonalZ[2]; // x + z and x - z before turning about Y
        void include(const Vec &v) {
            float x = v[0], y = v[1];
            diagonal = std::max(diagonal, std::abs(x) + std::abs(y));
            lowWeight = std::min(lowWeight, v[3]);
            highWeight = std::max(highWeight, v[3]);
            diagonalZ[0].include(x + v[2]);
            diagonalZ[1].include(x - v[2]);
            depth = std::max(depth, std::abs(v[2]));
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    };
    struct Pose {
        ActorPose mesh;
        Bounds bounds;
    };
    std::vector<Pose> poses;

public:
    ActorCoverage() = default;
    ActorCoverage(std::span<const Vertex> vertices, std::span<const Index> indices, std::span<const ActorPose> meshes) {
        if (vertices.empty() || indices.empty() || indices.size() > std::numeric_limits<unsigned>::max()) {
            throw std::invalid_argument("invalid actor meshes");
        }
        for (const auto &v : vertices) {
            if (!std::isfinite(v.position[0]) || !std::isfinite(v.position[1]) || !std::isfinite(v.position[2])) {
                throw std::invalid_argument("invalid actor position");
            }
        }
        // Unpartitioned uploads permit any subrange of a single flat mesh.
        const ActorPose flat{0, unsigned(indices.size()), 0};
        if (meshes.empty()) {
            meshes = std::span(&flat, 1);
        }
        poses.reserve(meshes.size());
        for (auto m : meshes) {
            if (!m.count || m.first > indices.size() || m.count > indices.size() - m.first ||
                m.baseVertex >= vertices.size() || m.baseVertex > unsigned(std::numeric_limits<int>::max())) {
                throw std::invalid_argument("invalid actor pose");
            }
            auto local = vertices.subspan(m.baseVertex);
            Bounds box;
            // Skip indices already included in the contiguous prefix.
            // A quad strip can introduce vertex 3 before vertex 2. Remember
            // that one extra vertex. Larger gaps simply revisit the index.
            unsigned prefix = 0, ahead = 0;
            for (auto i : indices.subspan(m.first, m.count)) {
                if (i < prefix) {
                    continue;
                }
                if (i >= local.size()) {
                    throw std::invalid_argument("invalid actor index");
                }
                if (i == prefix) {
                    prefix = std::max(ahead, prefix + 1);
                } else if (i == prefix + 1) {
                    ahead = i + 1;
                }
                box.include(local[i].position);
            }
            // Y increases upwards in model space. Trim only the coverage
            // used for damage, compositing and offscreen rejection.
            auto inset = m.transparent;
            box.left += inset.left;
            box.right -= inset.right;
            box.top += inset.bottom;
            box.bottom -= inset.top;
            if (box.left > box.right || box.top > box.bottom) {
                throw std::invalid_argument("invalid transparent actor border");
            }
            // Choose a single octagon only for nearly centered, round
            // meshes. Long platforms still benefit from separate strips.
            auto radius = std::max({-box.left, box.right, -box.top, box.bottom});
            auto least = std::min({-box.left, box.right, -box.top, box.bottom});
            if (least >= radius * 0.95f && box.diagonal < radius * 1.5f) {
                box.axis = radius;
            }
            poses.push_back({m, box});
        }
    }

    bool valid(const Actor &a) const {
        if (a.pose >= poses.size()) {
            return false;
        }
        auto m = poses[a.pose].mesh;
        return a.count && a.count <= m.count && a.first >= m.first && a.first - m.first <= m.count - a.count;
    }

    int baseVertex(const Actor &a) const {
        return int(poses[a.pose].mesh.baseVertex);
    }

    // Individual tile IDs in raster order.
    static unsigned listTiles(std::span<const std::uint32_t, 24> rows, std::span<std::uint32_t, 32 * 24> out) {
        unsigned count = 0;
        for (unsigned y = 0; y < rows.size(); ++y) {
            for (auto bits = rows[y]; bits; bits &= bits - 1) {
                out[count++] = y * 32 + std::countr_zero(bits);
            }
        }
        return count;
    }

    // A row has at most 16 disjoint runs. The direct presentation
    // path uses the same 10-bit origin and 5-bit width as changes.comp.
    static constexpr unsigned maxOverlayRuns = 16 * 24;
    static unsigned listRuns(std::span<const std::uint32_t, 24> rows, std::span<std::uint32_t, maxOverlayRuns> out) {
        unsigned count = 0;
        for (unsigned y = 0; y < rows.size(); ++y) {
            for (auto bits = rows[y]; bits;) {
                unsigned x = std::countr_zero(bits);
                // Carry through the run. An overflow ends at column 32.
                auto next = bits + (1u << x);
                unsigned width = std::countr_zero(next) - x;
                out[count++] = (y * 32 + x) | ((width - 1) << 10);
                bits &= next;
            }
        }
        return count;
    }

    // Add to the caller's mask. The returned rectangle covers only this
    // span of validated draws. The transforms can mirror either axis.
    Actor::Clip mask(std::span<std::uint32_t, 24> rows, std::span<const Actor> actors) const {
        return mask(rows, actors, [](const Actor &, bool) {});
    }

    // Keep clipped strips in draw order. An invisible draw has an
    // empty range. Rotated platforms can have several disjoint strips.
    struct Projection {
        std::vector<Actor::Clip> pieces;
        std::vector<unsigned> ends;

        std::span<const Actor::Clip> operator[](unsigned i) const {
            unsigned first = i ? ends[i - 1] : 0;
            return std::span(pieces).subspan(first, ends[i] - first);
        }
        void reset(std::size_t count) {
            pieces.clear();
            ends.clear();
            if (count > pieces.capacity()) {
                pieces.reserve(std::max<std::size_t>(count, 32));
            }
            if (count > ends.capacity()) {
                ends.reserve(std::max<std::size_t>(count, 32));
            }
        }
    };

    using Cached = std::optional<std::span<const Actor::Clip>>;

    template <class Visit>
    Actor::Clip mask(std::span<std::uint32_t, 24> rows, std::span<const Actor> actors, Visit visit) const {
        return project(rows, actors, visit, [](unsigned) { return Cached{}; }, nullptr);
    }

    // Consume any unchanged projections from the previous image.
    // The new image always receives its complete coverage, even when
    // the compositor will only need the edited part of the list.
    template <class Visit, class Reuse>
    Actor::Clip project(std::span<std::uint32_t, 24> rows, std::span<const Actor> actors, Visit visit, Reuse reuse,
                        Projection *result) const {
        if (result) {
            result->reset(actors.size());
        }
        unsigned left = 256, top = 192, right = 0, bottom = 0;
        bool visible;
        auto mark = [&](unsigned l, unsigned t, unsigned r, unsigned b) {
            if (result) {
                result->pieces.push_back({std::int16_t(l), std::int16_t(t), std::int16_t(r), std::int16_t(b)});
            }
            visible = true;
            std::uint32_t bits = (~0u << (l / 8)) & (~0u >> ((256 - r) / 8));
            for (unsigned row = t / 8; row <= (b - 1) / 8; ++row) {
                rows[row] |= bits;
            }
            left = std::min(l, left);
            top = std::min(t, top);
            right = std::max(r, right);
            bottom = std::max(b, bottom);
        };
        auto finish = [&](const Actor &a) {
            if (result) {
                result->ends.push_back(unsigned(result->pieces.size()));
            }
            visit(a, visible);
        };
        auto cover = [&](const Actor &a, float x0, float x1, float y0, float y1) {
            x0 = a.anchor[0] + x0 * a.anchor[2];
            x1 = a.anchor[0] + x1 * a.anchor[2];
            float scale = a.curved || a.spring ? 1.f : a.scaleY;
            y0 = a.anchor[1] - y0 * scale;
            y1 = a.anchor[1] - y1 * scale;
            // Scissors and tile ranges are half-open. A mesh that ends
            // exactly at x=8 cannot hit a sample in the next tile. Even
            // at 16x, its nearest sample center is 1/32 native pixel away.
            // Truncate relative to opposite edges of the 256x192 screen
            // to round down on the left/top and up on the right/bottom.
            auto c = a.clip;
            // Intersect in floating point before rounding. Once the
            // intervals overlap, both ends lie inside the scissor.
            float xMin = std::max(std::min(x0, x1), float(c.left));
            float xMax = std::min(std::max(x0, x1), float(c.right));
            float yMin = std::max(std::min(y0, y1), float(c.top));
            float yMax = std::min(std::max(y0, y1), float(c.bottom));
            if (xMin > xMax || yMin > yMax) {
                return;
            }
            int l = int(xMin), r = 256 + int(xMax - 256);
            int t = int(yMin), b = 192 + int(yMax - 192);
            if (l >= r || t >= b) {
                return;
            }
            mark(l, t, r, b);
        };
        for (unsigned i = 0; i < actors.size(); ++i) {
            const auto &a = actors[i];
            visible = false;
            if (auto cached = reuse(i)) {
                for (auto c : *cached) {
                    mark(c.left, c.top, c.right, c.bottom);
                }
                finish(a);
                continue;
            }
            const auto &box = poses[a.pose].bounds;
            float x0 = box.left, x1 = box.right;
            if (a.swingSpan()) {
                // The curve lies in its control triangle. Subdivide at
                // t=1/2 to keep the rotated strip's tile mask tight.
                auto span = a;
                float ax = a.anchor[2], ay = a.scaleY;
                float bx = a.turn[0] / 128.f, by = a.turn[1] / 128.f;
                float mx = (ax + bx) * .25f, my = (ay + by) * .25f;
                span.anchor[2] = span.scaleY = 1;
                auto half = [&](float x, float y) {
                    // WTuta includes foliage 16 px either side of the
                    // centreline. Ordinary rope strips extend only 4 px.
                    float radius = std::max(-box.top, box.bottom);
                    cover(span, std::min({x, x * .5f, mx}) - radius, std::max({x, x * .5f, mx}) + radius,
                          std::min({y, y * .5f, my}) - radius, std::max({y, y * .5f, my}) + radius);
                };
                half(ax, ay);
                half(bx, by);
                finish(a);
                continue;
            }
            if (a.rotateZ) {
                // A single bounding box for a long diagonal platform
                // would cause hundreds of empty tiles to be shaded.
                // Cover it in short strips using the shader's XY rotation.
                float c = a.turn[0] / 4096.f, s = a.turn[1] / 4096.f;
                if (a.yaw) {
                    // Project the rotated box into XZ exactly as in
                    // actor.vert, including the nose when facing us.
                    float cx = (x0 + x1) * .5f, cy = (box.top + box.bottom) * .5f;
                    float dx = (x1 - x0) * .5f, dy = (box.bottom - box.top) * .5f;
                    float x = (c * cx - s * cy) * a.anchor[2], y = s * cx + c * cy;
                    float rx =
                        (std::abs(c) * dx + std::abs(s) * dy) * std::abs(a.anchor[2]) + std::abs(a.scaleY) * box.depth;
                    float ry = std::abs(s) * dx + std::abs(c) * dy;
                    auto projected = a;
                    projected.anchor[2] = projected.scaleY = 1;
                    cover(projected, x - rx, x + rx, y - ry, y + ry);
                    finish(a);
                    continue;
                }
                if (!a.curved && (s == 0 || c == 0)) {
                    // A quarter turn leaves the edges axis-aligned.
                    cover(a, c * x0 - s * box.top, c * x1 - s * box.bottom, s * x0 + c * box.top,
                          s * x1 + c * box.bottom);
                    finish(a);
                    continue;
                }
                if (!a.curved && box.axis > 0) {
                    // The larger coefficient can use the full axis.
                    // The other gets only what remains of |x| + |y|.
                    float major = std::max(std::abs(c), std::abs(s)), minor = std::min(std::abs(c), std::abs(s));
                    float r = major * box.axis + minor * (box.diagonal - box.axis);
                    cover(a, -r, r, -r, r);
                    finish(a);
                    continue;
                }
                float pivot = a.curved ? a.scaleY * .5f : 0;
                float y = (box.top + box.bottom) * .5f + pivot;
                float dy = (box.bottom - box.top) * .5f;
                int strips = std::clamp(int(std::min(16.f, std::abs(s) * (x1 - x0) / 8.f)), 1, 16);
                float dx = (x1 - x0) / (2 * strips);
                float rx = std::abs(c) * dx + std::abs(s) * dy;
                float ry = std::abs(s) * dx + std::abs(c) * dy;
                for (int i = 0; i < strips; ++i) {
                    float x = x0 + (2 * i + 1) * dx;
                    float u = c * x - s * y, v = s * x + c * y + pivot;
                    cover(a, u - rx, u + rx, v - ry, v + ry);
                }
                if (a.curved) {
                    // The quadratic stem is monotone on both axes for
                    // the full range of cap angles. Bound each half by
                    // its endpoints plus the ribbon's 16-pixel radius.
                    float tip = -s * pivot, mid = tip * .25f;
                    float tipY = pivot * (1 + c);
                    float midY = pivot + (tipY - 2 * pivot - 1) * .25f;
                    cover(a, std::min(0.f, mid) - 16, std::max(0.f, mid) + 16, -17, midY + 16);
                    cover(a, std::min(mid, tip) - 16, std::max(mid, tip) + 16, midY - 16, tipY + 16);
                }
                finish(a);
                continue;
            }
            if (a.effect != Actor::Effect::None) {
                // The wave mesh already includes the highest crest.
                // A rope's control point stays between its pins in X.
                // Snow only deforms inward, inside its flat bounds.
                float dy = a.effect == Actor::Effect::Rope && !a.curved ? a.turn[1] / 128.f : 0.f;
                cover(a, x0, x1, box.top + std::min(0.f, dy), box.bottom + std::max(0.f, dy));
                finish(a);
                continue;
            }
            if (a.turn[0] || a.turn[1]) {
                // Project the common part of |c| and |s| along the
                // matching diagonal, then bound only the residual axis.
                // This avoids assuming the nose and flank coincide.
                float c = a.turn[0] / 4096.f, s = a.turn[1] / 4096.f;
                const auto &diag = box.diagonalZ[(a.turn[0] < 0) != (a.turn[1] < 0)];
                float ax = std::abs(c), az = std::abs(s);
                float common = std::min(ax, az);
                float tail = (az - common) * box.depth;
                float l = common * diag.lo + (ax - common) * box.left - tail;
                float r = common * diag.hi + (ax - common) * box.right + tail;
                x0 = c < 0 ? -r : l;
                x1 = c < 0 ? -l : r;
                if (a.yaw && a.curved) {
                    // The near edge can grow as the far edge shrinks.
                    // Bound both at the nearest depth, including the
                    // two centre vertices. Use the same scale as Vulkan.
                    float factor = 256.f / (256.f - 96.f * az);
                    cover(a, x0 * factor, x1 * factor, box.top * factor, box.bottom * factor);
                    finish(a);
                    continue;
                }
            }
            if (a.swapAxes) {
                cover(a, box.top, box.bottom, x0, x1);
            } else if (a.spring) {
                // actor.vert adds weight * scaleY before projection.
                // Dunes can move in one direction only.
                auto low = box.lowWeight * a.scaleY, high = box.highWeight * a.scaleY;
                cover(a, x0, x1, box.top + std::min(low, high), box.bottom + std::max(low, high));
            } else {
                cover(a, x0, x1, box.top, box.bottom);
            }
            finish(a);
        }
        if (left >= right) {
            return {0, 0, 0, 0};
        }
        return {std::int16_t(left), std::int16_t(top), std::int16_t(right), std::int16_t(bottom)};
    }
};
} // namespace g3
