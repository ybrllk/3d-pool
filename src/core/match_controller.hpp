#pragma once

#include "core/physics_solver.hpp"
#include "core/snooker_rules.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <array>
#include <string>
#include <vector>

namespace snooker {

enum class GameMode : uint8_t {
    SoloPractice,
    Local2Player
};

struct MatchConfig {
    GameMode mode = GameMode::SoloPractice;
    PracticeDrill practiceDrill = PracticeDrill::Standard15Red;
    int bestOfFrames = 3; // 1, 3, 5, or 7 for Local2Player
    std::array<std::string, 2> playerNames = {"Player 1", "Player 2"};
};

struct PracticeSnapshot {
    TableState table{};
    FrameState frame{};
    ShotInput lastShot{};
    bool hasLastShot = false;
};

// High-level controller managing Solo Practice (undo/retry/ball-dragging) & Best-of-N Local 2P
class MatchController {
public:
    explicit MatchController(const TableSpec& spec = TableSpec{});

    const TableGeometry& geometry() const { return geometry_; }
    const PhysicsSolver& physics() const { return physics_; }
    const SnookerRules& rules() const { return rules_; }

    const MatchConfig& config() const { return config_; }
    const TableState& table() const { return table_; }
    TableState& tableMutable() { return table_; }
    const FrameState& frame() const { return frame_; }
    FrameState& frameMutable() { return frame_; }

    const std::array<int, 2>& framesWon() const { return framesWon_; }
    int currentFrameNumber() const { return currentFrameNumber_; }
    int matchWinner() const { return matchWinner_; }
    const ShotTelemetry& lastTelemetry() const { return activeTelemetry_; }

    // Match lifecycle
    void startMatch(const MatchConfig& config);
    void startNextFrame();
    void restartCurrentFrame();
    void concedeFrame();

    // Cue ball placement in the D (or free dragging any ball in Solo Practice)
    bool setCueBallPositionInD(const Vec2& pos);
    bool confirmCueBallPlacement();
    bool moveBallInPractice(int ballId, const Vec2& pos);

    // Shot execution & real-time frame stepping
    bool executeShot(const ShotInput& shot);
    void stepSimulation(double dt);

    // Foul resolution (Local 2-Player)
    void resolveFoulChoice(FoulChoice choice);

    // Solo Practice Undo / Retry
    bool canUndo() const { return config_.mode == GameMode::SoloPractice && !undoStack_.empty(); }
    bool canRetry() const {
        return config_.mode == GameMode::SoloPractice && lastRetrySnapshot_.hasLastShot;
    }
    bool undoLastShot();
    bool retryLastShot();

private:
    TableGeometry geometry_;
    PhysicsSolver physics_;
    SnookerRules rules_;

    MatchConfig config_{};
    TableState table_{};
    FrameState frame_{};

    std::array<int, 2> framesWon_ = {0, 0};
    int currentFrameNumber_ = 1;
    int matchWinner_ = -1;

    ShotTelemetry activeTelemetry_{};
    int activeTouchingBallId_ = -1;

    std::vector<PracticeSnapshot> undoStack_;
    PracticeSnapshot lastRetrySnapshot_{};

    void onFrameEnded();
};

} // namespace snooker
