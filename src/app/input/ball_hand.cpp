#include "app/input/ball_hand.hpp"

#include "core/ruleset.hpp"

#include <cmath>

namespace snooker::input {

void BallHand::begin(const Vec2& at) {
    drag_.begin(at);
    held_ = -1;
    active_ = true;
}

int BallHand::over(const TableState& t, double ballRadius) const {
    int best = -1;
    double nearest = kReach * ballRadius;
    for (const BallState& b : t.balls) {
        if (!pool::isOnTable(b)) continue;
        const double d = std::hypot(b.pos.x - at().x, b.pos.z - at().z);
        if (d < nearest) nearest = d, best = b.id;
    }
    return best;
}

bool BallHand::pickUp(const TableState& t, double ballRadius) {
    held_ = over(t, ballRadius);
    if (held_ < 0) return false;
    const Vec3& p = t.balls[static_cast<std::size_t>(held_)].pos;
    home_ = {p.x, p.z};
    drag_.follow(home_);
    return true;
}

void BallHand::putDown(const TableState& t) {
    if (held_ < 0) return;
    const Vec3& p = t.balls[static_cast<std::size_t>(held_)].pos;
    drag_.follow({p.x, p.z});
    held_ = -1;
}

} // namespace snooker::input
