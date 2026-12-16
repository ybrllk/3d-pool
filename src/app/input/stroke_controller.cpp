#include "app/input/stroke_controller.hpp"

#include <raylib.h>

#include <algorithm>
#include <cmath>

namespace snooker::input {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxPullBack = 0.36;          // 36 cm full backswing
constexpr double kMinPullBackToShoot = 0.022;  // Must pull back at least 2.2 cm to arm shot
constexpr double kVelWindowSec = 0.045;        // 45 ms rolling velocity capture window
} // namespace

void StrokeController::resetForNewTurn(const TableState& /*state*/, double defaultYaw) {
    aimYaw_ = defaultYaw;
    manualElevationDeg_ = 0.0;
    tipOffsetX_ = 0.0;
    tipOffsetY_ = 0.0;
    cancelStroke();
}

void StrokeController::cancelStroke() {
    strokeActive_ = false;
    strokeViaSpaceToggle_ = false;
    pullBackMeters_ = 0.0;
    maxPullBackReached_ = 0.0;
    normalizedPowerPreview_ = 0.0;
    velHistory_.clear();
}

void StrokeController::clampTipOffset() {
    double r = std::sqrt(tipOffsetX_ * tipOffsetX_ + tipOffsetY_ * tipOffsetY_);
    if (r > 0.75) {
        tipOffsetX_ *= 0.75 / r;
        tipOffsetY_ *= 0.75 / r;
    }
}

void StrokeController::setTipOffset(double ox, double oy) {
    tipOffsetX_ = ox;
    tipOffsetY_ = oy;
    clampTipOffset();
}

std::optional<ShotInput> StrokeController::update(
    const TableState& state, const TableGeometry& geom,
    CameraView activeView, const app::AppSettings& settings,
    bool canAimAndShoot, bool uiCapturesMouse, bool uiCapturesKeyboard, float dt) {

    elapsedTime_ += static_cast<double>(dt);
    const double safeDt = std::max(static_cast<double>(dt), 1e-4);

    if (!canAimAndShoot) {
        cancelStroke();
        minAutoElevationDeg_ = geom.computeMinCueElevationDeg(state, aimYaw_);
        effectiveElevationDeg_ = std::max(manualElevationDeg_, minAutoElevationDeg_);
        return std::nullopt;
    }

    const bool shiftDown = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    const bool ctrlDown  = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    const bool altDown   = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);

    // -----------------------------------------------------------------------
    // 1. LIVE MICRO-ADJUSTMENTS (ALWAYS ACTIVE — EVEN DURING PULL-BACK PHASE!)
    // -----------------------------------------------------------------------
    const double microStepRad = static_cast<double>(settings.microAimStepDeg) * (kPi / 180.0);

    // Scroll Wheel (or Touchpad two-finger scroll):
    //   Plain scroll  -> micro-adjust aimYaw (even while pulled back!)
    //   Shift+scroll  -> micro-adjust cue elevation
    //   (Ctrl+scroll reserved for FreeOrbit zoom)
    if (!uiCapturesMouse && !ctrlDown) {
        float wheel = GetMouseWheelMove();
        if (std::abs(wheel) > 0.001f) {
            if (shiftDown) {
                manualElevationDeg_ = std::clamp(manualElevationDeg_ + wheel * 2.0, 0.0, 60.0);
            } else {
                aimYaw_ += static_cast<double>(wheel) * microStepRad;
            }
        }
    }

    // Arrow Keys (also active during pull-back for crisp mouse + touchpad micro-adjustments):
    if (!uiCapturesKeyboard) {
        // Left/Right tap -> crisp single micro-step; hold -> smooth micro-rotation
        if (IsKeyPressed(KEY_LEFT))  aimYaw_ -= microStepRad;
        if (IsKeyPressed(KEY_RIGHT)) aimYaw_ += microStepRad;
        if (IsKeyDown(KEY_LEFT))     aimYaw_ -= microStepRad * 8.5 * safeDt;
        if (IsKeyDown(KEY_RIGHT))    aimYaw_ += microStepRad * 8.5 * safeDt;

        // Up/Down -> cue elevation
        if (IsKeyPressed(KEY_UP))    manualElevationDeg_ = std::clamp(manualElevationDeg_ + 1.5, 0.0, 60.0);
        if (IsKeyPressed(KEY_DOWN))  manualElevationDeg_ = std::clamp(manualElevationDeg_ - 1.5, 0.0, 60.0);
        if (IsKeyDown(KEY_UP))       manualElevationDeg_ = std::clamp(manualElevationDeg_ + 18.0 * safeDt, 0.0, 60.0);
        if (IsKeyDown(KEY_DOWN))     manualElevationDeg_ = std::clamp(manualElevationDeg_ - 18.0 * safeDt, 0.0, 60.0);

        // Alt + WASD -> keyboard/touchpad-friendly tip spin nudges; Alt+X resets spin
        if (altDown) {
            const double spinSpeed = 1.2 * safeDt;
            if (IsKeyDown(KEY_W)) tipOffsetY_ += spinSpeed;
            if (IsKeyDown(KEY_S)) tipOffsetY_ -= spinSpeed;
            if (IsKeyDown(KEY_D)) tipOffsetX_ += spinSpeed;
            if (IsKeyDown(KEY_A)) tipOffsetX_ -= spinSpeed;
            if (IsKeyPressed(KEY_X)) resetTipOffset();
            clampTipOffset();
        }
    }

    // Recompute auto-elevation clearance for current aimYaw
    minAutoElevationDeg_ = geom.computeMinCueElevationDeg(state, aimYaw_);
    if (manualElevationDeg_ < minAutoElevationDeg_) {
        effectiveElevationDeg_ = minAutoElevationDeg_;
    } else {
        effectiveElevationDeg_ = manualElevationDeg_;
    }

    // -----------------------------------------------------------------------
    // 2. STROKE ENTRY & CANCELLATION (Mouse Hold LMB + Touchpad Space Toggle)
    // -----------------------------------------------------------------------
    if (!uiCapturesKeyboard && IsKeyPressed(KEY_SPACE)) {
        if (!strokeActive_) {
            strokeActive_ = true;
            strokeViaSpaceToggle_ = true;
            pullBackMeters_ = 0.0;
            maxPullBackReached_ = 0.0;
            velHistory_.clear();
        } else {
            cancelStroke();
            return std::nullopt;
        }
    }

    if (!strokeActive_ && !uiCapturesMouse && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        strokeActive_ = true;
        strokeViaSpaceToggle_ = false;
        pullBackMeters_ = 0.0;
        maxPullBackReached_ = 0.0;
        velHistory_.clear();
    }

    // Right-click or Esc always cancels an armed stroke cleanly
    if (strokeActive_ && (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(KEY_ESCAPE))) {
        cancelStroke();
        return std::nullopt;
    }

    // -----------------------------------------------------------------------
    // 3. COARSE MOUSE AIMING (When not currently in Stroke Mode)
    // -----------------------------------------------------------------------
    const Vector2 mouseDelta = GetMouseDelta();

    if (!strokeActive_) {
        if (!uiCapturesMouse) {
            // In Cue POV: right-drag OR plain mouse drag (or moving mouse with RMB held) aims smoothly.
            // To stay super comfortable on laptop touchpads without pointer-lock traps:
            //   - Right-Click drag always rotates aim smoothly in Cue POV
            //   - In Cue POV, plain Left-Click enters stroke; drag while holding Shift+hover or
            //     moving mouse horizontally in Cue POV with RMB rotates aim cleanly.
            //   - Additionally, let Q / E rotate aim smoothly for effortless touchpad play!
            const double fineScale = shiftDown ? 0.12 : 1.0;
            if (activeView == CameraView::CueAimPOV && IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
                aimYaw_ += static_cast<double>(mouseDelta.x) * 0.0032 * settings.aimSensitivity * fineScale;
            }
            if (!uiCapturesKeyboard && !altDown) {
                const double keyRate = 0.85 * settings.aimSensitivity * fineScale;
                if (IsKeyDown(KEY_Q) || (activeView == CameraView::CueAimPOV && IsKeyDown(KEY_A))) {
                    aimYaw_ -= keyRate * safeDt;
                }
                if (IsKeyDown(KEY_E) || (activeView == CameraView::CueAimPOV && IsKeyDown(KEY_D))) {
                    aimYaw_ += keyRate * safeDt;
                }
            }
        }
        return std::nullopt;
    }

    // -----------------------------------------------------------------------
    // 4. ACTIVE PULL-BACK & PUSH-FORWARD VELOCITY DELIVERY
    // -----------------------------------------------------------------------
    // If entered via Hold-LMB and user releases LMB without pushing through -> cancel cleanly
    if (!strokeViaSpaceToggle_ && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        cancelStroke();
        return std::nullopt;
    }

    // Positive mouseDelta.y = mouse pulled DOWN toward user = pulling cue BACK
    // Negative mouseDelta.y = mouse pushed UP away from user = pushing cue FORWARD to strike
    const double metersPerPixel = 0.00115 * static_cast<double>(settings.strokeSensitivity);
    const double dyMeters = static_cast<double>(mouseDelta.y) * metersPerPixel;
    const double dxPixels = static_cast<double>(mouseDelta.x);

    const double prevPullBack = pullBackMeters_;
    pullBackMeters_ = std::clamp(pullBackMeters_ + dyMeters, 0.0, kMaxPullBack);
    maxPullBackReached_ = std::max(maxPullBackReached_, pullBackMeters_);

    // Forward cue velocity sample (positive when pushing forward, i.e., mouseDelta.y < 0)
    const double forwardVel = (-dyMeters) / safeDt;
    const double lateralVel = dxPixels / safeDt;
    velHistory_.push_back(VelSample{elapsedTime_, forwardVel, lateralVel});
    while (!velHistory_.empty() && (elapsedTime_ - velHistory_.front().time) > kVelWindowSec) {
        velHistory_.pop_front();
    }

    // Show intuitive live stroke gauge (tracks backswing depth while drawing back)
    normalizedPowerPreview_ = std::clamp(pullBackMeters_ / kMaxPullBack, 0.0, 1.0);

    // Strike triggers when cue crosses forward through zero (impact with cue ball)
    if (maxPullBackReached_ >= kMinPullBackToShoot && prevPullBack > 0.0 && pullBackMeters_ <= 0.0001) {
        // Compute smoothed forward velocity from recent delivery window (rejects cheap-mouse spikes)
        double weightedSum = 0.0;
        double weightTotal = 0.0;
        double peakVel = 0.0;
        double avgLateral = 0.0;
        int latCount = 0;

        for (const auto& smp : velHistory_) {
            if (smp.forwardVel > 0.02) {
                double age = elapsedTime_ - smp.time;
                double w = std::max(0.1, 1.0 - age / kVelWindowSec);
                weightedSum += smp.forwardVel * w;
                weightTotal += w;
                peakVel = std::max(peakVel, smp.forwardVel);
                avgLateral += smp.lateralVel;
                ++latCount;
            }
        }

        const double avgForward = (weightTotal > 0.0) ? (weightedSum / weightTotal) : 0.0;
        // Blend 65% smoothed average + 35% peak for crisp, jitter-free responsiveness
        const double rawStrokeSpeed = 0.65 * avgForward + 0.35 * peakVel;

        if (rawStrokeSpeed > 0.08) {
            // Natural snooker touch curve: gentle touch stays delicate, brisk push reaches full power
            const double scaled = rawStrokeSpeed * 1.45;
            const double cueSpeed = std::clamp(scaled, 0.16, geom.spec().maxCueSpeed);

            ShotInput shot{};
            shot.aimYaw = aimYaw_;
            shot.elevationDeg = effectiveElevationDeg_;
            shot.cueSpeed = cueSpeed;
            shot.tipOffsetX = tipOffsetX_;
            shot.tipOffsetY = tipOffsetY_;

            // Optional Pro Free-Stroke: horizontal delivery drift adds realistic aim/side deviation
            if (settings.proFreeStroke && latCount > 0) {
                const double meanLat = avgLateral / static_cast<double>(latCount);
                const double clampedLat = std::clamp(meanLat * 0.00012, -0.045, 0.045);
                shot.aimYaw += clampedLat;
                shot.tipOffsetX = std::clamp(shot.tipOffsetX + clampedLat * 4.0, -0.75, 0.75);
            }

            cancelStroke();
            return shot;
        }
    }

    return std::nullopt;
}

} // namespace snooker::input
