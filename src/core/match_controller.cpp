#include "core/match_controller.hpp"

#include <algorithm>

namespace snooker {

MatchController::MatchController(const TableSpec& spec)
    : geometry_(spec), physics_(geometry_), rules_(geometry_) {
    startMatch(MatchConfig{});
}

void MatchController::startMatch(const MatchConfig& config) {
    config_ = config;
    framesWon_ = {0, 0};
    currentFrameNumber_ = 1;
    matchWinner_ = -1;
    undoStack_.clear();
    lastRetrySnapshot_ = PracticeSnapshot{};

    if (config_.mode == GameMode::SoloPractice) {
        rules_.startPracticeDrill(frame_, table_, config_.practiceDrill);
    } else {
        rules_.startNewFrame(frame_, table_, 0);
    }
}

void MatchController::startNextFrame() {
    if (matchWinner_ != -1) return;
    ++currentFrameNumber_;
    undoStack_.clear();
    lastRetrySnapshot_ = PracticeSnapshot{};

    if (config_.mode == GameMode::SoloPractice) {
        rules_.startPracticeDrill(frame_, table_, config_.practiceDrill);
    } else {
        int breaker = (currentFrameNumber_ - 1) % 2;
        rules_.startNewFrame(frame_, table_, breaker);
    }
}

void MatchController::restartCurrentFrame() {
    undoStack_.clear();
    lastRetrySnapshot_ = PracticeSnapshot{};
    if (config_.mode == GameMode::SoloPractice) {
        rules_.startPracticeDrill(frame_, table_, config_.practiceDrill);
    } else {
        int breaker = (currentFrameNumber_ - 1) % 2;
        rules_.startNewFrame(frame_, table_, breaker);
    }
}

void MatchController::concedeFrame() {
    if (config_.mode != GameMode::Local2Player) return;
    if (frame_.phase == TurnPhase::FrameOver || frame_.phase == TurnPhase::MatchOver) return;

    int winner = 1 - frame_.activePlayer;
    frame_.frameWinner = winner;
    frame_.phase = TurnPhase::FrameOver;
    frame_.statusBanner = config_.playerNames[frame_.activePlayer] + " conceded — " +
                          config_.playerNames[winner] + " wins Frame " +
                          std::to_string(currentFrameNumber_);
    onFrameEnded();
}

bool MatchController::setCueBallPositionInD(const Vec2& pos) {
    if (frame_.phase != TurnPhase::PlaceCueInD) return false;
    Vec2 clamped = geometry_.clampToD(pos);
    if (!geometry_.isPositionFree(table_, clamped, kCueBallId)) return false;

    BallState& cue = table_.cueBall();
    cue.pos = {clamped.x, geometry_.spec().ballRadius, clamped.z};
    cue.vel = {0.0, 0.0, 0.0};
    cue.angVel = {0.0, 0.0, 0.0};
    cue.pocketed = false;
    cue.inTable = true;
    cue.dropAnim = 0.0;
    return true;
}

bool MatchController::confirmCueBallPlacement() {
    if (frame_.phase != TurnPhase::PlaceCueInD) return false;
    const auto& cue = table_.cueBall();
    Vec2 pos{cue.pos.x, cue.pos.z};
    if (!geometry_.isInsideD(pos) || !geometry_.isPositionFree(table_, pos, kCueBallId)) {
        return false;
    }
    frame_.phase = TurnPhase::Aiming;
    rules_.updatePreShotState(frame_, table_);
    frame_.statusBanner = (config_.mode == GameMode::SoloPractice)
                              ? "Ready — Aim & deliver stroke"
                              : config_.playerNames[frame_.activePlayer] + " to play";
    return true;
}

bool MatchController::moveBallInPractice(int ballId, const Vec2& pos) {
    if (config_.mode != GameMode::SoloPractice) return false;
    if (frame_.phase == TurnPhase::Simulating) return false;
    if (ballId < 0 || ballId >= kMaxBalls) return false;
    if (!geometry_.isValidTablePosition(pos)) return false;
    if (!geometry_.isPositionFree(table_, pos, ballId)) return false;

    BallState& b = table_.balls[ballId];
    b.pos = {pos.x, geometry_.spec().ballRadius, pos.z};
    b.vel = {0.0, 0.0, 0.0};
    b.angVel = {0.0, 0.0, 0.0};
    b.pocketed = false;
    b.inTable = true;
    b.dropAnim = 0.0;
    rules_.updatePreShotState(frame_, table_);
    return true;
}

bool MatchController::executeShot(const ShotInput& shot) {
    if (frame_.phase != TurnPhase::Aiming) return false;

    if (config_.mode == GameMode::SoloPractice) {
        PracticeSnapshot snap{table_, frame_, shot, true};
        undoStack_.push_back(snap);
        if (undoStack_.size() > 64) {
            undoStack_.erase(undoStack_.begin());
        }
        lastRetrySnapshot_ = snap;
    }

    rules_.recordPreShotSnapshot(frame_, table_);
    activeTouchingBallId_ = frame_.touching.isTouching ? frame_.touching.ballId : -1;
    activeTelemetry_ = ShotTelemetry{};

    physics_.applyCueStrike(table_, shot, &activeTelemetry_.events);
    frame_.phase = TurnPhase::Simulating;
    return true;
}

void MatchController::stepSimulation(double dt) {
    if (frame_.phase != TurnPhase::Simulating) return;

    bool moving = physics_.step(table_, dt, &activeTelemetry_, activeTouchingBallId_);
    if (!moving) {
        rules_.evaluateShot(frame_, table_, activeTelemetry_);

        // In Solo Practice, keep player 0 at the table seamlessly and auto-handle fouls
        if (config_.mode == GameMode::SoloPractice) {
            frame_.activePlayer = 0;
            if (frame_.phase == TurnPhase::FoulDecision) {
                rules_.applyFoulChoice(frame_, table_, FoulChoice::PlayFromHere);
                frame_.activePlayer = 0;
            }
        } else if (frame_.phase == TurnPhase::FrameOver) {
            onFrameEnded();
        }
    }
}

void MatchController::resolveFoulChoice(FoulChoice choice) {
    if (frame_.phase != TurnPhase::FoulDecision) return;
    rules_.applyFoulChoice(frame_, table_, choice);
}

bool MatchController::undoLastShot() {
    if (!canUndo()) return false;
    PracticeSnapshot snap = undoStack_.back();
    undoStack_.pop_back();
    table_ = snap.table;
    frame_ = snap.frame;
    frame_.phase = TurnPhase::Aiming;
    rules_.updatePreShotState(frame_, table_);
    frame_.statusBanner = "Practice: Undid last shot";
    return true;
}

bool MatchController::retryLastShot() {
    if (!canRetry()) return false;
    table_ = lastRetrySnapshot_.table;
    frame_ = lastRetrySnapshot_.frame;
    frame_.phase = TurnPhase::Aiming;
    rules_.updatePreShotState(frame_, table_);
    frame_.statusBanner = "Practice: Restored exact pre-shot position for retry";
    return true;
}

void MatchController::onFrameEnded() {
    if (frame_.frameWinner < 0 || frame_.frameWinner > 1) return;
    ++framesWon_[frame_.frameWinner];

    int framesNeeded = (config_.bestOfFrames / 2) + 1;
    if (framesWon_[frame_.frameWinner] >= framesNeeded) {
        matchWinner_ = frame_.frameWinner;
        frame_.phase = TurnPhase::MatchOver;
        frame_.statusBanner = config_.playerNames[matchWinner_] + " WINS THE MATCH (" +
                              std::to_string(framesWon_[0]) + " - " +
                              std::to_string(framesWon_[1]) + ")!";
    }
}

} // namespace snooker
