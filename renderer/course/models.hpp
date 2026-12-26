#pragma once
#include "movement.hpp"
#include "g3/vulkan.hpp"

namespace native {
// Immutable pose ranges in the Vulkan mesh buffer. The draw list reuses
// storage reserved at stage load.
class Models {
    g3::Actor idle{}, jump{}, fall{};
    std::array<g3::Actor, 12> run{};
    std::array<g3::Actor, 8> walk{};
    std::vector<g3::Actor> visible;

public:
    Models(const Cartridge &cart, g3::Vulkan &gpu, const Course &course);
    std::span<const g3::Actor> draw(const Stage &stage, g3::Camera camera);
};
} // namespace native
