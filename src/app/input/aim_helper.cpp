#include "app/input/aim_helper.hpp"

#include "app/text/strings.hpp"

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

std::optional<Vec2> facingAim(const TableState& table, double R, const std::vector<int>& targets, double yaw) {
    if (table.balls.empty() || !live(table.balls[kCueBallId])) return std::nullopt;
    const Vec3& c = table.balls[kCueBallId].pos;
    const Vec2 look{std::sin(yaw), -std::cos(yaw)};
    std::optional<Vec2> best;
    bool bestOpen = false;
    double bestTurn = 0.0;
    for (const int id : targets) {
        if (id <= 0 || static_cast<std::size_t>(id) >= table.balls.size() || !live(table.balls[static_cast<std::size_t>(id)])) continue;
        const Vec3& b = table.balls[static_cast<std::size_t>(id)].pos;
        const double dx = b.x - c.x, dz = b.z - c.z, d = std::hypot(dx, dz);
        if (d < 1e-9) continue;
        const Vec2 dir{dx / d, dz / d};
        const bool open = firstContact(table, R, dir) == id;
        const double turn = 1.0 - (dir.x * look.x + dir.z * look.z); // Grows with the angle
        if (best && (open != bestOpen ? bestOpen : turn >= bestTurn)) continue;
        best = Vec2{b.x, b.z};
        bestOpen = open;
        bestTurn = turn;
    }
    return best;
}

int pocketAlongLine(const TableGeometry& geom, Vec2 from, Vec2 dir, double maxAngleRad) {
    const double dl = dir.length();
    if (dl < 1e-9) return -1;
    const Vec2 d = dir * (1.0 / dl);
    const double minCos = std::cos(maxAngleRad);
    double bestCos = minCos;
    int best = -1;
    for (const auto& p : geom.pockets()) {
        const Vec2 to = p.mouthCenter - from;
        const double len = to.length();
        if (len < 1e-6) return p.index;
        const double c = (to.x * d.x + to.z * d.z) / len;
        if (c > bestCos) {
            bestCos = c;
            best = p.index;
        }
    }
    return best;
}

int nearestPocket(const TableGeometry& geom, Vec2 pos) {
    double best = std::numeric_limits<double>::infinity();
    int idx = 0;
    for (const auto& p : geom.pockets()) {
        const double d = (p.mouthCenter - pos).lengthSq();
        if (d < best) {
            best = d;
            idx = p.index;
        }
    }
    return idx;
}

std::string pocketNameFacing(const TableGeometry& geom, int pocket, Vec2 far) {
    if (pocket < 0 || pocket >= static_cast<int>(geom.pockets().size())) return text::tr("No pocket");
    const auto& p = geom.pockets()[static_cast<std::size_t>(pocket)];
    // Snap to the nearest table axis so every pocket gets its own name from any view angle.
    Vec2 f{0.0, -1.0};
    if (std::abs(far.x) > std::abs(far.z)) f = {far.x > 0.0 ? 1.0 : -1.0, 0.0};
    else if (far.z != 0.0) f = {0.0, far.z > 0.0 ? 1.0 : -1.0};
    const Vec2 right{-f.z, f.x}; // Facing -z, right is +x
    const double along = p.mouthCenter.x * f.x + p.mouthCenter.z * f.z;
    const double across = p.mouthCenter.x * right.x + p.mouthCenter.z * right.z;
    if (!p.isCorner) {
        if (std::abs(across) >= std::abs(along)) return across < 0.0 ? text::tr("Left side") : text::tr("Right side");
        return along > 0.0 ? text::tr("Far side") : text::tr("Near side");
    }
    if (along > 0.0) return across < 0.0 ? text::tr("Far-left corner") : text::tr("Far-right corner");
    return across < 0.0 ? text::tr("Near-left corner") : text::tr("Near-right corner");
}

double drawnTipHeight(double ballRadius, double tipOffsetY, double elevationDeg) {
    const double e = elevationDeg * (3.14159265358979323846 / 180.0), oy = std::clamp(tipOffsetY, -0.8, 0.8);
    return ballRadius * (1.0 + oy * std::cos(e) + std::sqrt(1.0 - oy * oy) * std::sin(e));
}

double drawnCueElevationDeg(const TableSpec& spec, Vec2 cueBall, double aimYaw, double tipOffsetY, double playedDeg) {
    constexpr double kDeg = 3.14159265358979323846 / 180.0, kGap = 0.003, kLevel = 1.5, kSteepest = 32.0;
    double deg = std::max(playedDeg, kLevel);
    // Distance back along the cue's shadow to where the rail starts. Its top is level from there
    // out, so a cue that clears the start clears all of it.
    const Vec2 back{-std::sin(aimYaw), std::cos(aimYaw)};
    const auto toRail = [](double pos, double dir, double half) {
        return std::abs(dir) < 1e-9 ? 1e9 : ((dir > 0.0 ? half : -half) - pos) / dir;
    };
    const double run = std::max(0.02, std::min(toRail(cueBall.x, back.x, spec.halfWidth()), toRail(cueBall.z, back.z, spec.halfLength())));
    if (run >= kDrawnCueLength) return deg;
    for (; deg < kSteepest; deg += 0.05) {
        const double e = deg * kDeg;
        const double axis = drawnTipHeight(spec.ballRadius, tipOffsetY, deg) + run * std::tan(e);
        if (axis - drawnCueRadius(std::min(kDrawnCueLength, run / std::cos(e))) / std::cos(e) >= spec.railTopY + kGap) break;
    }
    return std::max(playedDeg, std::min(deg, kSteepest));
}

double drawnCueOverBallsDeg(const TableState& table, double ballRadius, double aimYaw, double tipOffsetX, double tipOffsetY, double deg) {
    constexpr double kDeg = 3.14159265358979323846 / 180.0, kGap = 0.002, kSteepest = 60.0, kStep = 0.1;
    constexpr double kReach = kDrawnCueLength + 0.26; // With the cue drawn all the way back
    const double ox = std::clamp(tipOffsetX, -0.8, 0.8), oy = std::clamp(tipOffsetY, -0.8, 0.8);
    const double depth = std::sqrt(std::max(0.0, 1.0 - ox * ox - oy * oy));
    const Vec3& cue = table.cueBall().pos;
    const Vec2 back{-std::sin(aimYaw), std::cos(aimYaw)}, right{back.z, -back.x};
    for (std::size_t i = 0; i < table.balls.size(); ++i) {
        const BallState& b = table.balls[i];
        if (static_cast<int>(i) == kCueBallId || !live(b)) continue;
        // Seen from the side, along the cue: how far behind the cue ball, how high, and how far off its line
        const Vec2 rel{b.pos.x - cue.x, b.pos.z - cue.z};
        const double behind = rel.dot(back), up = b.pos.y - cue.y, aside = rel.dot(right) - ox * ballRadius;
        if (behind < 0.0 || behind > kReach + ballRadius || std::abs(aside) > ballRadius + drawnCueRadius(kDrawnCueLength) + kGap) continue;
        for (; deg < kSteepest; deg += kStep) {
            const double c = std::cos(deg * kDeg), s = std::sin(deg * kDeg);
            // The tip rests on the cue ball, `depth` back along the cue and `oy` across it
            const double along = std::clamp(behind * c + up * s - depth * ballRadius, 0.0, kReach);
            const double off = up * c - behind * s - oy * ballRadius;
            const double past = behind * c + up * s - depth * ballRadius - along;
            const double clear = ballRadius + drawnCueRadius(std::min(along, kDrawnCueLength)) + kGap;
            if (past * past + off * off + aside * aside >= clear * clear) break;
        }
    }
    return deg;
}

int cyclePocket(int pocket, int step) {
    // Clockwise from above: top-left, top-right, right side, bottom-right, bottom-left, left side.
    static constexpr int kRing[6] = {0, 1, 3, 5, 4, 2};
    int at = 0;
    for (int i = 0; i < 6; ++i)
        if (kRing[i] == pocket) at = i;
    if (pocket < 0 || pocket > 5) return kRing[0];
    return kRing[((at + step) % 6 + 6) % 6];
}

void PocketCaller::update(bool needed, int aimed, int fallback) {
    if (!needed) {
        pocket_ = -1;
        manual_ = false;
        return;
    }
    if (manual_) return;
    if (aimed >= 0) pocket_ = aimed;
    else if (pocket_ < 0) pocket_ = fallback;
}

void PocketCaller::cycle(int step) {
    pocket_ = pocket_ < 0 ? cyclePocket(-1, 0) : cyclePocket(pocket_, step);
    manual_ = true;
}

} // namespace snooker::input
