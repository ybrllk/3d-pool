#pragma once

#include <string>

namespace snooker::app {

// Tries an invisible OpenGL 3.3 window. Raylib does not check whether its own window opened and
// crashes when it did not, so this must pass before InitWindow. Returns "" when the PC can run
// the game, else the driver's reason.
std::string probeOpenGL33();

// Shows a message the player cannot miss: a dialog on Windows (which has no console), and the
// error stream everywhere.
void showFatalError(const std::string& message);

} // namespace snooker::app
