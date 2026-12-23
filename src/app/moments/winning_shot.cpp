#include "app/moments/winning_shot.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::moments {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kPitch = 0.46;  // Looking down at the cloth (rad)
constexpr double kAside = 0.55;  // Off the line of the pot, so that the cue ball does not hide it
constexpr double kFov = 42.0;
constexpr double kNear = 1.15, kFar = 6.0;
constexpr double kWideX = 0.72, kLow = -0.55, kHigh = 0.52; // Clear of the score bar and the caption

} // namespace

std::optional<Vec2> onScreen(const input::CamPose& view, const Vec3& point, double aspect) {
    const Vec3 fwd = (view.target - view.position).normalized();
    const Vec3 right = fwd.cross(view.up).normalized(), up = right.cross(fwd);
    const Vec3 rel = point - view.position;
    const double z = rel.dot(fwd);
    if (z <= 0.05) return std::nullopt;
    const double tanV = std::tan(view.fovyDeg * kPi / 360.0);
    return Vec2{rel.dot(right) / (z * tanV * aspect), rel.dot(up) / (z * tanV)};
}

std::optional<WinningShot> winningShot(const TableGeometry& geometry, const ReplayRecorder& replay, int ball, double aspect,
                                       const input::RoomBounds& room) {
    if (!replay.hasRecording() || ball < 0 || ball >= kMaxBalls) return std::nullopt;
    const auto& events = replay.events();
    const auto drop = std::find_if(events.begin(), events.end(),
                                   [&](const ImpactEvent& e) { return e.type == ImpactType::BallPocketed && e.ballA == ball; });
    if (drop == events.end()) return std::nullopt;

    WinningShot w{};
    w.from = std::max(0.0, drop->time - kLead);
    w.to = std::min(replay.duration(), drop->time + kAfter);

    // Everything the view has to hold: both balls all the way to the drop, and the pocket
    const auto b = static_cast<std::size_t>(ball);
    const Vec3 pocket{drop->position.x, 0.0, drop->position.z};
    std::vector<Vec3> points{pocket};
    for (double t = w.from; t < drop->time; t += 0.05) {
        const TableState s = replay.sample(t);
        for (const std::size_t i : {static_cast<std::size_t>(kCueBallId), b})
            if (s.balls[i].inTable && !s.balls[i].pocketed) points.push_back(s.balls[i].pos);
    }
    Vec3 lo = pocket, hi = pocket;
    for (const Vec3& p : points) {
        lo = {std::min(lo.x, p.x), 0.0, std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), 0.0, std::max(hi.z, p.z)};
    }
    w.view.target = (lo + hi) * 0.5;
    w.view.fovyDeg = kFov;

    // Towards the pocket, from the side nearer the middle of the table
    const TableState start = replay.sample(w.from);
    Vec3 way = pocket - start.balls[b].pos;
    if (std::hypot(way.x, way.z) < 0.15) way = pocket - start.cueBall().pos; // It hung over the pocket
    if (std::hypot(way.x, way.z) < 0.15) way = {pocket.x, 0.0, pocket.z};
    const double line = std::atan2(way.x, -way.z);
    const auto eyeWay = [&](double yaw) {
        return Vec3{-std::sin(yaw) * std::cos(kPitch), std::sin(kPitch), std::cos(yaw) * std::cos(kPitch)};
    };
    const auto offCentre = [&](double yaw) {
        const Vec3 e = w.view.target + eyeWay(yaw) * 1.5;
        return std::hypot(e.x / geometry.spec().halfWidth(), e.z / geometry.spec().halfLength());
    };
    const double yaw = offCentre(line - kAside) < offCentre(line + kAside) ? line - kAside : line + kAside;
    const Vec3 out = eyeWay(yaw);
    const auto holdsAll = [&] {
        return std::all_of(points.begin(), points.end(), [&](const Vec3& p) {
            const auto at = onScreen(w.view, p, aspect);
            return at && std::abs(at->x) <= kWideX && at->z >= kLow && at->z <= kHigh;
        });
    };
    for (double d = kNear; d <= kFar; d += 0.05) {
        const double reach = input::CameraRig::clampDistanceToRoom(w.view.target, out, d, room);
        w.view.position = w.view.target + out * reach;
        if (holdsAll() || reach < d - 1e-6) break;
    }
    while (w.view.fovyDeg < 75.0 && !holdsAll()) w.view.fovyDeg += 1.0; // Against the wall: a wider lens
    return w;
}

} // namespace snooker::moments
