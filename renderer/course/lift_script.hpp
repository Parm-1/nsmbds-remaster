// SPDX-License-Identifier: GPL-3.0-or-later
// Compile-time adapter for the original SavageLift state machine.
struct LiftScript {
    static constexpr int ANGLE_EIGHTH_TURN = 0x2000;
#include "lift_handlers.inc"
    // Included inside LiftScript after the handlers generated from ov118.
    // The table starts on the first contact. Later steps never depend on
    // the player, including the drop when only horizontal motion is carried.
    static constexpr int FUNC_STEP_ENTER = 0, FUNC_STEP_EXIT = -1;
    static constexpr int POINT_LINE_FLAG_Y_NOT_CARRIED = 0x40;
    struct {
        int y;
    } mPos{}, mVelocity{};
    struct {
        int mAngleZ;
    } mRotation{};
    int mCurrentFuncStep = 1, mSequenceTableIndex = 0;
    int mHomeY = 0, mVelocityYPerFrame = 0, mTiltsRemaining = 0, mWaitTimer = 0;
    int mTiltAnglePerFrame = 0, mAmplitude = 0, mAmplitudePerFrame = 0, mSineAngle = 0, mSineAnglePerFrame = 0;
    bool falling = false;
    constexpr bool IsRiddenByGroupOne() const {
        return true;
    }
    constexpr void CombineLineFlags(int) {
        falling = true;
    }
    constexpr void ClearLineFlagBits(int) {
        falling = false;
    }
    constexpr void SetLineAngle(int) {}
    constexpr int FX_SinIdx(int angle) const {
        return lineTurns[std::uint16_t(angle) >> 4][1];
    }
    constexpr void AdvanceSequence() {
        auto old = gSequenceTable[mSequenceTableIndex++];
        auto next = gSequenceTable[mSequenceTableIndex];
        mCurrentFuncStep = FUNC_STEP_EXIT;
        dispatch(old.mKind, next.mFuncArgument);
        mCurrentFuncStep = FUNC_STEP_ENTER;
        dispatch(next.mKind, next.mFuncArgument);
    }
    constexpr bool running() const {
        return gSequenceTable[mSequenceTableIndex].mKind != 0;
    }
    constexpr void step() {
        auto command = gSequenceTable[mSequenceTableIndex];
        dispatch(command.mKind, command.mFuncArgument);
        mPos.y += mVelocity.y;
    }
};

// Positive Y points down in the port. Both shafts share the same trip.
struct LiftFrame {
    std::int16_t dy;
    std::int8_t tilt;
    constexpr int angle() const {
        return tilt * 0x100;
    }
    bool falling;
};

constexpr auto liftTrip = [] {
    constexpr auto count = [] {
        LiftScript script;
        unsigned n = 1;
        while (script.running()) {
            script.step();
            ++n;
        }
        return n;
    }();
    std::array<LiftFrame, count> trip{};
    LiftScript script;
    for (unsigned i = 1; i < count; ++i) {
        int previous = script.mPos.y;
        script.step();
        // The largest drop is 4.5 pixels per tick. Validate the
        // fixed12 deltas and 1/256-turn steps before narrowing them.
        int dy = previous - script.mPos.y;
        int angle = script.mRotation.mAngleZ;
        if (!std::in_range<std::int16_t>(dy) || angle % 256 || !std::in_range<std::int8_t>(angle / 256)) {
            throw "Unexpected SavageLift motion";
        }
        trip[i] = {std::int16_t(dy), std::int8_t(angle / 256), script.falling};
    }
    return trip;
}();
