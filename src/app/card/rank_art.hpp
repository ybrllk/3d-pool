#pragma once

// Paints the emblems of the ranks: a ball in the tier's own material, in a setting that grows from tier to tier. The
// number on the ball and what moves round it are drawn on top (ui/rank_view.cpp).

#include "app/cues/cue_art.hpp"
#include "app/rank/rank.hpp"

namespace snooker::card {

// What a tier is known by, for emblem, card and screens.
struct TierColours {
    cues::Rgb dark, mid, bright, light; // Of its metal
    cues::Rgb glow;                     // Of the light round it
    cues::Rgb ground, deep;             // Behind it, near the light and far from it
};
const TierColours& coloursOf(rank::Tier tier);
// The number its ball wears: 1 for Chalk to 8 for Black Eight.
constexpr int ballOf(rank::Tier tier) { return static_cast<int>(tier) + 1; }

inline constexpr float kEmblem = 512.0f;                                    // Units across
inline constexpr float kEmblemX = 256.0f, kEmblemY = 270.0f, kEmblemBall = 84.0f; // Its ball
cues::Picture paintEmblem(rank::Tier tier, int size);

} // namespace snooker::card
