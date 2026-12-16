#pragma once

#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker {

enum class BallOnType : uint8_t {
    Red,
    AnyColor,
    SpecificColor // Clearance order: Yellow -> Green -> Brown -> Blue -> Pink -> Black
};

enum class TurnPhase : uint8_t {
    PlaceCueInD,        // Break-off, after in-off foul, or re-spotted black
    Aiming,             // Normal shot ready
    Simulating,         // Balls moving
    FoulDecision,       // Opponent decides: Play from here / Opponent plays / Restore & Replay
    FrameOver,          // Frame ended (normal or conceded or 3-miss forfeit)
    MatchOver           // Best-of-N match completed
};

enum class FoulChoice : uint8_t {
    PlayFromHere,       // Non-offending player plays from current positions
    MakeOpponentPlay,   // Force offending player to play again from current positions
    RestoreAndReplay    // Foul & a Miss: restore exact pre-shot positions and force offender to replay
};

struct FoulInfo {
    bool occurred = false;
    int penaltyPoints = 0;
    std::string reason;
    bool isMissEligible = false;
    bool cueInOff = false;
    bool freeBallAvailable = false;
    bool frameForfeitedByThreeMisses = false;
    bool twoMissWarning = false;
    int offenderPlayer = 0;
};

struct TouchingBallInfo {
    bool isTouching = false;
    int ballId = -1;
    BallColor color = BallColor::Red;
    bool isBallOn = false;
};

struct FrameState {
    int activePlayer = 0;                  // 0 or 1
    std::array<int, 2> scores = {0, 0};
    int currentBreak = 0;
    std::array<int, 2> highestBreak = {0, 0};

    BallOnType ballOn = BallOnType::Red;
    BallColor specificColorOn = BallColor::Yellow; // Used when ballOn == SpecificColor
    BallColor nominatedColor = BallColor::Black;   // Nominated color when ballOn == AnyColor
    bool manualNomination = false;

    bool freeBallActive = false;
    int freeBallNominatedId = -1;          // Ball ID chosen as Free Ball

    bool isRespottedBlack = false;
    bool isBreakOffShot = true;

    TurnPhase phase = TurnPhase::PlaceCueInD;
    FoulInfo lastFoul{};
    TouchingBallInfo touching{};

    int consecutiveMisses = 0;             // WPBSA 3-consecutive-misses counter (when not snookered)
    bool wasSnookeredBeforeShot = false;

    int frameWinner = -1;                  // 0 or 1 when FrameOver
    std::string statusBanner;

    // Exact pre-shot snapshot for Foul & a Miss restore
    TableState preShotTable{};
    BallOnType preShotBallOn = BallOnType::Red;
    BallColor preShotSpecificColor = BallColor::Yellow;
};

class SnookerRules {
public:
    explicit SnookerRules(const TableGeometry& geometry);

    // Initializes a fresh standard 15-red frame
    void startNewFrame(FrameState& frame, TableState& table, int breakerPlayer = 0) const;

    // Initializes a practice drill frame (Standard15Red, LineUpDrill, ColorsClearance)
    void startPracticeDrill(FrameState& frame, TableState& table, PracticeDrill drill) const;

    // Refreshes pre-shot touching ball status & snooker status
    void updatePreShotState(FrameState& frame, const TableState& table) const;

    // Auto-nominates color closest to aim ray when ballOn == AnyColor (unless manually overridden)
    void updateAutoNomination(FrameState& frame, const TableState& table, double aimYaw) const;

    // Manual override for color nomination (Yellow..Black)
    void nominateColor(FrameState& frame, BallColor color) const;

    // Nominate a specific ball ID as Free Ball when freeBallActive is true
    bool nominateFreeBall(FrameState& frame, const TableState& table, int ballId) const;

    // Captures exact pre-shot snapshot right before applying cue strike
    void recordPreShotSnapshot(FrameState& frame, const TableState& table) const;

    // Evaluates the outcome of a completed shot and updates frame + table (respots, fouls, etc.)
    void evaluateShot(FrameState& frame, TableState& table, const ShotTelemetry& telemetry) const;

    // Applies opponent's choice after a foul (PlayFromHere / MakeOpponentPlay / RestoreAndReplay)
    void applyFoulChoice(FrameState& frame, TableState& table, FoulChoice choice) const;

    // Checks if a specific ball ID is currently a legal ball "on"
    bool isBallOn(const FrameState& frame, const BallState& ball) const;

    // Analytical WPBSA snooker detection: true if NO ball "on" has direct clear sight to both extreme edges
    bool isSnookered(const FrameState& frame, const TableState& table) const;

    // Detects if cue ball is touching any ball on the table
    TouchingBallInfo detectTouchingBall(const FrameState& frame, const TableState& table) const;

    // Calculates exact maximum points remaining on the table
    int pointsRemainingOnTable(const FrameState& frame, const TableState& table) const;

    // Counts remaining reds on the table
    int remainingReds(const TableState& table) const;

    // Value of the current ball "on" (1 for Red, nominated color value, or specific color value)
    int currentBallOnValue(const FrameState& frame) const;

private:
    const TableGeometry& geom_;

    void respotColorBall(TableState& table, int ballId) const;
    void advanceNextBallOnAfterClearance(FrameState& frame, const TableState& table) const;
    bool hasDirectExtremeEdgeSight(const TableState& table, const BallState& target,
                                   const FrameState& frame) const;
    void triggerRespottedBlack(FrameState& frame, TableState& table, int nextPlayer) const;
};

} // namespace snooker
