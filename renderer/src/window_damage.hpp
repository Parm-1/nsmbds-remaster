#pragma once
#include "g3/layout.hpp"
#include "g3/vulkan.hpp"
#include <bit>
#include <cstddef>
#include <cstring>
#include <optional>

namespace g3 {
// A 720p view already shades 30 x 30 pixels per native 8 x 8 tile.
// Keep the rectangle path on fractional tile edges at every resolution.
inline bool compareWindowTiles(LCDRect rect, WindowTileMode mode) {
    return rect.w > 0 && rect.h > 0 && !(rect.w % 32) && !(rect.h % 24) &&
           (mode == WindowTileMode::On || mode == WindowTileMode::Joined || mode == WindowTileMode::Split ||
            (mode == WindowTileMode::Auto && rect.h >= 720));
}

// Match the grouping push constant in changes.comp. At 720p an 8x8
// tile covers 30x30 pixels. Test its halves before joining. At 1080p
// the tile already covers 45x45 pixels, so use exact edges.
enum class WindowGrouping : uint32_t { Joined, Halves, Exact };

inline WindowGrouping windowGrouping(LCDRect rect, WindowTileMode mode) {
    if (mode == WindowTileMode::Joined || rect.h < 720 || !compareWindowTiles(rect, mode)) {
        return WindowGrouping::Joined;
    }
    return rect.h < 1080 ? WindowGrouping::Halves : WindowGrouping::Exact;
}

// The first three words also drive the indirect dispatch. A full
// dispatch visits the 96 groups in raster order, so their indices are
// implicit. Sparse dispatches keep an index and mask per active group.
struct alignas(16) WindowWork {
    static constexpr unsigned capacity = 24 * 4;
    std::uint32_t count = 0, y = 1, z = 1, repeated = 0;
    std::array<std::uint16_t, capacity> groups;

    explicit WindowWork(const TerrainDamage &damage) {
        // Each byte covers one eight-tile group. As soon as a row has
        // an empty group, use the sparse list so it never launches.
        auto first = damage.tiles[0];
        std::uint32_t difference = 0;
        for (auto bits : damage.tiles) {
            if ((bits - 0x01010101u) & ~bits & 0x80808080u) {
                pack(damage);
                return;
            }
            difference |= bits ^ first;
        }
        count = capacity;
        if (!difference) {
            // The header alone describes all rows, including full redraws.
            repeated = first;
        } else {
            std::memcpy(groups.data(), damage.tiles.data(), sizeof(damage.tiles));
        }
    }
    std::size_t bytes() const {
        auto payload = count < capacity ? count * sizeof(groups[0]) : repeated ? 0 : sizeof(TerrainDamage::tiles);
        return offsetof(WindowWork, groups) + payload;
    }

private:
    void pack(const TerrainDamage &damage) {
        // Keep the output cursor at pointer width until the final count.
        std::size_t n = 0;
        for (std::size_t row = 0; row < damage.tiles.size(); ++row) {
            auto bits = damage.tiles[row];
            if (!bits) {
                continue;
            }
            // A sparse dispatch can still have many complete rows.
            // Their four destinations are known before the first store.
            if (bits == ~0u) {
                for (unsigned i = 0; i < 4; ++i) {
                    groups[n + i] = std::uint16_t(((row * 4 + i) << 8) | 255u);
                }
                n += 4;
                continue;
            }
            for (unsigned i = 0; i < 4; ++i) {
                auto mask = (bits >> (8 * i)) & 255u;
                // At most one entry per group. Overwrite an empty
                // group's unused slot on the next iteration.
                groups[n] = std::uint16_t(((row * 4 + i) << 8) | mask);
                n += mask != 0;
            }
        }
        count = std::uint32_t(n);
    }
};
static_assert(sizeof(WindowWork) == 208 && offsetof(WindowWork, groups) == 16);

// The camera often moves while the same tiles need checking. Reuse the
// dispatch list across consecutive masks. Each upload slot keeps its own
// version because the producer queue and the swapchain rotate independently.
struct WindowPlan {
    TerrainDamage damage;
    std::optional<WindowWork> work;
    std::uint64_t version = 0;

    void invalidate() {
        // Existing slots may still carry the old version.
        work.reset();
    }
    bool prepare(const TerrainDamage &next) {
        if (work && damage.tiles == next.tiles) {
            return false;
        }
        damage = next;
        work.emplace(next);
        ++version;
        return true;
    }
    std::size_t upload(std::byte *dst, std::uint64_t &current) const {
        if (current == version) {
            return 0;
        }
        auto size = work->bytes();
        std::memcpy(dst, &*work, size);
        current = version;
        return size;
    }
};

// Presentation hints for integral tile edges. The GPU already clips the
// draw, so the number of rectangles here does not affect command reuse.
// Split each band at its widest clean gap. Two spans per row bound even
// a checkerboard to 48 rectangles. Extend matching spans independently
// when a moving object changes only one side of the band.
struct WindowRegions {
    static constexpr unsigned capacity = 24 * 2;

    template <class Emit> static void visit(const TerrainDamage &damage, LCDRect lcd, Emit emit) {
        int dx = lcd.w / 32, dy = lcd.h / 24;
        const auto &rows = damage.tiles;
        std::array<LCDRect, 2> pending{};
        auto flush = [&] {
            for (auto b : pending) {
                if (b.w) {
                    emit(b);
                }
            }
        };
        for (unsigned row = 0; row < rows.size();) {
            unsigned top = row;
            auto bits = rows[row++];
            if (!bits) {
                continue;
            }
            while (row < rows.size() && rows[row] == bits) {
                ++row;
            }
            int left = std::countr_zero(bits);
            int right = 32 - std::countl_zero(bits);
            int end = right, resume = right;
            // Walk runs, not columns. Each shift starts at a live bit
            // or a gap strictly before the last live bit.
            for (int x = left + std::countr_one(bits >> left); x < right;) {
                int width = std::countr_zero(bits >> x);
                if (width > resume - end) {
                    end = x;
                    resume = x + width;
                }
                x += width;
                x += std::countr_one(bits >> x);
            }
            auto span = [&](int start, int stop) {
                LCDRect b{lcd.x + start * dx, lcd.y + int(top) * dy, (stop - start) * dx, int(row - top) * dy};
                for (auto &old : pending) {
                    if (old.x == b.x && old.w == b.w && old.y + old.h == b.y) {
                        b.y = old.y;
                        b.h += old.h;
                        old.w = 0;
                        break;
                    }
                }
                return b;
            };
            auto first = span(left, end);
            auto second = resume < right ? span(resume, right) : LCDRect{};
            flush();
            pending = {first, second};
        }
        flush();
    }
};

// A moving actor and a scrolling band near the HUD often leave most of
// the window untouched. Find the cheapest horizontal split in two linear
// scans. Limit the result to two scissors even with hundreds of tile runs.
struct WindowDamage {
    LCDRect area;
    std::array<LCDRect, 2> clips;
    unsigned count = 1;

    WindowDamage(const TerrainDamage &damage, LCDRect lcd) : area(lcd), clips{lcd} {
        struct Bounds {
            int left = 32, top = 24, right = 0, bottom = 0;
            void add(unsigned row, std::uint32_t bits) {
                if (bits) {
                    left = std::min(left, std::countr_zero(bits));
                    right = std::max(right, 32 - std::countl_zero(bits));
                    top = std::min(top, int(row));
                    bottom = std::max(bottom, int(row + 1));
                }
            }
            int size() const {
                return bottom ? (right - left) * (bottom - top) : 0;
            }
            LCDRect fit(LCDRect r) const {
                // Round each edge outward. Guard a tie on a texel
                // boundary at fractional presentation scales.
                auto start = [](int i, int extent, int steps) { return std::max(0, i * extent / steps - 1); };
                auto end = [](int i, int extent, int steps) {
                    return std::min(extent, (i * extent + steps - 1) / steps + 1);
                };
                int x = start(left, r.w, 32), y = start(top, r.h, 24);
                return {r.x + x, r.y + y, end(right, r.w, 32) - x, end(bottom, r.h, 24) - y};
            }
        };
        auto &rows = damage.tiles;
        if (std::all_of(rows.begin(), rows.end(), [](auto bits) { return bits == ~0u; })) {
            return;
        }
        std::array<Bounds, 24> lower;
        Bounds all;
        for (unsigned i = 24; i > 0; --i) {
            all.add(i - 1, rows[i - 1]);
            lower[i - 1] = all;
        }
        if (!all.size()) {
            return;
        }
        area = clips[0] = all.fit(lcd);
        // A second draw must save at least 1/16 of a screen to justify
        // preserving the gap and resubmitting the actor overlay.
        int best = all.size() - 48;
        if (best <= 0) {
            return;
        }
        Bounds upper;
        for (unsigned i = 1; i < 24; ++i) {
            upper.add(i - 1, rows[i - 1]);
            int cost = upper.size() + lower[i].size();
            if (cost < best) {
                best = cost;
                clips = {upper.fit(lcd), lower[i].fit(lcd)};
                count = 2;
            }
        }
    }
};
} // namespace g3
