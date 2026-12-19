#include "app/input/placement_drag.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::input {

Vec2 PlacementDrag::update(const PlacementInput& in, const PlacementBounds& b) {
    Vec2 fwd = in.cameraForward;
    const double len = fwd.length();
    fwd = len > 1e-6 ? fwd * (1.0 / len) : Vec2{0.0, -1.0};
    const Vec2 right{-fwd.z, fwd.x}; // Forward rotated a quarter turn clockwise (seen from above)

    const double scale = std::max(0.05, in.sensitivity) * (in.precise ? kPrecise : 1.0);
    const double perPx = kMetersPerScreen / std::max(1.0, in.viewportH) * scale;
    const double across = in.mouseDx * perPx + in.keyX * kKeySpeed * scale * in.dt;
    const double ahead = -in.mouseDy * perPx + in.keyY * kKeySpeed * scale * in.dt;
    target_ = target_ + right * across + fwd * ahead;

    const double mx = std::max(0.0, b.halfWidth - b.ballRadius);
    const double mz = std::max(0.0, b.halfLength - b.ballRadius);
    target_.x = std::clamp(target_.x, -mx, mx);
    target_.z = std::clamp(target_.z, -mz, mz);
    return target_;
}

} // namespace snooker::input
