#include "app/input/pad_play.hpp"

#include <algorithm>

namespace snooker::input {

namespace {
constexpr double kHeightPerSec = 200.0; // In the camera's mouse pixels: the whole range in about a second
constexpr double kOrbitPerSec = 320.0;
constexpr double kTiltPerSec = 220.0;
constexpr double kZoomPerSec = 9.0;
constexpr double kPlaceSpeed = 2.2; // Against the arrow keys

double axis(bool plus, bool minus) { return (plus ? 1.0 : 0.0) - (minus ? 1.0 : 0.0); }
} // namespace

void padStroke(const PadFrame& pad, bool placing, StrokeInput& in) {
    in.precise = pad.isDown(PadButton::L1);
    in.pull = pad.pull;
    in.push = pad.push;
    in.pushIsSwitch = pad.pushIsSwitch;
    in.padShoot = pad.wasPressed(PadButton::A);
    in.padCancel = pad.wasPressed(PadButton::B);
    const bool spin = pad.isDown(PadButton::R1);
    if (spin) {
        in.spinStickX = stickCurve(pad.right.x);
        in.spinStickY = stickCurve(pad.right.y);
        in.spinCentre = pad.wasPressed(PadButton::RightStick);
    }
    if (placing) return;
    if (!spin) in.aimStick = stickCurve(pad.right.x);
    in.nudgeLeft = pad.isDown(PadButton::Left);
    in.nudgeRight = pad.isDown(PadButton::Right);
    in.up = in.up || pad.isDown(PadButton::Up);
    in.down = in.down || pad.isDown(PadButton::Down);
}

CameraInput padCamera(const PadFrame& pad, CameraMode mode, double dt) {
    CameraInput c{};
    const double x = stickCurve(pad.left.x), y = stickCurve(pad.left.y);
    if (mode == CameraMode::FreeOrbit) {
        if (pad.isDown(PadButton::L1)) {
            c.zoom = y * kZoomPerSec * dt;
        } else {
            c.dragDx = -x * kOrbitPerSec * dt; // The camera goes the way the stick points
            c.dragDy = y * kTiltPerSec * dt;
        }
    } else {
        c.zoom = x * kZoomPerSec * dt;
        c.dragDy = y * kHeightPerSec * dt;
    }
    return c;
}

void padPlacement(const PadFrame& pad, PlacementInput& in) {
    const bool spin = pad.isDown(PadButton::R1);
    if (!spin) {
        in.keyX += stickCurve(pad.right.x) * kPlaceSpeed;
        in.keyY += stickCurve(pad.right.y) * kPlaceSpeed;
    }
    in.keyX += axis(pad.isDown(PadButton::Right), pad.isDown(PadButton::Left)) * 0.25;
    in.keyY += axis(pad.isDown(PadButton::Up), pad.isDown(PadButton::Down)) * 0.25;
    in.precise = in.precise || pad.isDown(PadButton::L1);
}

PadX padXJob(bool canPushOut, bool canCall, bool practice) {
    if (canPushOut) return PadX::PushOut;
    if (canCall) return PadX::CallPocket;
    return practice ? PadX::Undo : PadX::None;
}

PadView padViewJob(bool canExtend, bool practice, bool hasReplay) {
    if (canExtend) return PadView::ExtraTime;
    if (practice) return PadView::Retry;
    return hasReplay ? PadView::Replay : PadView::None;
}

} // namespace snooker::input
