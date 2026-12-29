#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace g3 {
// One group row expands eight pixel rows across the 512-pixel atlas.
// The two maps precede the 48 rows of 32 panels in terrain.comp.
class AtlasDamage {
public:
    static constexpr unsigned width = 16, height = 64 + 64 + 48 * 2;

    void full() {
        rows.set();
        first = 0;
    }
    void clear() {
        if (pending()) {
            rows.reset();
            first = height;
        }
    }
    bool pending() const {
        return first < height;
    }

    // Compare the CPU shadow before overwriting it. Multiple loads can
    // precede one submission, so never discard a pending row here.
    void include(const std::byte *old, const Terrain &next) {
        if (rows.all()) {
            return;
        }
        // Foreground and backdrop characters overlap by 32 KiB. Index
        // them in the same 64-byte units as the atlas shader.
        enum { Changed = 1, WasBlank = 2, Blank = 4 };
        std::array<std::uint8_t, sizeof(Terrain::characters) / 64> state;
        static constexpr std::uint8_t zero[256]{};
        for (unsigned i = 0; i < state.size(); ++i) {
            auto before = old + offsetof(Terrain, characters) + 64 * i;
            auto after = next.characters + 64 * i;
            bool changed = std::memcmp(before, after, 64) != 0;
            bool blank = !std::memcmp(after, zero, 64);
            bool wasBlank = changed ? !std::memcmp(before, zero, 64) : blank;
            state[i] = changed * Changed | wasBlank * WasBlank | blank * Blank;
        }
        // Sixteen 256-colour banks per layer type. Index zero in every
        // bank is transparent, independent of the value in the palette.
        std::array<bool, 32> banks;
        for (unsigned i = 0; i < banks.size(); ++i) {
            unsigned entry = 8192 + 256 * i + 1;
            banks[i] = std::memcmp(old + offsetof(Terrain, palette) + 2 * entry, next.palette + entry, 510) != 0;
        }
        auto changed = [&](unsigned offset, unsigned tile, bool panel) {
            std::uint16_t previous;
            std::memcpy(&previous, old + offset, sizeof(previous));
            unsigned base = panel ? 0 : 512;
            auto flags = state[base + (tile & 1023)];
            // A blank animated foreground character can store a live
            // animation tag. Only character zero is exempted for panels.
            if ((!panel || ((tile | previous) & 1023) == 0) && (flags & Blank) &&
                (state[base + (previous & 1023)] & WasBlank)) {
                return false;
            }
            return tile != previous || (flags & Changed) || banks[(panel ? 0 : 16) + (tile >> 12)];
        };
        // An unused map or panel row often consists entirely of zero
        // references. Check it in bulk when character zero stayed blank.
        auto empty = [&](unsigned offset, const void *data, unsigned bytes, unsigned base) {
            return (state[base] & WasBlank) && (state[base] & Blank) && !std::memcmp(old + offset, zero, bytes) &&
                   !std::memcmp(data, zero, bytes);
        };
        auto map = [&](const std::uint16_t *tiles, unsigned offset, unsigned origin) {
            for (unsigned row = 0; row < 64; ++row) {
                if (empty(offset + 128 * row, tiles + 64 * row, 128, 512)) {
                    continue;
                }
                for (unsigned x = 0; x < 64; ++x) {
                    unsigned i = row * 64 + x;
                    if (changed(offset + 2 * i, tiles[i], false)) {
                        mark(origin + row);
                        break;
                    }
                }
            }
        };
        map(next.distant, offsetof(Terrain, distant), 0);
        map(next.near, offsetof(Terrain, near), 64);
        for (unsigned row = 0; row < 48; ++row) {
            if (empty(offsetof(Terrain, panels) + 256 * row, next.panels + 32 * row, 256, 0)) {
                continue;
            }
            for (unsigned j = 0; j < 32 * 4; ++j) {
                unsigned i = row * 128 + j;
                if (changed(offsetof(Terrain, panels) + 2 * i, next.panels[i / 4][i % 4], true)) {
                    mark(128 + row * 2);
                    rows.set(129 + row * 2);
                    break;
                }
            }
        }
    }

    // Each dense dispatch covers up to four disjoint runs of dirty rows.
    // The first three exclusive ends select one byte of skipped rows.
    // Unused ends exceed every valid dispatch index, including a full build.
    struct Batch {
        std::array<std::uint32_t, 3> ends{height, height, height};
        std::uint32_t skips = 0;
    };
    static_assert(height <= 256 && sizeof(Batch) == 16);

    template <class Emit> void visit(Emit emit) const {
        unsigned row = first;
        while (row < height) {
            Batch batch;
            unsigned count = 0;
            for (unsigned run = 0; run < 4; ++run) {
                // Row numbers are absolute in the atlas. Restart the local
                // dispatch index at zero for every batch.
                batch.skips |= (row - count) << (8 * run);
                do {
                    ++row;
                    ++count;
                } while (row < height && rows[row]);
                while (row < height && !rows[row]) {
                    ++row;
                }
                if (row == height) {
                    break;
                }
                if (run < batch.ends.size()) {
                    batch.ends[run] = count;
                }
            }
            emit(batch, count);
        }
    }

private:
    // Ordinary submissions only test this sentinel.
    unsigned first = height;
    std::bitset<height> rows;
    void mark(unsigned row) {
        first = std::min(first, row);
        rows.set(row);
    }
};
} // namespace g3
