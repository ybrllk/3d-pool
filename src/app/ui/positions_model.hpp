#pragma once
// The words of the "Saved positions" sheet (Raylib/ImGui-free, unit-tested).

#include "app/moments/positions.hpp"

#include <string>

namespace snooker::ui {

int ballsLeft(const TableState& t); // Without the cue ball
std::string positionGame(const moments::Position& p);  // "Chinese 8-Ball"
std::string positionBalls(const moments::Position& p); // "7 balls left"
// What a press on a picture does, over the pictures. `canKeep`: there is a position to save now.
std::string positionsHelp(bool canKeep, bool practice, bool matchWaits);

} // namespace snooker::ui
