#pragma once

#include "app/input/gamepad.hpp"

namespace snooker::input {

// Every controller as it stands this frame. `unknown` is set when one is plugged in that the
// system sees but whose buttons it cannot name; it reads as not connected.
PadRaws readPads(bool* unknown = nullptr);

} // namespace snooker::input
