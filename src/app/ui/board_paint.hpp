#pragma once

#include "app/rooms/room_art.hpp"
#include "app/rooms/score_board.hpp"

namespace snooker::ui {

// The arena's screen as a picture, in the fonts of the titles. Takes some milliseconds: only when something on it changed.
rooms::Picture paintBoard(const rooms::ScoreBoard& board);

} // namespace snooker::ui
