#include "core/snooker_ruleset.hpp"

#include <algorithm>

namespace snooker {

void SnookerRuleset::sync(RulesState& rules) {
    const FrameState& f = rules.snooker;
    rules.phase = f.phase;
    rules.activePlayer = f.activePlayer;
    rules.scores = f.scores;
    rules.frameWinner = f.frameWinner;
    rules.notice = f.notice;
    rules.isBreakShot = f.isBreakOffShot;
    rules.lastFoul.occurred = f.lastFoul.occurred;
    rules.lastFoul.penaltyPoints = f.lastFoul.penaltyPoints;
    rules.lastFoul.offender = f.lastFoul.occurred ? f.lastFoul.offenderPlayer : -1;
    rules.lastFoul.cause = f.lastFoul.cause;
    rules.lastFoul.replayAvailable = f.lastFoul.occurred && f.lastFoul.isMissEligible;
    rules.lastFoul.freeBallAvailable = f.lastFoul.occurred && f.lastFoul.freeBallAvailable;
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
    if (practice) rules.snooker.notice = {.id = NoticeId::FreePractice, .player = breaker};
    sync(rules);
}

void SnookerRuleset::startDrill(RulesState& rules, const TableState& table) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.shotClock = clock;
    rules.ruleset = GameRulesetType::Snooker;
    rules.tableOpen = false;
    engine_.startFrom(rules.snooker, table);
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
    engine_.applyTimeFoul(rules.snooker, table);
    sync(rules);
}

void SnookerRuleset::onControllerEdit(RulesState& rules, const TableState& table) const {
    FrameState& f = rules.snooker;
    f.phase = rules.phase;
    f.activePlayer = rules.activePlayer;
    f.isBreakOffShot = rules.isBreakShot;
    f.frameWinner = rules.frameWinner;
    if (f.phase == TurnPhase::Aiming) engine_.updatePreShotState(f, table); // touching / snookered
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

BallOn SnookerRuleset::ballOn(const RulesState& rules, const TableState&) const {
    const FrameState& f = rules.snooker;
    return f.freeBallActive ? BallOn{BallOnKind::FreeBall} : ballOnOf(f);
}

} // namespace snooker
