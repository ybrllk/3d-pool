#pragma once

#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <optional>
#include <string>

namespace snooker::input {

// First ball the cue ball would touch travelling from its spot along `dir` (unit, x/z), or -1.
int firstContact(const TableState& table, double ballRadius, Vec2 dir);

// Opening aim: the direction closest to `rackSpot` whose first contact is an eligible object
// ball (`redsOnly` limits snooker break-offs to the reds, so a thin cut on the end red is found
// when pink and blue cover the pack). Returns a point on that line at the rack spot's distance.
std::optional<Vec2> openingAimPoint(const TableState& table, double ballRadius, Vec2 rackSpot, bool redsOnly);

// --- Called pocket (Heyball 8-ball) ------------------------------------------------------------

// Pocket the object ball heads for from `from` along `dir` (unit, x/z): the pocket ahead of it
// with the smallest angle off the line, or -1 when none lies within `maxAngleRad`.
int pocketAlongLine(const TableGeometry& geom, Vec2 from, Vec2 dir, double maxAngleRad = 0.35);

// Pocket nearest to `pos`.
int nearestPocket(const TableGeometry& geom, Vec2 pos);

// A pocket named as the player sees it, with `far` the table direction away from them:
// "Far-left corner", "Near-right corner", "Left side" (or "Far side" when looking across).
std::string pocketNameFacing(const TableGeometry& geom, int pocket, Vec2 far);

// Next pocket going clockwise round the table as seen from above (step +1) or back (-1).
int cyclePocket(int pocket, int step);

// The pocket a human player has called. It follows the aim line until the player picks one by
// hand (Q), then stays put until no call is needed (shot played, turn over).
class PocketCaller {
public:
    // Once a frame. `needed` false clears the call; `aimed` is the pocket the aim line points to
    // (-1 when none) and `fallback` the one used before anything is aimed at.
    void update(bool needed, int aimed, int fallback);
    void cycle(int step);
    int pocket() const { return pocket_; }
    bool manual() const { return manual_; }

private:
    int pocket_ = -1;
    bool manual_ = false;
};

} // namespace snooker::input
