#pragma once

#include "core/types.hpp"

#include <array>

namespace snooker {

// The cue itself: straight, with this length and radius along it.
inline constexpr double kCueLength = 1.47;
inline constexpr double cueRadiusAt(double fromTip) { return 0.0065 + 0.0080 * fromTip / kCueLength; }

// What stands behind the cue ball along one line of aim, balls and cushion, and what it leaves of
// the cue ball to hit. The lower the tip, the steeper the cue has to come in over it.
//
// The cue rises by itself as far as is comfortable. What the tip cannot reach from there is blocked,
// until the player raises the cue further. A cue that touches a ball beside it goes over that ball,
// never under, so turning the aim onto a ball lifts the cue at once.
class CueRoom {
public:
    static constexpr double kSteepest = 60.0;   // No cue comes in steeper, degrees
    static constexpr double kNoseCover = 0.004; // Rubber and cloth above the point the balls touch

    CueRoom() = default; // Nothing behind
    CueRoom(const TableSpec& spec, const TableState& state, double aimYaw);

    // The angle at which the cue clears everything for this hit (tip in ball radii, as in ShotInput);
    // it can be below zero.
    double clearDeg(double tipX, double tipY) const;
    // The same as a rule: 0 where a normal, nearly level cue does.
    double neededDeg(double tipX, double tipY) const;
    // How far it rises by itself for this tip.
    double autoDeg(double tipX, double tipY) const;
    // The lowest the tip gets at this angle; -1 when all of the ball is open.
    double lowestTip(double tipX, double elevationDeg) const;
    // The lowest the tip gets with the cue raised to `raisedDeg` by the player, or by itself.
    double reach(double tipX, double raisedDeg) const;

    // The shot as the cue can play it: raised as far as it must be, the tip no lower than it gets.
    struct Held {
        ShotInput shot;            // elevationDeg is left as asked for
        double elevationDeg = 0.0; // The cue's angle
        double steepDeg = 0.0;     // How much of it is what stands behind, for tipLimit()
    };
    Held hold(const ShotInput& shot) const;
    // The same with the tip moved in to where it does not slip either.
    Held holdFirm(const ShotInput& shot, double maxCueSpeed) const;

private:
    struct Obstacle {
        bool ball = false;
        double behind = 0.0; // Along the cue's shadow, from the cue ball's centre
        double aside = 0.0;  // Ball: its centre off the line of aim, + = right
        double top = 0.0;    // Cushion: how high it is there, above the cue ball's centre
    };
    std::array<Obstacle, static_cast<std::size_t>(kMaxBalls) + 2> found_{};
    int count_ = 0;
    double R_ = 0.028575;
};

} // namespace snooker
