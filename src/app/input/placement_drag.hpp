#pragma once
// Ball-in-hand placement by relative mouse movement (Raylib-free, unit-tested).
// The old placement put the cue ball where the mouse ray met the cloth: from a low cue view a
// one-pixel move could jump it several centimetres. This moves a target by a fixed distance per
// pixel along the camera's own right/forward axes, so the feel is the same from every view.

#include "core/types.hpp"

namespace snooker::input {

struct PlacementInput {
    double mouseDx = 0.0, mouseDy = 0.0; // Pixels this frame (screen y grows downward)
    double viewportH = 1080.0;           // Pixels
    Vec2 cameraForward{0.0, -1.0};       // Camera look direction projected on the table
    double keyX = 0.0, keyY = 0.0;       // Arrow keys: -1..1 (right / forward)
    double dt = 0.0;
    bool precise = false;                // Shift
    double sensitivity = 1.0;            // Settings multiplier
};

struct PlacementBounds {
    double halfWidth = 0.0, halfLength = 0.0, ballRadius = 0.0;
};

class PlacementDrag {
public:
    static constexpr double kMetersPerScreen = 0.55;  // Mouse travel of one screen height
    static constexpr double kKeySpeed = 0.30;         // m/s with the arrow keys
    static constexpr double kPrecise = 0.15;          // Shift: same precision factor as aiming

    void begin(const Vec2& start) { target_ = start; }
    // Moves the target and returns it, kept inside the cushions.
    Vec2 update(const PlacementInput& in, const PlacementBounds& b);
    // The rules clamped the ball (e.g. into the D): follow it so the mouse never drifts away.
    void follow(const Vec2& placed) { target_ = placed; }
    const Vec2& target() const { return target_; }

private:
    Vec2 target_{};
};

} // namespace snooker::input
