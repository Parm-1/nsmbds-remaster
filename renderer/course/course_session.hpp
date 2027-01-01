// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "frame_changes.hpp"

namespace native {
// Interactive play keeps only the active course and its reachable rooms.
// Timed replays can still pass a preloaded Level chain to the constructor.
class CourseSession {
    std::unique_ptr<Level> level;

public:
    Stage stage;
    std::unique_ptr<Models> models;

    CourseSession(const Cartridge &cart, g3::ActorUpload &gpu, std::unique_ptr<Level> start, bool live = true)
        : level(std::move(start)), stage(*level), models(std::make_unique<Models>(cart, gpu, *level, live)) {}

    // Only called at a clear. The caller synchronizes outstanding draws
    // before replacing the resident textures and geometry.
    bool advance(const Cartridge &cart, g3::ActorUpload &gpu, std::optional<FrameChanges> &changes, bool nearMask) {
        auto dest = stage.nextAddress();
        if (!dest) {
            return false;
        }
        auto next = std::make_unique<Level>(cart, *dest);
        if (!stage.advance(*next)) {
            return false;
        }
        // Restart restores edited cells in the old course. The tracker
        // compares immutable masks while both courses are still alive.
        FrameChanges::enter(changes, next->start().terrain, nearMask);
        models = std::make_unique<Models>(cart, gpu, *next, true);
        level = std::move(next);
        return true;
    }
};
} // namespace native
