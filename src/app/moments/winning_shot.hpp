#pragma once

// The winning shot shown once more: which part of its recording to play, and where to watch it from.
// Raylib-free and unit-tested.

#include "app/input/camera_rig.hpp"
#include "core/replay_recorder.hpp"
#include "core/table_geometry.hpp"

#include <optional>
#include <vector>

namespace snooker::moments {

struct WinningShot {
    double from = 0.0, to = 0.0; // Of the recording (s)
    input::CamPose view{};
};

inline constexpr double kSlowMotion = 0.5;
inline constexpr double kLead = 3.5;  // At most this much of the shot before the ball drops...
inline constexpr double kAfter = 0.9; // ... and this much after it
inline constexpr double kPause = 0.6; // Between the balls stopping and the replay (real time)

// Nothing when the recording does not show `ball` dropping.
std::optional<WinningShot> winningShot(const TableGeometry& geometry, const ReplayRecorder& replay, int ball,
                                       double aspect, const input::RoomBounds& room = {});

// Where a point lands on the screen, -1..1 across and up; nothing for one behind the eye.
std::optional<Vec2> onScreen(const input::CamPose& view, const Vec3& point, double aspect);

} // namespace snooker::moments
