#pragma once

#include <array>
#include <string>

namespace snooker::ui {

// Turns a ruleset status banner into HUD text.
//  - Once the cue ball is placed, placement instructions ("place the cue ball behind the head
//    string", "has ball in hand", "Place cue ball in the D") are stale and are dropped.
//  - "Player 1/2" becomes the configured player name when one is given (empty: unchanged).
std::string presentBanner(const std::string& raw, bool placing, int activePlayer,
                          const std::array<std::string, 2>& names);

} // namespace snooker::ui
