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

#include "app/app_settings.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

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
};

struct StrokeResult {
    std::optional<ShotInput> shot;
    bool consumedRmb = false; // RMB cancelled the stroke; the camera must ignore it this frame
    bool consumedEsc = false; // Esc cancelled the stroke; do not open the pause drawer
};

class StrokeController {
public:
    static constexpr double kMaxPullBack = 0.30;        // m of virtual backswing
    static constexpr double kMinPullToShoot = 0.012;    // Pull-release must draw at least 1.2 cm
    static constexpr double kPixelsToMeters = 0.00075;  // Mouse travel -> virtual cue travel
    static constexpr double kMinPushSpeed = 0.06;       // Slower returns are not a stroke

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

    double tipOffsetX() const { return tipOffsetX_; }
    double tipOffsetY() const { return tipOffsetY_; }
    void setTipOffset(double ox, double oy);

    bool strokeArmed() const { return armed_; }
    bool viaSpaceToggle() const { return viaSpace_; }
    double pullBack() const { return pullBack_; }     // Current virtual draw (m), for the cue pose
    double powerPreview() const;                       // 0..1 for the HUD power bar

    // The shot the aim line should predict: the current aim, spin and elevation at the speed the
    // backswing would release now, or a medium pace (kPreviewSpeed) before the stroke is armed.
    static constexpr double kPreviewSpeed = 2.0;
    ShotInput previewShot() const;

    // Power curve used by Pull-Back & Release (exposed for tests and HUD ticks).
    static double pullReleaseSpeed(double pull, double maxSpeed);

private:
    ShotInput makeShot(double speed) const;
    void pushVelocitySample(double v);
    double recentForwardSpeed() const;

    double aimYaw_ = 0.0;
    double manualElevationDeg_ = 0.0;
    double minAutoElevationDeg_ = 0.0;
    double effectiveElevationDeg_ = 0.0;
    double tipOffsetX_ = 0.0;
    double tipOffsetY_ = 0.0;
    double maxCueSpeed_ = 7.5;
    app::StrokeStyle style_ = app::StrokeStyle::PullBackRelease;

    bool armed_ = false;
    bool viaSpace_ = false;
    double pullBack_ = 0.0;
    double maxPull_ = 0.0;

    // Fixed ring of recent forward stroke speeds (no allocation in the input path)
    std::array<double, 6> vel_{};
    int velCount_ = 0;
    int velHead_ = 0;
};

} // namespace snooker::input
