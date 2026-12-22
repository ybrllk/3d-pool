#pragma once

// Words what the rules report (core/messages.hpp) in the language in use.

#include "core/messages.hpp"
#include "core/ruleset_types.hpp"

#include <array>
#include <string>

namespace snooker::text {

const char* colourName(BallColor c);
// "Scratch - cue ball potted", without "Foul:" in front. "" for no foul.
std::string foulText(const FoulCause& cause);
// For the match line: "On the 3", "On solids", "Open table". "" when nothing is on.
std::string ballOnText(const BallOn& on);
// The line under the score bar. Once the cue ball is placed, `placing` is false and the lines that
// ask for it say whose turn it is instead. An empty name reads "Player 1" / "Player 2".
std::string noticeText(const Notice& n, bool placing, int activePlayer, const std::array<std::string, 2>& names);

} // namespace snooker::text
