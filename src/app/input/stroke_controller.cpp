#include "app/input/stroke_controller.hpp"

#include "core/miscue.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::input {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kMouseAimRadPerPixel = 0.0022;
constexpr double kArrowAimDegPerSec = 1.5;
constexpr double kArrowElevDegPerSec = 12.0;
constexpr double kScrollElevDeg = 1.0;
constexpr double kSpinPerSec = 1.2;
constexpr double kMaxElevationDeg = 60.0;
constexpr double kNudgeRepeat = 0.35; // s a nudge is held before it turns into a slow turn
constexpr double kPushGain = 4.0; // Virtual cue speed -> tip speed (mouse travel is short)
} // namespace

void StrokeController::resetForNewTurn(double defaultYaw) {
    setAimYaw(defaultYaw);
    manualElevationDeg_ = 0.0;
    tipOffsetX_ = 0.0;
    tipOffsetY_ = 0.0;
    cancelStroke();
}

void StrokeController::cancelStroke() {
    armed_ = false;
    viaSpace_ = false;
    viaPad_ = false;
    padLatch_ = true;
    pushing_ = false;
    pullHeld_ = pullAge_ = pushTime_ = 0.0;
    pullBack_ = 0.0;
    maxPull_ = 0.0;
    velCount_ = 0;
    velHead_ = 0;
}

void StrokeController::setAimYaw(double yaw) {
    aimYaw_ = std::remainder(yaw, 2.0 * kPi);
}

void StrokeController::setAimTowards(const Vec2& cueBall, const Vec2& point) {
    const double dx = point.x - cueBall.x, dz = point.z - cueBall.z;
    if (dx * dx + dz * dz < 1e-10) return;
    setAimYaw(std::atan2(dx, -dz));
}

void StrokeController::setManualElevationDeg(double deg) {
    manualElevationDeg_ = std::clamp(deg, 0.0, kMaxElevationDeg);
}

void StrokeController::setTipOffset(double ox, double oy) {
    tipOffsetX_ = ox;
    tipOffsetY_ = oy;
    const double r = std::sqrt(ox * ox + oy * oy);
    const double reach = miscues_ ? kMaxTipOffset : kSoftTipLimit;
    if (r > reach) {
        tipOffsetX_ *= reach / r;
        tipOffsetY_ *= reach / r;
    }
}

double StrokeController::pullReleaseSpeed(double pull, double maxSpeed) {
    const double p = std::clamp(pull / kMaxPullBack, 0.0, 1.0);
    // Most of the backswing covers real playing speeds (ball speed ~1.3x the tip speed): a third
    // of a pull is a slow roll, half is a medium-firm shot, and only the last fifth reaches power
    // and break speeds. The old p^1.5 curve made half a pull a power shot.
    return 0.12 + (maxSpeed - 0.12) * std::pow(p, 2.5);
}

double StrokeController::pullEnd() const {
    if (powerLimit_ >= 1.0 || style_ != app::StrokeStyle::PullBackRelease) return kMaxPullBack;
    return kMaxPullBack * std::pow(std::max(0.0, topSpeed() - 0.12) / (maxCueSpeed_ - 0.12), 1.0 / 2.5); // Where pullReleaseSpeed() gets there
}

double StrokeController::powerPreview() const {
    if (style_ == app::StrokeStyle::PullBackRelease)
        return armed_ ? pullReleaseSpeed(pullBack_, maxCueSpeed_) / maxCueSpeed_ : 0.0;
    return std::clamp(pullBack_ / kMaxPullBack, 0.0, powerLimit_);
}

ShotInput StrokeController::previewShot() const {
    double speed = kPreviewSpeed;
    if (armed_ && style_ == app::StrokeStyle::PullBackRelease && pullBack_ > 0.005)
        speed = pullReleaseSpeed(pullBack_, maxCueSpeed_);
    return makeShot(speed);
}

double StrokeController::safeTip() const {
    const double steep = room_.hold(previewShot()).steepDeg;
    if (!miscues_) return tipLimit(previewShot().cueSpeed, maxCueSpeed_, steep);
    if (style_ == app::StrokeStyle::VelocityPushThrough) return tipLimit(topSpeed(), maxCueSpeed_, steep);
    return tipLimit(powerPreview() * maxCueSpeed_, maxCueSpeed_, steep);
}

void StrokeController::pushVelocitySample(double v) {
    vel_[static_cast<std::size_t>(velHead_)] = v;
    velHead_ = (velHead_ + 1) % static_cast<int>(vel_.size());
    velCount_ = std::min(velCount_ + 1, static_cast<int>(vel_.size()));
}

double StrokeController::recentForwardSpeed() const {
    const int n = std::min(velCount_, 3);
    if (n == 0) return 0.0;
    double sum = 0.0, peak = 0.0;
    for (int i = 1; i <= n; ++i) {
        const int idx = (velHead_ - i + static_cast<int>(vel_.size())) % static_cast<int>(vel_.size());
        const double v = vel_[static_cast<std::size_t>(idx)];
        sum += v;
        peak = std::max(peak, v);
    }
    return std::max(0.0, 0.6 * (sum / n) + 0.4 * peak);
}

ShotInput StrokeController::makeShot(double speed) const {
    ShotInput s{};
    s.aimYaw = aimYaw_;
    s.elevationDeg = manualElevationDeg_; // The rest it rises by itself, which is no jump shot
    s.cueSpeed = std::clamp(speed, 0.05, topSpeed());
    s.tipOffsetX = tipOffsetX_;
    s.tipOffsetY = tipOffsetY();
    return miscues_ ? s : room_.holdFirm(s, maxCueSpeed_).shot;
}

StrokeResult StrokeController::update(const StrokeInput& in, const app::AppSettings& settings,
                                      const TableState& state, const TableGeometry& geom, bool canShoot,
                                      double dt) {
    StrokeResult out{};
    const double step = std::max(dt, 1e-4);
    maxCueSpeed_ = geom.spec().maxCueSpeed;
    miscues_ = settings.miscues;
    if (!miscues_) setTipOffset(tipOffsetX_, tipOffsetY_); // Just turned off: back inside
    if (!armed_) style_ = settings.stroke; // The style never changes mid-stroke
    if (in.pull < kPullStart) padLatch_ = false;
    const double pushBefore = pushPrev_;
    pushPrev_ = in.push;

    auto refreshElevation = [&]() {
        room_ = CueRoom(geom.spec(), state, aimYaw_);
        minAutoElevationDeg_ = room_.autoDeg(tipOffsetX_, tipOffsetY_);
        effectiveElevationDeg_ = std::max(manualElevationDeg_, minAutoElevationDeg_);
    };

    if (!canShoot) {
        cancelStroke();
        refreshElevation();
        return out;
    }

    // Cancel first, so the same RMB / Esc press is never seen by the camera or the pause drawer.
    if (in.cancelButton || (armed_ && (in.rmbPressed || in.escPressed || in.padCancel))) {
        if (armed_) {
            out.consumedRmb = in.rmbPressed;
            out.consumedEsc = in.escPressed;
        }
        cancelStroke();
        refreshElevation();
        return out;
    }

    // ---- Live micro-adjustments (also while the cue is drawn back) ----
    // Raising a cue that has risen by itself starts from where it is
    const auto raiseFrom = [&](double by) { return by > 0.0 ? std::max(manualElevationDeg_, effectiveElevationDeg_) : manualElevationDeg_; };
    const double aimBefore = aimYaw_;
    const double precision = in.shift || in.precise ? static_cast<double>(settings.precisionFactor) : 1.0;
    if (std::abs(in.scroll) > 1e-9) {
        if (in.shift) setManualElevationDeg(raiseFrom(in.scroll) + in.scroll * kScrollElevDeg);
        else if (in.scrollAims) setAimYaw(aimYaw_ + in.scroll * static_cast<double>(settings.microAimStepDeg) * kDeg);
    }
    const double arrow = (in.right ? 1.0 : 0.0) - (in.left ? 1.0 : 0.0);
    if (arrow != 0.0) setAimYaw(aimYaw_ + arrow * kArrowAimDegPerSec * kDeg * precision * step);
    const double elev = (in.up ? 1.0 : 0.0) - (in.down ? 1.0 : 0.0);
    if (elev != 0.0) setManualElevationDeg(raiseFrom(elev) + elev * kArrowElevDegPerSec * step);
    const double sx = (in.spinRight ? 1.0 : 0.0) - (in.spinLeft ? 1.0 : 0.0);
    const double sy = (in.spinUp ? 1.0 : 0.0) - (in.spinDown ? 1.0 : 0.0);
    if (sx != 0.0 || sy != 0.0) setTipOffset(tipOffsetX_ + sx * kSpinPerSec * step, (sy != 0.0 ? tipOffsetY() : tipOffsetY_) + sy * kSpinPerSec * step);
    if (in.spinStickX != 0.0 || in.spinStickY != 0.0)
        setTipOffset(tipOffsetX_ + in.spinStickX * kSpinPerSec * step, (in.spinStickY != 0.0 ? tipOffsetY() : tipOffsetY_) + in.spinStickY * kSpinPerSec * step);
    if (in.spinCentre) setTipOffset(0.0, 0.0);
    if (in.aimStick != 0.0)
        setAimYaw(aimYaw_ + in.aimStick * kStickAimDegPerSec * kDeg * static_cast<double>(settings.padAimSpeed) *
                                precision * (armed_ ? kArmedStick : 1.0) * step);
    const double nudge = (in.nudgeRight ? 1.0 : 0.0) - (in.nudgeLeft ? 1.0 : 0.0);
    if (nudge == 0.0) {
        nudgeAge_ = 0.0;
    } else {
        if (nudgeAge_ <= 0.0) setAimYaw(aimYaw_ + nudge * static_cast<double>(settings.microAimStepDeg) * kDeg);
        nudgeAge_ += step;
        if (nudgeAge_ > kNudgeRepeat) setAimYaw(aimYaw_ + nudge * kArrowAimDegPerSec * kDeg * precision * step);
    }

    // Coarse mouse aim only while no stroke is armed (the aim line is locked during the stroke)
    if (!armed_ && in.mouseAim && !in.lmbDown)
        setAimYaw(aimYaw_ + in.mouseDx * kMouseAimRadPerPixel * static_cast<double>(settings.aimSensitivity) * precision);
    out.turned = std::remainder(aimYaw_ - aimBefore, 2.0 * kPi);

    refreshElevation();

    // ---- Arm ----
    if (!armed_) {
        if (in.lmbPressed) {
            armed_ = true;
            viaSpace_ = false;
        } else if (in.spacePressed) {
            armed_ = true;
            viaSpace_ = true;
        } else if (in.pull >= kPullStart && !padLatch_) {
            armed_ = viaPad_ = true;
            pushing_ = false;
            pullHeld_ = in.pull;
            pullAge_ = 0.0;
        }
        pullBack_ = maxPull_ = 0.0;
        velCount_ = velHead_ = 0;
        return out; // The arming frame never moves the cue
    }

    if (viaPad_) {
        pushPrev_ = pushBefore; // padStroke needs to see R2 move
        padStroke(in, step, out);
        pushPrev_ = in.push;
        return out;
    }

    const double travel = in.mouseDy * kPixelsToMeters * static_cast<double>(settings.strokeSensitivity);
    const bool released = viaSpace_ ? in.spacePressed : (in.lmbReleased || !in.lmbDown);

    if (style_ == app::StrokeStyle::PullBackRelease) {
        pullBack_ = std::clamp(pullBack_ + travel, 0.0, pullEnd());
        maxPull_ = std::max(maxPull_, pullBack_);
        if (released) {
            if (pullBack_ >= kMinPullToShoot) out.shot = makeShot(pullReleaseSpeed(pullBack_, maxCueSpeed_));
            cancelStroke();
        }
        return out;
    }

    // Velocity Push-Through
    const double next = pullBack_ + travel;
    pushVelocitySample(-travel / step);
    if (released) {
        cancelStroke(); // Letting go without striking is a cancel
        return out;
    }
    if (maxPull_ >= kMinPullToShoot && next <= 0.0 && travel < 0.0) {
        const double v = recentForwardSpeed();
        if (v >= kMinPushSpeed) {
            out.shot = makeShot(v * kPushGain);
            cancelStroke();
            return out;
        }
        // Too gentle: the cue came back to the ball without a stroke. Stay armed.
        pullBack_ = 0.0;
        maxPull_ = 0.0;
        return out;
    }
    pullBack_ = std::clamp(next, 0.0, kMaxPullBack);
    maxPull_ = std::max(maxPull_, pullBack_);
    return out;
}

void StrokeController::padStroke(const StrokeInput& in, double step, StrokeResult& out) {
    // A finger leaving L2 as the other presses R2 must not take the power with it
    pullAge_ = in.pull >= pullHeld_ ? 0.0 : pullAge_ + step;
    if (in.pull >= pullHeld_ || pullAge_ > kPullHold) {
        pullHeld_ = in.pull;
        pullAge_ = 0.0;
    }

    // Where within the frame R2 passed a mark: frames are too coarse to time a quick squeeze
    const auto passed = [&](double mark) {
        const double d = in.push - pushPrev_;
        return d > 1e-9 ? std::clamp((mark - pushPrev_) / d, 0.0, 1.0) * step : 0.0;
    };
    double sinceStart = pushTime_ + step;
    if (!pushing_ && pushPrev_ < kPushStart && in.push >= kPushStart) {
        pushing_ = true;
        sinceStart = step - passed(kPushStart);
    } else if (pushing_ && in.push < kPushStart) {
        pushing_ = false; // Thought better of it
    }
    if (!pushing_) {
        if (pullHeld_ < kPullStart) {
            cancelStroke();
            return;
        }
        pullBack_ = std::min(std::clamp((pullHeld_ - kPullStart) / (1.0 - kPullStart), 0.0, 1.0) * kMaxPullBack, pullEnd());
        maxPull_ = std::max(maxPull_, pullBack_);
    }

    const bool timed = style_ == app::StrokeStyle::VelocityPushThrough && !in.pushIsSwitch && !in.padShoot;
    const bool pushed = pushing_ && in.push >= (timed ? kPushEnd : kPushFire);
    if (pullBack_ >= kMinPullToShoot && (pushed || in.padShoot)) {
        double speed = pullReleaseSpeed(pullBack_, maxCueSpeed_);
        if (timed) {
            const double took = sinceStart - (step - passed(kPushEnd));
            speed = maxCueSpeed_ * std::min(1.0, kFastPush / std::max(took, 1e-3));
        }
        out.shot = makeShot(speed);
        cancelStroke();
        return;
    }
    pushTime_ = sinceStart;
}

} // namespace snooker::input
