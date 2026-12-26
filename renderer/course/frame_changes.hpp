#pragma once
#include "g3/terrain.hpp"
#include "g3/actors.hpp"
#include <algorithm>

namespace native {
// The layer tables stay immutable while this view is active. Record a
// conservative bound in native rows for the presentation backend.
class FrameChanges {
    const g3::Terrain &terrain;
    struct Scroll {
        unsigned left, rate, velocity, tickOffset, bottom;
    };
    std::vector<Scroll> moving;
    std::vector<g3::Actor> lastActors;
    g3::Camera last{};
    bool valid = false;
    unsigned rows = 192, scenery = 192;
    unsigned scanY = ~0u;
    struct Animation {
        unsigned coin = 0, block = 0, question = 0;
    } animation;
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
            animation = {};
            for (int y = -int(next.y & 15); y < 192; y += 16) {
                for (int x = -int(next.x & 15); x < 256; x += 16) {
                    auto id = terrain.cells[((next.y + y) >> 4) & 255][((next.x + x) >> 4) & 511];
                    auto &panel = terrain.panels[std::min<unsigned>(id, 1535)];
                    for (unsigned i = 0; i < 4; ++i) {
                        unsigned pair = (panel[i] & 1023) >> 1;
                        unsigned bottom = std::clamp(y + 8 + int(i >> 1) * 8, 0, 192);
                        if (pair == 7 || pair == 8) {
                            animation.coin = std::max(animation.coin, bottom);
                        } else if (pair == 3 || pair == 4 || pair == 17 || pair == 18) {
                            animation.block = std::max(animation.block, bottom);
                        } else if (pair == 1 || pair == 2) {
                            animation.question = std::max(animation.question, bottom);
                        }
                    }
                }
            }
            haveAnimation = true;
        }
        unsigned bottom = delta & 6 ? animation.coin : 0;
        if (delta & 24) {
            bottom = std::max(bottom, animation.block);
        }
        if (first || (next.frame >= 11 && (delta & 96))) {
            bottom = std::max(bottom, animation.question);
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
                        band.velocity == unsigned(r.velocity) && band.tickOffset == delay) {
                        band.bottom = std::max(band.bottom, row + 1);
                        continue;
                    }
                }
                moving.push_back(
                    {unsigned(layer.left), unsigned(r.horizontalRate), unsigned(r.velocity), delay, row + 1});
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

    bool update(g3::Camera next, std::span<const g3::Actor> actors, bool dirty) {
        bool stationary = valid && !dirty && next.x == last.x && next.y == last.y;
        haveAnimation &= stationary;
        scenery = rows = 192;
        if (stationary && ((next.options ^ last.options) & ~(126u | g3::Camera::counterMask)) == 0) {
            scenery = std::max(scrollRows(next), animationRows(next));
            if ((next.options ^ last.options) & g3::Camera::counterMask) {
                unsigned bottom = 16;
                if (next.options & g3::Camera::topWipe) {
                    // The leading edge moves eight rows per tick. Keep a
                    // conservative full tile at its tip in either direction.
                    bottom = std::min(192u, 8u * std::max(next.wipePhase(), last.wipePhase()));
                } else if (next.options & g3::Camera::bottomWipe) {
                    bottom = 192;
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
