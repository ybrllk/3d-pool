#pragma once

// Paints the player's card: no picture files, and no GPU here. The writing goes on top of it later (ui/card_view.cpp).

#include "app/cues/cue_art.hpp"

namespace snooker::card {

using cues::Picture;
using cues::Rgb;

// The card's own measure: everything on it is placed in these units.
inline constexpr float kWide = 560.0f, kHigh = 353.0f;
inline constexpr float kRim = 10.6f;                        // Of the frame
inline constexpr float kOuterRound = 30.0f, kInnerRound = 21.8f;

constexpr int heightFor(int width) { return static_cast<int>(static_cast<float>(width) * kHigh / kWide + 0.5f); }

// Frame and background, clear outside the round corners.
Picture paintFace(int frame, int background, int width);
Picture paintFrame(int frame, int width);           // With an empty inside, for the strip of choices
Picture paintBackground(int background, int width); // To the edge
// The ball, lit, on a clear ground. The white spot for its number is on it, the number is not.
Picture paintBall(int ball, int size);
int ballNumber(int ball); // 0 for a ball without one
Rgb frameColour(int frame); // The one it is remembered by

} // namespace snooker::card
