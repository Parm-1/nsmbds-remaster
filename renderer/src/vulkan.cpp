#include "g3/vulkan.hpp"
#include "g3/wipe.hpp"
#include "g3/actor_history.hpp"
#include "g3/actor_vertices.hpp"
#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <bit>
#include <bitset>
#include <cstring>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <type_traits>

#include "compositor.h"
#include "terrainShader.h"
#include "terrainAtlas.h"
#include "windowTerrain.h"
#include "windowActors.h"
#include "windowScreens.h"
#include "actorTerrain.h"
#include "actorVertex.h"
#include "sharedActorVertex.h"
#include "compactActorVertex.h"
#include "clearVertex.h"
#include "spanVertex.h"
#include "rectVertex.h"
#include "clearFragment.h"
#include "g3/terrain.hpp"
#include "atlas_damage.hpp"
#include "coverage.hpp"
#include "swapchain.hpp"
#include "vertex.h"
#include "polygonVertex.h"
#include "g3/trace.hpp"
#include "fragment.h"

namespace g3 {
namespace {
using Usage = vk::BufferUsageFlagBits;
using Memory = vk::MemoryPropertyFlagBits;
using Stage = vk::PipelineStageFlagBits;
using Access = vk::AccessFlagBits;
using Layout = vk::ImageLayout;
using Format = vk::Format;
using Shader = vk::ShaderStageFlagBits;

constexpr unsigned textureSize = 512 * 1024, paletteSize = 96 * 1024;
constexpr unsigned textureRegion = textureSize + paletteSize, pageSize = tilePageSize;
constexpr unsigned terrainRow = sizeof(Terrain::cells[0]);
constexpr unsigned terrainPages = sizeof(Terrain) / pageSize;
static_assert(textureRegion % pageSize == 0 && offsetof(Terrain, cells) % pageSize == 0);
static_assert(pageSize % terrainRow == 0 && terrainRow % 64 == 0);
// The std430 uvec4 sprite mask starts at a 16-byte boundary after the
// scalar screen selector. The on-disk Display layout is unchanged.
constexpr unsigned coverageOffset = (sizeof(Display) + 15u) & ~15u;
static_assert(sizeof(Terrain) <= coverageOffset);
static_assert(sizeof(Coverage) == (256 + 192) * 16 && sizeof(SpriteDamage) == 16);
constexpr unsigned vramSize =
    (textureRegion + coverageOffset + 2 * sizeof(Coverage) + pageSize - 1) / pageSize * pageSize;
constexpr unsigned vertexBytes = Geometry::maxVertices * sizeof(Vertex);
constexpr unsigned indexBytes = Geometry::maxVertices * 3 * sizeof(Index);
constexpr unsigned slots = 3;
constexpr auto colorFormat = Format::eR8G8B8A8Unorm;
constexpr auto depthFormat = Format::eD32Sfloat;
static_assert(sizeof(Vertex) == 36 && std::endian::native == std::endian::little);

// One bit per native 8x8 compute workgroup. Transform a conservative
// mesh envelope once per actor, independently of the render resolution.
struct TerrainView {
    Camera camera;
    TerrainDamage coverage{};
};
static_assert(sizeof(TerrainView) == 112);
static_assert(offsetof(TerrainView, coverage) == 16);
static_assert(offsetof(TerrainDamage, tiles) == 0 && sizeof(TerrainDamage) == 24 * sizeof(std::uint32_t));

// Upload only changed uniform blocks. The mapped memory can be
// write-combined, so compare against the CPU copy for this slot.
// A geometry submission can overwrite the entire uniform range.
template <class T> unsigned uploadBlocks(std::byte *dst, T &saved, const T &next, bool valid) {
    constexpr size_t bytes = std::min(sizeof(T), sizeof(std::uint64_t));
    static_assert(sizeof(T) % bytes == 0);
    if (!valid) {
        std::memcpy(dst, &next, sizeof(T));
        saved = next;
        return sizeof(T);
    }
    auto old = std::as_writable_bytes(std::span(&saved, 1));
    auto src = std::as_bytes(std::span(&next, 1));
    unsigned written = 0;
    for (size_t i = 0; i < sizeof(T); i += bytes) {
        // Keep one load for the comparison and both stores. The compiler
        // cannot otherwise assume that writing dst leaves src intact.
        std::array<std::byte, bytes> block;
        std::memcpy(block.data(), src.data() + i, bytes);
        if (std::memcmp(old.data() + i, block.data(), bytes) != 0) {
            std::memcpy(dst + i, block.data(), bytes);
            std::memcpy(old.data() + i, block.data(), bytes);
            written += bytes;
        }
    }
    return written;
}

// Count the area of the strips emitted by clear.vert for benchmarking.
// Empty strips contribute zero. Interior gaps count as cleared pixels.
unsigned clearedTiles(const TerrainDamage &coverage, unsigned spansPerRow) {
    unsigned tiles = 0;
    if (spansPerRow == 1) {
        for (auto row : coverage.tiles) {
            if (row) {
                tiles += std::bit_width(row) - std::countr_zero(row);
            }
        }
        return tiles;
    }
    static constexpr auto widths = [] {
        std::array<std::uint8_t, 256> result{};
        for (unsigned i = 1; i < result.size(); ++i) {
            result[i] = std::bit_width(i) - std::countr_zero(i);
        }
        return result;
    }();
    for (auto row : coverage.tiles) {
        if (row) {
            tiles += widths[row & 255] + widths[(row >> 8) & 255] + widths[(row >> 16) & 255] + widths[row >> 24];
        }
    }
    return tiles;
}

// Distinguish tiles needing a redraw from tiles with no foreground.
// Only the former changes when the renderer adds damage from actors.
struct TerrainPass {
    const Camera &camera;
    const TerrainDamage &scenery;
    const TerrainDamage &emptyForeground;
    const TerrainScroll &scroll;
};

// Each draw addresses a contiguous range of attributes via firstInstance.
// Individual draws interleave one command and one set of attributes.
// Instanced batches split the same upload allocation into two streams.
using ActorDraw = vk::DrawIndexedIndirectCommand;
struct ActorInstance {
    Vec anchor;
    float scaleY;
    Word paletteShift;
    std::array<std::int16_t, 2> turn;
};
static_assert(sizeof(ActorDraw) == 20 && sizeof(ActorInstance) == 28);
struct ActorCommand {
    ActorDraw draw;
    ActorInstance instance;
};
static_assert(sizeof(ActorCommand) == sizeof(ActorDraw) + sizeof(ActorInstance));
ActorInstance attributes(const Actor &a) {
    Word appearance = a.paletteShift | (Word(a.swapAxes) << 25) | (Word(a.effect) << 26) | (Word(a.spring) << 28) |
                      (Word(a.yaw) << 29) | (Word(a.curved) << 30) | (Word(a.rotateZ) << 31);
    return {a.anchor, a.scaleY, appearance, a.turn};
}
// Uploads rotate independently of the color image. Compare against
// cached host bytes only, never read back write-combined device memory.
// Both streams start at index zero on every write. A shorter pass leaves
// the old tail intact. Large crowds still use the full upload allocation.
struct ActorUploads {
    static constexpr unsigned capacity = 32;
    std::array<ActorDraw, capacity> draws;
    std::array<ActorInstance, capacity> instances;
    unsigned validDraws = 0, validInstances = 0, count = 0;

    void invalidate() {
        validDraws = validInstances = count = 0;
    }

    unsigned writeDraw(std::byte *dst, unsigned i, const ActorDraw &draw) {
        if (i < capacity) {
            // Poses with identical topology often differ only in their
            // base vertex. Keep the index range and both instance fields.
            constexpr auto base = offsetof(ActorDraw, vertexOffset);
            static_assert(base == 12 && offsetof(ActorDraw, firstInstance) == 16);
            auto &old = draws[i];
            if (i < validDraws && std::memcmp(&old, &draw, base) == 0 &&
                old.firstInstance == draw.firstInstance) {
                if (old.vertexOffset == draw.vertexOffset) {
                    return 0;
                }
                old.vertexOffset = draw.vertexOffset;
                std::memcpy(dst + base, &draw.vertexOffset, sizeof(draw.vertexOffset));
                return sizeof(draw.vertexOffset);
            }
            draws[i] = draw;
            validDraws = std::max(validDraws, i + 1);
        }
        std::memcpy(dst, &draw, sizeof(draw));
        return sizeof(draw);
    }

    unsigned writeInstance(std::byte *dst, unsigned i, const ActorInstance &instance) {
        if (i < capacity) {
            // XY, scale/depth and animation change independently. Check
            // the entire tail once for the common translation-only case.
            // Compare packed bits, including the sign of a zero scale.
            constexpr unsigned pair = 2 * sizeof(Word);
            constexpr unsigned animation = offsetof(ActorInstance, paletteShift);
            static_assert(offsetof(ActorInstance, anchor) == 0 && animation + pair == sizeof(instance));
            auto *old = reinterpret_cast<std::byte *>(&instances[i]);
            auto *src = reinterpret_cast<const std::byte *>(&instance);
            if (i < validInstances) {
                auto update = [&](unsigned at, unsigned size) {
                    if (std::memcmp(old + at, src + at, size) == 0) {
                        return 0u;
                    }
                    std::memcpy(old + at, src + at, size);
                    std::memcpy(dst + at, src + at, size);
                    return size;
                };
                unsigned bytes = update(0, pair);
                if (std::memcmp(old + pair, src + pair, sizeof(instance) - pair) != 0) {
                    bytes += update(pair, animation - pair);
                    bytes += update(animation, pair);
                }
                return bytes;
            }
            instances[i] = instance;
            validInstances = std::max(validInstances, i + 1);
        }
        std::memcpy(dst, &instance, sizeof(instance));
        return sizeof(instance);
    }
};
struct ActorRun {
    ActorDraw draw;
    Actor::Clip clip;
};
// The window work list belongs to the acquired image. Keep it separate
// from the slot's actor mask and compact list of scenery updates.
using TileList = TerrainDamage::BandIds;
static_assert(sizeof(TileList) == 48 * 16); // std140 uvec4 tileIds[48]
static_assert(sizeof(TerrainDamage::TileHeader) == 8);
static_assert(TerrainDamage::runOffset == 576 && TerrainDamage::runOffset + TerrainDamage::maxRuns == sizeof(TileList));
constexpr unsigned windowBytes = sizeof(TerrainView) + sizeof(WindowWork);
static_assert(windowBytes == 320);
// Tile dispatch metadata and two map origins share a uvec4.
constexpr unsigned topOffset = windowBytes + sizeof(TerrainDamage::TileHeader);
constexpr unsigned listOffset = windowBytes + 16;
constexpr unsigned emptyOffset = listOffset + sizeof(TileList);
constexpr unsigned scrollOffset = emptyOffset + sizeof(TerrainDamage);
constexpr unsigned nearOffset = scrollOffset + sizeof(TerrainScroll::rows);
constexpr unsigned cameraBytes = nearOffset + sizeof(TerrainScroll::emptyNear);
static_assert(topOffset == 328 && emptyOffset == 1104 && scrollOffset == 1200);
static_assert(nearOffset == 1296 && cameraBytes == 1392);
constexpr unsigned actorOffset = vramSize + cameraBytes;
constexpr unsigned maxActors = (vertexBytes + indexBytes - cameraBytes) / sizeof(ActorCommand);
constexpr unsigned instanceOffset = actorOffset + maxActors * sizeof(ActorDraw);

// Append the dispatch dimensions after both upload ranges. Layered
// presentation also needs an indirect draw and its per-instance tile IDs.
constexpr unsigned countOffset = (vramSize + vertexBytes + indexBytes + 3) & ~3u;
static_assert(instanceOffset + maxActors * sizeof(ActorInstance) <= countOffset);
constexpr unsigned dispatchOffset = countOffset + sizeof(uint32_t);
static_assert(sizeof(vk::DispatchIndirectCommand) == 12 && offsetof(vk::DispatchIndirectCommand, y) == 4);
constexpr unsigned tileOffset = dispatchOffset + sizeof(vk::DispatchIndirectCommand);

constexpr unsigned uploadBytes(bool layered) {
    return tileOffset + (layered ? sizeof(TileDraw) : 0);
}

struct Buffer {
    vk::UniqueDeviceMemory memory;
    vk::UniqueBuffer buffer;
    std::byte *mapped = nullptr;
};
struct Target {
    vk::UniqueDeviceMemory memory;
    vk::UniqueImage image;
    vk::UniqueImageView view;
};
// Every tile the compositor can sample must be cleared in full.
vk::Rect2D renderArea(Actor::Clip region, unsigned scale, int step, int margin = 0) {
    int mask = step - 1;
    int x = std::max(0, region.left - margin) & ~mask;
    int y = std::max(0, region.top - margin) & ~mask;
    int right = std::min(256, region.right + margin + mask) & ~mask;
    int bottom = std::min(192, region.bottom + margin + mask) & ~mask;
    return {{int(x * scale), int(y * scale)}, {unsigned(right - x) * scale, unsigned(bottom - y) * scale}};
}

unsigned pixelsIn(vk::Rect2D r) {
    return r.extent.width * r.extent.height;
}

// Budget extra clears against the tiles actually sampled, independent of
// the draw count. Only project movement when recording a new render pass.
struct ActorClear {
    vk::Rect2D required{}, fixed{};
    unsigned target = 0, limit = 0;
    Actor::Clip region, previous, older;
    unsigned scale;

    int step() const {
        return scale >= 4 ? 8 : scale >= 2 ? 16 : 32;
    }

    // The GPU reads current row spans at draw time. Keep the same render
    // area across camera and pose changes so they never force a recording.
    // Partial repaints must also use their exact area. Enlarging it
    // could erase an actor that was left out of the draw list.
    explicit ActorClear(vk::Rect2D exact)
        : required(exact), fixed(required), target(pixelsIn(required)), limit(target), scale(1) {}

    ActorClear(Actor::Clip box, Actor::Clip last, Actor::Clip prior, unsigned factor, bool adaptive)
        : region(box), previous(last), older(prior), scale(factor) {
        if (box.left == box.right) {
            return;
        }
        if (!adaptive) {
            required = renderArea(box, scale, step());
            int margin = scale == 1 ? 16 : 8;
            fixed = box.right - box.left <= 64 ? renderArea(box, scale, step(), margin) : required;
            target = pixelsIn(fixed);
            limit = target + target / 2;
            return;
        }
        required = renderArea(box, scale, 8);
        // At 1x, 2-3x and 4x+ allow respectively 3, 2 or 1 extra
        // 64x64 native squares. Apply the same cap on misses and hits.
        unsigned budget = (scale >= 4 ? 1u : scale >= 2 ? 2u : 3u) * 64 * 64 * scale * scale;
        target = pixelsIn(required) + budget / 2;
        limit = pixelsIn(required) + budget;
    }

    vk::Rect2D fresh() const {
        if (!limit || fixed.extent.width) {
            return fixed;
        }
        bool compact = region.right - region.left <= 64;
        auto extra = [&](int delta, int prior, bool vertical) {
            // At 1x a small retreat can reverse before this slot is
            // reused. Keep the stationary margin for up to half a tile.
            if (delta <= 0) {
                return scale < 4 && delta >= (scale == 1 ? -4 : 0) ? 2 : 0;
            }
            // A jump beyond a whole cell often means a new actor joined.
            if (delta > 16) {
                return 0;
            }
            if (scale == 1 && vertical && delta == 1) {
                return 16;
            }
            if (compact || scale == 1) {
                return compact ? std::min(delta * step(), 32) : step();
            }
            // A wide strip costs more to extend vertically than horizontally.
            // At higher scales wait for two outward steps on this edge
            // before reserving space for sustained motion.
            if (prior <= 0 || prior > 16) {
                return scale < 4 ? 4 : 0;
            }
            int lead = step();
            return std::min(delta * (vertical ? lead / 2 : lead), 32);
        };
        int left = extra(previous.left - region.left, older.left - previous.left, false);
        int top = extra(previous.top - region.top, older.top - previous.top, true);
        int right = extra(region.right - previous.right, previous.right - older.right, false);
        int bottom = extra(region.bottom - previous.bottom, previous.bottom - older.bottom, true);
        auto padded = [&](int divisor) {
            auto box = region;
            box.left -= left / divisor;
            box.top -= top / divisor;
            box.right += right / divisor;
            box.bottom += bottom / divisor;
            return renderArea(box, scale, 8);
        };
        auto area = padded(1);
        if (scale > 1 && !compact && pixelsIn(area) > limit) {
            // Keep some movement room even when the full prediction
            // would exceed the same extra-pixel budget used on hits.
            area = padded(2);
        }
        return pixelsIn(area) <= limit ? area : required;
    }
};

bool covers(vk::Rect2D old, vk::Rect2D next) {
    auto ends = [](int offset, unsigned length) { return unsigned(offset) + length; };
    return old.offset.x <= next.offset.x && old.offset.y <= next.offset.y &&
           ends(old.offset.x, old.extent.width) >= ends(next.offset.x, next.extent.width) &&
           ends(old.offset.y, old.extent.height) >= ends(next.offset.y, next.extent.height);
}

// A frame slot often alternates between a draw, an unchanged actor layer
// and a terrain-only update. Keep a small set of its primary recordings.
// Camera, pose, transforms and dispatch dimensions come from the current
// upload. The render area and scissors are baked into the command buffer.
struct TerrainCommands {
    struct Key {
        unsigned draws;
        bool keep, shade, wipe, capture, clipped, partial, blend;
        // Compare one word per candidate. All seven state bits are
        // independent and the validated draw count fits above them.
        // Render area and per-draw scissors are checked separately.
        constexpr unsigned tag() const {
            static_assert(maxActors <= (~0u >> 7));
            return (draws << 7) | (unsigned(keep) << 6) | (unsigned(shade) << 5) | (unsigned(wipe) << 4) |
                   (unsigned(capture) << 3) | (unsigned(clipped) << 2) | (unsigned(partial) << 1) | unsigned(blend);
        }
    };
    struct Entry {
        vk::UniqueCommandBuffer cmd;
        unsigned tag = 0, pixels = 0;
        vk::Rect2D area;
        std::vector<Actor::Clip> clips;
    };
    std::array<Entry, 8> entries;
    std::array<unsigned, 8> recent{0, 1, 2, 3, 4, 5, 6, 7};
    unsigned used = 0;
    // After a full search the front entry has the smallest compatible
    // area covering this rectangle. A promotion on an early hit cancels it.
    vk::Rect2D tightFor{};
    bool tight = false;

    // A submission without an actor draw has no render area or scissors.
    // Only the dispatch and its pipeline can vary. Keep these recordings
    // out of the area search and allocate each one on first use.
    std::array<vk::UniqueCommandBuffer, 5> dispatches;
    unsigned validDispatches = 0;

    void invalidate() {
        used = 0;
        validDispatches = 0;
    }

    static vk::CommandBuffer acquire(vk::UniqueCommandBuffer &buffer, vk::Device device, vk::CommandPool pool) {
        if (!buffer) {
            auto buffers = device.allocateCommandBuffersUnique({pool, vk::CommandBufferLevel::ePrimary, 1});
            buffer = std::move(buffers.front());
        }
        return *buffer;
    }

    // Called after both slot fences retire. A miss records into an unused
    // buffer or replaces the least recently submitted one.
    template <class T>
    bool select(vk::Device device, vk::CommandPool pool, Key key, std::span<const T> actors, const ActorClear &clear,
                vk::Rect2D &area, vk::CommandBuffer &cmd) {
        if (!key.draws && !key.capture) {
            // Zero skips shading. Otherwise distinguish scenery from
            // composition with retained actors, with or without a wipe.
            unsigned index = key.shade ? 1u + unsigned(key.keep) + 2u * key.wipe : 0u;
            cmd = acquire(dispatches[index], device, pool);
            unsigned bit = 1u << index;
            bool hit = (validDispatches & bit) != 0;
            validDispatches |= bit;
            return hit;
        }
        // Prefer a tighter fit once a match consumes over half the budget.
        const unsigned tag = key.tag();
        unsigned limit = clear.limit;
        unsigned i = used;
        for (unsigned j = 0; j < used; ++j) {
            const auto &entry = entries[recent[j]];
            if (entry.tag != tag || entry.pixels > limit || !covers(entry.area, clear.required)) {
                continue;
            }
            if (key.clipped && !std::equal(actors.begin(), actors.end(), entry.clips.begin(),
                                           [](const T &a, Actor::Clip clip) { return a.clip == clip; })) {
                continue;
            }
            // If the request grew, every smaller fit would also have
            // matched the previous search, including its tag and scissors.
            // The front entry and its competitors have not changed.
            if (!j && (entry.pixels <= clear.target || (tight && covers(clear.required, tightFor)))) {
                area = entry.area;
                cmd = *entry.cmd;
                return true;
            }
            i = j;
            if (entry.pixels <= clear.target) {
                break;
            }
            limit = entry.pixels - 1;
        }
        const bool hit = i < used;
        if (!hit) {
            i = std::min<unsigned>(used, entries.size() - 1);
            used = i + 1;
        }
        auto index = recent[i];
        if (i) {
            std::move_backward(recent.begin(), recent.begin() + i, recent.begin() + i + 1);
            recent[0] = index;
        }
        auto &entry = entries[index];
        if (!hit) {
            entry.tag = tag;
            entry.area = clear.fresh();
            entry.pixels = pixelsIn(entry.area);
            entry.clips.clear();
            if (key.clipped) {
                entry.clips.reserve(actors.size());
                for (auto &actor : actors) {
                    entry.clips.push_back(actor.clip);
                }
            }
        }
        // On a miss fresh() stays within the search limit, so no
        // smaller recording could have been disqualified by that limit.
        tight = !hit || entry.pixels > clear.target;
        tightFor = clear.required;
        area = entry.area;
        cmd = acquire(entry.cmd, device, pool);
        return hit;
    }
};

// Keep the actor history with the pixels that were actually drawn.
// Only the upload buffers, descriptors and commands rotate in shared mode.
struct RenderTarget {
    Target color;
    vk::UniqueFramebuffer framebuffer;
    ActorHistory history;
    Actor::Clip region{0, 0, 0, 0}, priorRegion{0, 0, 0, 0};
    unsigned tileCount = 0;
};

// Only the rectangles path reserves this range, after the existing
// upload data. Even DS geometry and presentation counters leave it intact.
struct ClearUpload {
    static constexpr unsigned capacity = sizeof(vk::DrawIndirectCommand) + ActorClearRects::capacity * sizeof(uint32_t);
    unsigned offset, count = 0, tiles = 0;
    TerrainDamage last;

    explicit ClearUpload(unsigned at) : offset(at) {}

    void initialize(std::byte *mapped) const {
        // The list always starts with a four-vertex strip. Only the
        // instance count can change after this slot is allocated.
        vk::DrawIndirectCommand draw(4, 0, 0, 0);
        std::memcpy(mapped + offset, &draw, sizeof(draw));
    }

    void update(std::byte *mapped, const TerrainDamage &coverage, TerrainStats &stats) {
        if (count && last.tiles == coverage.tiles) {
            ++stats.reusedClearLists;
            return;
        }
        ActorClearRects rects(coverage);
        using Draw = vk::DrawIndirectCommand;
        if (count != rects.count) {
            count = rects.count;
            std::memcpy(mapped + offset + offsetof(Draw, instanceCount), &count, sizeof(count));
            ++stats.clearCountWrites;
            stats.clearUploadBytes += sizeof(count);
        }
        tiles = rects.tiles;
        last = coverage;
        unsigned boundsBytes = count * sizeof(uint32_t);
        std::memcpy(mapped + offset + sizeof(Draw), rects.bounds.data(), boundsBytes);
        stats.clearUploadBytes += boundsBytes;
    }
};

struct Slot {
    std::unique_ptr<ClearUpload> clear;
    RenderTarget *output3D = nullptr;
    Target lcd;
    vk::Extent2D lcdSize;
    bool lcdReady = false;
    struct {
        TerrainDamage::TileCache cache;
        // Both words can be zero on the first list. Use values outside
        // the range of a 32x24 tile grid until each word is written.
        TerrainDamage::TileHeader header{~0u, ~0u};
    } tileList;
    // The indirect command lives beyond the shared geometry range, so
    // it survives a geometry pass even when the tile list does not.
    vk::DispatchIndirectCommand terrainDispatch{};
    // Host copies let us compare without reading write-combined Vulkan memory.
    TerrainView view{};
    TerrainDamage foreground;
    // Cache exactly what was uploaded, including the tagged origins.
    decltype(TerrainScroll::top) origins{};
    decltype(TerrainScroll::rows) offsets{};
    decltype(TerrainScroll::emptyNear) emptyNear{};
    bool projectionValid = false;
    ActorUploads actorUploads;
    bool shading = false;
    Buffer upload, readback, screens;
    Buffer *output = nullptr;
    vk::Image lcdImage;
    vk::DescriptorSet graphics, composite;
    bool dual = false, terrain = false;
    bool keepActors = false, counted = false, partial = false;
    vk::Rect2D area;
    uint64_t secondaryVersion = 0;
    decltype(Engine::oam) secondaryOam{};
    TerrainCommands commands;
    vk::UniqueCommandBuffer oneShot;
    vk::CommandBuffer cmd;
    vk::UniqueFence fence;
    bool pending = false;
    bool captured = false, wiping = false, blending = false, builtAtlas = false;
    unsigned query = 0, queryCount = 0;
};

unsigned pipelineKey(const Batch &b) {
    return b.faces | (b.blend << 2) | (b.writeDepth << 3) | (b.equalDepth << 4) | (b.format << 5);
}

} // namespace

struct Vulkan::Impl {
    vk::UniqueInstance instance;
    vk::UniqueSurfaceKHR surface;
    vk::PhysicalDeviceProperties properties;
    vk::PhysicalDeviceMemoryProperties memory;
    vk::UniqueDevice device;
    vk::Queue queue;
    vk::UniqueCommandPool pool;
    vk::UniqueRenderPass pass, rowPass, retainedPass;
    bool rectangles = false;
    Target depth;
    vk::UniqueDescriptorSetLayout setLayout;
    vk::UniqueDescriptorPool descriptorPool;
    vk::UniquePipelineLayout layout;
    vk::UniqueShaderModule vs, packedVs, fs;
    vk::UniquePipelineCache cache;
    std::array<vk::UniquePipeline, 32 * 9 * 2> pipelines;
    Buffer vram, meshes;
    // The optional attribute table occupies the start of the mesh buffer.
    // Its descriptor is shared by all three frame slots. Binding 1 on each
    // slot remains available to the span clear and DS polygon shaders.
    vk::DeviceSize meshVertexOffset = 0, meshIndexOffset = 0;
    vk::DescriptorSet actorSet;
    enum class Mesh { Direct, Shared, Compact };
    Mesh requestedMesh = Mesh::Direct, activeMesh = Mesh::Direct;
    std::array<vk::UniquePipeline, 3> actorPipelines, blendedActorPipelines;
    vk::UniquePipeline rowPipeline;
    ActorCoverage bounds;
    // Single-producer scratch. Recorded indirect draws read only slot data.
    std::vector<ActorRun> actorRuns;
    ActorCoverage::Projection projected;
    ActorEdits edits, targetEdits;
    ActorRepaint repaintActors;
    unsigned indirectLimit = 1;
    PFN_vkCmdDrawIndexedIndirectCountKHR drawCount = nullptr;
    TerrainStats stats;
    bool windowTracked = false;
    void invalidateActors() {
        windowTracked = false;
        for (auto &image : targets) {
            image.history.draws.clear();
        }
    }
    void record(Slot &, const Frame &, bool capture, bool dual, bool terrain, std::span<const Actor> actors);
    Actor::Clip prepareActors(Slot &, TerrainView &, std::span<const Actor> &list, bool &clipped,
                              std::optional<TerrainDamage> &repaint, bool reuseMask);
    void drawActors(Slot &, std::span<const Actor>, vk::Rect2D);
    template <class T> void drawFixedBatches(Slot &, std::span<const T>);
    void makeReadable(Slot &);
    std::array<std::byte, vramSize> shadow{};
    // The first submission initializes all VRAM. On later submissions
    // the first write to each clean page replaces its previous bounds.
    struct PageRange {
        std::uint16_t first = 0, end = pageSize;
        bool split = false;
    };
    // Only a clean whole terrain page can be split. A second write before
    // submission falls back to its ordinary enclosing page range.
    struct RowRange {
        std::uint16_t first, end;
    };
    static constexpr unsigned rowCount = terrainPages * (pageSize / terrainRow);
    std::array<RowRange, rowCount> terrainRows;
    // Each split page contributes at most one region per 1 KiB row.
    // Reuse this CPU scratch array after recording the copy command.
    std::array<vk::BufferCopy, vramSize / pageSize - terrainPages + rowCount> copies;
    void replaceTerrainPage(unsigned offset, const std::byte *source);
    std::array<PageRange, vramSize / pageSize> pageRanges;
    std::bitset<vramSize / pageSize> dirty;
    unsigned firstPage = 0, endPage = vramSize / pageSize;
    // Small foreground edits share the page upload with ordinary VRAM
    // writes, but invalidate just the edited cells in the retained image.
    // A Ghost House stair step changes 98 scattered cells, only a few
    // inside the viewport. Keep their damage local instead of resetting it.
    std::array<std::uint32_t, 128> changedCells{};
    unsigned cellCount = 0;
    Camera previousCamera{};
    bool resetTerrain = true;
    vk::UniqueQueryPool queries;
    std::uint64_t timestampMask = 0;
    double totalUs = 0;
    unsigned timedFrames = 0;
    vk::UniqueDescriptorSetLayout compositeSet;
    vk::UniqueDescriptorPool compositePool;
    vk::UniquePipelineLayout compositeLayout;
    vk::UniquePipeline compositePipeline;
    struct TerrainPipelines {
        vk::UniquePipeline scenery, combined, background;
    } normal, transition;
    // Only the newest terrain frame is observable. Keep its pixels across
    // producer slots, while each slot still owns its geometry and commands.
    Buffer terrainOutput;
    Target terrainLCD;
    Buffer atlas;
    vk::UniquePipeline atlasPipeline;
    bool terrainLoaded = false;
    AtlasDamage atlasDamage;
    void buildAtlas(Slot &slot);
    Coverage masks[2]{};
    std::uint16_t previousOam[2][128][4]{};
    bool haveOam = false;
    uint64_t secondaryVersion = 1;
    void initCompositor(bool terrain, bool actors = false);
    void record3D(Slot &slot, const Frame &f);
    void compose(Slot &slot);
    void display(const Display &screen, const TilePages *tiles);
    const bool sharedColor, instanced;
    const ActorBatching batching;
    std::array<RenderTarget, slots> targets;
    std::array<Slot, slots> ring;
    std::unique_ptr<Swapchain<slots>> swapchain;
    unsigned current = slots - 1;
    unsigned scale;
    vk::Extent2D extent;

    Impl(unsigned scale, bool timestamps, Surface *window, DevicePreference preference, WindowTileMode mode,
         ColorBuffering color, ActorBatching batching, TerrainThreads threads, ActorClears clears, NearMask mask);
    ~Impl() {
        (void) vkDeviceWaitIdle(*device);
    }
    void initPass(ActorClears clears);
    void initSlot(Slot &slot);
    void prepareOutput(unsigned index, bool dual, bool capture);
    unsigned memoryType(vk::MemoryRequirements req, vk::MemoryPropertyFlags flags) const;
    vk::UniqueDeviceMemory allocate(vk::MemoryRequirements req, vk::MemoryPropertyFlags required,
                                    vk::MemoryPropertyFlags preferred = {});
    Buffer buffer(unsigned bytes, vk::BufferUsageFlags flags, bool mapped, bool unified = false);
    Target target(Format format, vk::ImageUsageFlags usage, vk::ImageAspectFlagBits aspect, vk::Extent2D size);
    vk::Pipeline pipeline(const Batch &batch, bool packed, bool actor = false, Mesh mesh = Mesh::Direct);
    enum class Draw { Geometry, Actors, ClearRows };
    vk::UniquePipeline makePipeline(const Batch &b, const vk::PipelineShaderStageCreateInfo (&stages)[2],
                                    const vk::PipelineVertexInputStateCreateInfo &input, Draw draw);
    void initRowClear();
    enum class Write { Ordinary, Room, Cell };
    bool update(unsigned offset, std::span<const std::byte> bytes, unsigned size, unsigned base,
                Write kind = Write::Ordinary);
    void uploadVram(Slot &slot);
    void submit(const Frame &frame, bool capture, bool dual = false, const TerrainPass *pass = nullptr,
                std::span<const Actor> actors = {}, bool present = false);
    void terrain(const TerrainPass &pass, std::span<const Actor> actors, bool capture, bool present);
    bool prepareTiles(Slot &slot, const TerrainDamage &damage, const TerrainDamage &emptyForeground,
                      const TerrainScroll &scroll);
    void wait(unsigned index) {
        auto &slot = ring[index];
        if (swapchain) {
            swapchain->wait(index);
        }
        if (slot.pending) {
            if (device->waitForFences(*slot.fence, true, UINT64_MAX) != vk::Result::eSuccess) {
                throw std::runtime_error("Vulkan fence timeout");
            }
            slot.pending = false;
        }
        if (slot.queryCount) {
            std::uint64_t ticks[3];
            auto result = device->getQueryPoolResults(*queries, slot.query, slot.queryCount, sizeof(ticks), ticks,
                                                      sizeof(ticks[0]), vk::QueryResultFlagBits::e64);
            if (result != vk::Result::eSuccess) {
                throw std::runtime_error("timestamp query failed");
            }
            auto us = [&](unsigned end) {
                return double((ticks[end] - ticks[end - 1]) & timestampMask) * properties.limits.timestampPeriod / 1000;
            };
            double scene = us(1);
            totalUs += scene;
            if (slot.builtAtlas) {
                stats.atlasFrameUs += scene;
            }
            if (slot.queryCount == 3) {
                stats.windowTailUs += us(2);
            }
            ++timedFrames;
            slot.queryCount = 0;
        }
    }
};

Vulkan::Impl::Impl(unsigned factor, bool timestamps, Surface *window, DevicePreference preference, WindowTileMode mode,
                   ColorBuffering color, ActorBatching batching, TerrainThreads threads, ActorClears clears,
                   NearMask mask)
    : sharedColor(color == ColorBuffering::Shared), instanced(batching == ActorBatching::Instanced), batching(batching),
      scale(factor), extent(256 * factor, 192 * factor) {
    if (scale < 1 || scale > 16) {
        throw std::invalid_argument("scale must be 1..16");
    }
    vk::ApplicationInfo app("G3", 1, nullptr, 0, VK_API_VERSION_1_1);
    auto extensions = window ? window->extensions() : std::vector<const char *>{};
    instance = vk::createInstanceUnique({{}, &app, {}, extensions});
    if (window) {
        surface = vk::UniqueSurfaceKHR(window->create(*instance), *instance);
    }
    vk::PhysicalDevice selected;
    unsigned family = 0;
    int best = -1;
    for (auto gpu : instance->enumeratePhysicalDevices()) {
        auto props = gpu.getProperties();
        if (props.apiVersion < VK_API_VERSION_1_1 || !(gpu.getFormatProperties(depthFormat).optimalTilingFeatures &
                                                       vk::FormatFeatureFlagBits::eDepthStencilAttachment)) {
            continue;
        }
        auto queues = gpu.getQueueFamilyProperties();
        bool efficient = preference == DevicePreference::LowPower;
        int score = props.deviceType == vk::PhysicalDeviceType::eDiscreteGpu     ? (efficient ? 2 : 3)
                    : props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu ? (efficient ? 3 : 2)
                    : props.deviceType == vk::PhysicalDeviceType::eCpu           ? 0
                                                                                 : 1;
        for (unsigned i = 0; i < queues.size(); ++i) {
            if ((!surface || gpu.getSurfaceSupportKHR(i, *surface)) && score > best &&
                (queues[i].queueFlags & vk::QueueFlagBits::eGraphics) &&
                (queues[i].queueFlags & vk::QueueFlagBits::eCompute) &&
                (gpu.getFormatProperties(colorFormat).optimalTilingFeatures &
                 vk::FormatFeatureFlagBits::eStorageImage)) {
                selected = gpu;
                family = i;
                properties = props;
                best = score;
            }
        }
    }
    if (!selected) {
        throw std::runtime_error("no suitable Vulkan 1.1 graphics device with D32 depth");
    }
    if (window && properties.deviceType == vk::PhysicalDeviceType::eCpu && !window->allowCpuPresentation()) {
        throw std::runtime_error("CPU Vulkan driver, preferring SDL blit");
    }
    if (threads == TerrainThreads::Auto) {
        // Avoid leaving half of a wide subgroup idle. The reported
        // subgroup size is a core Vulkan 1.1 property.
        vk::PhysicalDeviceSubgroupProperties subgroup;
        vk::PhysicalDeviceProperties2 info;
        info.pNext = &subgroup;
        selected.getProperties2(&info);
        threads = subgroup.subgroupSize > 32 ? TerrainThreads::Single : TerrainThreads::Paired;
    }
    stats.terrainThreads = threads == TerrainThreads::Paired ? 32u : 64u;
    stats.nearMask =
        mask == NearMask::On || (mask == NearMask::Auto && properties.deviceType != vk::PhysicalDeviceType::eCpu);
    memory = selected.getMemoryProperties();
    float priority = 1;
    vk::DeviceQueueCreateInfo q({}, family, 1, &priority);
    vk::DeviceCreateInfo spec({}, q);
    auto support = selected.getFeatures();
    vk::PhysicalDeviceFeatures enable;
    if (support.multiDrawIndirect && support.drawIndirectFirstInstance) {
        enable.multiDrawIndirect = enable.drawIndirectFirstInstance = true;
        indirectLimit = properties.limits.maxDrawIndirectCount;
        spec.pEnabledFeatures = &enable;
    }
    // Vulkan 1.1 devices can expose draw count separately from multi-draw.
    // Bound the maximum even on hardware with very large indirect limits.
    constexpr unsigned maxBatch = 16;
    static_assert(maxActors >= maxBatch);
    const unsigned batchLimit = std::bit_floor(std::min(maxBatch, indirectLimit));
    const bool count = batching != ActorBatching::Fixed && batchLimit >= 4;
    bool incremental = false, counted = false;
    if (window || count) {
        for (const auto &ext : selected.enumerateDeviceExtensionProperties()) {
            incremental |= window && std::strcmp(ext.extensionName, VK_KHR_INCREMENTAL_PRESENT_EXTENSION_NAME) == 0;
            counted |= count && std::strcmp(ext.extensionName, VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME) == 0;
        }
    }
    const char *extensionsToEnable[3]{};
    if (window) {
        extensionsToEnable[spec.enabledExtensionCount++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    }
    if (incremental) {
        extensionsToEnable[spec.enabledExtensionCount++] = VK_KHR_INCREMENTAL_PRESENT_EXTENSION_NAME;
    }
    if (counted) {
        extensionsToEnable[spec.enabledExtensionCount++] = VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME;
    }
    spec.ppEnabledExtensionNames = extensionsToEnable;
    device = selected.createDeviceUnique(spec);
    if (counted) {
        drawCount = reinterpret_cast<PFN_vkCmdDrawIndexedIndirectCountKHR>(
            device->getProcAddr("vkCmdDrawIndexedIndirectCountKHR"));
        if (drawCount) {
            stats.actorBatchLimit = batchLimit;
        }
    }
    queue = device->getQueue(family, 0);
    pool = device->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
    if (window) {
        swapchain = std::make_unique<Swapchain<slots>>(*window, selected, *device, queue, *surface, *pool, incremental,
                                                       mode, scale);
    }
    initPass(clears);
    using Image = vk::ImageUsageFlagBits;
    depth = target(depthFormat, Image::eDepthStencilAttachment | Image::eTransientAttachment,
                   vk::ImageAspectFlagBits::eDepth, extent);

    vram = buffer(vramSize, Usage::eStorageBuffer | Usage::eTransferDst, false);
    dirty.set();
    constexpr auto ssbo = vk::DescriptorType::eStorageBuffer;
    vk::DescriptorSetLayoutBinding bindings[] = {{0, ssbo, 1, Shader::eFragment}, {1, ssbo, 1, Shader::eVertex}};
    setLayout = device->createDescriptorSetLayoutUnique({{}, bindings});
    vk::DescriptorPoolSize poolSize(ssbo, (slots + 1) * 2);
    descriptorPool = device->createDescriptorPoolUnique({{}, slots + 1, poolSize});
    layout = device->createPipelineLayoutUnique({{}, *setLayout});
    vs = device->createShaderModuleUnique({{}, sizeof(vertex), vertex});
    packedVs = device->createShaderModuleUnique({{}, sizeof(polygonVertex), polygonVertex});
    fs = device->createShaderModuleUnique({{}, sizeof(fragment), fragment});
    cache = device->createPipelineCacheUnique({});
    if (timestamps) {
        unsigned bits = selected.getQueueFamilyProperties()[family].timestampValidBits;
        if (!bits) {
            throw std::runtime_error("graphics queue has no timestamp support");
        }
        timestampMask = UINT64_MAX >> (64 - bits);
        queries = device->createQueryPoolUnique({{}, vk::QueryType::eTimestamp, slots * 3});
    }
    for (unsigned i = 0; i < slots; ++i) {
        ring[i].query = i * 3;
        ring[i].output3D = &targets[sharedColor ? 0 : i];
        initSlot(ring[i]);
        if (swapchain) {
            auto &slot = ring[i];
            vk::DescriptorBufferInfo camera(*slot.upload.buffer, vramSize, windowBytes);
            swapchain->attach(i, *slot.output3D->color.view, camera, tileOffset, uploadBytes(scale > 1),
                              slot.upload.mapped, timestamps);
        }
    }
}

unsigned Vulkan::Impl::memoryType(vk::MemoryRequirements req, vk::MemoryPropertyFlags flags) const {
    for (unsigned i = 0; i < memory.memoryTypeCount; ++i) {
        if ((req.memoryTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) {
            return i;
        }
    }
    return UINT32_MAX;
}

vk::UniqueDeviceMemory Vulkan::Impl::allocate(vk::MemoryRequirements req, vk::MemoryPropertyFlags required,
                                              vk::MemoryPropertyFlags preferred) {
    auto index = memoryType(req, required | preferred);
    if (index == UINT32_MAX && preferred) {
        index = memoryType(req, required);
    }
    if (index == UINT32_MAX) {
        throw std::runtime_error("no suitable Vulkan memory type");
    }
    return device->allocateMemoryUnique({req.size, index});
}

Buffer Vulkan::Impl::buffer(unsigned bytes, vk::BufferUsageFlags flags, bool mapped, bool unified) {
    Buffer out;
    out.buffer = device->createBufferUnique({{}, bytes, flags});
    auto req = device->getBufferMemoryRequirements(*out.buffer);
    auto required =
        mapped ? Memory::eHostVisible | Memory::eHostCoherent : vk::MemoryPropertyFlags(Memory::eDeviceLocal);
    if (unified) {
        auto direct = Memory::eDeviceLocal | Memory::eHostCached | Memory::eHostVisible | Memory::eHostCoherent;
        if (memoryType(req, direct) != UINT32_MAX) {
            required = direct;
            mapped = true;
        }
    }
    out.memory = allocate(req, required);
    device->bindBufferMemory(*out.buffer, *out.memory, 0);
    if (mapped) {
        out.mapped = static_cast<std::byte *>(device->mapMemory(*out.memory, 0, bytes));
    }
    return out;
}

Target Vulkan::Impl::target(Format format, vk::ImageUsageFlags usage, vk::ImageAspectFlagBits aspect,
                            vk::Extent2D size) {
    Target out;
    out.image = device->createImageUnique({{},
                                           vk::ImageType::e2D,
                                           format,
                                           {size.width, size.height, 1},
                                           1,
                                           1,
                                           vk::SampleCountFlagBits::e1,
                                           vk::ImageTiling::eOptimal,
                                           usage});
    auto req = device->getImageMemoryRequirements(*out.image);
    // A transient depth attachment has no contents to preserve after
    // the pass. Tile-based devices may keep it entirely on chip.
    vk::MemoryPropertyFlags preferred;
    if (usage & vk::ImageUsageFlagBits::eTransientAttachment) {
        preferred = Memory::eLazilyAllocated;
    }
    if (usage & vk::ImageUsageFlagBits::eColorAttachment) {
        stats.colorBytes += req.size;
    }
    out.memory = allocate(req, Memory::eDeviceLocal, preferred);
    device->bindImageMemory(*out.image, *out.memory, 0);
    out.view =
        device->createImageViewUnique({{}, *out.image, vk::ImageViewType::e2D, format, {}, {aspect, 0, 1, 0, 1}});
    return out;
}

void Vulkan::Impl::initPass(ActorClears clears) {
    using Load = vk::AttachmentLoadOp;
    using Store = vk::AttachmentStoreOp;
    constexpr auto one = vk::SampleCountFlagBits::e1;
    vk::AttachmentDescription attachments[] = {{{},
                                                colorFormat,
                                                one,
                                                Load::eClear,
                                                Store::eStore,
                                                Load::eDontCare,
                                                Store::eDontCare,
                                                Layout::eUndefined,
                                                Layout::eColorAttachmentOptimal},
                                               {{},
                                                depthFormat,
                                                one,
                                                Load::eClear,
                                                Store::eDontCare,
                                                Load::eDontCare,
                                                Store::eDontCare,
                                                Layout::eUndefined,
                                                Layout::eDepthStencilAttachmentOptimal}};
    vk::AttachmentReference color(0, Layout::eColorAttachmentOptimal), depth(1, Layout::eDepthStencilAttachmentOptimal);
    vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, 0, nullptr, 1, &color, nullptr, &depth);
    // Depth reuse only needs framebuffer-local ordering. For shared
    // color, also finish all earlier samples and capture reads before
    // the next clear and its implicit layout transition. A scaled
    // window can sample the same actor texel at unrelated coordinates.
    auto tests = Stage::eEarlyFragmentTests | Stage::eLateFragmentTests;
    auto writes = Access::eDepthStencilAttachmentWrite;
    vk::SubpassDependency reuse(VK_SUBPASS_EXTERNAL, 0, tests, tests | Stage::eColorAttachmentOutput, writes,
                                writes | Access::eDepthStencilAttachmentRead | Access::eColorAttachmentWrite,
                                vk::DependencyFlagBits::eByRegion);
    vk::SubpassDependency reuseColor(
        VK_SUBPASS_EXTERNAL, 0,
        Stage::eColorAttachmentOutput | Stage::eComputeShader | Stage::eFragmentShader | Stage::eTransfer,
        Stage::eColorAttachmentOutput, Access::eColorAttachmentWrite, Access::eColorAttachmentWrite);
    vk::SubpassDependency dependencies[] = {reuse, reuseColor};
    rectangles = clears == ActorClears::Rectangles || clears == ActorClears::RetainedRectangles;
    stats.actorRetention = clears == ActorClears::Retained || clears == ActorClears::RetainedRectangles;
    if (stats.actorRetention) {
        dependencies[1].dstAccessMask |= Access::eColorAttachmentRead;
    }
    unsigned dependencyCount = sharedColor || stats.actorRetention ? 2u : 1u;
    vk::RenderPassCreateInfo info({}, attachments, subpass, {dependencyCount, dependencies});
    pass = device->createRenderPassUnique(info);
    if (rectangles || clears == ActorClears::Rows || clears == ActorClears::Spans) {
        stats.clearSpansPerRow = rectangles ? 0 : clears == ActorClears::Spans ? 4 : 1;
        // Only the load operations differ, so the geometry pipelines and
        // framebuffers remain compatible with the ordinary DS pass.
        attachments[0].loadOp = attachments[1].loadOp = Load::eDontCare;
        rowPass = device->createRenderPassUnique(info);
    }
    if (stats.actorRetention) {
        // A partial pass starts with the previous color in GENERAL.
        // Attachment clears preserve color outside the render area. An
        // indirect clear uses the whole viewport and must load color first.
        attachments[0].initialLayout = Layout::eGeneral;
        if (rectangles) {
            attachments[0].loadOp = Load::eLoad;
        }
        retainedPass = device->createRenderPassUnique(info);
    }
}

void Vulkan::Impl::initSlot(Slot &slot) {
    using Image = vk::ImageUsageFlagBits;
    using Aspect = vk::ImageAspectFlagBits;
    auto &output = *slot.output3D;
    if (!output.framebuffer) {
        auto usage = Image::eColorAttachment | Image::eTransferSrc | Image::eStorage;
        if (swapchain) {
            usage |= Image::eSampled;
        }
        output.color = target(colorFormat, usage, Aspect::eColor, extent);
        vk::ImageView views[] = {*output.color.view, *depth.view};
        output.framebuffer = device->createFramebufferUnique({{}, *pass, views, extent.width, extent.height, 1});
    }
    // A timed window copies the draw counts to the end of the staging slot.
    // Interactive play needs neither the copy nor a GPU-to-host transfer.
    auto measure = swapchain && queries;
    unsigned bytes = uploadBytes(swapchain && scale > 1) + (measure ? sizeof(WindowHistory::Batch) : 0);
    if (rectangles) {
        slot.clear = std::make_unique<ClearUpload>(bytes);
        bytes += ClearUpload::capacity;
    }
    slot.upload = buffer(bytes,
                         (measure ? vk::BufferUsageFlags(Usage::eTransferDst) : vk::BufferUsageFlags{}) |
                             Usage::eVertexBuffer | Usage::eIndexBuffer | Usage::eTransferSrc | Usage::eStorageBuffer |
                             Usage::eUniformBuffer | Usage::eIndirectBuffer,
                         true);
    if (slot.clear) {
        slot.clear->initialize(slot.upload.mapped);
    }
    slot.graphics = device->allocateDescriptorSets({*descriptorPool, *setLayout}).front();
    vk::DescriptorBufferInfo textures(*vram.buffer, 0, vramSize);
    // The native clear vertex shader reads the TerrainView prefix here.
    static_assert(sizeof(TerrainView) <= 2048 * sizeof(trace::Polygon));
    vk::DescriptorBufferInfo polygons(*slot.upload.buffer, vramSize, 2048 * sizeof(trace::Polygon));
    constexpr auto ssbo = vk::DescriptorType::eStorageBuffer;
    vk::WriteDescriptorSet writes[] = {{slot.graphics, 0, 0, 1, ssbo, nullptr, &textures},
                                       {slot.graphics, 1, 0, 1, ssbo, nullptr, &polygons}};
    device->updateDescriptorSets(writes, {});
    auto cmds = device->allocateCommandBuffersUnique({*pool, vk::CommandBufferLevel::ePrimary, 1});
    slot.oneShot = std::move(cmds.front());
    slot.fence = device->createFenceUnique({});
}

vk::Pipeline Vulkan::Impl::pipeline(const Batch &b, bool packed, bool actor, Mesh mesh) {
    auto &p = actor ? (b.blend ? blendedActorPipelines : actorPipelines)[unsigned(mesh)]
                    : pipelines[pipelineKey(b) + (packed ? 32 * 9 : 0)];
    if (p) {
        return *p;
    }
    vk::UniqueShaderModule pose;
    if (actor) {
        if (mesh == Mesh::Compact) {
            pose = device->createShaderModuleUnique({{}, sizeof(compactActorVertex), compactActorVertex});
        } else if (mesh == Mesh::Shared) {
            pose = device->createShaderModuleUnique({{}, sizeof(sharedActorVertex), sharedActorVertex});
        } else {
            pose = device->createShaderModuleUnique({{}, sizeof(actorVertex), actorVertex});
        }
    }
    vk::PipelineShaderStageCreateInfo stages[] = {{{},
                                                   Shader::eVertex,
                                                   actor    ? *pose
                                                   : packed ? *packedVs
                                                            : *vs,
                                                   "main"},
                                                  {{}, Shader::eFragment, *fs, "main"}};
    // Retain a generic shader for mixed batches. For homogeneous draws the
    // driver can eliminate all unrelated texture decoders at pipeline creation.
    // Hint 9 adds the native OBJ fast path to mixed actor batches only.
    const unsigned hint = actor ? 9u : b.format;
    const vk::SpecializationMapEntry entry(0, 0, sizeof(hint));
    const vk::SpecializationInfo format(1, &entry, sizeof(hint), &hint);
    stages[1].pSpecializationInfo = &format;
    unsigned stride = instanced ? sizeof(ActorInstance) : sizeof(ActorCommand);
    vk::VertexInputBindingDescription bindings[] = {{0, sizeof(Vertex)}, {1, stride, vk::VertexInputRate::eInstance}};
    vk::VertexInputAttributeDescription attrs[] = {{0, 0, Format::eR32G32B32A32Sfloat, offsetof(Vertex, position)},
                                                   {1, 0, Format::eR32G32Sfloat, offsetof(Vertex, s)},
                                                   {2, 0, Format::eR8G8B8A8Unorm, offsetof(Vertex, rgba)},
                                                   {3, 0, Format::eR32G32Uint, offsetof(Vertex, texture)},
                                                   {4, 1, Format::eR32G32B32A32Sfloat, offsetof(ActorInstance, anchor)},
                                                   {5, 1, Format::eR32Sfloat, offsetof(ActorInstance, scaleY)},
                                                   {6, 1, Format::eR32Uint, offsetof(ActorInstance, paletteShift)},
                                                   {7, 1, Format::eR16G16Sint, offsetof(ActorInstance, turn)}};
    vk::PipelineVertexInputStateCreateInfo input;
    if (mesh != Mesh::Direct) {
        // Both table layouts fetch the last word as normalized color.
        // In compact points it also supplies the grayscale record index.
        bindings[0].stride =
            mesh == Mesh::Compact ? sizeof(CompactActorVertexTable::Point) : sizeof(ActorVertexTable::Point);
        attrs[2] = vk::VertexInputAttributeDescription(0, 0, Format::eR32G32B32A32Uint, 0);
        attrs[3] = vk::VertexInputAttributeDescription(2, 0, Format::eR8G8B8A8Unorm, bindings[0].stride - 4);
        input = vk::PipelineVertexInputStateCreateInfo({}, 2, bindings, 6, attrs + 2);
    } else if (!packed) {
        input = vk::PipelineVertexInputStateCreateInfo({}, actor ? 2u : 1u, bindings, actor ? 8u : 4u, attrs);
    }
    p = makePipeline(b, stages, input, actor ? Draw::Actors : Draw::Geometry);
    return *p;
}

void Vulkan::Impl::initRowClear() {
    bool split = stats.clearSpansPerRow == 4;
    auto vs = rectangles ? device->createShaderModuleUnique({{}, sizeof(rectVertex), rectVertex})
              : split    ? device->createShaderModuleUnique({{}, sizeof(spanVertex), spanVertex})
                         : device->createShaderModuleUnique({{}, sizeof(clearVertex), clearVertex});
    auto fs = device->createShaderModuleUnique({{}, sizeof(clearFragment), clearFragment});
    vk::PipelineShaderStageCreateInfo stages[] = {{{}, Shader::eVertex, *vs, "main"},
                                                  {{}, Shader::eFragment, *fs, "main"}};
    vk::VertexInputBindingDescription binding(0, sizeof(std::uint32_t), vk::VertexInputRate::eInstance);
    vk::VertexInputAttributeDescription attr(0, 0, Format::eR32Uint, 0);
    vk::PipelineVertexInputStateCreateInfo input;
    if (!split) {
        input = vk::PipelineVertexInputStateCreateInfo({}, binding, attr);
    }
    rowPipeline = makePipeline({0, 0, 0, 3, false, true, false}, stages, input, Draw::ClearRows);
}

vk::UniquePipeline Vulkan::Impl::makePipeline(const Batch &b, const vk::PipelineShaderStageCreateInfo (&stages)[2],
                                              const vk::PipelineVertexInputStateCreateInfo &input, Draw draw) {
    bool rows = draw == Draw::ClearRows;
    vk::PipelineInputAssemblyStateCreateInfo assembly({}, rows ? vk::PrimitiveTopology::eTriangleStrip
                                                               : vk::PrimitiveTopology::eTriangleList);
    vk::Rect2D scissor({0, 0}, extent);
    vk::PipelineViewportStateCreateInfo viewport({}, 1, nullptr, 1, &scissor);
    using Cull = vk::CullModeFlagBits;
    auto cull = b.faces == 3 ? Cull::eNone : b.faces == 2 ? Cull::eBack : Cull::eFront;
    vk::PipelineRasterizationStateCreateInfo raster({}, false, false, vk::PolygonMode::eFill, cull,
                                                    vk::FrontFace::eCounterClockwise, false, 0, 0, 0, 1);
    vk::PipelineMultisampleStateCreateInfo samples;
    vk::PipelineDepthStencilStateCreateInfo depth({}, true, b.writeDepth,
                                                  rows           ? vk::CompareOp::eAlways
                                                  : b.equalDepth ? vk::CompareOp::eEqual
                                                                 : vk::CompareOp::eLess);
    using Factor = vk::BlendFactor;
    using Component = vk::ColorComponentFlagBits;
    vk::PipelineColorBlendAttachmentState blend(b.blend, Factor::eSrcAlpha, Factor::eOneMinusSrcAlpha,
                                                vk::BlendOp::eAdd, Factor::eOne, Factor::eOne, vk::BlendOp::eMax,
                                                Component::eR | Component::eG | Component::eB | Component::eA);
    if (draw == Draw::Actors && b.blend) {
        // Source-over on transparent black preserves premultiplied RGB
        // and coverage for the final composition over the terrain.
        blend.dstAlphaBlendFactor = Factor::eOneMinusSrcAlpha;
        blend.alphaBlendOp = vk::BlendOp::eAdd;
    }
    vk::PipelineColorBlendStateCreateInfo blending({}, false, vk::LogicOp::eCopy, blend);
    const vk::DynamicState states[] = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    vk::PipelineDynamicStateCreateInfo dynamic({}, draw == Draw::Geometry ? 1u : 2u, states);
    vk::GraphicsPipelineCreateInfo create({}, stages, &input, &assembly, nullptr, &viewport, &raster, &samples, &depth,
                                          &blending, &dynamic, *layout, *pass);
    return device->createGraphicsPipelineUnique(*cache, create).value;
}

// Rooms share large parts of their character, palette and scroll
// banks as well as blank map cells. Find changed words while the
// previous room is still in shadow. Skip long equal runs in blocks.
void Vulkan::Impl::replaceTerrainPage(unsigned offset, const std::byte *source) {
    for (unsigned i = 0; i < pageSize; i += terrainRow) {
        auto &row = terrainRows[(offset + i - textureRegion) / terrainRow];
        auto dst = shadow.data() + offset + i;
        auto src = source + i;
        if (!std::memcmp(dst, src, terrainRow)) {
            row = {};
            continue;
        }
        unsigned first = 0, end = terrainRow;
        // At least one byte differs, so neither search can pass it.
        while (!std::memcmp(dst + first, src + first, 64)) {
            first += 64;
        }
        while (!std::memcmp(dst + end - 64, src + end - 64, 64)) {
            end -= 64;
        }
        while (!std::memcmp(dst + first, src + first, 4)) {
            first += 4;
        }
        while (!std::memcmp(dst + end - 4, src + end - 4, 4)) {
            end -= 4;
        }
        row = {std::uint16_t(first), std::uint16_t(end)};
        std::memcpy(dst + first, src + first, end - first);
    }
}

bool Vulkan::Impl::update(unsigned offset, std::span<const std::byte> bytes, unsigned size, unsigned base, Write kind) {
    if (offset > size || bytes.size() > size - offset) {
        throw std::out_of_range("G3 VRAM write");
    }
    bool changed = false;
    offset += base;
    while (!bytes.empty()) {
        unsigned n = std::min<unsigned>(pageSize - offset % pageSize, bytes.size());
        if (std::memcmp(shadow.data() + offset, bytes.data(), n)) {
            unsigned page = offset / pageSize;
            auto &range = pageRanges[page];
            auto first = std::uint16_t(offset % pageSize);
            auto end = std::uint16_t(first + n);
            if (dirty[page]) {
                range.split = false;
                range.first = std::min(range.first, first);
                range.end = std::max(range.end, end);
            } else {
                range = {first, end, kind == Write::Room && n == pageSize};
                dirty.set(page);
            }
            if (range.split) {
                replaceTerrainPage(offset, bytes.data());
            } else {
                std::memcpy(shadow.data() + offset, bytes.data(), n);
            }
            firstPage = std::min(firstPage, page);
            endPage = std::max(endPage, page + 1);
            resetTerrain |= kind != Write::Cell;
            changed = true;
        }
        bytes = bytes.subspan(n);
        offset += n;
    }
    return changed;
}

// One shared device-local copy. Synchronize it only when texture or palette data changes.
void Vulkan::Impl::uploadVram(Slot &slot) {
    if (!endPage) {
        return;
    }
    auto cmd = slot.cmd;
    vk::BufferMemoryBarrier barrier(Access::eShaderRead, Access::eTransferWrite, VK_QUEUE_FAMILY_IGNORED,
                                    VK_QUEUE_FAMILY_IGNORED, *vram.buffer, 0, vramSize);
    cmd.pipelineBarrier(Stage::eFragmentShader | Stage::eComputeShader | Stage::eTransfer, Stage::eTransfer, {}, {},
                        barrier, {});
    unsigned count = 0;
    auto transfer = [&](unsigned offset, unsigned end) {
        unsigned bytes = end - offset;
        stats.vramUploadBytes += bytes;
        std::memcpy(slot.upload.mapped + offset, shadow.data() + offset, bytes);
        // Keep contiguous rows in dense character banks in one region.
        if (count && copies[count - 1].srcOffset + copies[count - 1].size == offset) {
            copies[count - 1].size += bytes;
        } else {
            copies[count++] = vk::BufferCopy(offset, offset, bytes);
        }
    };
    if (!resetTerrain && cellCount > 1) {
        // Only cell edits are pending. Consecutive rows are 1 KiB apart,
        // so copying the enclosing pages can transfer most of a room.
        // Merge repeated, paired and adjacent words into disjoint runs.
        static_assert(std::tuple_size_v<decltype(changedCells)> <= std::tuple_size_v<decltype(copies)>);
        constexpr unsigned base = textureRegion + offsetof(Terrain, cells);
        static_assert(base % 4 == 0);
        auto last = changedCells.begin() + cellCount;
        if (!std::is_sorted(changedCells.begin(), last)) {
            std::sort(changedCells.begin(), last);
        }
        for (unsigned i = 0; i < cellCount;) {
            unsigned first = changedCells[i++] & ~1u;
            unsigned end = first + 2;
            while (i < cellCount && (changedCells[i] & ~1u) <= end) {
                end = (changedCells[i++] & ~1u) + 2;
            }
            transfer(base + first * 2, base + end * 2);
        }
        stats.vramPageBytes += dirty.count() * pageSize;
    } else {
        for (unsigned i = firstPage; i < endPage;) {
            if (!dirty[i]) {
                ++i;
                continue;
            }
            if (pageRanges[i].split) {
                unsigned offset = i++ * pageSize;
                stats.vramPageBytes += pageSize;
                for (unsigned j = offset; j < offset + pageSize; j += terrainRow) {
                    auto row = terrainRows[(j - textureRegion) / terrainRow];
                    if (row.end) {
                        transfer(j + row.first, j + row.end);
                    }
                }
                continue;
            }
            // Keep a single region for consecutive pages. Trim only its
            // outer edges and include the adjacent bytes in each 32-bit
            // word from the CPU shadow, including for odd halfword edits.
            unsigned first = i;
            while (i < endPage && dirty[i] && !pageRanges[i].split) {
                ++i;
            }
            unsigned offset = first * pageSize + (pageRanges[first].first & ~3u);
            unsigned end = (i - 1) * pageSize + ((pageRanges[i - 1].end + 3u) & ~3u);
            stats.vramPageBytes += (i - first) * pageSize;
            transfer(offset, end);
        }
    }
    cmd.copyBuffer(*slot.upload.buffer, *vram.buffer, count, copies.data());
    std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
    cmd.pipelineBarrier(Stage::eTransfer, Stage::eFragmentShader | Stage::eComputeShader, {}, {}, barrier, {});
}

// Both fences for this slot have retired. Rebind only on a change of
// destination. Dual LCDs retain their per-slot secondary-screen history.
void Vulkan::Impl::prepareOutput(unsigned index, bool dual, bool capture) {
    auto &slot = ring[index];
    if (!swapchain) {
        Buffer &output = dual ? slot.screens : terrainOutput;
        if (slot.output == &output) {
            return;
        }
        unsigned bytes = extent.width * extent.height * (dual ? 8 : 4);
        if (!output.buffer) {
            output = buffer(bytes, Usage::eStorageBuffer | Usage::eTransferSrc, false, true);
        }
        vk::DescriptorBufferInfo pixels(*output.buffer, 0, bytes);
        vk::WriteDescriptorSet write(slot.composite, 2, 0, 1, vk::DescriptorType::eStorageBuffer, nullptr, &pixels);
        device->updateDescriptorSets(write, {});
        slot.output = &output;
    } else {
        // Ordinary terrain presentation needs one native plane regardless
        // of actor scale. High-resolution captures have a separate target.
        constexpr vk::Extent2D native(256, 192);
        auto size = dual ? vk::Extent2D(extent.width, extent.height * 2) : capture ? extent : native;
        if (slot.lcdSize == size) {
            return;
        }
        Target next;
        auto &lcd = size == native ? terrainLCD : next;
        slot.lcdReady = bool(lcd.image);
        if (!slot.lcdReady) {
            using Image = vk::ImageUsageFlagBits;
            lcd = target(colorFormat, Image::eStorage | Image::eSampled | Image::eTransferSrc,
                         vk::ImageAspectFlagBits::eColor, size);
        }
        vk::DescriptorImageInfo image({}, *lcd.view, Layout::eGeneral);
        vk::WriteDescriptorSet write(slot.composite, 2, 0, 1, vk::DescriptorType::eStorageImage, &image);
        device->updateDescriptorSets(write, {});
        swapchain->setLCD(index, *lcd.view);
        slot.lcdImage = *lcd.image;
        // Release the slot's private image when returning to native size.
        std::swap(slot.lcd, next);
        slot.lcdSize = size;
    }
    slot.commands.invalidate();
    slot.secondaryVersion = 0;
}

void Vulkan::Impl::initCompositor(bool terrain, bool actors) {
    if (!compositeLayout) {
        using Type = vk::DescriptorType;
        auto outputType = swapchain ? Type::eStorageImage : Type::eStorageBuffer;
        vk::DescriptorSetLayoutBinding bindings[] = {{0, Type::eStorageBuffer, 1, Shader::eCompute},
                                                     {1, Type::eStorageImage, 1, Shader::eCompute},
                                                     {2, outputType, 1, Shader::eCompute},
                                                     {3, Type::eStorageBuffer, 1, Shader::eCompute},
                                                     {4, Type::eUniformBuffer, 1, Shader::eCompute}};
        compositeSet = device->createDescriptorSetLayoutUnique({{}, bindings});
        vk::DescriptorPoolSize sizes[] = {
            {Type::eStorageBuffer, slots * 3}, {Type::eStorageImage, slots * 2}, {Type::eUniformBuffer, slots}};
        compositePool = device->createDescriptorPoolUnique({{}, slots, sizes});
        vk::PushConstantRange region(Shader::eCompute, 0, sizeof(SpriteDamage));
        compositeLayout = device->createPipelineLayoutUnique({{}, *compositeSet, region});
        for (auto &slot : ring) {
            slot.composite = device->allocateDescriptorSets({*compositePool, *compositeSet}).front();
            vk::DescriptorBufferInfo camera(*slot.upload.buffer, vramSize, cameraBytes);
            vk::DescriptorBufferInfo state(*vram.buffer, textureRegion, coverageOffset + sizeof(masks));
            vk::DescriptorImageInfo image({}, *slot.output3D->color.view, Layout::eGeneral);
            vk::WriteDescriptorSet writes[] = {{slot.composite, 0, 0, 1, Type::eStorageBuffer, nullptr, &state},
                                               {slot.composite, 1, 0, 1, Type::eStorageImage, &image},
                                               {slot.composite, 4, 0, 1, Type::eUniformBuffer, nullptr, &camera}};
            // Binding 2 depends on the active output and is set on first use.
            device->updateDescriptorSets(writes, {});
        }
    }
    if (terrain && !atlas.buffer) {
        // Allocate the atlas exclusively for the native runtime. Only an
        // existing DS session can have these descriptor sets in flight.
        if (compositePipeline) {
            queue.waitIdle();
        }
        constexpr unsigned size = sizeof(Word) * (1536 * 256 + 2 * 512 * 512);
        atlas = buffer(size, Usage::eStorageBuffer, false);
        vk::DescriptorBufferInfo pixels(*atlas.buffer, 0, size);
        for (auto &slot : ring) {
            vk::WriteDescriptorSet update(slot.composite, 3, 0, 1, vk::DescriptorType::eStorageBuffer, nullptr,
                                          &pixels);
            device->updateDescriptorSets(update, {});
        }
        auto bake = device->createShaderModuleUnique({{}, sizeof(terrainAtlas), terrainAtlas});
        vk::PipelineShaderStageCreateInfo stage({}, Shader::eCompute, *bake, "main");
        atlasPipeline = device->createComputePipelineUnique(*cache, {{}, stage, *compositeLayout}).value;
    }
    auto select = [&](std::span<const Word> offscreen, std::span<const Word> window) {
        return swapchain ? window : offscreen;
    };
    auto code = actors    ? select(actorTerrain, windowActors)
                : terrain ? select(terrainShader, windowTerrain)
                          : select(compositor, windowScreens);
    auto shader = device->createShaderModuleUnique({{}, code.size_bytes(), code.data()});
    auto make = [&](unsigned resolution, bool wipe = false) {
        const uint32_t values[] = {resolution, wipe, stats.terrainThreads / 8, stats.nearMask};
        const vk::SpecializationMapEntry entries[] = {{0, 0, 4}, {1, 4, 4}, {2, 8, 4}, {3, 12, 4}};
        const vk::SpecializationInfo params(terrain ? 4u : 1u, entries, sizeof(values), values);
        vk::PipelineShaderStageCreateInfo stage({}, Shader::eCompute, *shader, "main", &params);
        return device->createComputePipelineUnique(*cache, {{}, stage, *compositeLayout}).value;
    };
    if (!terrain) {
        compositePipeline = make(scale);
        return;
    }
    for (auto *set : {&normal, &transition}) {
        bool wipe = set == &transition;
        if (actors) {
            set->combined = make(scale, wipe);
        } else {
            set->scenery = make(scale, wipe);
            if (swapchain && scale > 1) {
                set->background = make(1, wipe);
            }
        }
    }
}

// Decode palette and tile references on the GPU once per course. The
// mutable cell grid is deliberately separate, so hits and pickups never
// invalidate the atlas. Serialize replacement against prior camera reads.
void Vulkan::Impl::buildAtlas(Slot &slot) {
    auto cmd = slot.cmd;
    vk::MemoryBarrier order(Access::eShaderRead | Access::eShaderWrite, Access::eShaderWrite);
    cmd.pipelineBarrier(Stage::eComputeShader, Stage::eComputeShader, {}, order, {}, {});
    cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *atlasPipeline);
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *compositeLayout, 0, slot.composite, {});
    // Batches write disjoint rows and share both barriers. Terrain and
    // the dual-screen compositor use the same push constant range.
    static_assert(sizeof(AtlasDamage::Batch) == sizeof(SpriteDamage));
    atlasDamage.visit([&](const AtlasDamage::Batch &batch, unsigned count) {
        cmd.pushConstants(*compositeLayout, Shader::eCompute, 0, sizeof(batch), &batch);
        cmd.dispatch(AtlasDamage::width, count, 1);
        stats.atlasGroups += AtlasDamage::width * count;
        ++stats.atlasDispatches;
    });
    vk::MemoryBarrier ready(Access::eShaderWrite, Access::eShaderRead);
    cmd.pipelineBarrier(Stage::eComputeShader, Stage::eComputeShader, {}, ready, {}, {});
}

void Vulkan::Impl::makeReadable(Slot &slot) {
    auto cmd = slot.cmd;
    vk::ImageMemoryBarrier readable(Access::eColorAttachmentWrite, Access::eShaderRead, Layout::eColorAttachmentOptimal,
                                    Layout::eGeneral, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                                    *slot.output3D->color.image, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
    cmd.pipelineBarrier(Stage::eColorAttachmentOutput, Stage::eComputeShader | Stage::eFragmentShader, {}, {}, {},
                        readable);
}
void Vulkan::Impl::compose(Slot &slot) {
    auto cmd = slot.cmd;
    makeReadable(slot);
    cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *compositePipeline);
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *compositeLayout, 0, slot.composite, {});
    // The image in this slot can be several frames old. If only OAM changed,
    // redraw the old and new sprite locations over the retained background.
    SpriteDamage damage{0, 0, 256, 192};
    if (slot.secondaryVersion == secondaryVersion) {
        damage = SpriteDamage::between(slot.secondaryOam, previousOam[1]);
    }
    const bool secondary = damage.left < damage.right && damage.top < damage.bottom;
    unsigned extra = secondary ? (damage.bottom - damage.top + 7) / 8 : 0;
    cmd.pushConstants(*compositeLayout, Shader::eCompute, 0, sizeof(damage), &damage);
    cmd.dispatch(256 / 8, 192 / 8 + extra, 1);
}

void Vulkan::Impl::display(const Display &screen, const TilePages *tiles) {
    if (!compositePipeline) {
        initCompositor(false);
    }
    if (terrainLoaded) {
        // The course uses the same storage as the logical display.
        terrainLoaded = false;
        tiles = nullptr;
        ++secondaryVersion;
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (!haveOam || std::memcmp(&previousOam[i], screen.engine[i].oam, sizeof(previousOam[i])) != 0) {
            masks[i].build(screen.engine[i]);
            std::memcpy(&previousOam[i], screen.engine[i].oam, sizeof(previousOam[i]));
        }
    }
    haveOam = true;
    const auto bytes = std::as_bytes(std::span(&screen, 1));
    auto upload = [&](unsigned start, unsigned length) {
        return update(start, bytes.subspan(start, length), sizeof(screen), textureRegion);
    };
    upload(0, sizeof(Engine));
    // OAM differences are tracked against each slot rather than globally.
    bool changed = upload(sizeof(Engine), offsetof(Engine, oam));
    upload(sizeof(Engine) + offsetof(Engine, oam), sizeof(Engine::oam));
    changed |= upload(sizeof(Engine) + offsetof(Engine, bgExt), sizeof(Engine) - offsetof(Engine, bgExt));
    auto bank = [&](unsigned base, unsigned length) {
        if (!tiles) {
            return upload(base, length);
        }
        bool modified = false;
        for (unsigned offset = 0; offset < length; offset += pageSize) {
            if ((*tiles)[(base + offset - offsetof(Display, bgA)) / pageSize]) {
                modified |= upload(base + offset, pageSize);
            }
        }
        return modified;
    };
    bank(offsetof(Display, bgA), sizeof(screen.bgA));
    changed |= bank(offsetof(Display, bgB), sizeof(screen.bgB));
    bank(offsetof(Display, objA), sizeof(screen.objA));
    changed |= bank(offsetof(Display, objB), sizeof(screen.objB));
    changed |= upload(offsetof(Display, mainOnTop), sizeof(screen.mainOnTop));
    // A swapped secondary can contain 3D geometry, which changes independently.
    if (changed || !screen.mainOnTop) {
        ++secondaryVersion;
    }
    update(0, std::as_bytes(std::span(masks)), sizeof(masks), textureRegion + coverageOffset);
}

void Vulkan::Impl::record3D(Slot &slot, const Frame &f) {
    const bool packed = !f.polygons.empty();
    auto cmd = slot.cmd;
    auto channel = [&](unsigned shift) { return float((f.clearColor >> shift) & 31) / 31; };
    vk::ClearValue clear[] = {vk::ClearColorValue(std::array{channel(0), channel(5), channel(10), channel(16)}),
                              vk::ClearDepthStencilValue(f.clearDepth / 32767.f, 0)};
    cmd.beginRenderPass({*pass, *slot.output3D->framebuffer, {{0, 0}, extent}, clear}, vk::SubpassContents::eInline);
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, slot.graphics, {});
    constexpr vk::DeviceSize vertexOffset = vramSize;
    if (!packed) {
        cmd.bindVertexBuffers(0, *slot.upload.buffer, vertexOffset);
    }
    cmd.bindIndexBuffer(*slot.upload.buffer, vramSize + vertexBytes, vk::IndexType::eUint16);
    unsigned lastKey = ~0u, lastViewport = ~0u;
    for (auto &b : f.batches) {
        if (!b.count) {
            continue;
        }
        if (pipelineKey(b) != lastKey) {
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline(b, packed));
            lastKey = pipelineKey(b);
        }
        if (b.viewport != lastViewport) {
            unsigned x = b.viewport & 255, y = (b.viewport >> 8) & 255;
            unsigned right = (b.viewport >> 16) & 255, top = b.viewport >> 24;
            vk::Viewport vp(float(x * scale), float((191 - top) * scale), float((right + 1 - x) * scale),
                            float((top + 1 - y) * scale), 0, 1);
            cmd.setViewport(0, vp);
            lastViewport = b.viewport;
        }
        cmd.drawIndexed(b.count, 1, b.first, 0, 0);
    }
    cmd.endRenderPass();
}

void Vulkan::Impl::record(Slot &slot, const Frame &f, bool capture, bool dual, bool camera,
                          std::span<const Actor> actors) {
    bool direct = (dual || camera) && slot.output && slot.output->mapped;
    auto cmd = slot.cmd;
    bool firstUse = swapchain && (camera || dual) && !slot.lcdReady;
    cmd.begin({cmd == *slot.oneShot ? vk::CommandBufferUsageFlagBits::eOneTimeSubmit : vk::CommandBufferUsageFlags{}});
    if (queries) {
        cmd.resetQueryPool(*queries, slot.query, 3);
        cmd.writeTimestamp(Stage::eTopOfPipe, *queries, slot.query);
    }
    if (firstUse) {
        // Keep both LCDs in GENERAL so the next partial secondary pass
        // retains previous pixels and the presentation sampler can read them.
        vk::ImageMemoryBarrier initialize({}, Access::eShaderWrite, Layout::eUndefined, Layout::eGeneral,
                                          VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, slot.lcdImage,
                                          {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
        cmd.pipelineBarrier(Stage::eTopOfPipe, Stage::eComputeShader, {}, {}, {}, initialize);
    }
    uploadVram(slot);
    if (camera) {
        if (atlasDamage.pending()) {
            buildAtlas(slot);
            ++stats.atlasBuilds;
        }
        if (!actors.empty() && !slot.keepActors) {
            drawActors(slot, actors, slot.area);
        }
        if (slot.shading) {
            // One queue owns the retained plane. Finish earlier writes and
            // any sampling or capture reads before the next partial write.
            // Actor rasterization and the CPU upload ring stay independent.
            if (!firstUse) {
                vk::PipelineStageFlags prior = Stage::eComputeShader | Stage::eTransfer;
                if (swapchain) {
                    prior |= Stage::eFragmentShader;
                }
                vk::MemoryBarrier order(Access::eShaderWrite, Access::eShaderWrite);
                cmd.pipelineBarrier(prior, Stage::eComputeShader, {}, order, {}, {});
            }
            auto &set = slot.wiping ? transition : normal;
            auto shader = set.background && !capture ? *set.background : actors.empty() ? *set.scenery : *set.combined;
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, shader);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *compositeLayout, 0, slot.composite, {});
            cmd.dispatchIndirect(*slot.upload.buffer, dispatchOffset);
        }
    } else {
        record3D(slot, f);
    }
    if (dual) {
        compose(slot);
    }
    if (queries) {
        cmd.writeTimestamp(Stage::eBottomOfPipe, *queries, slot.query + 1);
    }
    if (capture && direct) {
        vk::MemoryBarrier visible(Access::eShaderWrite, Access::eHostRead);
        cmd.pipelineBarrier(Stage::eComputeShader, Stage::eHost, {}, visible, {}, {});
    } else if (capture) {
        if (dual || camera) {
            vk::MemoryBarrier readable(Access::eShaderWrite, Access::eTransferRead);
            cmd.pipelineBarrier(Stage::eComputeShader, Stage::eTransfer, {}, readable, {}, {});
            if (swapchain) {
                vk::BufferImageCopy copy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {},
                                         {extent.width, extent.height * (dual ? 2u : 1u), 1});
                cmd.copyImageToBuffer(slot.lcdImage, Layout::eGeneral, *slot.readback.buffer, copy);
            } else {
                vk::BufferCopy copy(0, 0, extent.width * extent.height * (dual ? 8 : 4));
                cmd.copyBuffer(*slot.output->buffer, *slot.readback.buffer, copy);
            }
        } else {
            vk::ImageMemoryBarrier toCopy(Access::eColorAttachmentWrite, Access::eTransferRead,
                                          Layout::eColorAttachmentOptimal, Layout::eTransferSrcOptimal,
                                          VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *slot.output3D->color.image,
                                          {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
            cmd.pipelineBarrier(Stage::eColorAttachmentOutput, Stage::eTransfer, {}, {}, {}, toCopy);
            vk::BufferImageCopy copy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {},
                                     {extent.width, extent.height, 1});
            cmd.copyImageToBuffer(*slot.output3D->color.image, Layout::eTransferSrcOptimal, *slot.readback.buffer,
                                  copy);
        }
        vk::MemoryBarrier toHost(Access::eTransferWrite, Access::eHostRead);
        cmd.pipelineBarrier(Stage::eTransfer, Stage::eHost, {}, toHost, {}, {});
    }
    cmd.end();
}

// A 32-column dispatch covers complete rows. A single column addresses
// individual tiles. Both use the same pipeline and recorded command.
bool Vulkan::Impl::prepareTiles(Slot &slot, const TerrainDamage &damage, const TerrainDamage &emptyForeground,
                                const TerrainScroll &scroll) {
    const auto &rows = damage.tiles;
    unsigned prefix = 0;
    while (prefix < rows.size() && rows[prefix] == ~0u) {
        ++prefix;
    }
    vk::DispatchIndirectCommand dispatch{32, prefix, 1};
    if (std::any_of(rows.begin() + prefix, rows.end(), [](auto bits) { return bits != 0; })) {
        TileList ids;
        auto *base = slot.upload.mapped + vramSize;
        auto &previous = slot.tileList.header;
        std::span<std::byte, sizeof(TileList)> mapped(base + listOffset, sizeof(TileList));
        auto list = damage.prepareUpload(ids, slot.tileList.cache);
        auto header = slot.tileList.cache.header();
        // The number of groups in runs and the band ends for single
        // tiles change independently. Compare against this slot's copy.
        for (unsigned i = 0; i < header.size(); ++i) {
            if (previous[i] != header[i]) {
                std::memcpy(base + windowBytes + i * sizeof(header[i]), &header[i], sizeof(header[i]));
                previous[i] = header[i];
                stats.terrainIdBytes += sizeof(header[i]);
            }
        }
        auto bytes = list.count - list.first;
        if (bytes) {
            std::memcpy(mapped.data() + list.first, ids.data() + list.first, bytes);
        }
        auto runStart = TerrainDamage::runOffset + list.firstRun;
        auto runs = list.runCount - list.firstRun;
        if (runs) {
            std::memcpy(mapped.data() + runStart, ids.data() + runStart, runs);
        }
        stats.terrainIdBytes += bytes + runs;
        dispatch = vk::DispatchIndirectCommand{1, list.groups(), 1};
    } else if (!prefix) {
        return false;
    }
    // Each half of a uniform vector holds two mask rows or four X
    // offsets. The two map origins remain independent four-byte words.
    auto *mapped = slot.upload.mapped + vramSize;
    const bool valid = slot.projectionValid;
    unsigned written = 0, checked = 0;
    auto update = [&](unsigned offset, auto &saved, const auto &next) {
        written += uploadBlocks(mapped + offset, saved, next, valid);
        checked += sizeof(next);
    };
    update(emptyOffset, slot.foreground.tiles, emptyForeground.tiles);
    auto project = [&](unsigned i) {
        auto origin = scroll.mapOrigin(i);
        update(topOffset + i * sizeof(origin), slot.origins[i], origin);
        // Initialize each slot after geometry. Uniform pans can then
        // leave its last mixed table intact until the layer needs it.
        if (!valid || !(origin & TerrainScroll::uniformOrigin)) {
            update(scrollOffset + i * sizeof(scroll.rows[i]), slot.offsets[i], scroll.rows[i]);
        }
    };
    project(0);
    project(1);
    if (stats.nearMask) {
        update(nearOffset, slot.emptyNear, scroll.emptyNear);
    }
    stats.terrainProjectionBytes += written;
    stats.reusedProjectionBytes += checked - written;
    slot.projectionValid = true;
    if (queries) {
        stats.emptyForegroundGroups += damage.countInside(emptyForeground.tiles);
        if (stats.nearMask) {
            stats.emptyNearGroups += damage.countInside(scroll.emptyNear);
        }
        for (unsigned i = 0; i < scroll.rows.size(); ++i) {
            // A uniform origin means every dispatched tile uses it.
            if (slot.origins[i] & TerrainScroll::uniformOrigin) {
                stats.projectedGroups[i] += dispatch.x * dispatch.y;
            } else {
                TerrainDamage projected;
                for (unsigned y = 0; y < rows.size(); ++y) {
                    projected.tiles[y] = scroll.rows[i][y] ? rows[y] : 0u;
                }
                stats.projectedGroups[i] += TerrainDamage::countTiles(projected.tiles);
            }
        }
    }
    // Depth stays one for the lifetime of this slot. Grid and list
    // dispatches can have the same height, even when the width changes.
    auto &saved = slot.terrainDispatch;
    auto *command = slot.upload.mapped + dispatchOffset;
    if (!saved.x) {
        std::memcpy(command, &dispatch, sizeof(dispatch));
        saved = dispatch;
        stats.terrainDispatchBytes += sizeof(dispatch);
    } else {
        if (saved.x != dispatch.x) {
            std::memcpy(command + offsetof(vk::DispatchIndirectCommand, x), &dispatch.x, sizeof(dispatch.x));
            saved.x = dispatch.x;
            stats.terrainDispatchBytes += sizeof(dispatch.x);
        }
        if (saved.y != dispatch.y) {
            std::memcpy(command + offsetof(vk::DispatchIndirectCommand, y), &dispatch.y, sizeof(dispatch.y));
            saved.y = dispatch.y;
            stats.terrainDispatchBytes += sizeof(dispatch.y);
        }
    }
    ++stats.terrainDispatches;
    stats.terrainGroups += dispatch.x * dispatch.y;
    return true;
}

void Vulkan::Impl::submit(const Frame &f, bool capture, bool dual, const TerrainPass *pass,
                          std::span<const Actor> actors, bool present) {
    const Camera *camera = pass ? &pass->camera : nullptr;
    const bool packed = !f.polygons.empty();
    if (packed && (!f.vertices.empty() || f.polygons.size() > 2048)) {
        throw std::invalid_argument("invalid polygon stream");
    }
    if (f.vertices.size_bytes() > vertexBytes || f.indices.size_bytes() > indexBytes) {
        throw std::length_error("G3 frame exceeds upload capacity");
    }
    for (const auto &b : f.batches) {
        auto v = b.viewport;
        if ((v & 255) > ((v >> 16) & 255) || ((v >> 8) & 255) > (v >> 24) || (v >> 24) >= 192) {
            throw std::invalid_argument("invalid G3 viewport");
        }
        if (b.faces < 1 || b.faces > 3 || b.format > 8 || b.first > f.indices.size() ||
            b.count > f.indices.size() - b.first) {
            throw std::invalid_argument("invalid G3 batch");
        }
    }
    const unsigned next = (current + 1) % slots;
    auto &slot = ring[next];
    wait(next);
    slot.cmd = *slot.oneShot;
    if (dual || camera) {
        prepareOutput(next, dual, capture);
    }
    bool direct = (dual || camera) && slot.output && slot.output->mapped;
    if (capture && !direct && !slot.readback.buffer) {
        slot.readback = buffer(extent.width * extent.height * 8, Usage::eTransferDst, true);
    }
    auto *dst = slot.upload.mapped + vramSize;
    bool reuse = false;
    TerrainDamage windowDamage;
    if (camera) {
        const auto &last = ring[current];
        bool reset =
            resetTerrain || atlasDamage.pending() || !last.terrain || (swapchain && (!present || !windowTracked));
        windowDamage = reset ? TerrainDamage::full() : pass->scenery;
        if (!reset) {
            for (unsigned i = 0; i < cellCount; ++i) {
                // Match the wrapped 512x256 cell map in terrain.comp.
                // Include the partially visible cell at either leading edge.
                unsigned cell = changedCells[i];
                auto mark = [&](const Camera &view) {
                    int x = int(((cell % 512) * 16 + 15 - view.x) & 8191) - 15;
                    int y = int(((cell / 512) * 16 + 15 - view.y) & 4095) - 15;
                    windowDamage.add(x, y, x + 16, y + 16);
                };
                mark(*camera);
                // A removed panel can leave pixels outside the new
                // footprint if the camera moved on the same tick.
                if (previousCamera.x != camera->x || previousCamera.y != camera->y) {
                    mark(previousCamera);
                }
            }
        }
        auto &output = *slot.output3D;
        // Shared color has one history. With rotating images the compositor
        // and the attachment can have two different previous draw lists.
        bool same = edits.compare(last.output3D->history.draws, actors);
        if (!sharedColor) {
            same = retainedPass ? targetEdits.compare(output.history.draws, actors)
                                : std::ranges::equal(actors, output.history.draws);
        }
        bool keep = same && !actors.empty();
        const auto *diff = sharedColor ? &edits : retainedPass ? &targetEdits : nullptr;
        bool reuseMask = diff && diff->repaintOnly();
        auto &nextProjection = keep || reuseMask ? output.history.projection : projected;
        std::optional<TerrainDamage> repaint;
        bool layered = normal.background && !capture;
        bool wiping = camera->wipePhase() != 0;
        // Check the full list before narrowing it to damaged actors.
        bool blend = !actors.empty() && (actors.back().effect == Actor::Effect::Water || actors.back().translucent);
        TerrainView view{*camera};
        if (wiping && camera->rotationStep()) {
            // Only the upload copy carries the inverse transform. Integer
            // camera coordinates use at most 13 bits. The high halves hold
            // signed 12-bit-fraction coefficients shared by the whole view.
            double angle = camera->rotationStep() * (std::numbers::pi / 128);
            view.camera.x |= std::uint32_t(std::lround(4096 * std::cos(angle))) << 16;
            view.camera.y |= std::uint32_t(std::lround(4096 * std::sin(angle))) << 16;
        }
        if (blend) {
            view.camera.options |= 1u << 7;
        }
        if (layered) {
            // Preserve counter priority even if an actor enters the counter area later.
            view.camera.options |= 1u << 30;
        }
        vk::Rect2D area{};
        bool clipped = false;
        Actor::Clip region{0, 0, 0, 0};
        // Culling or a partial repaint can shrink the submitted list.
        // History and tile damage still refer to the original ordering.
        auto list = actors;
        slot.partial = false;
        slot.keepActors = keep;
        if (keep) {
            ++stats.reusedActors;
            view.coverage = output.history.covered;
        } else {
            if (reuseMask) {
                ++stats.reusedActorMasks;
                view.coverage = output.history.covered;
            }
            region = prepareActors(slot, view, list, clipped, repaint, reuseMask);
            if (region.left == region.right) {
                actors = list = {};
            }
        }
        // Camera XY, frame/options and each pair of actor rows can
        // change independently. A shared image can reuse a pose from
        // another slot, so only a per-slot hit guarantees the same mask.
        unsigned written = keep && !sharedColor ? uploadBlocks(dst, slot.view.camera, view.camera, slot.terrain)
                                                : uploadBlocks(dst, slot.view, view, slot.terrain);
        stats.terrainViewBytes += written;
        stats.reusedViewBytes += sizeof(view) - written;
        // The same damage also restores vacated screen tiles. Only a
        // rotating attachment needs a separate comparison for the screen.
        auto sceneryDamage = windowDamage;
        if (sharedColor && repaint) {
            windowDamage.include(*repaint);
        } else if (!sharedColor || !keep) {
            edits.include(windowDamage, last.output3D->history, actors, nextProjection, view.coverage);
        }
        // Cell edits, moving actors and parallax can dirty tiles that
        // stayed black. Keep the actor attachment and its history intact
        // for reopening. Full redraws and target resets still shade all tiles.
        if (wiping && previousCamera.wipePhase() && !reset && !camera->rotationStep() &&
            !previousCamera.rotationStep() && pass->scenery.tiles != TerrainDamage::full().tiles) {
            WipeRegion before(previousCamera), now(*camera);
            now.trim(windowDamage, before);
            if (layered) {
                now.trim(sceneryDamage, before);
            }
        }
        // The collision overlay needs panel IDs even on transparent tiles.
        static constexpr TerrainDamage unknown{};
        bool shading = prepareTiles(slot, layered ? sceneryDamage : windowDamage,
                                    (camera->options & 1u) ? unknown : pass->emptyForeground, pass->scroll);
        if (slot.clear && !slot.keepActors && !actors.empty()) {
            // Only the clear draw sees the restricted mask. The window
            // and the image history still need all the retained tiles.
            if (slot.partial) {
                slot.clear->update(slot.upload.mapped, repaintActors.clearMask, stats);
                output.tileCount = 0;
            } else {
                slot.clear->update(slot.upload.mapped, view.coverage, stats);
                output.tileCount = slot.clear->tiles;
            }
        } else if (!keep && !reuseMask) {
            output.tileCount = 0;
        }
        if (layered && !actors.empty()) {
            // Preserve coverage for direct repaints. On tiled windows
            // the GPU selects the visible runs from the existing mask.
            if (sharedColor || !keep || slot.captured || slot.wiping != wiping || slot.blending != blend) {
                swapchain->setOverlay(next, view.coverage, wiping, blend);
            }
            if (!output.tileCount) {
                output.tileCount = TerrainDamage::countTiles(view.coverage.tiles);
            }
            ++stats.overlayFrames;
            stats.overlayTiles += output.tileCount;
        }
        // Transfers, layout initialization and direct indexed draws depend
        // on this submission. Never put those commands in the cache.
        slot.counted = false;
        ActorClear clear = slot.keepActors ? ActorClear(vk::Rect2D{})
                           : rowPass       ? ActorClear(vk::Rect2D({}, extent))
                           : slot.partial ? ActorClear(slot.area)
                                          : ActorClear(region, last.output3D->region, last.output3D->priorRegion, scale,
                                                       batching != ActorBatching::Fixed);
        unsigned draws = slot.keepActors ? 0u : unsigned(instanced ? actorRuns.size() : list.size());
        if (!endPage && !atlasDamage.pending() && (!swapchain || slot.lcdReady) && draws <= indirectLimit) {
            if (draws && !clipped && draws <= stats.actorBatchLimit) {
                // The recorded command knows only the upper bound. Publish
                // the live count and instances together after the slot fence.
                if (slot.actorUploads.count != draws) {
                    std::memcpy(slot.upload.mapped + countOffset, &draws, sizeof(draws));
                    slot.actorUploads.count = draws;
                    stats.actorUploadBytes += sizeof(draws);
                }
                draws = stats.actorBatchLimit;
                slot.counted = true;
                ++stats.countedActorPasses;
            }
            // A layered window uses the scenery pipeline even when
            // there are actors. The window pass composes them separately.
            TerrainCommands::Key key{
                draws, slot.keepActors && !layered, shading, wiping, capture, clipped, slot.partial, blend};
            auto select = [&](auto batch) {
                return slot.commands.select(*device, *pool, key, batch, clear, area, slot.cmd);
            };
            reuse = instanced ? select(std::span<const ActorRun>(actorRuns)) : select(list);
        } else {
            // A one-time recording cannot cover any later movement.
            // Keep the fixed comparison mode's historical clear area.
            area = batching == ActorBatching::Fixed ? clear.fresh() : clear.required;
        }
        if (!keep) {
            // The previous submission can use this same color target.
            // Save its unpadded bounds before replacing them.
            output.priorRegion = last.output3D->region;
            output.region = region;
            stats.actorHistoryWrites += output.history.replace(actors, view.coverage, nextProjection, diff);
        }
        slot.shading = shading;
        slot.wiping = wiping;
        slot.blending = blend;
        // Keep full coverage and draw history for the next frame, even
        // if this recording only touches a subset of the actor layer.
        actors = list;
        slot.area = area;
    } else {
        // Raw geometry and packed polygons share the actor upload range.
        slot.actorUploads.invalidate();
        if (packed) {
            std::memcpy(dst, f.polygons.data(), f.polygons.size_bytes());
        } else if (!f.vertices.empty()) {
            std::memcpy(dst, f.vertices.data(), f.vertices.size_bytes());
        }
        if (!f.indices.empty()) {
            std::memcpy(dst + vertexBytes, f.indices.data(), f.indices.size_bytes());
        }
    }

    if (camera && !actors.empty() && !slot.keepActors) {
        ++stats.actorPasses;
        if (rowPass) {
            ++stats.rowClears;
            const auto &coverage = slot.output3D->history.covered;
            unsigned tiles;
            if (auto &clear = slot.clear) {
                stats.clearInstances += clear->count;
                tiles = clear->tiles;
            } else {
                stats.clearInstances += coverage.tiles.size() * stats.clearSpansPerRow;
                tiles = clearedTiles(coverage, stats.clearSpansPerRow);
            }
            stats.actorPixels += tiles * 64 * scale * scale;
        } else {
            stats.actorPixels += pixelsIn(slot.area);
        }
    }
    if (reuse) {
        ++stats.reusedCommands;
    } else {
        record(slot, f, capture, dual, camera != nullptr, actors);
    }
    auto source = normal.background && !actors.empty() ? Scanout::Layers : Scanout::Terrain;
    bool batched =
        present && swapchain->draw(next, source, false, false, slot.cmd, windowDamage, queries.get(), slot.query + 2);
    if (batched) {
        stats.partialPresents += swapchain->partial();
        stats.comparedWindows += swapchain->compared();
        stats.windowPixels += swapchain->drawnPixels();
        ++stats.batchedPresents;
    } else {
        // A zero-sized or out-of-date window must still execute pending
        // terrain uploads. Keep the resulting image available for repaint.
        device->resetFences(*slot.fence);
        queue.submit(vk::SubmitInfo({}, {}, slot.cmd), *slot.fence);
        slot.pending = true;
    }
    dirty.reset();
    firstPage = dirty.size();
    endPage = cellCount = 0;
    resetTerrain = false;
    if (queries) {
        // The timestamp pair is read when this slot retires, after the
        // next room may already have replaced the current terrain.
        slot.builtAtlas = camera && atlasDamage.pending();
        slot.queryCount = batched ? 3u : 2u;
    }
    if (camera) {
        previousCamera = *camera;
        atlasDamage.clear();
    }
    if (dual) {
        slot.secondaryVersion = secondaryVersion;
        std::memcpy(slot.secondaryOam, previousOam[1], sizeof(slot.secondaryOam));
    }
    if (swapchain && (dual || camera)) {
        slot.lcdReady = true;
    }
    slot.dual = dual;
    if (!camera) {
        // A geometry pass replaces the image even when the submitting
        // slot had no terrain commands. Its upload range is also reused.
        slot.output3D->history.draws.clear();
        if (slot.terrain) {
            if (swapchain) {
                swapchain->invalidateWork(next);
            }
            slot.tileList = {};
            slot.projectionValid = false;
        }
    }
    slot.terrain = camera != nullptr;
    windowTracked = present;
    slot.captured = capture;
    current = next;
}

Vulkan::Vulkan(unsigned scale, bool timestamps, Surface *window, DevicePreference preference, WindowTileMode mode,
               ColorBuffering color, ActorBatching batching, TerrainThreads threads, ActorClears clears, NearMask mask,
               ActorVertices vertices)
    : impl(
          std::make_unique<Impl>(scale, timestamps, window, preference, mode, color, batching, threads, clears, mask)) {
    if (vertices == ActorVertices::Compact) {
        impl->requestedMesh = Impl::Mesh::Compact;
    } else if (vertices == ActorVertices::Shared ||
               (vertices == ActorVertices::Auto && impl->properties.deviceType != vk::PhysicalDeviceType::eCpu)) {
        impl->requestedMesh = Impl::Mesh::Shared;
    }
}
Vulkan::~Vulkan() = default;
std::string_view Vulkan::deviceName() const {
    return impl->properties.deviceName.data();
}
void Vulkan::writeTexture(unsigned offset, std::span<const std::byte> data) {
    if (impl->update(offset, data, textureSize, 0) && impl->meshes.buffer) {
        impl->invalidateActors();
    }
}
void Vulkan::writePalette(unsigned offset, std::span<const std::byte> data) {
    if (impl->update(offset, data, paletteSize, textureSize) && impl->meshes.buffer) {
        impl->invalidateActors();
    }
}
void Vulkan::submit(const Frame &frame, bool capture) {
    impl->submit(frame, capture);
}
void Vulkan::submitScreens(const Frame &frame, const Display &screen, bool capture, const TilePages *tiles) {
    impl->display(screen, tiles);
    impl->submit(frame, capture, true);
}
void Vulkan::loadTerrain(const Terrain &terrain, AtlasUpdate update) {
    auto &v = *impl;
    if (!v.normal.scenery) {
        v.initCompositor(true);
    }
    // Switching views may only change cells, flags or scroll state. Only
    // the graphics, palettes and maps preceding cells feed the atlas pass.
    auto bytes = std::as_bytes(std::span(&terrain, 1));
    constexpr auto prefix = offsetof(Terrain, cells);
    auto kind = v.terrainLoaded && update == AtlasUpdate::ChangedRows ? Impl::Write::Room : Impl::Write::Ordinary;
    auto previous = v.shadow.data() + textureRegion;
    if (!v.terrainLoaded || std::memcmp(previous, bytes.data(), prefix)) {
        if (!v.terrainLoaded || update == AtlasUpdate::Full) {
            // The first load and a return from DS display share no valid history.
            v.atlasDamage.full();
        } else {
            v.atlasDamage.include(previous, terrain);
        }
        v.update(0, bytes.first(prefix), sizeof(terrain), textureRegion, kind);
    }
    v.update(prefix, bytes.subspan(prefix), sizeof(terrain), textureRegion, kind);
    v.terrainLoaded = true;
}
void Vulkan::updateCell(unsigned column, unsigned row, std::uint16_t value) {
    if (!impl->terrainLoaded || column >= 512 || row >= 256) {
        throw std::out_of_range("invalid terrain update");
    }
    auto cell = row * 512 + column;
    auto offset = offsetof(Terrain, cells) + cell * sizeof(value);
    auto &v = *impl;
    if (v.update(offset, std::as_bytes(std::span(&value, 1)), sizeof(Terrain), textureRegion, Impl::Write::Cell) &&
        !v.resetTerrain) {
        if (v.cellCount == v.changedCells.size()) {
            v.resetTerrain = true;
        } else {
            v.changedCells[v.cellCount++] = cell;
        }
    }
}

void Vulkan::loadActors(std::span<const Vertex> vertices, std::span<const Index> indices,
                        std::span<const ActorPose> poses) {
    // Native actor banks are allocated to size. Only a single pose has
    // the 16-bit index limit of a DS geometry frame.
    constexpr size_t maxBytes = std::numeric_limits<unsigned>::max() - 3;
    if (vertices.size_bytes() > maxBytes || indices.size_bytes() > maxBytes - vertices.size_bytes()) {
        throw std::invalid_argument("invalid actor meshes");
    }
    ActorCoverage bounds(vertices, indices, poses);
    auto &v = *impl;
    if (v.retainedPass || v.batching == ActorBatching::Auto) {
        v.repaintActors.draws.reserve(ActorUploads::capacity);
    }
    if (v.instanced) {
        v.actorRuns.reserve(ActorUploads::capacity);
    }
    if (!v.normal.combined) {
        v.initCompositor(true, true);
    }
    std::optional<ActorVertexTable> table;
    std::optional<CompactActorVertexTable> compact;
    if (v.requestedMesh == Impl::Mesh::Compact) {
        compact = CompactActorVertexTable::pack(vertices);
    } else if (v.requestedMesh == Impl::Mesh::Shared) {
        table = ActorVertexTable::pack(vertices);
    }
    auto mesh = table || compact ? v.requestedMesh : Impl::Mesh::Direct;
    bool shared = mesh != Impl::Mesh::Direct;
    if (shared && !v.actorSet) {
        v.actorSet = v.device->allocateDescriptorSets({*v.descriptorPool, *v.setLayout}).front();
    }
    v.pipeline({0, 0, 0, 3, false, true, false}, false, true, mesh);
    if (v.rowPass && !v.rowPipeline) {
        v.initRowClear();
    }
    // Prefer a single coherent device-local allocation on shared-memory
    // hardware. The first queue submission makes the host writes visible.
    const unsigned vertexOffset = compact ? compact->tableBytes() : table ? table->tableBytes() : 0;
    const unsigned indexOffset = compact ? compact->sizeBytes() : table ? table->sizeBytes() : vertices.size_bytes();
    const unsigned size = (indexOffset + indices.size_bytes() + 3) & ~3u;
    auto usage = Usage::eTransferDst | Usage::eVertexBuffer | Usage::eIndexBuffer;
    if (shared) {
        usage |= Usage::eStorageBuffer;
    }
    auto meshes = v.buffer(size, usage, false, true);
    auto write = [&](std::byte *dst) {
        auto writeTable = [&](const auto &packed) {
            std::memcpy(dst, packed.attributes.data(), vertexOffset);
            for (size_t i = 0; i < vertices.size(); ++i) {
                auto point = packed.point(i, vertices[i]);
                std::memcpy(dst + vertexOffset + i * sizeof(point), point.data(), sizeof(point));
            }
        };
        if (compact) {
            writeTable(*compact);
        } else if (table) {
            writeTable(*table);
        } else {
            std::memcpy(dst, vertices.data(), vertices.size_bytes());
        }
        std::memcpy(dst + indexOffset, indices.data(), indices.size_bytes());
    };
    if (meshes.mapped) {
        write(meshes.mapped);
        v.device->unmapMemory(*meshes.memory);
        meshes.mapped = nullptr;
        if (v.meshes.buffer) {
            // In-flight command buffers may still read the old meshes.
            v.queue.waitIdle();
        }
    } else {
        auto data = v.buffer(size, Usage::eTransferSrc, true);
        write(data.mapped);
        auto cmd =
            std::move(v.device->allocateCommandBuffersUnique({*v.pool, vk::CommandBufferLevel::ePrimary, 1}).front());
        cmd->begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
        cmd->copyBuffer(*data.buffer, *meshes.buffer, vk::BufferCopy(0, 0, size));
        vk::MemoryBarrier visible(Access::eTransferWrite, Access::eVertexAttributeRead | Access::eIndexRead);
        vk::PipelineStageFlags stages = Stage::eVertexInput;
        if (shared) {
            stages |= Stage::eVertexShader;
            visible.dstAccessMask |= Access::eShaderRead;
        }
        cmd->pipelineBarrier(Stage::eTransfer, stages, {}, visible, {}, {});
        cmd->end();
        v.queue.submit(vk::SubmitInfo({}, {}, *cmd));
        v.queue.waitIdle();
    }
    for (auto &slot : v.ring) {
        slot.commands.invalidate();
    }
    v.invalidateActors();
    std::swap(v.meshes, meshes);
    v.activeMesh = mesh;
    v.meshVertexOffset = vertexOffset;
    v.meshIndexOffset = indexOffset;
    if (shared) {
        vk::DescriptorBufferInfo textures(*v.vram.buffer, 0, vramSize);
        vk::DescriptorBufferInfo attributes(*v.meshes.buffer, 0, vertexOffset);
        constexpr auto ssbo = vk::DescriptorType::eStorageBuffer;
        vk::WriteDescriptorSet writes[] = {{v.actorSet, 0, 0, 1, ssbo, nullptr, &textures},
                                           {v.actorSet, 1, 0, 1, ssbo, nullptr, &attributes}};
        v.device->updateDescriptorSets(writes, {});
    }
    v.stats.actorVertexCount = vertices.size();
    v.stats.actorTableBytes = vertexOffset;
    v.stats.actorIndexBytes = indices.size_bytes();
    v.stats.actorMeshBytes = indexOffset + indices.size_bytes();
    v.bounds = std::move(bounds);
}

Actor::Clip Vulkan::Impl::prepareActors(Slot &slot, TerrainView &view, std::span<const Actor> &list, bool &clipped,
                                        std::optional<TerrainDamage> &repaint, bool reuseMask) {
    auto actors = list;
    const auto &previous = ring[current].output3D->history.projection;
    auto reused = reuseMask ? unsigned(actors.size()) : edits.matches + edits.repaints;
    stats.reusedActorBounds += reused;
    stats.actorProjections += actors.size() - reused;
    Actor::Clip scissor{};
    auto project = [&](auto visit) {
        auto reuse = [&](unsigned i) {
            return reused ? edits.lookup(previous, i, unsigned(actors.size())) : ActorCoverage::Cached{};
        };
        const auto &diff = sharedColor ? edits : targetEdits;
        // When all actors move, emit instances as they are projected.
        bool retain = retainedPass && diff.canRetain();
        if (!retain && !reuseMask) {
            return bounds.project(view.coverage.tiles, actors, visit, reuse, &projected);
        }
        // A palette change or lava phase can reuse the entire image's
        // tile mask and clipped strips, including invisible draws.
        const auto &saved = slot.output3D->history;
        const auto &next = reuseMask ? saved.projection : projected;
        auto region = reuseMask ? slot.output3D->region
                                : bounds.project(view.coverage.tiles, actors, [](const Actor &, bool) {}, reuse, &projected);
        if (region.left == region.right) {
            return region;
        }
        if (retain) {
            diff.include(repaint.emplace(), saved, actors, next, view.coverage);
            auto mode = rectangles ? repaintActors.selectRectangles(view.coverage, *repaint, region, actors, next, diff)
                                   : repaintActors.select(view.coverage, *repaint, region, actors, next);
            stats.culledActors += repaintActors.culled;
            stats.retainedActors += repaintActors.retained;
            if (mode == ActorRepaint::Reuse) {
                slot.keepActors = true;
                ++stats.reusedActors;
                actors = {};
            } else if (mode == ActorRepaint::Partial) {
                slot.partial = true;
                ++stats.partialActorPasses;
                if (!rectangles) {
                    scissor = repaintActors.box;
                    slot.area = renderArea(scissor, scale, 8);
                }
                actors = list = repaintActors.draws;
            }
        }
        for (unsigned i = 0; i < actors.size(); ++i) {
            visit(actors[i], slot.partial || !next[i].empty());
        }
        return region;
    };
    auto &uploads = slot.actorUploads;
    unsigned bytes = 0;
    if (!instanced) {
        bool hidden = false;
        auto region = project([&](const Actor &, bool visible) { hidden |= !visible; });
        if (region.left == region.right) {
            stats.culledActors += actors.size();
            return region;
        }
        // Partial redraws already contain only visible draws. For full
        // passes, copy only when the projection actually removed a mesh.
        if (hidden && batching == ActorBatching::Auto) {
            const auto &next = reuseMask ? slot.output3D->history.projection : projected;
            auto &visible = repaintActors.draws;
            visible.clear();
            for (unsigned i = 0; i < actors.size(); ++i) {
                if (!next[i].empty()) {
                    visible.push_back(actors[i]);
                }
            }
            stats.culledActors += actors.size() - visible.size();
            actors = list = visible;
        }
        for (unsigned i = 0; i < actors.size(); ++i) {
            const auto &a = actors[i];
            clipped |= a.clip != scissor;
            auto *dst = slot.upload.mapped + actorOffset + i * sizeof(ActorCommand);
            if (actors.size() <= indirectLimit) {
                bytes += uploads.writeDraw(dst, i, {a.count, 1, a.first, bounds.baseVertex(a), i});
            }
            bytes += uploads.writeInstance(dst + offsetof(ActorCommand, instance), i, attributes(a));
        }
        stats.actorUploadBytes += bytes;
        stats.actorInstances += actors.size();
        stats.actorDraws += actors.size();
        return region;
    }
    actorRuns.clear();
    unsigned instances = 0;
    auto region = project([&](const Actor &a, bool visible) {
        if (!visible) {
            return;
        }
        // Only adjacent draws with identical geometry and scissors
        // can share a draw. The shader reads the transform, palette
        // and animation flags independently for every instance.
        int base = bounds.baseVertex(a);
        auto matches = [&](const ActorRun &prev) {
            return prev.draw.firstIndex == a.first && prev.draw.indexCount == a.count &&
                   prev.draw.vertexOffset == base && prev.clip == a.clip;
        };
        if (!actorRuns.empty() && matches(actorRuns.back())) {
            ++actorRuns.back().draw.instanceCount;
        } else {
            clipped |= a.clip != scissor;
            actorRuns.push_back({{a.count, 1, a.first, base, instances}, a.clip});
        }
        auto *dst = slot.upload.mapped + instanceOffset + instances * sizeof(ActorInstance);
        bytes += uploads.writeInstance(dst, instances, attributes(a));
        ++instances;
    });
    // Write each finished command once. The direct path records from
    // the same runs and needs only the instance stream on the device.
    if (actorRuns.size() <= indirectLimit) {
        for (unsigned i = 0; i < actorRuns.size(); ++i) {
            auto *dst = slot.upload.mapped + actorOffset + i * sizeof(ActorDraw);
            bytes += uploads.writeDraw(dst, i, actorRuns[i].draw);
        }
    }
    stats.actorUploadBytes += bytes;
    stats.culledActors += actors.size() - instances;
    stats.actorInstances += instances;
    stats.actorDraws += actorRuns.size();
    return region;
}

void Vulkan::Impl::drawActors(Slot &slot, std::span<const Actor> actors, vk::Rect2D area) {
    auto cmd = slot.cmd;
    vk::ClearValue clear[] = {vk::ClearColorValue(std::array<float, 4>{}), vk::ClearDepthStencilValue(1, 0)};
    auto renderPass = slot.partial ? *retainedPass : rowPass ? *rowPass : *pass;
    cmd.beginRenderPass({renderPass, *slot.output3D->framebuffer, area, clear}, vk::SubpassContents::eInline);
    cmd.setViewport(0, vk::Viewport(0, 0, float(extent.width), float(extent.height), 0, 1));
    bool shared = activeMesh != Mesh::Direct;
    if (!shared || stats.clearSpansPerRow == 4) {
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, slot.graphics, {});
    }
    if (rowPass) {
        // Spans reads binding 1 directly. Rows uses one word per instance.
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *rowPipeline);
        cmd.setScissor(0, area);
        if (auto &clear = slot.clear) {
            cmd.bindVertexBuffers(0, *slot.upload.buffer,
                                  vk::DeviceSize(clear->offset + sizeof(vk::DrawIndirectCommand)));
            cmd.drawIndirect(*slot.upload.buffer, clear->offset, 1, sizeof(vk::DrawIndirectCommand));
        } else {
            if (stats.clearSpansPerRow == 1) {
                cmd.bindVertexBuffers(0, *slot.upload.buffer,
                                      vk::DeviceSize(vramSize + offsetof(TerrainView, coverage)));
            }
            cmd.draw(4, slot.output3D->history.covered.tiles.size() * stats.clearSpansPerRow, 0, 0);
        }
    }
    if (shared) {
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *layout, 0, actorSet, {});
    }
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,
                     slot.blending ? pipeline({0, 0, 0, 3, true, true, false}, false, true, activeMesh)
                                   : *actorPipelines[unsigned(activeMesh)]);
    cmd.bindVertexBuffers(0, *meshes.buffer, meshVertexOffset);
    cmd.bindIndexBuffer(*meshes.buffer, meshIndexOffset, vk::IndexType::eUint16);
    auto offset = instanced ? instanceOffset : actorOffset + offsetof(ActorCommand, instance);
    cmd.bindVertexBuffers(1, *slot.upload.buffer, vk::DeviceSize(offset));
    if (slot.counted) {
        cmd.setScissor(0, slot.partial ? area : vk::Rect2D({}, extent));
        drawCount(cmd, *slot.upload.buffer, actorOffset, *slot.upload.buffer, countOffset, stats.actorBatchLimit,
                  instanced ? sizeof(ActorDraw) : sizeof(ActorCommand));
    } else if (instanced) {
        drawFixedBatches(slot, std::span<const ActorRun>(actorRuns));
    } else {
        drawFixedBatches(slot, actors);
    }
    cmd.endRenderPass();
    makeReadable(slot);
}

template <class T> void Vulkan::Impl::drawFixedBatches(Slot &slot, std::span<const T> actors) {
    auto cmd = slot.cmd;
    // A pipe clips just the entering actor. Keep adjacent draws with
    // identical scissors in one indirect batch and preserve depth order.
    for (unsigned first = 0; first < actors.size();) {
        auto c = actors[first].clip;
        unsigned end = first + 1;
        while (end < actors.size() && actors[end].clip == c) {
            ++end;
        }
        if (c.left < c.right && c.top < c.bottom) {
            vk::Rect2D scissor({int(c.left * scale), int(c.top * scale)},
                               {unsigned((c.right - c.left) * scale), unsigned((c.bottom - c.top) * scale)});
            cmd.setScissor(0, scissor);
            if (actors.size() <= indirectLimit) {
                constexpr unsigned stride = std::is_same_v<T, Actor> ? sizeof(ActorCommand) : sizeof(ActorDraw);
                cmd.drawIndexedIndirect(*slot.upload.buffer, actorOffset + first * stride, end - first, stride);
            } else {
                // Vulkan 1.1 allows devices without multi-draw or indirect firstInstance.
                for (unsigned i = first; i < end; ++i) {
                    if constexpr (std::is_same_v<T, Actor>) {
                        const auto &a = actors[i];
                        cmd.drawIndexed(a.count, 1, a.first, bounds.baseVertex(a), i);
                    } else {
                        const auto &draw = actors[i].draw;
                        cmd.drawIndexed(draw.indexCount, draw.instanceCount, draw.firstIndex, draw.vertexOffset,
                                        draw.firstInstance);
                    }
                }
            }
        }
        first = end;
    }
}

TerrainStats Vulkan::terrainStats() const {
    auto stats = impl->stats;
    if (impl->swapchain) {
        impl->swapchain->windowStats(stats);
    }
    return stats;
}

void Vulkan::startTerrain(const Camera &camera, std::span<const Actor> actors, bool transitions) {
    bool software = impl->properties.deviceType == vk::PhysicalDeviceType::eCpu;
    if (software && transitions) {
        // Mesa can defer compilation until a pipeline's first dispatch.
        // A pipe hides the player, wipes the scenery, then reveals actors.
        // Request one tile per variant. Actor damage still applies, and
        // the full scene below overwrites all of these offscreen draws.
        TerrainDamage tile;
        tile.tiles[0] = 1;
        if (!impl->normal.background) {
            submitTerrain(camera, false, {}, tile);
        }
        auto wipe = camera;
        wipe.setWipe(false, 2);
        submitTerrain(wipe, false, {}, tile);
        // A layered window uses one background pipeline either way.
        if (!impl->normal.background && !actors.empty()) {
            submitTerrain(wipe, false, actors, tile);
        }
    }
    if (!impl->swapchain) {
        submitTerrain(camera, false, actors);
        return;
    }
    presentTerrain(camera, actors);
    if (software) {
        // The tile comparison pipeline first runs on a recycled image.
        // Show the same scene with no new damage until then, bounded
        // even if a resize invalidates the swapchain during startup.
        auto &window = *impl->swapchain;
        for (auto left = window.terrainWarmupLimit(); left && !window.compared(); --left) {
            presentTerrain(camera, actors, TerrainDamage{});
        }
    }
}

void Vulkan::submitTerrain(const Camera &camera, bool capture, std::span<const Actor> actors,
                           const TerrainDamage &scenery, const TerrainDamage &emptyForeground,
                           const TerrainScroll &scroll) {
    impl->terrain({camera, scenery, emptyForeground, scroll}, actors, capture, false);
}
void Vulkan::presentTerrain(const Camera &camera, std::span<const Actor> actors, unsigned changedRows,
                            unsigned sceneryRows) {
    if (!changedRows || changedRows > 192 || sceneryRows > 192) {
        throw std::invalid_argument("invalid window update height");
    }
    TerrainDamage damage;
    damage.add(0, 0, 256, std::min(changedRows, sceneryRows));
    presentTerrain(camera, actors, damage);
}
void Vulkan::presentTerrain(const Camera &camera, std::span<const Actor> actors, const TerrainDamage &scenery,
                            const TerrainDamage &emptyForeground, const TerrainScroll &scroll) {
    if (!impl->swapchain) {
        throw std::logic_error("Vulkan window unavailable");
    }
    impl->terrain({camera, scenery, emptyForeground, scroll}, actors, false, true);
}
void Vulkan::Impl::terrain(const TerrainPass &pass, std::span<const Actor> actors, bool capture, bool present) {
    if (!terrainLoaded) {
        throw std::logic_error("load terrain before submitting a camera");
    }
    if (actors.size() > maxActors) {
        throw std::length_error("Actor list exceeds frame upload capacity");
    }
    for (auto &a : actors) {
        if (!std::isfinite(a.anchor[0]) || !std::isfinite(a.anchor[1]) || !std::isfinite(a.anchor[2]) ||
            !std::isfinite(a.scaleY) || !bounds.valid(a) || a.clip.left < 0 || a.clip.top < 0 || a.clip.right > 256 ||
            a.clip.bottom > 192 || a.clip.left > a.clip.right || a.clip.top > a.clip.bottom) {
            throw std::invalid_argument("invalid actor draw");
        }
    }
    submit({}, capture, false, &pass, actors, present);
}
void Vulkan::present(bool dual, bool bottom, const Word *topPixels, const Word *bottomPixels) {
    auto &v = *impl;
    if (!v.swapchain) {
        throw std::logic_error("Vulkan window unavailable");
    }
    unsigned index = v.current;
    if (topPixels && bottomPixels) {
        // A capture-dependent frame used the DS software renderer. The
        // fragment shader consumes its native BGRA planes without scaling or
        // swizzling them on the CPU. The previous GPU output stays cached.
        index = (index + 1) % slots;
        auto &slot = v.ring[index];
        v.wait(index);
        constexpr auto bytes = 256 * 192 * sizeof(Word);
        if (dual || !bottom) {
            std::memcpy(slot.upload.mapped, topPixels, bytes);
        }
        if (dual || bottom) {
            std::memcpy(slot.upload.mapped + bytes, bottomPixels, bytes);
        }
        v.swapchain->draw(index, Scanout::Software, dual, bottom);
    } else {
        auto &slot = v.ring[index];
        if (!slot.dual && !(slot.terrain && !dual && !bottom)) {
            throw std::logic_error("No composed frame to present");
        }
        auto source = slot.dual                                                                     ? Scanout::Screens
                      : v.normal.background && !slot.captured && !slot.output3D->history.draws.empty() ? Scanout::Layers
                                                                                                    : Scanout::Terrain;
        v.swapchain->draw(index, source, dual, bottom);
    }
}
double Vulkan::wait() {
    for (unsigned i = 0; i < slots; ++i) {
        impl->wait(i);
    }
    double us = impl->timedFrames ? impl->totalUs / impl->timedFrames : 0;
    impl->totalUs = 0;
    impl->timedFrames = 0;
    return us;
}
std::span<const std::byte> Vulkan::pixels() {
    auto &slot = impl->ring[impl->current];
    if (!slot.captured) {
        throw std::logic_error("submit with capture enabled before pixels()");
    }
    impl->wait(impl->current);
    auto *pixels =
        (slot.dual || slot.terrain) && slot.output && slot.output->mapped ? slot.output->mapped : slot.readback.mapped;
    return {pixels, impl->extent.width * impl->extent.height * 4u};
}
std::span<const std::byte> Vulkan::secondaryPixels() {
    auto &slot = impl->ring[impl->current];
    if (!slot.dual) {
        throw std::logic_error("no secondary surface for G3-only submissions");
    }
    auto primary = pixels();
    return {primary.data() + primary.size(), primary.size()};
}

} // namespace g3
