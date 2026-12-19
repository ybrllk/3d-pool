#pragma once
// Draws BallTrails as thin fading ribbons just above the cloth.

#include "app/ball_trails.hpp"

namespace snooker::renderer {

void drawBallTrails(const app::BallTrails& trails, const TableState& table, double ballRadius);

} // namespace snooker::renderer
