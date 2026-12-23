#pragma once

#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace snooker::input {

// First ball the cue ball would touch travelling from its spot along `dir` (unit, x/z), or -1.
int firstContact(const TableState& table, double ballRadius, Vec2 dir);

// Opening aim: the direction closest to `rackSpot` whose first contact is an eligible object
// ball (`redsOnly` limits snooker break-offs to the reds, so a thin cut on the end red is found
// when pink and blue cover the pack). Returns a point on that line at the rack spot's distance.
std::optional<Vec2> openingAimPoint(const TableState& table, double ballRadius, Vec2 rackSpot, bool redsOnly);

// Where a turn starts looking: the ball that may be hit (`targets`) with the smallest turn from
// `yaw`, those with a clear way to them first. Nothing when there is none.
std::optional<Vec2> facingAim(const TableState& table, double ballRadius, const std::vector<int>& targets, double yaw);

// The cue as drawn: straight, with this length and radius along it.
inline constexpr double kDrawnCueLength = 1.47;
inline constexpr double drawnCueRadius(double fromTip) { return 0.0065 + 0.0080 * fromTip / kDrawnCueLength; }
// Tip-to-ball height at the contact point, above the slate.
double drawnTipHeight(double ballRadius, double tipOffsetY, double elevationDeg);

// How steeply to draw the cue: at least `playedDeg` (the shot's own elevation), and enough to pass
// over the rails behind the cue ball instead of through them. For the eye only; the shot is
// unchanged. Stops at 32 degrees, where a ball frozen to a cushion would ask for more.
double drawnCueElevationDeg(const TableSpec& spec, Vec2 cueBall, double aimYaw, double tipOffsetY, double playedDeg);
// The same for the balls behind the cue ball: `deg`, or as much more as the whole cue needs to pass
// over them, also while it is drawn back. For the eye only. Stops at 60 degrees.
double drawnCueOverBallsDeg(const TableState& table, double ballRadius, double aimYaw, double tipOffsetX, double tipOffsetY, double deg);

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
