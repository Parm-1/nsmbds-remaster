#pragma once

#include "geometry.hpp"
#include "display.hpp"
#include <bitset>
#include <memory>
#include <string_view>

namespace g3 {
struct Surface;
struct Terrain;
struct Camera;
struct Actor {
    unsigned first, count;
    Vec anchor; // screen x, feet y, signed horizontal scale, depth
    float scaleY = 1;
    Word paletteShift = 0; // 16-byte units for indexed character textures
    // Half-open scissor in native screen coordinates, before internal scaling.
    struct Clip {
        std::int16_t left = 0, top = 0, right = 256, bottom = 192;
        bool operator==(const Clip &) const = default;
    } clip{};
    bool operator==(const Actor &) const = default;
};

// Optional live VRAM change mask. Indices are 4 KiB pages relative to
// Display::bgA, covering both BG and both OBJ banks in layout order.
constexpr unsigned tilePageSize = 4096;
using TilePages = std::bitset<(offsetof(Display, mainOnTop) - offsetof(Display, bgA)) / tilePageSize>;

enum class DevicePreference { Performance, LowPower };
struct TerrainStats {
    std::uint64_t reusedCommands = 0;
    std::uint64_t reusedActors = 0;
    std::uint64_t atlasBuilds = 0;
};

// One graphics queue, three asynchronous offscreen targets. Single producer.
class Vulkan {
public:
    explicit Vulkan(unsigned scale = 1, bool timestamps = false, Surface *surface = nullptr,
                    DevicePreference preference = DevicePreference::Performance);
    ~Vulkan();
    std::string_view deviceName() const;
    void writeTexture(unsigned offset, std::span<const std::byte> bytes);
    void writePalette(unsigned offset, std::span<const std::byte> bytes);
    // Copies CPU geometry before returning. Readback is opt-in.
    void submit(const Frame &frame, bool capture = false);
    // Present one surface. Preserve the second DS output independently for the host.
    void submitScreens(const Frame &frame, const Display &screen, bool capture = false,
                       const TilePages *tiles = nullptr);
    // Native single-screen path. Meshes and terrain stay resident across draws.
    // A submitScreens call replaces the resident terrain with DS display state.
    void loadTerrain(const Terrain &terrain);
    void updateCell(unsigned column, unsigned row, std::uint16_t value);
    void loadActors(std::span<const Vertex> vertices, std::span<const Index> indices);
    void submitTerrain(const Camera &camera, bool capture = false, std::span<const Actor> actors = {});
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
