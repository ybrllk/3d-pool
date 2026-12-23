#include "core/cue_room.hpp"

#include "core/miscue.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {
constexpr double kDeg = 3.14159265358979323846 / 180.0;
constexpr double kReach = kCueLength + 0.26; // With the cue drawn all the way back
constexpr double kGap = 0.002;               // Between the cue and what it passes over
constexpr double kNoseToTop = 0.045;         // From the nose back to where the cushion is as high as the rail

constexpr double kLevel = 4.0;    // A cue is never quite level: up to here nothing is in its way
constexpr double kEasy = 15.0;    // The cue rises this far for any hit...
constexpr double kNoHop = 24.0;   // ...and this far for the middle of the ball: less than a jump shot
constexpr double kAlways = 0.30;  // A hit this far above the middle is always open

// The cue's axis has to be this far above a ball's centre, square to the cue. Negative: it passes
// beside it. A ball next to the cue ball is measured from the tip, where the cue ends.
double overBall(double R, double behind, double aside, double tipX) {
    const double past = std::max(0.0, R * std::sqrt(std::max(0.0, 1.0 - tipX * tipX)) - behind);
    const double clear = R + cueRadiusAt(std::clamp(behind, 0.0, kCueLength)) + kGap, side = aside - tipX * R;
    const double sq = clear * clear - side * side - past * past;
    return sq > 0.0 ? std::sqrt(sq) : -1.0;
}
} // namespace

CueRoom::CueRoom(const TableSpec& spec, const TableState& state, double aimYaw) : R_(spec.ballRadius) {
    const BallState& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;
    const Vec2 back{-dm::sin(aimYaw), dm::cos(aimYaw)}, right{back.z, -back.x};

    // Over the nose of the cushion it crosses first, then over the first rail top
    double run = 1e9, top = 1e9;
    const auto wall = [&](double at, double dir, double half) {
        if (std::abs(dir) < 1e-9) return;
        const double t = std::max(0.0, ((dir > 0.0 ? half : -half) - at) / dir);
        run = std::min(run, t);
        top = std::min(top, t + kNoseToTop / std::abs(dir));
    };
    wall(cue.pos.x, back.x, spec.halfWidth());
    wall(cue.pos.z, back.z, spec.halfLength());
    if (run < kReach) found_[static_cast<std::size_t>(count_++)] = {false, run, 0.0, spec.cushionHeight + kNoseCover - cue.pos.y};
    if (top < kReach) found_[static_cast<std::size_t>(count_++)] = {false, top, 0.0, spec.railTopY - cue.pos.y};

    const double widest = R_ + cueRadiusAt(kCueLength) + kGap;
    for (const BallState& b : state.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        const Vec2 rel{b.pos.x - cue.pos.x, b.pos.z - cue.pos.z};
        const double behind = rel.dot(back), aside = rel.dot(right);
        if (behind <= 0.0 || behind > kReach + R_ || std::abs(aside) > widest + R_) continue; // R_: the tip can be to one side
        found_[static_cast<std::size_t>(count_++)] = {true, behind, aside, 0.0};
    }
}

double CueRoom::clearDeg(double tipX, double tipY) const {
    double most = -90.0;
    for (int i = 0; i < count_; ++i) {
        const Obstacle& o = found_[static_cast<std::size_t>(i)];
        double e = 0.0;
        if (o.ball) { // behind * sin e + tipY * R has to be `over`
            const double over = overBall(R_, o.behind, o.aside, tipX);
            if (over < 0.0) continue;
            e = dm::asin(std::clamp((over - tipY * R_) / o.behind, -1.0, 1.0));
        } else { // behind * sin e - high * cos e has to be the cue's radius less tipY * R
            const double high = o.top + kGap, far = std::sqrt(o.behind * o.behind + high * high);
            const double under = cueRadiusAt(std::min(o.behind, kCueLength)) - tipY * R_;
            e = dm::atan2(high, o.behind) + dm::asin(std::clamp(under / far, -1.0, 1.0));
        }
        most = std::max(most, e / kDeg);
    }
    return std::min(most, kSteepest);
}

double CueRoom::neededDeg(double tipX, double tipY) const {
    const double deg = clearDeg(tipX, tipY);
    return deg <= kLevel ? 0.0 : deg;
}

double CueRoom::autoDeg(double tipX, double tipY) const {
    const double needed = neededDeg(tipX, tipY);
    if (needed <= kEasy) return needed;
    const double middle = std::min(neededDeg(tipX, 0.0), std::max(kNoHop, neededDeg(tipX, kAlways)));
    return std::min(needed, std::max(kEasy, middle));
}

double CueRoom::lowestTip(double tipX, double elevationDeg) const {
    const double e = std::max(elevationDeg, kLevel) * kDeg, sine = dm::sin(e), cosine = dm::cos(e);
    double lowest = -1.0;
    for (int i = 0; i < count_; ++i) {
        const Obstacle& o = found_[static_cast<std::size_t>(i)];
        double height = 0.0;
        if (o.ball) {
            const double over = overBall(R_, o.behind, o.aside, tipX);
            if (over < 0.0) continue;
            height = over - o.behind * sine;
        } else {
            height = cueRadiusAt(std::min(o.behind, kCueLength)) - o.behind * sine + (o.top + kGap) * cosine;
        }
        lowest = std::max(lowest, height / R_);
    }
    return std::min(lowest, 1.0);
}

double CueRoom::reach(double tipX, double raisedDeg) const {
    return lowestTip(tipX, std::max(raisedDeg, autoDeg(tipX, -kMaxTipOffset)));
}

CueRoom::Held CueRoom::hold(const ShotInput& shot) const {
    Held h{shot, 0.0, 0.0};
    h.elevationDeg = std::clamp(std::max(shot.elevationDeg, autoDeg(shot.tipOffsetX, shot.tipOffsetY)), 0.0, kSteepest);
    if (neededDeg(shot.tipOffsetX, shot.tipOffsetY) > h.elevationDeg)
        h.shot.tipOffsetY = std::max(shot.tipOffsetY, lowestTip(shot.tipOffsetX, h.elevationDeg));
    // The bridge is as awkward wherever the tip goes, so the circle on the dial stays put
    h.steepDeg = std::min(std::max(shot.elevationDeg, autoDeg(0.0, 0.0)), neededDeg(0.0, -0.5));
    return h;
}

CueRoom::Held CueRoom::holdFirm(const ShotInput& shot, double maxCueSpeed) const {
    Held h = hold(shot);
    // Moving the tip to the middle can put it over another part of what stands behind: a few rounds settle it
    for (int i = 0; i < 24 && isMiscue(h.shot, maxCueSpeed, h.steepDeg); ++i) {
        ShotInput in = withinTipLimit(h.shot, maxCueSpeed, h.steepDeg);
        const double low = reach(in.tipOffsetX, shot.elevationDeg), limit = tipLimit(in.cueSpeed, maxCueSpeed, h.steepDeg);
        if (in.tipOffsetY < low && low < limit) { // It cannot come down: less to the side instead
            in.tipOffsetY = low;
            in.tipOffsetX = std::copysign(0.999 * std::sqrt(limit * limit - low * low), in.tipOffsetX);
        }
        h = hold(in);
    }
    return h;
}

} // namespace snooker
