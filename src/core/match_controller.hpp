#pragma once

#include "core/ai_player.hpp"
#include "core/miscue.hpp"
#include "core/physics_solver.hpp"
#include "core/replay_recorder.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <array>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace snooker {

// A career rival's strength (0 Easy .. 1 Pro, see AIPlayer::configure) and way of playing.
struct AIPersona {
    double skill = 0.5;
    AIStyle style = AIStyle::Balanced;
};

struct MatchConfig {
    GameRulesetType ruleset = GameRulesetType::Heyball;
    PlayMode playMode = PlayMode::Local2Player;
    AIDifficulty aiDifficulty = AIDifficulty::Medium;
    std::optional<AIPersona> aiPersona; // Career rival; replaces aiDifficulty when set
    TableSizeOption tableSize = TableSizeOption::JoyQ8_9ft; // Snooker only
    PocketSize pockets = PocketSize::Pro;
    int bestOfFrames = 3;
    int targetPoints = 30; // Instead of bestOfFrames, for rule sets that score points
    bool shotClockEnabled = false;
    double shotClockSeconds = 45.0;
    uint64_t rngSeed = 42;
    int firstBreaker = 0;
    // Online: a time foul is an action like a shot. The clock stops at zero and callTimeFoul() ends it.
    bool clockIsCalled = false;
    bool lag = false;                // The lag for the break, on its own table: see lagFor()
    std::optional<TableState> drill; // Training: starts from here, by the drill rules, with no rack
};

// The computer's turn as it can be watched. Its shot is known, and its cue out, once `cueOut` is set.
struct AITurn {
    bool cueOut = false;
    bool hitting = false;   // Past the practice strokes: drawing back for the hit
    bool pushOut = false;   // It has declared one
    double progress = 0.0;  // 0..1 of studying, then of lining up
    double gap = 0.0;       // Tip to ball (m)
    double power = 0.0;     // 0..1 of the top cue speed, as far as the cue is drawn
    ShotInput shot{};
};

// Everything a shot can change, to compare or hand over. The balls' names and the settings are not in it.
struct MatchSnapshot {
    TableState table{};
    RulesState rules{};
    std::array<int, 2> framesWon = {0, 0};
    int matchWinner = -1;
};

// Where a match stands, for it to go on another day: the snapshot, and what the rack began with.
struct MatchStanding {
    MatchSnapshot now{};
    int frameNumber = 1;
    int frameBreaker = 0;
    std::array<int, 2> pointsBefore = {0, 0};
    std::array<int, 2> framesWonBefore = {0, 0};
    double clockLeft = 0.0; // Seconds on the shot clock
};

// A shot as it was struck: where the match stood, and what was played.
struct StruckShot {
    MatchStanding from{};
    ShotInput shot{};
};

// Owns one match of any mode: table geometry, physics, the active ruleset, AI, replay and the
// shot clock. Real-time driven by update(frameDt), which runs physics on a fixed 1/240 s
// accumulator (identical results at any frame rate) and exposes an interpolated renderTable().
class MatchController {
public:
    static constexpr double kShotTimeoutSeconds = 35.0; // Physics safety timeout per shot
    static constexpr int kAIPlayer = 1;                 // In VsAI the human is player 0

    MatchController();
    ~MatchController();
    MatchController(const MatchController&) = delete;
    MatchController& operator=(const MatchController&) = delete;

    // --- Lifecycle ---
    void startMatch(const MatchConfig& config);
    // Goes on with a match from where standing() left it. Its replay and undo steps are gone.
    void resumeMatch(const MatchConfig& config, const MatchStanding& from);
    MatchStanding standing() const; // Not while the balls run
    void startNextFrame();
    void restartFrame();
    void concedeFrame(); // Against the AI it is always the player who concedes

    // Live, with someone watching: a frame never waits for the computer's plan, the study just goes on
    // until it is there. Otherwise update() waits for it, so a headless match is the same every time.
    void setLive(bool live) { live_ = live; }
    // Real-time tick: physics accumulator, interpolation, shot clock and AI.
    void update(double frameDt);

    // --- Actions (return false when not allowed in the current phase) ---
    bool executeShot(const ShotInput& shot);
    bool placeCueBall(const Vec2& pos);           // Validate, place and confirm in one step
    bool setCueBallPosition(const Vec2& pos);     // Drag preview while placing
    bool confirmCueBallPlacement();
    bool isCuePlacementValid(const Vec2& pos) const;
    bool declarePushOut();                        // 9-Ball, shot right after the break
    bool canDeclarePushOut() const;
    // Called pocket (Heyball 8-ball): only while aiming at a shot that needs one; -1 clears it.
    bool needsCalledPocket() const;
    bool setCalledPocket(int pocketIndex);
    // The live call: while aiming at a shot that needs one, or during that shot. -1 otherwise.
    int calledPocket() const;
    void applyPushOutChoice(bool playFromHere);
    void applyFoulChoice(FoulChoice choice);
    void applyBreakChoice(BreakChoice choice);
    void requestShotClockExtension();
    bool canExtendShotClock() const; // The player to act has the clock running and extra time left
    bool clockExpired() const;    // With clockIsCalled: the player at the table is out of time...
    void callTimeFoul();          // ... and this is the foul. Nothing if there is no clock on it.
    void holdShotClock(bool hold) { clockHeld_ = hold; }

    MatchSnapshot snapshot() const { return {table_, rules_, framesWon_, matchWinner_}; }
    // Goes on from there; the clock starts anew. Not while the balls run.
    void adopt(const MatchSnapshot& s);

    // --- Free Practice ---
    bool moveBallInPractice(int ballId, const Vec2& pos);
    // The balls as they lay in `from`, a match or practice of the same game, for its player at the table
    // to play on alone. Not between racks, nor from the middle of a shot.
    bool setUpPractice(const MatchSnapshot& from);
    bool undoPracticeShot();
    bool retryPracticeShot();
    bool canUndo() const { return isPractice() && !undoStack_.empty(); }
    bool canRetry() const { return isPractice() && hasRetry_; }

    // --- Queries ---
    const MatchConfig& config() const { return config_; }
    const TableGeometry& geometry() const { return *geometry_; }
    const PhysicsSolver& physics() const { return *physics_; }
    const IRuleset& ruleset() const { return *ruleset_; }
    const TableState& table() const { return table_; }
    const TableState& renderTable() const { return renderTable_; }
    const RulesState& rulesState() const { return rules_; }
    TurnPhase phase() const { return rules_.phase; }
    int activePlayer() const { return rules_.activePlayer; }
    bool lastFoulOccurred() const { return rules_.lastFoul.occurred; }
    const ShotClockState& shotClock() const { return rules_.shotClock; }
    double shotClockRemaining() const { return rules_.shotClock.remainingSeconds; }
    const ShotTelemetry& lastTelemetry() const { return telemetry_; }
    const ShotInput& lastShot() const { return lastShot_; }
    const StruckShot& struck() const { return struck_; } // The one the balls run from; of any player
    double lastTipLimit() const { return lastTipLimit_; }       // How far out the tip held for it
    const CueRoom& lastRoom() const { return lastRoom_; }       // What stood behind the cue ball
    const ReplayRecorder& replay() const { return replay_; }
    ReplayRecorder& replay() { return replay_; }
    const AIPlayer& ai() const { return ai_; }
    BallOn ballOn() const { return ruleset_->ballOn(rules_, table_); }

    bool isPractice() const { return config_.playMode == PlayMode::FreePractice; }
    bool isAITurn() const;
    bool isHumanTurn() const { return !isAITurn(); }
    AITurn aiTurn() const;
    void skipAIWait(); // Straight to the backswing, or the decision, of the AI's current turn
    double shotElapsedSeconds() const { return shotTime_; }
    // Fixed 1/240 s physics steps run since construction (frame-pacing telemetry).
    uint64_t fixedStepsTotal() const { return fixedStepsTotal_; }

    int frameNumber() const { return frameNumber_; }
    const std::array<int, 2>& framesWon() const { return framesWon_; }
    int framesToWin() const { return config_.bestOfFrames / 2 + 1; }
    int matchWinner() const { return matchWinner_; }
    // Match points of a player including this rack's; 0 for rule sets that do not score them.
    int playerPoints(int player) const;
    // The match score: points or racks won, whichever the match is played to.
    std::array<int, 2> matchScore() const;
    // One more plain rack wins them the match. Never in a match of a single rack.
    bool atMatchPoint(int player) const;

private:
    MatchConfig config_{};
    std::unique_ptr<TableGeometry> geometry_;
    std::unique_ptr<PhysicsSolver> physics_;
    std::unique_ptr<IRuleset> ruleset_;
    AIPlayer ai_;
    struct AIPlanResult {
        AIPlayer::ShotPlan plan;
        AIPlayer ai;
    };
    std::future<AIPlanResult> aiPlan_;
    void startAIPlan();
    void cancelAIPlan();
    bool live_ = false;
    ReplayRecorder replay_;

    TableState table_{};
    TableState prevStep_{};
    TableState renderTable_{};
    RulesState rules_{};
    ShotTelemetry telemetry_{};
    ShotInput lastShot_{};
    StruckShot struck_{};
    double lastTipLimit_ = kSoftTipLimit;
    CueRoom lastRoom_{};

    double accumulator_ = 0.0;
    double shotTime_ = 0.0;
    uint64_t fixedStepsTotal_ = 0;
    int stepsSinceRecord_ = 0;
    int touchingBallId_ = -1;
    Vec2 touchingInitPos_{};
    double aiTimer_ = 0.0;                  // Since its turn, or its last action, began
    std::optional<AIStroke> aiStroke_;      // Set once its shot is known...
    AIPlayer::ShotPlan aiPlanned_{};
    bool aiCueOut_ = false;                 // ... and announced, with the cue coming out
    bool aiSkip_ = false;

    int frameNumber_ = 1;
    std::array<int, 2> framesWon_ = {0, 0};
    int matchWinner_ = -1;
    bool clockHeld_ = false;
    int frameBreaker_ = 0;                          // Who opens this rack (a re-break does not change it)
    std::array<int, 2> pointsBefore_ = {0, 0};      // Points and racks won before this rack
    std::array<int, 2> framesWonBefore_ = {0, 0};

    struct PracticeSnapshot {
        TableState table;
        RulesState rules;
        ShotInput shot;
    };
    std::vector<PracticeSnapshot> undoStack_;
    PracticeSnapshot retry_{};
    bool hasRetry_ = false;
    bool lastShotUndone_ = false;

    void rebuildWorld(const TableSpec& spec, GameRulesetType type);
    void beginFrame();
    void configureAI(uint64_t salt);
    uint64_t rackSeed() const;
    void finishShot();
    void afterRulesChange();   // Practice auto-resolution, frame/match end, clock reset
    void resetShotClock();
    bool shotIsTimed() const; // The clock is on, and there is something to do
    void tickShotClock(double dt);
    void tickAI(double dt);
    void takeAIPlan();
    void endAIAction();
    void syncRenderToTable();
};

} // namespace snooker
