#pragma once
// C++17 so the optional producer can live in a separate emulator build.
#include "display.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

namespace g3::trace {
constexpr std::uint32_t magic = 0x31524733; // "3GR1", little-endian
constexpr unsigned pageSize = 4096;
struct Point {
    std::int32_t x, y, z, w;
    std::int16_t s, t;
    std::uint32_t rgb;
};
struct Polygon {
    std::uint32_t attr, texture, palette, count;
    Point point[10];
};
struct Memory {
    Display display;
    std::uint8_t texture[512 * 1024], palette[96 * 1024];
    std::uint32_t reference[2][192][256]; // ARGB from the software renderer
};
struct Header {
    std::uint32_t signature, polygons, pages, clearColor, clearDepth, referenceNs;
};
static_assert(sizeof(Header) == 24 && sizeof(Polygon) == 256 && sizeof(Memory) == 2187268);
constexpr unsigned pageCount = (sizeof(Memory) + pageSize - 1) / pageSize;
inline unsigned length(unsigned page) {
    return std::min<std::size_t>(pageSize, sizeof(Memory) - page * pageSize);
}

// Unchanged pages come from the preceding frame, initially all zero.
class Writer {
    std::unique_ptr<Memory> previous = std::make_unique<Memory>();
    std::FILE *file;

public:
    explicit Writer(std::FILE *stream) : file(stream) {}
    bool write(Header h, const Memory &state, const std::vector<Polygon> &polys) {
        h.signature = magic;
        h.polygons = polys.size();
        h.pages = 0;
        std::array<std::uint32_t, pageCount> changed;
        auto old = reinterpret_cast<unsigned char *>(previous.get());
        auto next = reinterpret_cast<const unsigned char *>(&state);
        for (unsigned i = 0; i < pageCount; ++i) {
            unsigned offset = i * pageSize;
            if (std::memcmp(old + offset, next + offset, length(i))) {
                changed[h.pages++] = i;
            }
        }
        if (std::fwrite(&h, sizeof(h), 1, file) != 1) {
            return false;
        }
        if (h.polygons && std::fwrite(polys.data(), sizeof(Polygon), h.polygons, file) != h.polygons) {
            return false;
        }
        for (unsigned j = 0; j < h.pages; ++j) {
            auto i = changed[j], offset = i * pageSize, n = length(i);
            if (std::fwrite(&i, sizeof(i), 1, file) != 1 || std::fwrite(next + offset, n, 1, file) != 1) {
                return false;
            }
            std::memcpy(old + offset, next + offset, n);
        }
        return true;
    }
};

struct Record {
    struct Page {
        std::uint32_t index;
        std::array<unsigned char, pageSize> bytes;
    };
    Header header;
    std::vector<Polygon> polygons;
    std::vector<Page> pages;
    void apply(Memory &state, bool includeReference = true) const {
        auto ptr = reinterpret_cast<unsigned char *>(&state);
        for (auto &p : pages) {
            auto offset = p.index * pageSize;
            if (!includeReference && offset >= offsetof(Memory, reference)) {
                break;
            }
            std::memcpy(ptr + offset, p.bytes.data(), length(p.index));
        }
    }
};

inline std::vector<Record> read(std::FILE *file) {
    auto get = [&](void *dst, std::size_t n) {
        if (n && std::fread(dst, 1, n, file) != n) {
            throw std::runtime_error("truncated frame capture");
        }
    };
    std::vector<Record> records;
    std::size_t budget = std::size_t(2048) * 1024 * 1024;
    while (true) {
        Header h{};
        auto n = std::fread(&h, 1, sizeof(h), file);
        if (!n && std::feof(file)) {
            break;
        }
        if (n != sizeof(h) || h.signature != magic || h.polygons > 2048 || h.pages > pageCount ||
            h.clearDepth > 32767) {
            throw std::runtime_error("invalid frame header");
        }
        auto bytes = sizeof(Record) + h.pages * sizeof(Record::Page) + h.polygons * sizeof(Polygon);
        if (bytes > budget || records.size() >= 36000) {
            throw std::runtime_error("capture too large");
        }
        budget -= bytes;
        auto &r = records.emplace_back();
        r.header = h;
        r.polygons.resize(h.polygons);
        get(r.polygons.data(), h.polygons * sizeof(Polygon));
        for (auto &p : r.polygons) {
            if (p.count < 3 || p.count > 10) {
                throw std::runtime_error("invalid polygon");
            }
        }
        r.pages.resize(h.pages);
        unsigned first = 0;
        for (auto &p : r.pages) {
            get(&p.index, sizeof(p.index));
            if (p.index < first || p.index >= pageCount) {
                throw std::runtime_error("invalid page");
            }
            first = p.index + 1;
            get(p.bytes.data(), length(p.index));
        }
    }
    if (records.empty()) {
        throw std::runtime_error("empty capture");
    }
    return records;
}
} // namespace g3::trace
