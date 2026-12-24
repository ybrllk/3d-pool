#include "app/opening/opening.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::opening {

namespace {

constexpr double kStep = PhysicsSolver::kFixedDt;
double both(double t) { return t * t * (3.0 - 2.0 * t); } // Slow at either end
double through(double t, double from, double length) { return std::clamp((t - from) / length, 0.0, 1.0); }

} // namespace

Opening::Opening(const TableGeometry& geometry, GameRulesetType game, uint64_t seed) : geometry_(geometry) {
    now_ = game == GameRulesetType::Snooker ? geometry_.createSnookerRack() : geometry_.createHeyballRack(seed);
    const TableSpec& spec = geometry_.spec();
    whiteZ_ = 0.56 * spec.halfLength();
    now_.cueBall().pos = {-0.10, spec.ballRadius, whiteZ_};
    double front = -1e9;
    Vec2 head{};
    for (const BallState& b : now_.balls)
        if (b.inTable && b.id != kCueBallId && b.pos.z < 0.0 && std::abs(b.pos.x) < 1e-3 && b.pos.z > front) front = b.pos.z, head = {b.pos.x, b.pos.z};
    if (game == GameRulesetType::Snooker) { // The front of the reds, past the pink and the blue
        front = -1e9;
        for (int id = kFirstRedId; id <= kLastRedId; ++id)
            if (const Vec3& p = now_.balls[static_cast<std::size_t>(id)].pos; p.z > front) front = p.z, head = {p.x, p.z};
        now_.cueBall().pos.x = 0.0;
        for (BallState& b : now_.balls) // Out of the way of a straight shot
            if (b.id != kCueBallId && b.pos.z > front + 0.001 && std::abs(b.pos.x) < 0.07) b.pos.x += 0.22;
    }
    rackZ_ = front;
    const Vec3& white = now_.cueBall().pos;
    shot_.aimYaw = std::atan2(head.x + 0.004 - white.x, -(head.z - white.z));
    shot_.elevationDeg = geometry_.computeMinCueElevationDeg(now_, shot_.aimYaw);
    shot_.cueSpeed = 9.5;
    before_ = now_;
    telemetry_.events.reserve(512);
}

void Opening::press() {
    if (stage_ == Stage::Waiting) {
        stage_ = Stage::Breaking;
        solver_.applyCueStrike(now_, shot_, &telemetry_.events);
        before_ = now_;
    } else {
        stage_ = Stage::Over;
    }
}

double Opening::speed() const {
    if (stage_ == Stage::Waiting) return 0.0;
    if (hit_ < 0.0) return 0.45;
    if (hit_ < kSlowFor) return 0.45 + (0.09 - 0.45) * both(through(hit_, 0.0, 0.07)); // Down at once...
    return 0.09 + (0.85 - 0.09) * both(through(hit_, kSlowFor, 0.40));                 // ... and up again
}

double Opening::cover() const { return stage_ == Stage::Over ? 1.0 : hit_ < 0.0 ? 0.0 : through(hit_, kCoverFrom, kCoverFor); }

void Opening::update(double dt) {
    if (stage_ == Stage::Waiting) waited_ += dt;
    if (stage_ != Stage::Breaking) return;
    struck_ += dt;
    if (hit_ >= 0.0) hit_ += dt;
    left_ += dt * speed();
    while (left_ >= kStep) {
        left_ -= kStep;
        before_ = now_;
        solver_.stepFixed(now_, telemetry_);
        if (hit_ < 0.0 && std::any_of(telemetry_.events.begin(), telemetry_.events.end(), [](const ImpactEvent& e) { return e.type == ImpactType::BallBall; })) {
            hit_ = 0.0;
            left_ = std::min(left_, kStep * 0.5);
        }
    }
    if (hit_ >= kCoverFrom + kCoverFor || struck_ > 6.0) stage_ = Stage::Over; // The second only if nothing was hit
}

TableState Opening::table() const { return PhysicsSolver::interpolate(before_, now_, std::clamp(left_ / kStep, 0.0, 1.0)); }

input::CamPose Opening::view() const {
    const double t = both(through(struck_, 0.0, 0.62)), in = both(through(hit_, 0.0, 1.6));
    const auto mix = [t](double a, double b) { return a + (b - a) * t; };
    const double sway = std::sin(waited_ * 0.35);
    input::CamPose p{};
    p.position = {mix(0.10 + 0.05 * sway, 0.34 - 0.10 * in), mix(0.150 + 0.012 * std::cos(waited_ * 0.27), 0.46 - 0.07 * in), mix(whiteZ_ + 0.46, rackZ_ + 1.10 - 0.22 * in)};
    p.target = {mix(-0.06, 0.0), mix(0.13, 0.07), mix(whiteZ_ - 0.9, rackZ_ - 0.12)};
    p.fovyDeg = mix(40.0, 46.0);
    return p;
}

Letter letterAt(int which, int of, double sinceHit) {
    if (sinceHit <= 0.0) return {};
    const double side = of > 1 ? 2.0 * which / (of - 1) - 1.0 : 0.0; // -1 at the left end, 1 at the right one
    const double odd = which % 2 == 0 ? 1.0 : -1.0, t = std::min(sinceHit, kSlowFor) * 0.22 + std::max(0.0, sinceHit - kSlowFor) * 2.4;
    Letter l{};
    l.x = static_cast<float>((2.6 * side + 0.35 * odd) * t);
    l.y = static_cast<float>((-1.9 - 0.7 * odd * (1.0 - std::abs(side))) * t + 1.9 * t * t);
    l.turn = static_cast<float>((70.0 * side + 55.0 * odd) * t);
    l.alpha = static_cast<float>(1.0 - through(sinceHit, kCoverFrom - 0.25, 0.4));
    return l;
}

bool startsGame(int key) {
    if (key <= 0) return false;
    if (key >= 280 && key <= 284) return false; // Caps, Scroll and Num Lock, Print Screen, Pause
    if (key >= 290 && key <= 301) return false; // F1 to F12
    if (key >= 340 && key <= 348) return false; // Shift, Ctrl, Alt, the Windows key, the menu key
    return key != 24 && key != 25;              // Android's volume keys
}

} // namespace snooker::opening
