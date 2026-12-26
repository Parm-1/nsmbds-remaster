#pragma once
#include <vulkan/vulkan.h>
#include <vector>

namespace g3 {
// The platform owns the window. Vulkan owns the surface and swapchain.
struct Surface {
    virtual std::vector<const char *> extensions() const = 0;
    virtual VkSurfaceKHR create(VkInstance instance) const = 0;
    virtual VkExtent2D drawable() const = 0;
    // A platform with a cheaper CPU blitter can decline software swapchains.
    virtual bool allowCpuPresentation() const {
        return true;
    }
    virtual bool uncapped() const = 0;
    virtual ~Surface() = default;
};
} // namespace g3
