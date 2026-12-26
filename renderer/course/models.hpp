#pragma once
#include "movement.hpp"
#include "g3/vulkan.hpp"

namespace native {
// Immutable pose ranges in the Vulkan mesh buffer. The draw list reuses
// storage reserved at stage load.
class Models {
    struct Character {
        g3::Actor idle{}, jump{}, fall{};
        std::array<g3::Actor, 12> run{};
    } small, large;
    using Rising = std::array<g3::Actor, 16>;
    Rising mushroom{}, flower{}, star{}, life{};
    std::array<g3::Actor, 4> coin{}, shot{}, question{};
    g3::Actor brick{};
    std::array<g3::Actor, 8> walk{};
    std::vector<g3::Actor> visible;

public:
    Models(const Cartridge &cart, g3::Vulkan &gpu, const Course &course);
    std::span<const g3::Actor> draw(const Stage &stage, g3::Camera camera);
};
} // namespace native
