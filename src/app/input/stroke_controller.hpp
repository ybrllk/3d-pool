#pragma once

// Dual-style cue stroke controller. Pure C++ (no Raylib): the app samples devices into a
// StrokeInput each frame, so every rule below is unit-tested headless.
//
//  Aim          mouse X (CueAim view, button up) or setAimTowards() for point-and-click views
//  Micro-aim    scroll / Left-Right arrows, live EVEN during pull-back; Shift = 0.15x on arrows
//  Elevation    Up/Down arrows, Shift+Scroll; auto-raised above obstructing balls / cushions
//  Stroke       hold LMB (or press Space once on touchpads) and draw the mouse back
//    Pull-Back & Release (default): power = drawn distance, fires on button / Space release
//    Velocity Push-Through: push forward through the ball; tip speed = stroke speed at contact
//  Cancel       RMB, Esc or the HUD button while a stroke is armed (consumed: no RMB conflict)
//  Spin         W/A/S/D nudge the tip offset (Spin Dial sets it directly)
//  Controller   right stick aims (slower once the cue is drawn), L2 draws the cue back, R2 pushes
//               it through; power is locked as R2 starts to move. A shoots too while L2 is held.
//               Letting go of L2, or B, cancels. L2 must come up before the next stroke.

#include "app/app_settings.hpp"
#include "core/table_geometry.hpp"
#include "core/cue_room.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace snooker::input {

struct StrokeInput {
    double mouseDx = 0.0;     // Pixels this frame
    double mouseDy = 0.0;     // Pixels this frame (+ = toward the player = draw back)
    double scroll = 0.0;      // Wheel notches this frame
    bool lmbPressed = false;
    bool lmbDown = false;
    bool lmbReleased = false;
    bool rmbPressed = false;
    bool escPressed = false;
    bool spacePressed = false;
    bool cancelButton = false;
    bool shift = false;
    bool left = false, right = false, up = false, down = false; // Held keys
    bool spinUp = false, spinDown = false, spinLeft = false, spinRight = false;
    bool mouseAim = true;     // Plain mouse X aims (CueAim view); false in orbit / top-down
    bool scrollAims = true;   // False where plain scroll belongs to the camera (Free Orbit)

    // Controller
    double aimStick = 0.0;               // -1..1, + turns right
    double spinStickX = 0.0, spinStickY = 0.0; // -1..1
    bool spinCentre = false;
    bool precise = false;                // L1
    bool nudgeLeft = false, nudgeRight = false; // Held: one step, then a slow turn
    double pull = 0.0, push = 0.0;       // Triggers, 0..1
    bool pushIsSwitch = false;           // R2 is only on or off: no speed to read
    bool padShoot = false;               // A pressed
    bool padCancel = false;              // B pressed
};

struct StrokeResult {
    std::optional<ShotInput> shot;
    bool consumedRmb = false; // RMB cancelled the stroke; the camera must ignore it this frame
    bool consumedEsc = false; // Esc cancelled the stroke; do not open the pause drawer
    double turned = 0.0;      // How far the player turned the aim (rad)
};

class StrokeController {
public:
    static constexpr double kMaxPullBack = 0.30;        // m of virtual backswing
    static constexpr double kMinPullToShoot = 0.012;    // Pull-release must draw at least 1.2 cm
    static constexpr double kPixelsToMeters = 0.00075;  // Mouse travel -> virtual cue travel
    static constexpr double kMinPushSpeed = 0.06;       // Slower returns are not a stroke
    static constexpr double kStickAimDegPerSec = 70.0;  // Right stick at the edge
    static constexpr double kArmedStick = 0.25;         // ... once the cue is drawn back
    static constexpr double kPullStart = 0.08;          // L2 travel before the cue moves
    static constexpr double kPullHold = 0.08;           // s a finger may slip off L2 before it counts
    static constexpr double kPushStart = 0.05;          // R2: power locks
    static constexpr double kPushFire = 0.35;           // R2: shoots (Pull-Back & Release)
    static constexpr double kPushEnd = 0.80;            // R2: shoots (Push-Through)
    static constexpr double kFastPush = 0.045;          // s from start to end for a full-power push

    void resetForNewTurn(double defaultYaw);
    void cancelStroke();

    StrokeResult update(const StrokeInput& in, const app::AppSettings& settings, const TableState& state,
                        const TableGeometry& geom, bool canShoot, double dt);

    double aimYaw() const { return aimYaw_; }
    void setAimYaw(double yaw);
    // Point-and-click aim (top-down / orbit): face the cue ball toward a slate point.
    void setAimTowards(const Vec2& cueBall, const Vec2& point);

    double manualElevationDeg() const { return manualElevationDeg_; }
    void setManualElevationDeg(double deg);
    double effectiveElevationDeg() const { return effectiveElevationDeg_; }
    double minAutoElevationDeg() const { return minAutoElevationDeg_; }

    // Where the tip hits: as set, but no lower than what stands behind the cue ball lets it.
    double tipOffsetX() const { return tipOffsetX_; }
    double tipOffsetY() const { return std::max(tipOffsetY_, room_.reach(tipOffsetX_, manualElevationDeg_)); }
    void setTipOffset(double ox, double oy);
    // The player wants to hit lower than the cue can get.
    bool tipBlocked() const { return tipOffsetY() > tipOffsetY_ + 1e-6; }
    const CueRoom& room() const { return room_; }

    bool strokeArmed() const { return armed_; }
    bool viaSpaceToggle() const { return viaSpace_; }
    bool viaPad() const { return viaPad_; }
    double pullBack() const { return pullBack_; }     // Current virtual draw (m), for the cue pose
    double powerPreview() const;                       // 0..1 for the HUD power bar

    // The shot a release would play now: the current aim, spin and elevation at the backswing's
    // speed, or a medium pace (kPreviewSpeed) before the stroke is armed. For the dial and the cue.
    static constexpr double kPreviewSpeed = 2.0;
    ShotInput previewShot() const;

    // The shot the aim line predicts: always at one pace. Following the backswing's speed swung the
    // object ball's line by up to 5 degrees while the cue itself never turned. From about this
    // speed up, throw with spin changes little, so the line holds for all but softer spin shots and
    // side spin near full power.
    static constexpr double kAimLineSpeed = 3.0;
    ShotInput aimLineShot() const { return makeShot(kAimLineSpeed); }

    // How far out the tip holds, in ball radii, for the backswing as it is now. Pushing through has
    // no speed until the cue lands, so it shows what holds at any speed.
    double safeTip() const;

    // The most this shot may have, as a share of the cue's top speed (a story's sore wrist). Every way of
    // shooting keeps to it: the pull stops there, and a harder push is no harder.
    void setPowerLimit(double share) { powerLimit_ = std::clamp(share, 0.05, 1.0); }
    double powerLimit() const { return powerLimit_; }

    // Power curve used by Pull-Back & Release (exposed for tests and HUD ticks).
    static double pullReleaseSpeed(double pull, double maxSpeed);

private:
    ShotInput makeShot(double speed) const;
    double topSpeed() const { return maxCueSpeed_ * powerLimit_; }
    double pullEnd() const; // How far back the cue goes
    void padStroke(const StrokeInput& in, double step, StrokeResult& out);
    void pushVelocitySample(double v);
    double recentForwardSpeed() const;

    double aimYaw_ = 0.0;
    double manualElevationDeg_ = 0.0;
    double minAutoElevationDeg_ = 0.0;
    double effectiveElevationDeg_ = 0.0;
    CueRoom room_{};
    double tipOffsetX_ = 0.0; // As set by the player
    double tipOffsetY_ = 0.0;
    double maxCueSpeed_ = 7.5;
    double powerLimit_ = 1.0;
    bool miscues_ = true;
    app::StrokeStyle style_ = app::StrokeStyle::PullBackRelease;

    bool armed_ = false;
    bool viaSpace_ = false;
    bool viaPad_ = false;
    bool padLatch_ = false;   // L2 has been down since before this stroke: wait for it to come up
    bool pushing_ = false;    // R2 is on its way: power is locked
    double pullHeld_ = 0.0;   // L2, ignoring a finger that slips for a moment
    double pullAge_ = 0.0;
    double pushPrev_ = 0.0;
    double pushTime_ = 0.0;   // s since R2 passed kPushStart
    double nudgeAge_ = 0.0;
    double pullBack_ = 0.0;
    double maxPull_ = 0.0;

    // Fixed ring of recent forward stroke speeds (no allocation in the input path)
    std::array<double, 6> vel_{};
    int velCount_ = 0;
    int velHead_ = 0;
};

} // namespace snooker::input
