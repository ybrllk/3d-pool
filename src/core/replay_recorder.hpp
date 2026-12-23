#pragma once

#include "core/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace snooker {

// Pure-core instant-replay recorder. Captures every ball pose at 60 Hz while a shot simulates and
// plays it back at 0.5x or 1.0x without touching the authoritative table.
class ReplayRecorder {
public:
    static constexpr double kRecordHz = 60.0;
    static constexpr std::size_t kReserveFrames = 60 * 36; // > 35 s shot timeout

    struct BallPose {
        float x = 0.f, y = 0.f, z = 0.f;
        float qw = 1.f, qx = 0.f, qy = 0.f, qz = 0.f;
        float dropAnim = 0.f;
        bool inTable = false;
        bool pocketed = false;
    };
    struct Keyframe {
        double time = 0.0;
        std::array<BallPose, kMaxBalls> balls{};
    };

    ReplayRecorder();

    // --- Recording (driven by MatchController) ---
    void clear();
    void beginShot(const TableState& preShot);
    void record(const TableState& state, double shotTime); // Keeps at most kRecordHz frames/s
    void endShot(const TableState& finalState, double shotTime,
                 const std::vector<ImpactEvent>& events);

    bool hasRecording() const { return keyframes_.size() >= 2 && !recording_; }
    bool isRecording() const { return recording_; }
    std::size_t frameCount() const { return keyframes_.size(); }
    const std::vector<Keyframe>& keyframes() const { return keyframes_; }
    // The shot's impacts, timed like the keyframes: from its start.
    const std::vector<ImpactEvent>& events() const { return events_; }
    double duration() const { return keyframes_.empty() ? 0.0 : keyframes_.back().time; }

    // --- Playback ---
    void startPlayback(double speed = 1.0, double from = 0.0);
    void stopPlayback();
    void update(double dt);
    bool isPlaying() const { return playing_; }
    double playbackTime() const { return playTime_; }
    double speed() const { return speed_; }
    void setSpeed(double speed);

    // Pose of every ball at the current playback time (ids, colours and numbers from the shot).
    const TableState& playbackTable() const { return playbackTable_; }
    // Pose at an arbitrary time inside the recording.
    TableState sample(double t) const;

private:
    std::vector<Keyframe> keyframes_;
    std::vector<ImpactEvent> events_;
    TableState base_{};
    TableState playbackTable_{};
    bool recording_ = false;
    bool playing_ = false;
    double playTime_ = 0.0;
    double speed_ = 1.0;

    static Keyframe capture(const TableState& state, double t);
};

} // namespace snooker
