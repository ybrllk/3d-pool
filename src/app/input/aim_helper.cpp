#include "app/input/aim_helper.hpp"

#include <cmath>
#include <limits>

namespace snooker::input {

namespace {
bool live(const BallState& b) { return b.inTable && !b.pocketed; }
} // namespace

int firstContact(const TableState& table, double R, Vec2 dir) {
    if (table.balls.empty()) return -1;
    const Vec3& c = table.balls[kCueBallId].pos;
    const double r2 = 4.0 * R * R;
    double best = std::numeric_limits<double>::infinity();
    int hit = -1;
    for (const auto& o : table.balls) {
        if (o.id == kCueBallId || !live(o)) continue;
        const double ox = o.pos.x - c.x, oz = o.pos.z - c.z;
        const double along = ox * dir.x + oz * dir.z;
        if (along <= 0.0) continue;
        const double side = ox * dir.z - oz * dir.x;
        const double rem = r2 - side * side;
        if (rem < 0.0) continue;
        const double t = along - std::sqrt(rem);
        if (t < best) {
            best = t;
            hit = o.id;
        }
    }
    return hit;
}

std::optional<Vec2> openingAimPoint(const TableState& table, double R, Vec2 rackSpot, bool redsOnly) {
    if (table.balls.empty() || !live(table.balls[kCueBallId])) return std::nullopt;
    const Vec3& c = table.balls[kCueBallId].pos;
    const double dx = rackSpot.x - c.x, dz = rackSpot.z - c.z;
    const double dist = std::hypot(dx, dz);
    if (dist < 1e-9) return std::nullopt;
    const double base = std::atan2(dx, dz);
    auto eligible = [&](int id) {
        if (id < 0) return false;
        const BallState& b = table.balls[static_cast<std::size_t>(id)];
        return !redsOnly || b.color == BallColor::Red;
    };
    // Sweep outwards from the rack direction in fine steps (0.05 deg), alternating sides
    constexpr double kStep = 0.05 * 3.14159265358979323846 / 180.0;
    constexpr int kSteps = 3000; // +-150 deg
    for (int k = 0; k <= kSteps; ++k) {
        for (int sgn : {1, -1}) {
            if (k == 0 && sgn < 0) continue;
            const double a = base + sgn * k * kStep;
            const Vec2 dir{std::sin(a), std::cos(a)};
            if (eligible(firstContact(table, R, dir))) return Vec2{c.x + dir.x * dist, c.z + dir.z * dist};
        }
    }
    return std::nullopt;
}

} // namespace snooker::input
