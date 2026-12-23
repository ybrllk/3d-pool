#pragma once

// Training: seven lessons and twelve drills. Where the balls start, what counts as a good shot, and
// how many stars a result earns. The words are the app's (src/app/ui/training_model.cpp).

#include "core/match_controller.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <array>
#include <optional>
#include <vector>

namespace snooker::training {

inline constexpr int kLessons = 7, kDrills = 12;
inline constexpr int kExercises = kLessons + kDrills; // Lessons first
inline constexpr int kTries = 5;

constexpr bool isLesson(int exercise) { return exercise >= 0 && exercise < kLessons; }

// Everything a good shot must do. The white has to stay on the table in any case.
struct Goal {
    bool pot = false;        // An object ball goes down
    bool circle = false;     // The white stops in the circle
    bool cushion = false;    // The white touches a cushion on the way (after its first ball, if there is one)
    bool target = false;     // Hits Layout::target before any other ball or cushion
    double back = 0.0;       // The white stops this far (m) behind the place it hit the ball
    double right = 0.0;      // ... or comes this far to the right off the first cushion, sent there straighter than that
    double side = 0.0;       // The tip at least this far to the right (ball radii); 0: anywhere
    double low = 0.0;        // ... or this far below the centre
    double power = 0.0;      // At least this share of the top cue speed
};

struct Exercise {
    GameRulesetType balls = GameRulesetType::Heyball;
    Goal goal{};
    bool run = false;                    // Goes on until a miss; the score is the balls potted
    int most = 0;                        // The best possible score
    std::array<int, 3> starsAt{0, 0, 0}; // Drills: the scores that earn one, two and three stars
    double aimOffDeg = 0.0;              // The cue starts this far off the line to the first ball, so aiming is part of it
    Vec2 tip{};                          // Lessons in spin: where to hit the white, right and up in ball radii
};

const Exercise& exercise(int id);

struct Circle {
    Vec2 centre{};
    double radius = 0.0;
    bool holds(const Vec2& p) const { return (p - centre).lengthSq() <= radius * radius; }
};

struct Layout {
    TableState table{};
    std::optional<Circle> circle;
    int target = -1;  // Ball id
    Vec2 aimAt{};     // Where the cue points at first, before Exercise::aimOffDeg
};

// The balls for try 0..kTries-1. Lessons and runs have the same layout every time.
Layout layoutOf(int id, int attempt, const TableGeometry& geom);

// The match an exercise is played in: 9-ft table, Standard pockets.
MatchConfig matchFor(int id, int attempt);

bool isGood(int id, const Layout& layout, const ShotInput& shot, const ShotTelemetry& telemetry, const TableState& after,
            bool foul, double maxCueSpeed);

int starsFor(int id, int score);

// One go at an exercise.
class Session {
public:
    enum class Next {
        PlayOn,  // A run: carry on from here
        SetUp,   // Put the balls up for try()
        Finished
    };

    explicit Session(int id) : id_(id) {}

    // After each finished shot: `good` as isGood() says, `potted` object balls that went down.
    // Once finished, nothing more counts.
    Next shotDone(bool good, int potted, bool tableClear);

    int id() const { return id_; }
    int attempt() const { return static_cast<int>(tries_.size()) % kTries; }
    const std::vector<bool>& tries() const { return tries_; } // Good or not; not used by runs
    int score() const { return score_; }                      // Good tries, or balls in a row
    bool finished() const { return finished_; }
    int misses() const { return misses_; }

private:
    int id_ = 0;
    std::vector<bool> tries_;
    int score_ = 0;
    int misses_ = 0;
    bool finished_ = false;
};

} // namespace snooker::training
