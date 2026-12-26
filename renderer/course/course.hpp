#pragma once
#include "g3/terrain.hpp"
#include <array>
#include <span>
#include <string_view>
#include <vector>

namespace native {
struct Address {
    unsigned world, course, area;
    static Address parse(std::string_view value);
    unsigned index() const;
};
struct Course {
    g3::Terrain terrain{};
    int left, top, width, height, spawnX, spawnY;
    unsigned objects;
    struct Spawn {
        int x, y;
    };
    std::vector<Spawn> walkers;
    g3::Camera camera(int x, int y, unsigned frame = 0, bool collision = false) const;
};
using Bytes = std::span<const std::uint8_t>;
void decompress(Bytes source, std::span<std::uint8_t> output);

class Cartridge {
    friend class Models;
    std::vector<std::uint8_t> rom;
    Bytes file(unsigned id) const;

public:
    explicit Cartridge(const char *path);
    void load(Address address, Course &dest) const;
};
} // namespace native
