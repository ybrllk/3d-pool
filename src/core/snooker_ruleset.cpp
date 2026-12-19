#include "core/snooker_ruleset.hpp"

#include <algorithm>

namespace snooker {

void SnookerRuleset::sync(RulesState& rules) {
    const FrameState& f = rules.snooker;
    rules.phase = f.phase;
    rules.activePlayer = f.activePlayer;
    rules.scores = f.scores;
    rules.frameWinner = f.frameWinner;
    rules.statusBanner = f.statusBanner;
    rules.isBreakShot = f.isBreakOffShot;
    rules.lastFoul.occurred = f.lastFoul.occurred;
    rules.lastFoul.penaltyPoints = f.lastFoul.penaltyPoints;
    rules.lastFoul.offender = f.lastFoul.occurred ? f.lastFoul.offenderPlayer : -1;
    rules.lastFoul.reason = f.lastFoul.reason;
}

void SnookerRuleset::startFrame(RulesState& rules, TableState& table, int breaker, uint64_t,
                                bool practice) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.ruleset = GameRulesetType::Snooker;
    rules.shotClock = clock;
    rules.shotClock.extensionUsed = {false, false};
    rules.shotClock.remainingSeconds = clock.limitSeconds;
    rules.practice = practice;
    rules.breaker = breaker;
    rules.tableOpen = false;
    engine_.startNewFrame(rules.snooker, table, breaker);
    rules.snooker.threeMissRuleEnabled = !practice;
    if (practice) rules.snooker.statusBanner = "Free Practice - place the cue ball in the D";
    sync(rules);
}

void SnookerRuleset::prepareShot(RulesState& rules, const TableState& table) const {
    engine_.recordPreShotSnapshot(rules.snooker, table);
    rules.snooker.lastFoul = FoulInfo{};
    sync(rules);
}

void SnookerRuleset::evaluateShot(RulesState& rules, TableState& table,
                                  const ShotTelemetry& telemetry) const {
    engine_.evaluateShot(rules.snooker, table, telemetry);
    sync(rules);
}

void SnookerRuleset::applyTimeFoul(RulesState& rules, TableState& table) const {
    FrameState& f = rules.snooker;
    const int offender = f.activePlayer;
    const int opponent = 1 - offender;
    const int penalty = std::max(4, engine_.currentBallOnValue(f));
    f.scores[opponent] += penalty;
    f.currentBreak = 0;
    f.lastFoul = FoulInfo{};
    f.lastFoul.occurred = true;
    f.lastFoul.penaltyPoints = penalty;
    f.lastFoul.reason = "Foul: Shot clock expired";
    f.lastFoul.offenderPlayer = offender;
    f.activePlayer = opponent;
    if (f.phase != TurnPhase::PlaceCueInD) f.phase = TurnPhase::Aiming;
    engine_.updatePreShotState(f, table);
    f.statusBanner = "Shot clock expired (+" + std::to_string(penalty) + " pts to P" +
                     std::to_string(opponent + 1) + ")";
    sync(rules);
}

void SnookerRuleset::applyFoulChoice(RulesState& rules, TableState& table, FoulChoice choice) const {
    engine_.applyFoulChoice(rules.snooker, table, choice);
    sync(rules);
}

std::vector<int> SnookerRuleset::legalTargets(const RulesState& rules, const TableState& table) const {
    std::vector<int> out;
    const FrameState& f = rules.snooker;
    for (const auto& b : table.balls) {
        if (b.id == kCueBallId || !b.inTable || b.pocketed) continue;
        if (engine_.isBallOn(f, b)) out.push_back(b.id);
    }
    return out;
}

int SnookerRuleset::touchingBallId(const RulesState& rules) const {
    const auto& t = rules.snooker.touching;
    return t.isTouching ? t.ballId : -1;
}

std::string SnookerRuleset::ballOnLabel(const RulesState& rules, const TableState&) const {
    const FrameState& f = rules.snooker;
    if (f.freeBallActive) return "Free ball";
    switch (f.ballOn) {
        case BallOnType::Red:           return "Red";
        case BallOnType::AnyColor:      return "Colour";
        case BallOnType::SpecificColor: return ballColorName(f.specificColorOn);
    }
    return "-";
}

} // namespace snooker
