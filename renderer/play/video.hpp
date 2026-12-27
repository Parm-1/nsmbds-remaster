#pragma once
#include "g3/vulkan.hpp"
#include "replay.hpp"

namespace melonDS {
class NDS;
class GPU;
} // namespace melonDS

namespace player {
// Lifetime encloses the console. GPU callbacks collect the frame before
// VBlank changes the visible polygon list and the game's display registers.
class Video {
    struct Planes;
    std::unique_ptr<g3::Vulkan> gpu;
    std::unique_ptr<g3::Display> display;
    g3::TilePages tiles;
    g3::trace::Record record{};
    g3::Replay geometry;
    g3::Frame draws{};
    bool geometryChanged = false;
    std::exception_ptr renderError;
    void submit(melonDS::GPU &g, bool textureChanged, bool paletteChanged) noexcept;
    bool ready = false, capture, hasFrame = false;
    // The console owns both front buffers until the next RunFrame.
    const g3::Word *softwareLCD[2]{};
    std::vector<g3::Word> rgba[2];
    bool converted[2]{};
    unsigned scale;

public:
    Video(bool vulkan, unsigned scale, bool timestamps, g3::Surface *surface, bool readback);
    bool captured() const {
        return capture;
    }
    bool hasImage() const {
        return hasFrame;
    }
    void present(bool dual, bool bottom) {
        if (hasFrame) {
            gpu->present(dual, bottom, softwareLCD[0], softwareLCD[1]);
        }
    }
    void attach(melonDS::NDS &nds);
    void begin() {
        ready = false;
    }
    void finish(melonDS::NDS &nds, bool readBoth);
    double drain() {
        return gpu ? gpu->wait() : 0;
    }
    std::span<const std::byte> pixels(unsigned screen);
    std::string_view device() const;
    unsigned vulkanFrames = 0, softwareFrames = 0;
};
} // namespace player
