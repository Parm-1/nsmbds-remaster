// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "frame_changes.hpp"
#include "selector.hpp"

namespace native {
// Interactive play keeps only the active course and its reachable rooms.
// Timed replays can still pass a preloaded Level chain to the constructor.
class CourseSession {
    std::unique_ptr<Level> level;

public:
    Stage stage;
    std::unique_ptr<Models> models;

    CourseSession(const Cartridge &cart, g3::ActorUpload &gpu, std::unique_ptr<Level> start, bool live = true,
                  bool withShell = false)
        : level(std::move(start)), stage(*level), models(std::make_unique<Models>(cart, gpu, *level, live, withShell)) {}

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
        replace(cart, gpu, changes, nearMask, std::move(next));
        return true;
    }

    void select(const Cartridge &cart, g3::ActorUpload &gpu, std::optional<FrameChanges> &changes, bool nearMask,
                const CourseSelector &menu, const CourseProgress &progress) {
        if (!menu.open(menu.selected())) {
            throw std::logic_error("Course path is still closed");
        }
        auto next = std::make_unique<Level>(cart, menu.selected());
        progress.enter(stage, *next);
        replace(cart, gpu, changes, nearMask, std::move(next));
    }

private:
    void replace(const Cartridge &cart, g3::ActorUpload &gpu, std::optional<FrameChanges> &changes, bool nearMask,
                 std::unique_ptr<Level> next) {
        // Restart restores edited cells in the old course. The tracker
        // compares immutable masks while both courses are still alive.
        FrameChanges::enter(changes, next->start().terrain, nearMask);
        bool withShell = stage.form == Form::Shell || stage.storedPower() == Reward::Shell;
        models = std::make_unique<Models>(cart, gpu, *next, true, withShell);
        level = std::move(next);
    }
};
} // namespace native
