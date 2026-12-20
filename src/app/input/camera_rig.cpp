#include "app/input/camera_rig.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace snooker::input {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kTransBase = 0.40;  // s, shortest mode transition
constexpr double kTransSpeed = 9.0;  // m/s of eye travel added per second of transition
constexpr double kTransMax = 1.40;   // s
constexpr double kTopLengthMargin = 1.28;
constexpr double kTopWidthMargin = 1.36;
constexpr double kOverviewRise = 1.6;   // s, gentle lift off the cue after the strike
constexpr double kOverviewReturn = 1.1; // s, back down to aim once the balls stop

Vec3 eyeDirection(double yaw, double pitch) {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}
} // namespace

const char* cameraModeName(CameraMode m) {
    switch (m) {
        case CameraMode::CueAim: return "Cue Aim";
        case CameraMode::FreeOrbit: return "Free Orbit";
        case CameraMode::TopDown: return "Top-Down";
        case CameraMode::ShotFollow: return "Shot Follow";
    }
    return "Cue Aim";
}

CameraRig::CameraRig() = default;

void CameraRig::setMode(CameraMode m) {
    if (m == mode_) return;
    mode_ = m;
    startTransition();
}

void CameraRig::startTransition(double duration) {
    if (!initialised_) return;
    transFrom_ = cur_;
    transT_ = 0.0;
    transDur_ = duration; // 0: measured from the eye travel on the first update
}

CameraRig::Polar CameraRig::overviewGoal(const CameraContext& ctx) const {
    Polar g{};
    g.target = {0.0, 0.0, 0.0};
    g.yaw = ctx.aimYaw;
    g.pitch = kOverviewPitch;
    g.fov = baseFov_;
    // Dolly out until every cabinet corner (at rail height) is inside the frame, leaving room
    // for the HUD at the top and bottom of the screen.
    constexpr double kMarginX = 0.90, kMarginY = 0.78;
    const Vec3 dir = eyeDirection(g.yaw, g.pitch);
    const Vec3 fwd = dir * -1.0;
    const Vec3 right = fwd.cross(Vec3{0.0, 1.0, 0.0}).normalized();
    const Vec3 up = right.cross(fwd);
    double tanV = std::tan(g.fov * kDeg * 0.5);
    double tanH = tanV * std::max(ctx.aspect, 0.2);
    auto fits = [&](double d) {
        const Vec3 eye = g.target + dir * d;
        for (double sx : {-1.0, 1.0})
            for (double sz : {-1.0, 1.0}) {
                const Vec3 rel = Vec3{sx * ctx.tableHalfWidth, 0.05, sz * ctx.tableHalfLength} - eye;
                const double z = rel.dot(fwd);
                if (z <= 0.05) return false;
                if (std::abs(rel.dot(right) / z) > tanH * kMarginX) return false;
                if (std::abs(rel.dot(up) / z) > tanV * kMarginY) return false;
            }
        return true;
    };
    double lo = 0.5, hi = 14.0;
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (fits(mid)) hi = mid;
        else lo = mid;
    }
    g.dist = hi;
    // A low ceiling stops the dolly: widen the lens instead so the far rail stays in frame.
    const double dRoom = clampDistanceToRoom(g.target, dir, g.dist, room_);
    if (dRoom < g.dist - 1e-6) {
        g.dist = dRoom;
        double fLo = g.fov, fHi = 80.0;
        for (int i = 0; i < 32; ++i) {
            const double mid = 0.5 * (fLo + fHi);
            tanV = std::tan(mid * kDeg * 0.5);
            tanH = tanV * std::max(ctx.aspect, 0.2);
            if (fits(g.dist)) fHi = mid;
            else fLo = mid;
        }
        g.fov = fHi;
    }
    return g;
}

void CameraRig::cycleMode() { setMode(static_cast<CameraMode>((static_cast<int>(mode_) + 1) % 4)); }

double CameraRig::dampFactor(double rate, double dt) {
    if (rate <= 0.0) return 1.0;
    return 1.0 - std::exp(-rate * std::max(dt, 0.0));
}

double CameraRig::angleDelta(double a, double b) {
    double d = std::fmod(b - a + kPi, 2.0 * kPi);
    if (d < 0.0) d += 2.0 * kPi;
    return d - kPi;
}

double CameraRig::clampDistanceToRoom(const Vec3& target, const Vec3& dir, double dist, const RoomBounds& room) {
    constexpr double kMargin = 0.05;
    double tExit = dist;
    auto axis = [&](double p, double d, double lo, double hi) {
        if (d > 1e-9) tExit = std::min(tExit, (hi - kMargin - p) / d);
        else if (d < -1e-9) tExit = std::min(tExit, (lo + kMargin - p) / d);
    };
    axis(target.x, dir.x, -room.halfX, room.halfX);
    axis(target.y, dir.y, room.floorY, room.ceilingY);
    axis(target.z, dir.z, -room.halfZ, room.halfZ);
    return std::clamp(tExit, 0.1, std::max(dist, 0.1));
}

CameraRig::Polar CameraRig::goalFor(const CameraContext& ctx) const {
    Polar g{};
    g.fov = baseFov_;
    switch (mode_) {
        case CameraMode::CueAim: {
            if (cueFrozen_) return cueFrozenGoal_;
            const Vec3 dir{std::sin(ctx.aimYaw), 0.0, -std::cos(ctx.aimYaw)};
            g.target = ctx.cueBall + dir * 0.32;
            g.target.y = 0.03;
            g.yaw = ctx.aimYaw;
            g.pitch = std::clamp(0.16 + ctx.elevationDeg * kDeg * 0.6 + cueEye_, 0.04, 1.25);
            g.dist = cueDist_;
            break;
        }
        case CameraMode::FreeOrbit:
            g.target = {0.0, 0.0, 0.0};
            g.yaw = orbitYaw_;
            g.pitch = orbitPitch_;
            g.dist = orbitDist_;
            break;
        case CameraMode::TopDown: {
            // Table length across the screen; fit both extents with a small margin.
            g.target = {0.0, 0.0, 0.0};
            g.yaw = kPi * 0.5;
            g.pitch = 89.0 * kDeg;
            // Margins keep the rails clear of the HUD (top banner, scoreboard, spin panel); a
            // slightly wider lens keeps the 12-ft table under the 3.55 m ceiling.
            g.fov = std::max(baseFov_, 50.0);
            const double tanH = std::tan(g.fov * kDeg * 0.5);
            const double aspect = std::max(ctx.aspect, 0.2);
            g.dist = std::max(ctx.tableHalfLength * kTopLengthMargin / (tanH * aspect),
                              ctx.tableHalfWidth * kTopWidthMargin / tanH);
            break;
        }
        case CameraMode::ShotFollow: {
            const Vec3 focus = ctx.anyMoving ? ctx.cueBall * 0.3 + ctx.motionFocus * 0.7 : ctx.cueBall;
            g.target = {focus.x, 0.02, focus.z};
            g.yaw = initialised_ ? cur_.yaw : ctx.aimYaw;
            g.pitch = 0.66;
            g.dist = 1.9;
            break;
        }
    }
    return g;
}

void CameraRig::applyInput(const CameraInput& in, const CameraContext& ctx) {
    (void)ctx;
    switch (mode_) {
        case CameraMode::CueAim:
            cueEye_ = std::clamp(cueEye_ + in.dragDy * 0.004, -0.12, 0.90);
            cueDist_ = std::clamp(cueDist_ * std::pow(0.9, in.zoom), 0.45, 2.4);
            break;
        case CameraMode::FreeOrbit:
            orbitYaw_ += in.dragDx * 0.005;
            orbitPitch_ = std::clamp(orbitPitch_ + in.dragDy * 0.004, 0.08, 1.50);
            orbitDist_ = std::clamp(orbitDist_ * std::pow(0.9, in.zoom), 0.6, 7.0);
            break;
        case CameraMode::TopDown:
        case CameraMode::ShotFollow:
            break;
    }
}

void CameraRig::buildPose(const CameraContext& ctx) {
    (void)ctx;
    const Vec3 dir = eyeDirection(cur_.yaw, cur_.pitch);
    const double d = clampDistanceToRoom(cur_.target, dir, cur_.dist, room_);
    pose_.target = cur_.target;
    pose_.position = cur_.target + dir * d;
    pose_.fovyDeg = cur_.fov;
    // Near-vertical views use the horizontal forward as "up" so the basis never degenerates.
    pose_.up = cur_.pitch > 1.45 ? Vec3{std::sin(cur_.yaw), 0.0, -std::cos(cur_.yaw)} : Vec3{0.0, 1.0, 0.0};
}

void CameraRig::snap(const CameraContext& ctx) {
    transT_ = -1.0;
    cur_ = goalFor(ctx);
    initialised_ = true;
    buildPose(ctx);
}

void CameraRig::update(const CameraContext& ctx, const CameraInput& in, double dt) {
    // CueAim keeps a steady view of the outcome while the shot runs: by default it rises
    // and pulls back over the whole table, then eases back to aiming once the balls stop.
    if (ctx.simulating && !cueFrozen_ && mode_ == CameraMode::CueAim) {
        cueFrozenGoal_ = shotOverview_ ? overviewGoal(ctx) : goalFor(ctx);
        cueFrozen_ = true;
        if (shotOverview_) startTransition(kOverviewRise);
    } else if (!ctx.simulating && cueFrozen_) {
        cueFrozen_ = false;
        if (shotOverview_ && mode_ == CameraMode::CueAim) startTransition(kOverviewReturn);
    }
    applyInput(in, ctx);
    if (!initialised_) {
        snap(ctx);
        return;
    }
    const Polar g = goalFor(ctx);
    if (transT_ >= 0.0) {
        const Polar& a = transFrom_;
        if (transDur_ <= 0.0) {
            // Approximate eye travel: arc swept by yaw/pitch plus dolly and target moves
            const double r = 0.5 * (a.dist + g.dist);
            const double travel = std::abs(angleDelta(a.yaw, g.yaw)) * r * std::cos(0.5 * (a.pitch + g.pitch)) +
                                  std::abs(g.pitch - a.pitch) * r + std::abs(g.dist - a.dist) +
                                  (g.target - a.target).length();
            transDur_ = std::clamp(kTransBase + travel / kTransSpeed, kTransBase, kTransMax);
        }
        transT_ += std::max(dt, 0.0);
        const double u = std::clamp(transT_ / transDur_, 0.0, 1.0);
        const double s = u * u * u * (u * (u * 6.0 - 15.0) + 10.0); // smootherstep
        cur_.target = a.target + (g.target - a.target) * s;
        cur_.yaw = a.yaw + angleDelta(a.yaw, g.yaw) * s;
        cur_.pitch = a.pitch + (g.pitch - a.pitch) * s;
        cur_.dist = a.dist + (g.dist - a.dist) * s;
        cur_.fov = a.fov + (g.fov - a.fov) * s;
        if (u >= 1.0) transT_ = -1.0;
        buildPose(ctx);
        return;
    }
    const double rate = mode_ == CameraMode::ShotFollow ? std::min(damping_, 4.0) : damping_;
    const double f = dampFactor(rate, dt);
    cur_.target += (g.target - cur_.target) * f;
    cur_.yaw += angleDelta(cur_.yaw, g.yaw) * f;
    cur_.pitch += (g.pitch - cur_.pitch) * f;
    cur_.dist += (g.dist - cur_.dist) * f;
    cur_.fov += (g.fov - cur_.fov) * f;
    buildPose(ctx);
}

bool canopyBlocksView(const CamPose& pose, const CanopyBox& canopy) {
    // Slab test of the eye -> target segment against the canopy's box.
    const Vec3 a = pose.position;
    const Vec3 d = pose.target - pose.position;
    double t0 = 0.0, t1 = 1.0;
    auto slab = [&](double p, double v, double lo, double hi) {
        if (std::abs(v) < 1e-12) return p >= lo && p <= hi;
        double ta = (lo - p) / v, tb = (hi - p) / v;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        return t0 <= t1;
    };
    return slab(a.x, d.x, -canopy.halfX, canopy.halfX) && slab(a.y, d.y, canopy.underY, canopy.topY) &&
           slab(a.z, d.z, -canopy.halfZ, canopy.halfZ);
}

Vec2 screenFarDirection(const CamPose& pose) {
    Vec3 v = pose.target - pose.position;
    const double vl = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (vl < 1e-9) return {0.0, -1.0};
    v = v * (1.0 / vl);
    const double ud = pose.up.x * v.x + pose.up.y * v.y + pose.up.z * v.z;
    const Vec3 screenUp = pose.up - v * ud;
    Vec2 far{v.x + screenUp.x, v.z + screenUp.z};
    const double fl = far.length();
    return fl < 1e-9 ? Vec2{0.0, -1.0} : far * (1.0 / fl);
}

bool canopyBlocksTable(const CamPose& pose, const CanopyBox& canopy, double halfWidth, double halfLength) {
    if (canopyBlocksView(pose, canopy)) return true;
    CamPose ray = pose;
    for (int ix = -1; ix <= 1; ++ix)
        for (int iz = -1; iz <= 1; ++iz) {
            ray.target = {ix * halfWidth, 0.0, iz * halfLength};
            if (canopyBlocksView(ray, canopy)) return true;
        }
    return false;
}

} // namespace snooker::input
