#include "core/miscue.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace snooker {

namespace {
constexpr double kEdge = 1e-9;        // A tip put exactly on the edge holds
constexpr double kSlidingGrip = 0.4;  // A tip that slides grips less than one that holds
constexpr double kPushLeft = 0.45;    // Share of the push that arrives before the tip is off the ball
constexpr double kLeastWander = 0.05; // Radians, see wander()
constexpr double kMostWander = 0.14;
constexpr double kSteepFrom = 10.0;   // Degrees over an obstacle: a normal bridge up to here...
constexpr double kSteepTo = 40.0;     // ...and on the fingertips from here

double tipDistance(const ShotInput& s) { return std::sqrt(s.tipOffsetX * s.tipOffsetX + s.tipOffsetY * s.tipOffsetY); }

// A tip that slides off the top or bottom comes off to one side or the other. Which one is read
// from the shot itself, so that a replay or a retry does the same again. A tip that was already to
// one side slips off that side, which adds to the push away from it.
double wander(const ShotInput& s) {
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (const double v : {s.aimYaw, s.cueSpeed, s.tipOffsetX, s.tipOffsetY}) {
        h = (h ^ std::bit_cast<uint64_t>(v)) * 0xBF58476D1CE4E5B9ull;
        h ^= h >> 31;
    }
    const double u = static_cast<double>(h >> 11) * 0x1.0p-53; // 0..1
    const double size = kLeastWander + (kMostWander - kLeastWander) * std::abs(2.0 * u - 1.0);
    const bool left = std::abs(s.tipOffsetX) > 0.02 ? s.tipOffsetX > 0.0 : u < 0.5;
    return left ? -size : size;
}
} // namespace

double tipLimit(double cueSpeed, double maxCueSpeed, double steepDeg) {
    const double power = maxCueSpeed > 0.0 ? std::clamp(cueSpeed / maxCueSpeed, 0.0, 1.0) : 0.0;
    const double steep = std::clamp((steepDeg - kSteepFrom) / (kSteepTo - kSteepFrom), 0.0, 1.0);
    return (kSoftTipLimit + (kHardTipLimit - kSoftTipLimit) * power) * (1.0 - kSteepLoss * steep);
}

bool isMiscue(const ShotInput& shot, double maxCueSpeed, double steepDeg) {
    return tipDistance(shot) > tipLimit(shot.cueSpeed, maxCueSpeed, steepDeg) + kEdge;
}

ShotInput withinTipLimit(ShotInput shot, double maxCueSpeed, double steepDeg) {
    if (!isMiscue(shot, maxCueSpeed, steepDeg)) return shot;
    const double k = tipLimit(shot.cueSpeed, maxCueSpeed, steepDeg) / tipDistance(shot);
    shot.tipOffsetX *= k;
    shot.tipOffsetY *= k;
    return shot;
}

TipSlip slipOf(const ShotInput& shot, double maxCueSpeed, double steepDeg) {
    if (!isMiscue(shot, maxCueSpeed, steepDeg)) return {1.0, 0.0, shot.tipOffsetX, shot.tipOffsetY};
    const double d = tipDistance(shot);
    const double sideways = shot.tipOffsetX / d, upward = shot.tipOffsetY / d;
    // A tip that holds pushes along the cue. One that slides pushes nearly straight into the ball,
    // away from the side it hit; `lever` is what is left of the push's distance from the centre.
    const double lever = kSlidingGrip * tipLimit(shot.cueSpeed, maxCueSpeed, steepDeg);
    const double turned = dm::asin(std::min(d, kMaxTipOffset)) - dm::asin(lever);
    TipSlip s{};
    s.push = kPushLeft * dm::cos(turned); // The part into or off the slate is lost: the ball stays down
    s.yaw = -turned * sideways + wander(shot) * std::abs(upward);
    s.offsetX = lever * sideways;
    s.offsetY = lever * upward;
    return s;
}

} // namespace snooker
