#include "app/ball_trails.hpp"

#include <algorithm>

namespace snooker::app {

void BallTrails::clear() {
    for (auto& t : trails_) {
        t.count = 0;
        t.first = 0;
    }
    sinceRest_ = 1e9;
}

void BallTrails::update(const TableState& table, bool shotRunning, double dt) {
    if (shotRunning && !running_) {
        clear();
        sinceRest_ = 0.0;
        for (const BallState& b : table.balls) { // Start each trail where the ball sits
            if (b.id < 0 || b.id >= kMaxBalls || !b.inTable || b.pocketed) continue;
            Trail& t = trails_[static_cast<std::size_t>(b.id)];
            t.pts[0] = {b.pos.x, b.pos.z};
            t.count = 1;
        }
    }
    running_ = shotRunning;
    if (!shotRunning) {
        sinceRest_ += std::max(dt, 0.0);
        return;
    }
    sinceRest_ = 0.0;
    for (const BallState& b : table.balls) {
        if (b.id < 0 || b.id >= kMaxBalls || !b.inTable) continue;
        Trail& t = trails_[static_cast<std::size_t>(b.id)];
        if (t.count == 0) continue;
        const Vec2 p{b.pos.x, b.pos.z};
        const Vec2 last = t.at(t.count - 1);
        // A pocketed ball's trail ends at the drop; still balls add nothing
        if (b.pocketed && b.dropAnim > 0.0) continue;
        if ((p - last).length() < kSpacing) continue;
        if (t.count < kMaxPoints) {
            t.pts[static_cast<std::size_t>((t.first + t.count) % kMaxPoints)] = p;
            ++t.count;
        } else {
            t.pts[static_cast<std::size_t>(t.first)] = p; // Overwrite the oldest
            t.first = (t.first + 1) % kMaxPoints;
        }
    }
}

double BallTrails::opacity() const {
    if (sinceRest_ <= kHold) return 1.0;
    return std::clamp(1.0 - (sinceRest_ - kHold) / kFade, 0.0, 1.0);
}

} // namespace snooker::app
