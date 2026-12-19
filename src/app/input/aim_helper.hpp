#pragma once

#include "core/types.hpp"

#include <optional>

namespace snooker::input {

// First ball the cue ball would touch travelling from its spot along `dir` (unit, x/z), or -1.
int firstContact(const TableState& table, double ballRadius, Vec2 dir);

// Opening aim: the direction closest to `rackSpot` whose first contact is an eligible object
// ball (`redsOnly` limits snooker break-offs to the reds, so a thin cut on the end red is found
// when pink and blue cover the pack). Returns a point on that line at the rack spot's distance.
std::optional<Vec2> openingAimPoint(const TableState& table, double ballRadius, Vec2 rackSpot, bool redsOnly);

} // namespace snooker::input
