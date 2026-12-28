#include "app/input/camera_rig.hpp"

#include "app/text/strings.hpp"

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
constexpr double kOverviewRise = 1.6;   // s, gentle lift off the cue after the strike
constexpr double kOverviewReturn = 1.1; // s, back down to aim once the balls stop
constexpr double kWatchMove = 0.8;      // s, to the side of an opponent's cue: shorter than its quickest stroke
constexpr double kTvCutIn = 0.30;       // s behind the cue after the hit, so that the hit is seen
constexpr double kTvCutOut = 0.50;      // s on the balls after they stop
constexpr double kTvPitch = 0.56;       // rad: the whole table, and still its depth
constexpr double kTvLens = 20.0;        // deg at first; the ceiling keeps it nearer, with a wider one
constexpr double kTvBottom = 0.03;      // Of the window: the table may reach down beside the control hint
constexpr double kWatchSide = 0.42;     // rad off the shot line
constexpr double kAimAhead = 0.32;      // m, how far in front of the cue ball an aiming player looks
constexpr double kAimHigh = 0.03;       // m, ... and how high over the cloth
constexpr double kAimDist = 1.05;       // m, from there to the eye until the player zooms
constexpr double kBallLowest = 0.84;    // Of the window's height: the cue ball stays above it
constexpr double kStepBack = 3.3;       // At most so many times as far from the cue ball
constexpr double kWiden = 13.0;         // deg, at most so much wider a lens

Vec3 eyeDirection(double yaw, double pitch) {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

// Near-vertical views use the horizontal forward as "up" so the basis never degenerates.
Vec3 viewUp(double yaw, double pitch) {
    return pitch > 1.45 ? Vec3{std::sin(yaw), 0.0, -std::cos(yaw)} : Vec3{0.0, 1.0, 0.0};
}
} // namespace

const char* cameraModeName(CameraMode m) {
    switch (m) {
        case CameraMode::CueAim: return text::tr("Cue Aim");
        case CameraMode::FreeOrbit: return text::tr("Free Orbit");
        case CameraMode::TopDown: return text::tr("Top-Down");
        case CameraMode::ShotFollow: return text::tr("Shot Follow");
    }
    return text::tr("Cue Aim");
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
    frameTable(g, ctx);
    return g;
}

CameraRig::Polar CameraRig::tvGoal(const CameraContext& ctx) const {
    Polar g{};
    g.yaw = ctx.tvYaw;
    g.pitch = kTvPitch;
    g.fov = kTvLens;
    CameraContext shown = ctx;
    shown.insets.top = std::max(ctx.insets.top, ctx.aimTop);
    shown.insets.bottom = kTvBottom;
    frameTable(g, shown);
    return g;
}

bool CameraRig::wantsTv(const CameraContext& ctx) const {
    return tvCamera_ && mode_ == CameraMode::CueAim && (ctx.simulating || ctx.opponentTurn || ctx.question || (ctx.rackOver && tv_));
}

bool CameraRig::switchTv(const CameraContext& ctx, double dt) {
    const bool want = wantsTv(ctx), otherMode = mode_ != tvMode_;
    tvMode_ = mode_;
    if (want == tv_) {
        tvWait_ = 0.0;
        return false;
    }
    tvWait_ += std::max(dt, 0.0);
    if (!otherMode && tvWait_ < (want ? kTvCutIn : kTvCutOut)) return false;
    tv_ = want;
    tvWait_ = 0.0;
    return !otherMode; // Between two views the player chose it glides
}

double CameraRig::aimPitch(const CameraContext& ctx, double extra) const {
    return std::clamp(0.16 + ctx.elevationDeg * kDeg * 0.6 + extra, 0.04, 1.25);
}

void CameraRig::keepLineInView(Polar& g, const CameraContext& ctx) const {
    const Vec3 aim{std::sin(ctx.aimYaw), 0.0, -std::cos(ctx.aimYaw)};
    const auto toCushion = [](double at, double way, double half) { return std::abs(way) < 1e-9 ? 1e9 : (std::copysign(half, way) - at) / way; };
    const double line = std::clamp(std::min(toCushion(ctx.cueBall.x, aim.x, ctx.clothHalfWidth), toCushion(ctx.cueBall.z, aim.z, ctx.clothHalfLength)), 0.0, 10.0);
    const double r = ctx.cueBall.y;
    const auto lens = [&](double more) { return g.fov + std::min(1.0, 4.0 * more) * kWiden; }; // `more`: 0 as the player has it, 1 as far as it goes; the lens first, to stay near
    const auto back = [](double more) { return 1.0 + more * (kStepBack - 1.0); };
    // What fits on the screen above and below its middle, as angles
    const auto above = [&](double more) { return std::atan((1.0 - 2.0 * ctx.aimTop) * std::tan(lens(more) * kDeg * 0.5)); };
    const auto below = [&](double more) { return std::atan((2.0 * kBallLowest - 1.0) * std::tan(lens(more) * kDeg * 0.5)); };
    // How far below the horizon the eye sees the cue ball and a ball at the end of the line
    struct Eye {
        double back, up; // From the cue ball
    };
    const auto eyeAt = [&](double pitch, double dist) { return Eye{dist * std::cos(pitch) - kAimAhead, kAimHigh + dist * std::sin(pitch) - r}; };
    const auto toBall = [](const Eye& e) { return std::atan2(e.up, e.back); };
    const auto toEnd = [&](const Eye& e) { return std::atan2(e.up - r, e.back + line); };
    // Only for the cue: a player who stands up to look down on the ball is not sent away from it
    const Eye usual = eyeAt(aimPitch(ctx, std::min(cueEye_, 0.0)), kAimDist);
    const auto fits = [&](double m) {
        const Eye e{usual.back * back(m), usual.up * back(m)};
        return toBall(e) - toEnd(e) <= above(m) + below(m);
    };
    double more = 0.0;
    if (!fits(0.0)) {
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 30; ++i) {
            const double mid = 0.5 * (lo + hi);
            if (fits(mid)) hi = mid;
            else lo = mid;
        }
        more = hi;
    }
    Eye eye = eyeAt(g.pitch, g.dist);
    eye = {eye.back * back(more), eye.up * back(more)};
    const double wanted = std::max(std::min(g.pitch, toEnd(eye) + above(more)), std::min(g.pitch, toBall(eye) - below(more))); // The cue ball comes first
    if (more == 0.0 && wanted == g.pitch) return;
    g.pitch = wanted;
    g.dist *= back(more);
    g.fov = lens(more);
    g.target = ctx.cueBall - aim * eye.back + Vec3{0.0, eye.up, 0.0} - eyeDirection(g.yaw, g.pitch) * g.dist;
}

CameraRig::Polar CameraRig::watchGoal(const CameraContext& ctx) const {
    const Vec3 dir{std::sin(ctx.aimYaw), 0.0, -std::cos(ctx.aimYaw)};
    Polar g{};
    g.target = ctx.cueBall + dir * 0.55;
    g.target.y = 0.0;
    g.pitch = std::clamp(0.28 + ctx.elevationDeg * kDeg * 0.25 + cueEye_, 0.08, 1.25);
    g.dist = 1.8 * cueDist_ / 1.05;
    g.fov = baseFov_;
    g.yaw = ctx.aimYaw - kWatchSide; // The cue comes in from the lower left, clear of the dial
    return g;
}

void CameraRig::frameTable(Polar& g, const CameraContext& ctx) const {
    const Vec3 dir = eyeDirection(g.yaw, g.pitch);
    const Vec3 fwd = dir * -1.0;
    const Vec3 right = fwd.cross(viewUp(g.yaw, g.pitch)).normalized();
    const Vec3 up = right.cross(fwd);
    const double aspect = std::max(ctx.aspect, 0.2);
    // The free part of the screen, -1..1 with y up
    const double x0 = -1.0 + 2.0 * ctx.insets.left, x1 = 1.0 - 2.0 * ctx.insets.right;
    const double y0 = -1.0 + 2.0 * ctx.insets.bottom, y1 = 1.0 - 2.0 * ctx.insets.top;

    // Slides the view until the table is inside the free part; false when it is too big to fit
    const auto place = [&](double d, double fovDeg) {
        const double tanV = std::tan(fovDeg * kDeg * 0.5), tanH = tanV * aspect;
        Vec3 target{0.0, 0.0, 0.0};
        for (int i = 0; i < 16; ++i) {
            const Vec3 eye = target + dir * d;
            double bx0 = 1e9, bx1 = -1e9, by0 = 1e9, by1 = -1e9;
            for (double sx : {-1.0, 1.0})
                for (double sz : {-1.0, 1.0})
                    for (double height : {0.0, 0.05}) { // Cloth level and the top of the rails
                        const Vec3 rel = Vec3{sx * ctx.tableHalfWidth, height, sz * ctx.tableHalfLength} - eye;
                        const double z = rel.dot(fwd);
                        if (z <= 0.05) return false;
                        const double x = rel.dot(right) / (z * tanH), y = rel.dot(up) / (z * tanV);
                        bx0 = std::min(bx0, x), bx1 = std::max(bx1, x);
                        by0 = std::min(by0, y), by1 = std::max(by1, y);
                    }
            if (bx1 - bx0 > x1 - x0 || by1 - by0 > y1 - y0) return false;
            const double dx = bx0 < x0 ? x0 - bx0 : std::min(0.0, x1 - bx1);
            const double dy = by0 < y0 ? y0 - by0 : std::min(0.0, y1 - by1);
            if (std::abs(dx) < 1e-3 && std::abs(dy) < 1e-3) {
                g.target = target;
                return true;
            }
            target = target - right * (dx * d * tanH) - up * (dy * d * tanV);
        }
        return false;
    };

    double lo = 0.5, hi = 14.0;
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (place(mid, g.fov)) hi = mid;
        else lo = mid;
    }
    g.dist = hi;
    place(hi, g.fov);
    // A low ceiling stops the dolly: widen the lens instead so the far rail stays in frame.
    const double dRoom = clampDistanceToRoom(g.target, dir, g.dist, room_);
    if (dRoom < g.dist - 1e-6) {
        g.dist = dRoom;
        double fLo = g.fov, fHi = 80.0;
        for (int i = 0; i < 32; ++i) {
            const double mid = 0.5 * (fLo + fHi);
            if (place(g.dist, mid)) fHi = mid;
            else fLo = mid;
        }
        g.fov = fHi;
        place(g.dist, g.fov);
    }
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
            if (tv_) return tvGoal(ctx);
            if (cueFrozen_) return cueFrozenGoal_;
            if (watching_) return watchGoal(ctx);
            const Vec3 dir{std::sin(ctx.aimYaw), 0.0, -std::cos(ctx.aimYaw)};
            g.target = ctx.cueBall + dir * kAimAhead;
            g.target.y = kAimHigh;
            g.yaw = ctx.aimYaw;
            g.pitch = aimPitch(ctx, cueEye_);
            g.dist = cueDist_;
            keepLineInView(g, ctx);
            break;
        }
        case CameraMode::FreeOrbit:
            g.target = {0.0, 0.0, 0.0};
            g.yaw = orbitYaw_;
            g.pitch = orbitPitch_;
            g.dist = orbitDist_;
            break;
        case CameraMode::TopDown: {
            // Table length across the screen. A slightly wider lens keeps the 12-ft table under
            // the 3.55 m ceiling.
            g.yaw = kPi * 0.5;
            g.pitch = 89.0 * kDeg;
            g.fov = std::max(baseFov_, 50.0);
            frameTable(g, ctx);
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

void CameraRig::turnWithHand(double turn, const Vec3& cueBall) {
    if (turn == 0.0 || mode_ != CameraMode::CueAim || tv_ || cueFrozen_ || watching_) return;
    const double c = std::cos(turn), s = std::sin(turn);
    const auto round = [&](Polar& p) {
        const Vec3 d = p.target - cueBall;
        p.target = {cueBall.x + d.x * c - d.z * s, p.target.y, cueBall.z + d.x * s + d.z * c};
        p.yaw += turn;
    };
    round(cur_);
    if (transT_ >= 0.0) round(transFrom_);
}

void CameraRig::buildPose(const CameraContext& ctx) {
    (void)ctx;
    const Vec3 dir = eyeDirection(cur_.yaw, cur_.pitch);
    const double d = clampDistanceToRoom(cur_.target, dir, cur_.dist, room_);
    pose_.target = cur_.target;
    pose_.position = cur_.target + dir * d;
    pose_.fovyDeg = cur_.fov;
    pose_.up = viewUp(cur_.yaw, cur_.pitch);
}

void CameraRig::snap(const CameraContext& ctx) {
    transT_ = -1.0;
    tv_ = wantsTv(ctx);
    tvMode_ = mode_;
    tvWait_ = 0.0;
    cur_ = goalFor(ctx);
    initialised_ = true;
    buildPose(ctx);
}

void CameraRig::update(const CameraContext& ctx, const CameraInput& in, double dt) {
    // CueAim keeps a steady view of the outcome while the shot runs: by default it rises
    // and pulls back over the whole table, then eases back to aiming once the balls stop.
    // A question about the table is answered with the whole table in view, and a result is read
    // from the same place.
    const bool cut = initialised_ && switchTv(ctx, dt);
    const bool rise = shotOverview_ && !tvCamera_;
    const bool ask = ctx.question && !ctx.simulating && !tvCamera_ && mode_ == CameraMode::CueAim;
    if (ask && !asked_) {
        CameraContext from = ctx;
        if (cueFrozen_) from.aimYaw = cueFrozenGoal_.yaw; // Seen the way the shot was: no swing round the table
        cueFrozenGoal_ = overviewGoal(from);
        cueFrozen_ = true;
        startTransition(kOverviewRise);
    }
    const bool glideBack = rise || asked_;
    asked_ = ask;
    if (ctx.simulating && !cueFrozen_ && mode_ == CameraMode::CueAim) {
        cueFrozenGoal_ = rise ? overviewGoal(ctx) : goalFor(ctx);
        cueFrozen_ = true;
        if (rise) startTransition(kOverviewRise);
    } else if (!ctx.simulating && cueFrozen_ && !ctx.question && !ctx.rackOver && !(ctx.opponentTurn && !ctx.opponentCue)) {
        // An opponent studying the table is watched from where the last shot was
        cueFrozen_ = false;
        if (mode_ == CameraMode::CueAim && !ctx.opponentCue && glideBack) startTransition(kOverviewReturn);
    }
    const bool watch = ctx.opponentCue && !tvCamera_;
    if (watch != watching_) {
        watching_ = watch;
        if (mode_ == CameraMode::CueAim && !cueFrozen_) startTransition(watching_ ? kWatchMove : kOverviewReturn);
    }
    applyInput(in, ctx);
    if (!initialised_) {
        snap(ctx);
        return;
    }
    turnWithHand(in.turn, ctx.cueBall);
    const Polar g = goalFor(ctx);
    if (cut) {
        transT_ = -1.0;
        cur_ = g;
        buildPose(ctx);
        return;
    }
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
