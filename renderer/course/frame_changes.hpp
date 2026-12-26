#pragma once
#include "g3/terrain.hpp"
#include "g3/actors.hpp"
#include <algorithm>

namespace native {
// The layer tables stay immutable while this view is active. Track the
// scenery separately so each target can also restore its old actor tiles.
class FrameChanges {
    const g3::Terrain &terrain;
    struct Scroll {
        unsigned left, rate, velocity, tickOffset, top, bottom;
    };
    std::vector<Scroll> moving;
    std::vector<g3::Actor> lastActors;
    g3::Camera last{};
    bool valid = false;
    unsigned rows = 192, scenery = 192;
    unsigned scanY = ~0u;
    g3::TerrainDamage damage;
    struct Animation {
        g3::TerrainDamage tiles;
        unsigned bottom = 0;
        void mark(int x, int y) {
            if (x <= -8 || x >= 256 || y <= -8 || y >= 192) {
                return;
            }
            tiles.add(x, y, x + 8, y + 8);
            bottom = std::max(bottom, unsigned(std::min(192, y + 8)));
        }
    } coin, block, question;
    bool haveAnimation = false;

    // Mirror the three animated tile groups in terrain.comp. Only scan
    // the visible panels if an animation advances while the camera rests.
    unsigned animationRows(g3::Camera next) {
        unsigned delta = last.options ^ next.options;
        bool first = (last.frame >= 11) != (next.frame >= 11);
        if (!first && !(delta & 126)) {
            return 0;
        }
        if (!haveAnimation) {
            coin = block = question = {};
            for (int y = -int(next.y & 15); y < 192; y += 16) {
                for (int x = -int(next.x & 15); x < 256; x += 16) {
                    auto id = terrain.cells[((next.y + y) >> 4) & 255][((next.x + x) >> 4) & 511];
                    auto &panel = terrain.panels[std::min<unsigned>(id, 1535)];
                    for (unsigned i = 0; i < 4; ++i) {
                        unsigned pair = (panel[i] & 1023) >> 1;
                        int left = x + int(i & 1) * 8, top = y + int(i >> 1) * 8;
                        if (pair == 7 || pair == 8) {
                            coin.mark(left, top);
                        } else if (pair == 3 || pair == 4 || pair == 17 || pair == 18) {
                            block.mark(left, top);
                        } else if (pair == 1 || pair == 2) {
                            question.mark(left, top);
                        }
                    }
                }
            }
            haveAnimation = true;
        }
        unsigned bottom = 0;
        auto mark = [&](const Animation &group) {
            damage.include(group.tiles);
            bottom = std::max(bottom, group.bottom);
        };
        if (delta & 6) {
            mark(coin);
        }
        if (delta & 24) {
            mark(block);
        }
        if (first || (next.frame >= 11 && (delta & 96))) {
            mark(question);
        }
        return bottom;
    }

    // Only needed when the camera stops. Match the signed vertical
    // offset and the horizontal-blank delay in terrain.comp. Line zero
    // precedes the first update. Lines 1..191 use rates from 0..190.
    void scan(unsigned y) {
        moving.clear();
        for (auto &layer : terrain.layers) {
            unsigned line = layer.offset + (((std::int64_t(y) - layer.bottomCameraY) * layer.verticalRate) >> 12);
            for (unsigned row = 0; row < 192; ++row) {
                unsigned delay = row != 0;
                auto r = layer.rows[(line + row - delay) & 511u];
                if (!r.velocity) {
                    continue;
                }
                if (!moving.empty()) {
                    auto &band = moving.back();
                    if (band.left == unsigned(layer.left) && band.rate == unsigned(r.horizontalRate) &&
                        band.velocity == unsigned(r.velocity) && band.tickOffset == delay && band.bottom == row) {
                        band.bottom = row + 1;
                        continue;
                    }
                }
                moving.push_back(
                    {unsigned(layer.left), unsigned(r.horizontalRate), unsigned(r.velocity), delay, row, row + 1});
            }
        }
        scanY = y;
    }

    unsigned scrollRows(g3::Camera next) {
        if (last.frame == next.frame) {
            return 0;
        }
        if (next.y != scanY) {
            scan(next.y);
        }
        unsigned bottom = 0;
        for (auto s : moving) {
            unsigned origin = (next.x - s.left) * s.rate;
            auto pixel = [&](unsigned tick) { return ((origin + (tick + s.tickOffset) * s.velocity) >> 12) & 511u; };
            if (pixel(next.frame) != pixel(last.frame)) {
                damage.add(0, s.top, 256, s.bottom);
                bottom = std::max(bottom, s.bottom);
            }
        }
        return bottom;
    }

public:
    explicit FrameChanges(const g3::Terrain &t) : terrain(t) {}
    unsigned changedRows() const {
        return rows;
    }

    // At higher actor scales the LCD holds only scenery and counters.
    // A change to the overlaid mesh need not invalidate either.
    unsigned sceneryRows() const {
        return scenery;
    }

    const g3::TerrainDamage &sceneryDamage() const {
        return damage;
    }

    // The renderer already knows which cells were written. Invalidate
    // the cached animation lookup and submit those edits even if the
    // remaining scenery and all actors are unchanged.
    bool updateScene(g3::Camera next, std::span<const g3::Actor> actors, bool cellsChanged) {
        haveAnimation &= !cellsChanged;
        return update(next, actors, false) || cellsChanged;
    }

    bool update(g3::Camera next, std::span<const g3::Actor> actors, bool dirty) {
        bool stationary = valid && !dirty && next.x == last.x && next.y == last.y;
        haveAnimation &= stationary;
        scenery = rows = 192;
        if (stationary && ((next.options ^ last.options) & ~(126u | g3::Camera::counterMask)) == 0) {
            damage = {};
            scenery = scrollRows(next);
            scenery = std::max(scenery, animationRows(next));
            if ((next.options ^ last.options) & g3::Camera::counterMask) {
                unsigned bottom = 16;
                if (next.iris()) {
                    // Outside both projected quads the screen stays black.
                    int r = std::max(last.irisRadius(), next.irisRadius());
                    damage.add(128 - r, 96 - r, 128 + r, 96 + r);
                    bottom = std::min(192, 96 + r);
                } else if (next.options & g3::Camera::wipeMask) {
                    // transmission() changes only across the moving edge.
                    // Include both its old and new extent, in either direction.
                    int first = 8 * int(std::min(next.wipePhase(), last.wipePhase())) - 38;
                    int end = 8 * int(std::max(next.wipePhase(), last.wipePhase()));
                    if (next.options & g3::Camera::bottomWipe) {
                        damage.add(0, 192 - end, 256, 192 - first);
                        bottom = 192;
                    } else {
                        damage.add(0, first, 256, end);
                        bottom = std::min(192, end);
                    }
                } else {
                    damage.add(0, 0, 256, bottom);
                }
                scenery = std::max(scenery, bottom);
            }
            if (std::equal(actors.begin(), actors.end(), lastActors.begin(), lastActors.end())) {
                rows = scenery;
                if (rows) {
                    last = next;
                }
                return rows != 0;
            }
        } else {
            damage = g3::TerrainDamage::full();
        }
        if (actors.empty()) {
            lastActors.clear();
        } else {
            lastActors.assign(actors.begin(), actors.end());
        }
        last = next;
        valid = true;
        return true;
    }
};
} // namespace native
