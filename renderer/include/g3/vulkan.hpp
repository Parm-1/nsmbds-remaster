#pragma once

#include "actors.hpp"
#include "display.hpp"
#include "terrain.hpp"
#include <array>
#include <bitset>
#include <memory>
#include <string_view>

namespace g3 {
struct Surface;
// Optional live VRAM change mask. Indices are 4 KiB pages relative to
// Display::bgA, covering both BG and both OBJ banks in layout order.
constexpr unsigned tilePageSize = 4096;
using TilePages = std::bitset<(offsetof(Display, mainOnTop) - offsetof(Display, bgA)) / tilePageSize>;

enum class DevicePreference { Performance, LowPower };
// Split permits a second background rectangle per tile on aligned
// windows at 1080p and above. Auto and On use one rectangle per tile.
enum class WindowTileMode { Auto, On, Off, Joined, Split };
// The standalone player can keep one actor image across all upload slots.
// Independent color images allow the DS path to overlap multiple 3D frames.
enum class ColorBuffering { PerSlot, Shared };
// Auto culls clipped meshes and uses GPU draw counts where available.
// Instanced additionally packs consecutive compatible draws together.
enum class ActorBatching { Fixed, Auto, Instanced };
// Shared uses a lossless attribute table if it fits and saves space.
// Auto keeps direct vertex fetches on software Vulkan devices.
enum class ActorVertices { Auto, Direct, Shared, Compact };
// Bounds uses attachment clears. Rows and Spans use one instanced draw
// with one or four independent strips per tile row, respectively.
// Retained preserves color outside a tile-aligned update rectangle.
// Rectangles joins matching runs across adjacent rows in an indirect draw.
// RetainedRectangles can preserve stationary actors between disjoint edits.
enum class ActorClears { Bounds, Rows, Spans, Retained, Rectangles, RetainedRectangles };
// Keep the 8x8 tile grid fixed. Paired lanes shade two pixels in one row.
enum class TerrainThreads { Auto, Paired, Single };
// Auto skips transparent near tiles on GPU devices. CPU drivers keep
// direct sampling unless explicitly selected for a comparison.
enum class NearMask { Auto, On, Off };
// Full refreshes the entire atlas when the resident graphics change.
// Identical graphics and cell-only updates skip the bake in both modes.
enum class AtlasUpdate { ChangedRows, Full };
struct TerrainStats {
    unsigned terrainThreads = 0;
    bool nearMask = false;
    unsigned actorBatchLimit = 0;
    // Resident actor bank, excluding allocation padding. A zero table
    // size means the vertex stream uses the direct layout.
    unsigned actorVertexCount = 0, actorTableBytes = 0, actorIndexBytes = 0, actorMeshBytes = 0;
    unsigned clearSpansPerRow = 0;
    bool actorRetention = false;
    // Visible actors left in the attachment, including passes skipped
    // when the only edits are outside the remaining coverage.
    std::uint64_t retainedActors = 0, partialActorPasses = 0;
    std::uint64_t countedActorPasses = 0;
    std::uint64_t colorBytes = 0; // Bound color attachment memory, excluding the LCD and depth.
    std::uint64_t reusedCommands = 0;
    std::uint64_t reusedActors = 0;
    // Cleared scaled pixels, including replayed commands. Cached poses
    // issue no clear. Clear draws are separate from geometry draws.
    std::uint64_t actorPasses = 0, actorPixels = 0, rowClears = 0;
    std::uint64_t clearInstances = 0, clearUploadBytes = 0, clearCountWrites = 0, reusedClearLists = 0;
    std::uint64_t actorDraws = 0, actorInstances = 0, culledActors = 0;
    // Actor records copied into the CPU history of the target image.
    std::uint64_t actorHistoryWrites = 0;
    // Color-only changes that reused all actor strips and the tile mask.
    std::uint64_t reusedActorMasks = 0;
    // Bytes written to mapped draw, instance and indirect count buffers.
    std::uint64_t actorUploadBytes = 0;
    // Per-draw CPU work on actor image misses, including offscreen draws.
    std::uint64_t actorProjections = 0, reusedActorBounds = 0;
    // An atlas dispatch can combine four disjoint runs of eight-pixel rows.
    std::uint64_t atlasBuilds = 0, atlasDispatches = 0, atlasGroups = 0;
    // Staged VRAM transfers and the same edits rounded out to whole pages.
    std::uint64_t vramUploadBytes = 0, vramPageBytes = 0;
    std::uint64_t terrainGroups = 0, terrainIdBytes = 0;
    // Terrain compute commands and host writes to their indirect dimensions.
    std::uint64_t terrainDispatches = 0, terrainDispatchBytes = 0;
    // Camera and 24 rows of actor coverage, counted separately from scrolling.
    std::uint64_t terrainViewBytes = 0, reusedViewBytes = 0;
    std::uint64_t terrainProjectionBytes = 0, reusedProjectionBytes = 0;
    // Timed runs only. Tiles that can skip each layer's lookups.
    std::uint64_t emptyForegroundGroups = 0, emptyNearGroups = 0;
    // Tile rows with a precomputed scroll offset, counted per dispatched tile.
    std::array<std::uint64_t, 2> projectedGroups{};
    std::uint64_t batchedPresents = 0;
    std::uint64_t partialPresents = 0, windowPixels = 0;
    // Optional incremental presentation hints sent to the driver.
    std::uint64_t presentRegions = 0, presentRegionPixels = 0;
    // Pixels are measured before overlay. The optional skipped count
    // becomes available after a drain when timestamps are requested.
    std::uint64_t comparedWindows = 0, fineWindows = 0, halfWindows = 0, windowGroups = 0, skippedWindowPixels = 0;
    // Timed comparisons that needed only actor runs, counted per eight-tile group.
    std::uint64_t actorOnlyGroups = 0;
    // Host writes for the window comparison dispatch and masks.
    std::uint64_t windowWorkBytes = 0;
    // Snapshot storage per swapchain image and logical reads in timed comparisons.
    std::uint64_t windowSnapshotBytes = 0, windowSnapshotReadBytes = 0;
    std::uint64_t reusedWindowPlans = 0;
    std::uint64_t backgroundTiles = 0, backgroundSplits = 0, backgroundRuns = 0;
    std::uint64_t overlayFrames = 0, overlayTiles = 0;
    // Host-generated lists for direct window draws, including the draw header.
    std::uint64_t overlayUploadRuns = 0, overlayUploadBytes = 0;
    // Timed window comparisons only. Direct repaints are excluded.
    std::uint64_t drawnOverlayTiles = 0, overlayRuns = 0;
    // Accumulated scene time for submissions that rebuilt the terrain
    // atlas. Includes uploads, actors and compositing on those frames.
    double atlasFrameUs = 0;
    // Device time between scene completion and the end of the batched
    // window pass. Includes any waiting on the acquired image.
    double windowTailUs = 0;
};

// One graphics queue, three asynchronous frame slots. Single producer.
class Vulkan final : public ActorUpload {
public:
    explicit Vulkan(unsigned scale = 1, bool timestamps = false, Surface *surface = nullptr,
                    DevicePreference preference = DevicePreference::Performance,
                    WindowTileMode mode = WindowTileMode::Auto, ColorBuffering color = ColorBuffering::PerSlot,
                    ActorBatching batching = ActorBatching::Fixed, TerrainThreads threads = TerrainThreads::Auto,
                    ActorClears clears = ActorClears::Bounds, NearMask mask = NearMask::Auto,
                    ActorVertices vertices = ActorVertices::Auto);
    ~Vulkan() override;
    std::string_view deviceName() const;
    void writeTexture(unsigned offset, std::span<const std::byte> bytes) override;
    void writePalette(unsigned offset, std::span<const std::byte> bytes) override;
    // Copies CPU geometry before returning. Readback is opt-in.
    void submit(const Frame &frame, bool capture = false);
    // Present one surface. Preserve the second DS output independently for the host.
    void submitScreens(const Frame &frame, const Display &screen, bool capture = false,
                       const TilePages *tiles = nullptr);
    // Native single-screen path. Meshes and terrain stay resident across draws.
    // A submitScreens call replaces the resident terrain with DS display state.
    void loadTerrain(const Terrain &terrain, AtlasUpdate update = AtlasUpdate::ChangedRows);
    void updateCell(unsigned column, unsigned row, std::uint16_t value);
    // With no pose table, all draws address one flat mesh at base vertex zero.
    void loadActors(std::span<const Vertex> vertices, std::span<const Index> indices,
                    std::span<const ActorPose> poses = {}) override;
    // Submit the first full scene and present it if a window is attached.
    // Software drivers can compile deferred variants before the game clock starts.
    void startTerrain(const Camera &camera, std::span<const Actor> actors, bool transitions);
    // Scenery changes are relative to the previous submission. Omit the
    // mask for a full redraw. Actor damage is computed independently.
    // Each set bit in emptyForeground guarantees all 64 foreground
    // samples are transparent in the current view, including animations.
    // Optional offsets must refer to this camera and the loaded layer tables.
    void submitTerrain(const Camera &camera, bool capture = false, std::span<const Actor> actors = {},
                       const TerrainDamage &scenery = TerrainDamage::full(), const TerrainDamage &emptyForeground = {},
                       const TerrainScroll &scroll = {});
    void presentTerrain(const Camera &camera, std::span<const Actor> actors, const TerrainDamage &scenery,
                        const TerrainDamage &emptyForeground = {}, const TerrainScroll &scroll = {});
    // Submit the terrain and the window pass together. No readback.
    // Rows at and below changedRows must match the previous window image.
    // A smaller sceneryRows excludes actor changes on either path.
    // Zero scenery rows means only actors changed. Both bounds default to
    // a full refresh. At 1x the actors share the same image as the terrain.
    void presentTerrain(const Camera &camera, std::span<const Actor> actors = {}, unsigned changedRows = 192,
                        unsigned sceneryRows = 192);
    // Lifetime counters. Command reuse still executes the recorded work.
    TerrainStats terrainStats() const;
    // Present the last dual output without CPU readback. Optional software
    // LCDs contain two native BGRA planes for DS display-capture frames.
    void present(bool dual, bool bottom, const Word *topPixels = nullptr, const Word *bottomPixels = nullptr);
    // Wait for the most recent submission. RGBA8 span expires on the next submit.
    std::span<const std::byte> pixels();
    // Optional second surface for a host-supplied overlay. Same size and lifetime.
    std::span<const std::byte> secondaryPixels();
    // Drain all slots. Returns mean device timestamp interval in microseconds
    // since the previous drain, or zero if timing is disabled.
    double wait();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace g3
