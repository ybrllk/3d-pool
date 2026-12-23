#include "core/replay_recorder.hpp"

#include <algorithm>

namespace snooker {

ReplayRecorder::ReplayRecorder() {
    keyframes_.reserve(kReserveFrames);
    events_.reserve(256);
}

ReplayRecorder::Keyframe ReplayRecorder::capture(const TableState& state, double t) {
    Keyframe k;
    k.time = t;
    for (int i = 0; i < kMaxBalls; ++i) {
        const BallState& b = state.balls[i];
        BallPose& p = k.balls[i];
        p.x = static_cast<float>(b.pos.x);
        p.y = static_cast<float>(b.pos.y);
        p.z = static_cast<float>(b.pos.z);
        p.qw = static_cast<float>(b.orientation.w);
        p.qx = static_cast<float>(b.orientation.x);
        p.qy = static_cast<float>(b.orientation.y);
        p.qz = static_cast<float>(b.orientation.z);
        p.dropAnim = static_cast<float>(b.dropAnim);
        p.inTable = b.inTable;
        p.pocketed = b.pocketed;
    }
    return k;
}

void ReplayRecorder::clear() {
    keyframes_.clear();
    events_.clear();
    recording_ = false;
    playing_ = false;
    playTime_ = 0.0;
}

void ReplayRecorder::beginShot(const TableState& preShot) {
    clear();
    base_ = preShot;
    playbackTable_ = preShot;
    recording_ = true;
    keyframes_.push_back(capture(preShot, 0.0));
}

void ReplayRecorder::record(const TableState& state, double shotTime) {
    if (!recording_) return;
    const double minGap = 1.0 / kRecordHz - 1e-9;
    if (!keyframes_.empty() && shotTime - keyframes_.back().time < minGap) return;
    keyframes_.push_back(capture(state, shotTime));
}

void ReplayRecorder::endShot(const TableState& finalState, double shotTime,
                             const std::vector<ImpactEvent>& events) {
    if (!recording_) return;
    const double t = keyframes_.empty() ? shotTime : std::max(shotTime, keyframes_.back().time + 1e-6);
    keyframes_.push_back(capture(finalState, t));
    events_ = events;
    for (ImpactEvent& e : events_) e.time -= base_.simTime; // The table's clock runs through the whole rack
    recording_ = false;
    playbackTable_ = finalState;
}

void ReplayRecorder::setSpeed(double speed) { speed_ = std::clamp(speed, 0.1, 2.0); }

void ReplayRecorder::startPlayback(double speed, double from) {
    if (keyframes_.size() < 2 || recording_) return;
    setSpeed(speed);
    playing_ = true;
    playTime_ = std::clamp(from, 0.0, duration());
    playbackTable_ = sample(playTime_);
}

void ReplayRecorder::stopPlayback() { playing_ = false; }

void ReplayRecorder::update(double dt) {
    if (!playing_) return;
    playTime_ += std::max(0.0, dt) * speed_;
    if (playTime_ >= duration()) {
        playTime_ = duration();
        playbackTable_ = sample(playTime_);
        playing_ = false;
        return;
    }
    playbackTable_ = sample(playTime_);
}

TableState ReplayRecorder::sample(double t) const {
    TableState out = base_;
    if (keyframes_.empty()) return out;
    t = std::clamp(t, 0.0, duration());

    // Binary search for the keyframe pair around t.
    auto it = std::upper_bound(keyframes_.begin(), keyframes_.end(), t,
                               [](double v, const Keyframe& k) { return v < k.time; });
    const std::size_t hi = std::min<std::size_t>(
        static_cast<std::size_t>(it - keyframes_.begin()), keyframes_.size() - 1);
    const std::size_t lo = hi == 0 ? 0 : hi - 1;
    const Keyframe& a = keyframes_[lo];
    const Keyframe& b = keyframes_[hi];
    const double span = b.time - a.time;
    const double alpha = span > 1e-9 ? std::clamp((t - a.time) / span, 0.0, 1.0) : 1.0;

    for (int i = 0; i < kMaxBalls; ++i) {
        const BallPose& pa = a.balls[i];
        const BallPose& pb = b.balls[i];
        BallState& dst = out.balls[i];
        const BallPose& snap = alpha < 0.5 ? pa : pb;
        dst.inTable = snap.inTable;
        dst.pocketed = snap.pocketed;
        dst.vel = {};
        dst.angVel = {};
        auto lerp = [alpha](float x, float y) { return static_cast<double>(x) + alpha * (y - x); };
        dst.pos = {lerp(pa.x, pb.x), lerp(pa.y, pb.y), lerp(pa.z, pb.z)};
        dst.dropAnim = lerp(pa.dropAnim, pb.dropAnim);
        dst.orientation = Quat::slerp(Quat{pa.qw, pa.qx, pa.qy, pa.qz}, Quat{pb.qw, pb.qx, pb.qy, pb.qz},
                                      alpha);
    }
    out.simTime = t;
    return out;
}

} // namespace snooker
