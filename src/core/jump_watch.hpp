#pragma once

#include "core/types.hpp"

namespace snooker {

// Follows the cue ball of one shot and says which ball it jumped over, by the snooker definition:
// it passes over any part of a ball, touching it or not, before it has hit one; or it hits its first
// ball from above and comes down beyond it. What it does after that contact, once it has landed or
// met a cushion or another ball, no longer counts. Of several, it is the one with the highest number,
// in snooker the dearest. Call once per slice of the simulation, after the balls have moved; it
// allocates nothing.
void watchJump(const TableState& table, ShotTelemetry& telemetry, double ballRadius);

} // namespace snooker
