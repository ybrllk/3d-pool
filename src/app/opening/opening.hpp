#pragma once

// The first thing seen: the name over the game's own table, and any press breaks the rack. A real break by the game's own
// physics, slowed down as the balls part. No drawing and no sound here. Raylib-free and unit-tested.

#include "app/input/camera_rig.hpp"
#include "core/physics_solver.hpp"
#include "core/ruleset_types.hpp"

#include <cstdint>
#include <vector>

namespace snooker::opening {

inline constexpr double kSlowFor = 0.70;   // s the balls take to part
inline constexpr double kCoverFrom = 1.30; // s after the hit the 8 sets off for the player
inline constexpr double kCoverFor = 0.42;

class Opening {
public:
    enum class Stage : uint8_t { Waiting, Breaking, Over };

    Opening(const TableGeometry& geometry, GameRulesetType game, uint64_t seed);

    void press();            // The first breaks, the next ends it
    void update(double dt);  // Real seconds
    Stage stage() const { return stage_; }
    double waited() const { return waited_; }
    double sinceHit() const { return hit_; } // s since the white met the rack; below zero before
    double speed() const;    // Of the balls just now, 1 as in life
    double cover() const;    // 0..1 how near the 8 has come: at 1 there is nothing else to see
    TableState table() const;
    const std::vector<ImpactEvent>& events() const { return telemetry_.events; }
    double simTime() const { return now_.simTime; }
    input::CamPose view() const;

private:
    TableGeometry geometry_; // Its own: the match behind the menu may change the table
    PhysicsSolver solver_{geometry_};
    TableState before_{}, now_{};
    ShotTelemetry telemetry_{};
    ShotInput shot_{};
    Stage stage_ = Stage::Waiting;
    double waited_ = 0.0, struck_ = 0.0, hit_ = -1.0, left_ = 0.0;
    double whiteZ_ = 0.0, rackZ_ = 0.0;
};

// Where a letter of the name is while the balls fly: from its place, in heights of the lettering.
struct Letter {
    float x = 0.0f, y = 0.0f, turn = 0.0f, alpha = 1.0f; // Degrees
};
Letter letterAt(int which, int of, double sinceHit);

// Whether a key means "in": not those that belong to the window, or that only go with others. Raylib's numbers.
bool startsGame(int key);

} // namespace snooker::opening
