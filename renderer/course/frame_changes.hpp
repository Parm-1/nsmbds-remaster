#pragma once
#include "g3/terrain.hpp"
#include "g3/actors.hpp"
#include <algorithm>

namespace native {
// Track visual state at simulation ticks, independently of swapchain images.
// The immutable course scroll tables stay valid for this object's lifetime.
class FrameChanges {
    const g3::Terrain &terrain;
    struct Scroll {
        unsigned left, rate, velocity;
        bool operator==(const Scroll &) const = default;
    };
    std::vector<Scroll> moving;
    std::vector<g3::Actor> lastActors;
    g3::Camera last{};
    bool valid = false;

    // Match the fixed-point shift and wrap in terrain.comp. Only whole
    // pixels affect the nearest-neighbor backdrop.
    bool scrollChanged(g3::Camera next) const {
        if (moving.empty() || last.frame == next.frame) {
            return false;
        }
        auto changed = [&](Scroll s, unsigned offset) {
            unsigned origin = (next.x - s.left) * s.rate;
            auto pixel = [&](unsigned tick) { return ((origin + (tick + offset) * s.velocity) >> 12) & 511u; };
            return pixel(next.frame) != pixel(last.frame);
        };
        // Line zero precedes the first horizontal-blank update.
        for (auto &layer : terrain.layers) {
            auto line = layer.offset + (((std::int64_t(next.y) - layer.bottomCameraY) * layer.verticalRate) >> 12);
            auto r = layer.rows[line & 511];
            if (r.velocity && changed({unsigned(layer.left), unsigned(r.horizontalRate), unsigned(r.velocity)}, 0)) {
                return true;
            }
        }
        // Conservatively include off-screen bands. Repeated rates cost a
        // single comparison, regardless of how many scanlines share them.
        for (auto s : moving) {
            if (changed(s, 1)) {
                return true;
            }
        }
        return false;
    }

public:
    explicit FrameChanges(const g3::Terrain &t) : terrain(t) {
        for (auto &layer : t.layers) {
            for (auto r : layer.rows) {
                if (!r.velocity) {
                    continue;
                }
                Scroll s{unsigned(layer.left), unsigned(r.horizontalRate), unsigned(r.velocity)};
                if (std::find(moving.begin(), moving.end(), s) == moving.end()) {
                    moving.push_back(s);
                }
            }
        }
    }

    bool update(g3::Camera next, std::span<const g3::Actor> actors, bool dirty) {
        // Before tick 11 the question tiles use the original character bank.
        if (valid && !dirty && next.x == last.x && next.y == last.y && next.options == last.options &&
            (next.frame >= 11) == (last.frame >= 11) && !scrollChanged(next) &&
            std::equal(actors.begin(), actors.end(), lastActors.begin(), lastActors.end())) {
            return false;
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
