#pragma once

#include "geometry.hpp"
#include "display.hpp"
#include <memory>
#include <string_view>

namespace g3 {

// One graphics queue, three asynchronous offscreen targets. Single producer.
class Vulkan {
public:
    explicit Vulkan(unsigned scale = 1, bool timestamps = false);
    ~Vulkan();
    std::string_view deviceName() const;
    void writeTexture(unsigned offset, std::span<const std::byte> bytes);
    void writePalette(unsigned offset, std::span<const std::byte> bytes);
    // Copies CPU geometry before returning. Readback is opt-in.
    void submit(const Frame &frame, bool capture = false);
    // Present one surface. Preserve the second DS output independently for the host.
    void submitScreens(const Frame &frame, const Display &screen, bool capture = false);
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
