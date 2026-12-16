#pragma once

#include "app/app_settings.hpp"
#include "app/input/camera_rig.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <deque>
#include <optional>

namespace snooker::input {

// Pull-back & push-forward velocity-based stroke controller with:
// - Dual activation: Hold Left-Click (mouse) OR Space toggle (touchpad-friendly)
// - Live micro-adjustments via Scroll Wheel & Left/Right arrows EVEN during pull-back
// - Cue elevation via Up/Down arrows & Shift+Scroll (auto-clamped above obstruction clearance)
// - Aim-locked by default + optional Pro Free-Stroke horizontal drift
class StrokeController {
public:
    void resetForNewTurn(const TableState& state, double defaultYaw = 0.0);
    void cancelStroke();

    // Updates aim, elevation, tip offset, and pull-back/push-forward delivery.
    // Returns a populated ShotInput on the exact frame the cue tip strikes the cue ball.
    std::optional<ShotInput> update(const TableState& state, const TableGeometry& geom,
                                    CameraView activeView, const app::AppSettings& settings,
                                    bool canAimAndShoot, bool uiCapturesMouse,
                                    bool uiCapturesKeyboard, float dt);

    double aimYaw() const { return aimYaw_; }
    void setAimYaw(double yaw) { aimYaw_ = yaw; }

    double effectiveElevationDeg() const { return effectiveElevationDeg_; }
    double minAutoElevationDeg() const { return minAutoElevationDeg_; }
    bool isAutoElevated() const { return minAutoElevationDeg_ > 0.5; }

    double tipOffsetX() const { return tipOffsetX_; }
    double tipOffsetY() const { return tipOffsetY_; }
    void setTipOffset(double ox, double oy);
    void resetTipOffset() { tipOffsetX_ = 0.0; tipOffsetY_ = 0.0; }

    bool isStrokeActive() const { return strokeActive_; }
    bool isTouchpadToggleMode() const { return strokeViaSpaceToggle_; }
    double pullBackMeters() const { return pullBackMeters_; }
    double normalizedPowerPreview() const { return normalizedPowerPreview_; }

private:
    struct VelSample {
        double time = 0.0;
        double forwardVel = 0.0; // m/s equivalent forward stroke speed
        double lateralVel = 0.0; // Horizontal drift (used only in Pro Free-Stroke)
    };

    double aimYaw_ = 0.0;
    double manualElevationDeg_ = 0.0;
    double minAutoElevationDeg_ = 0.0;
    double effectiveElevationDeg_ = 0.0;
    double tipOffsetX_ = 0.0;
    double tipOffsetY_ = 0.0;

    bool strokeActive_ = false;
    bool strokeViaSpaceToggle_ = false;
    double pullBackMeters_ = 0.0;
    double maxPullBackReached_ = 0.0;
    double normalizedPowerPreview_ = 0.0;
    double elapsedTime_ = 0.0;

    std::deque<VelSample> velHistory_;

    void clampTipOffset();
};

} // namespace snooker::input
