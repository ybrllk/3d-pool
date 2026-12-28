#pragma once

#include "app/cues/cue_rack.hpp"
#include "app/cues/cue_shape.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace snooker::renderer {

struct CuePose {
    double aimYaw = 0.0;       // Core convention: 0 = -Z, + = right
    double elevationDeg = 3.0;
    double tipOffsetX = 0.0;   // In ball radii
    double tipOffsetY = 0.0;
    double pullBack = 0.0;     // Metres the tip is drawn back from the ball
    cues::Choice choice{};
};

// Where the cue lies: one place for its picture and for its shadow.
struct CueLine {
    Vec3 tip{};
    Vec3 forward{}; // Towards the ball and down
    Vec3 right{};
};
inline CueLine cueLine(const Vec3& ball, double ballRadius, const CuePose& pose) {
    const double elev = pose.elevationDeg * std::numbers::pi / 180.0;
    const Vec3 right{std::cos(pose.aimYaw), 0.0, std::sin(pose.aimYaw)};
    const Vec3 fwd{std::sin(pose.aimYaw) * std::cos(elev), -std::sin(elev), -std::cos(pose.aimYaw) * std::cos(elev)};
    const Vec3 up = right.cross(fwd);
    const double ox = std::clamp(pose.tipOffsetX, -0.8, 0.8), oy = std::clamp(pose.tipOffsetY, -0.8, 0.8);
    const double depth = std::sqrt(std::max(0.0, 1.0 - ox * ox - oy * oy));
    const double gap = 0.006 + std::max(0.0, pose.pullBack);
    return {ball + (right * ox + up * oy) * ballRadius - fwd * (ballRadius * depth + gap), fwd, right};
}

// The cue as the lamp sees it: a stick that gets thicker towards the handle.
struct CueShade {
    Vec3 tip{}, butt{};
    double tipRadius = 0.0, buttRadius = 0.0; // 0: it casts no shadow
};
inline CueShade cueShade(const Vec3& ball, double ballRadius, const CuePose& pose, int level) {
    if (level <= 0) return {}; // Low draws what a shot needs and no more
    const CueLine line = cueLine(ball, ballRadius, pose);
    const auto parts = cues::parts(pose.choice.type);
    return {line.tip, line.tip - line.forward * cues::length(pose.choice.type), parts.front().r0, parts.back().r1};
}

} // namespace snooker::renderer
