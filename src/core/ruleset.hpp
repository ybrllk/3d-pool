#pragma once

#include "core/messages.hpp"
#include "core/ruleset_types.hpp"
#include "core/snooker_rules.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace snooker {

class PhysicsSolver;

struct FoulRecord {
    bool occurred = false;
    int penaltyPoints = 0; // Snooker only; pool fouls award ball in hand
    int offender = -1;
    FoulCause cause{};
    bool replayAvailable = false;   // Snooker foul & a miss: the non-offender may restore and replay
    bool freeBallAvailable = false; // Snooker: the incoming player is snookered after the foul
};

struct ShotClockState {
    bool enabled = false;
    double limitSeconds = 45.0;
    double remainingSeconds = 45.0;
    double extensionSeconds = 30.0;
    std::array<bool, 2> extensionUsed = {false, false}; // One extension per player per rack
    static constexpr double kWarnSeconds = 10.0;
    static constexpr double kCountdownSeconds = 5.0;
    bool warning() const { return enabled && remainingSeconds <= kWarnSeconds; }
    bool countdown() const { return enabled && remainingSeconds <= kCountdownSeconds; }
};

// Complete, copyable rules state for one frame/rack of any mode. The AI copies it freely to
// evaluate simulated shots, so it must stay a plain value type.
struct RulesState {
    GameRulesetType ruleset = GameRulesetType::Heyball;
    TurnPhase phase = TurnPhase::BallInHandBehindHeadString;
    int activePlayer = 0;
    int breaker = 0;
    bool practice = false;

    std::array<int, 2> scores = {0, 0}; // Snooker points; pool: balls legally potted
    FoulRecord lastFoul{};
    int frameWinner = -1;
    Notice notice{};

    // Pool (Heyball + 9-Ball)
    bool isBreakShot = true;
    bool tableOpen = true;                                         // Heyball groups not yet decided
    std::array<BallGroup, 2> playerGroup = {BallGroup::Cue, BallGroup::Cue}; // Cue = unassigned
    std::array<int, 2> consecutiveFouls = {0, 0};
    int ballOnId = -1;            // 9-Ball: lowest numbered ball at the start of the shot
    bool pushOutAvailable = false; // 9-Ball: shot right after a legal break may be a push-out
    bool pushOutDeclared = false;
    int pushOutShooter = -1;
    // Heyball: pocket index (0-5) the striker called for the 8 on this shot, -1 when none.
    // Cleared once the shot is judged.
    int calledPocket = -1;

    // Modes scored in points towards a target (Chinese 9-Ball)
    std::array<int, 2> carriedPoints = {0, 0}; // Match points before this rack, set by the controller
    std::array<int, 2> rackPoints = {0, 0};    // Won in this rack so far
    int targetPoints = 0;                      // Points that win the match, 0 when there is no target
    std::array<int, 2> rackFouls = {0, 0};     // Over the whole rack, not in a row
    RackResult rackResult = RackResult::None;
    int resultPoints = 0;                      // What that result paid the winner
    bool goldRun = false;         // The breaker is still in the visit that began with a pot on the break
    bool fullTableVisit = false;  // This visit began after the break with the 1 and the 9 up
    uint32_t breakChoices = 0;    // BreakDecision: a bit per BreakChoice on offer
    int breakCrossings = 0;       // Of the 3 the last break needed
    int reracks = 0;
    int weakBreaks = 0;           // In this rack
    uint64_t rackSeed = 0;

    // The lag for the break (LagRules), never part of a match that is saved or sent
    std::array<double, 2> lagGap = {-1.0, -1.0};

    // Snooker (WPBSA engine state)
    FrameState snooker{};

    ShotClockState shotClock{};
};

// Common interface implemented by HeyballRules, NineBallRules and SnookerRuleset.
// All methods are const and act only on the passed state, so the AI can run them on copies.
class IRuleset {
public:
    virtual ~IRuleset() = default;

    virtual GameRulesetType type() const = 0;
    virtual const TableGeometry& geometry() const = 0;

    // Racks the balls and sets up the opening phase for `breaker`.
    virtual void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                            bool practice) const = 0;

    // Starts from a position set up for an exercise instead of a rack, with player 0 to shoot.
    virtual void startDrill(RulesState& rules, const TableState& table) const;

    // Called right before the cue strike (snapshots, touching ball, ball on).
    virtual void prepareShot(RulesState& rules, const TableState& table) const = 0;

    // Judges a finished shot, respots balls and moves the game to its next phase.
    virtual void evaluateShot(RulesState& rules, TableState& table,
                              const ShotTelemetry& telemetry) const = 0;

    // Shot clock ran out for the active player.
    virtual void applyTimeFoul(RulesState& rules, TableState& table) const = 0;

    virtual void applyFoulChoice(RulesState&, TableState&, FoulChoice) const {}
    virtual void applyPushOutChoice(RulesState&, TableState&, bool /*playFromHere*/) const {}
    virtual void applyBreakChoice(RulesState&, TableState&, BreakChoice) const {}

    // --- Match format. The controller asks these instead of knowing any mode. ---
    // True when a match is first to RulesState::targetPoints; otherwise it is best of N racks.
    virtual bool scoresPoints() const { return false; }
    virtual int nextBreaker(int lastBreaker, int /*rackWinner*/) const { return 1 - lastBreaker; }
    // Ends the rack for `loser`, with whatever it is worth to the other player.
    virtual void applyConcede(RulesState& rules, const TableState&, int loser) const {
        rules.frameWinner = 1 - loser;
        rules.phase = TurnPhase::FrameOver;
    }
    // Points for clearing the table from here in this visit; 0 where racks are not scored.
    virtual int clearancePoints(const RulesState&) const { return 0; }
    // Points for the plainest way to win a rack; 0 where racks are not scored.
    virtual int plainWinPoints() const { return 0; }
    // A ball worth sending in off the ball on, because it wins the rack however early it drops.
    // -1: the AI does not look for such combinations.
    virtual int combinationBall(const RulesState&, const TableState&) const { return -1; }

    virtual bool canDeclarePushOut(const RulesState&) const { return false; }

    // True when the active player must call a pocket before shooting (Heyball: shooting at the 8).
    // The call is stored in RulesState::calledPocket.
    virtual bool needsCalledPocket(const RulesState&, const TableState&) const { return false; }

    // Ball ids the active player may legally contact first (AI targeting & aim assist).
    virtual std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const = 0;

    // Ball touching the cue ball that must not be disturbed (snooker push-shot rule), or -1.
    virtual int touchingBallId(const RulesState&) const { return -1; }

    // What the player at the table has to hit, for the HUD.
    virtual BallOn ballOn(const RulesState& rules, const TableState& table) const = 0;

    // Pool modes open with a power break at the rack; snooker opens with a soft break-off.
    virtual bool usesPowerBreak() const { return true; }
    // Hopping over a ball is fair play in the pool games and a foul in snooker.
    virtual bool allowsJumpShots() const { return true; }

    // The one shot to play, where there is no choice to make: the AI only has to hit it well. Straight up
    // the table is yaw 0.
    virtual std::optional<ShotInput> onlyShot(const PhysicsSolver&, const TableState&) const { return std::nullopt; }

    // The controller edited shared fields (phase, activePlayer, isBreakShot, frameWinner),
    // e.g. after cue-ball placement, practice ball moves or undo. A ruleset with its own engine
    // state mirrors them here; this keeps the controller free of mode-specific code.
    virtual void onControllerEdit(RulesState&, const TableState&) const {}
};

std::unique_ptr<IRuleset> makeRuleset(GameRulesetType type, const TableGeometry& geometry);
// The rules a training exercise is played by: snooker keeps its own, because the order of the balls is
// the exercise; pool balls have none (DrillRules).
std::unique_ptr<IRuleset> makeDrillRuleset(GameRulesetType type, const TableGeometry& geometry);
TableSpec tableSpecFor(GameRulesetType type, TableSizeOption size, PocketSize pockets = PocketSize::Pro);
// Opens the spec's pocket mouths to the chosen size (Pro leaves them untouched).
TableSpec withPocketSize(TableSpec spec, PocketSize pockets);

// --- Shared pool helpers (used by Heyball and 9-Ball) ----------------------------------------
namespace pool {

int countBits(uint32_t mask);
bool isOnTable(const BallState& b);
int countOnTable(const TableState& table, BallGroup group);

// Puts a ball back on the slate at `pos`, clearing every pocket/drop field.
void restoreToSlate(BallState& b, const Vec2& pos, double radius);

// WPA spotting: foot spot, else the nearest free point on the long string behind it (toward the
// foot cushion), else in front of it.
void spotBall(const TableGeometry& geom, TableState& table, int ballId);

// After a scratch the cue ball is brought back up to a free default spot so it is visible while
// the incoming player places it.
void returnCueBallForPlacement(const TableGeometry& geom, TableState& table, bool kitchenOnly);

// Hands ball in hand to the opponent of the offender and records the foul.
void awardBallInHand(const TableGeometry& geom, RulesState& rules, TableState& table,
                     FoulCause cause, bool kitchenOnly);

} // namespace pool

} // namespace snooker
