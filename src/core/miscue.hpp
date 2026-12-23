#pragma once

#include "core/types.hpp"

namespace snooker {

// Miscues: how far from the ball's centre the tip can hit before the chalk stops holding it.
// About half the ball's radius on a real table. A little more here on a soft stroke, because a hard
// one is less accurate. There is no luck in it: the same shot always holds or always slips.
inline constexpr double kSoftTipLimit = 0.60; // In ball radii, at no speed
inline constexpr double kHardTipLimit = 0.50; // ... at the table's top cue speed
inline constexpr double kMaxTipOffset = 0.75; // As far out as the tip can be aimed at all

// A cue that has to come in steeply over a ball or a cushion holds less well (`steepDeg`, see
// CueRoom::Held): up to this share less at 40 degrees. A jump shot in the open is not affected.
inline constexpr double kSteepLoss = 0.30;

double tipLimit(double cueSpeed, double maxCueSpeed, double steepDeg = 0.0);
bool isMiscue(const ShotInput& shot, double maxCueSpeed, double steepDeg = 0.0);
// The same shot with its tip moved in to the edge of what holds, if it was outside.
ShotInput withinTipLimit(ShotInput shot, double maxCueSpeed, double steepDeg = 0.0);

// What a slipping tip does to the cue ball.
struct TipSlip {
    double push = 1.0;    // Share of the stroke that still reaches the ball
    double yaw = 0.0;     // Radians the ball leaves off the aim line (+ = right)
    double offsetX = 0.0; // Where the push acts, for the little spin that is left
    double offsetY = 0.0;
};
TipSlip slipOf(const ShotInput& shot, double maxCueSpeed, double steepDeg = 0.0);

} // namespace snooker
