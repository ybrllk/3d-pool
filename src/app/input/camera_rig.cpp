#include "app/input/camera_rig.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::input {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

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

void CameraRig::setMode(CameraMode m) { mode_ = m; }

void CameraRig::cycleMode() {
    mode_ = static_cast<CameraMode>((static_cast<int>(mode_) + 1) % 4);
}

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
            const double tanH = std::tan(baseFov_ * kDeg * 0.5);
            const double aspect = std::max(ctx.aspect, 0.2);
            g.dist = std::max(ctx.tableHalfLength * 1.08 / (tanH * aspect), ctx.tableHalfWidth * 1.14 / tanH);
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
    cur_ = goalFor(ctx);
    initialised_ = true;
    buildPose(ctx);
}

void CameraRig::update(const CameraContext& ctx, const CameraInput& in, double dt) {
    // CueAim keeps a steady view of the outcome while the shot runs.
    if (ctx.simulating && !cueFrozen_ && mode_ == CameraMode::CueAim) {
        cueFrozenGoal_ = goalFor(ctx);
        cueFrozen_ = true;
    } else if (!ctx.simulating) {
        cueFrozen_ = false;
    }
    applyInput(in, ctx);
    if (!initialised_) {
        snap(ctx);
        return;
    }
    const Polar g = goalFor(ctx);
    const double rate = mode_ == CameraMode::ShotFollow ? std::min(damping_, 4.0) : damping_;
    const double f = dampFactor(rate, dt);
    cur_.target += (g.target - cur_.target) * f;
    cur_.yaw += angleDelta(cur_.yaw, g.yaw) * f;
    cur_.pitch += (g.pitch - cur_.pitch) * f;
    cur_.dist += (g.dist - cur_.dist) * f;
    cur_.fov += (g.fov - cur_.fov) * f;
    buildPose(ctx);
}

} // namespace snooker::input
