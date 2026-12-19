#include "core/nineball_rules.hpp"

namespace snooker {

int NineBallRules::lowestBallId(const TableState& table) {
    int best = -1;
    int bestNum = 1 << 30;
    for (const auto& b : table.balls) {
        if (b.id == kCueBallId || !pool::isOnTable(b)) continue;
        if (b.number < bestNum) {
            bestNum = b.number;
            best = b.id;
        }
    }
    return best;
}

int NineBallRules::nineBallId(const TableState& table) const {
    for (const auto& b : table.balls) {
        if (b.id != kCueBallId && b.inTable && b.number == 9) return b.id;
    }
    return 9;
}

void NineBallRules::startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                               bool practice) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.ruleset = GameRulesetType::NineBall;
    rules.shotClock = clock;
    rules.shotClock.extensionUsed = {false, false};
    rules.shotClock.remainingSeconds = clock.limitSeconds;
    rules.practice = practice;
    rules.breaker = breaker;
    rules.activePlayer = breaker;
    rules.isBreakShot = true;
    rules.tableOpen = false;
    table = geom_.createNineBallRack(seed);
    rules.ballOnId = lowestBallId(table);
    rules.phase = TurnPhase::BallInHandBehindHeadString;
    rules.statusBanner = "Player " + std::to_string(breaker + 1) +
                         " to break - place the cue ball behind the head string";
}

void NineBallRules::prepareShot(RulesState& rules, const TableState& table) const {
    rules.lastFoul = FoulRecord{};
    rules.ballOnId = lowestBallId(table);
    if (rules.pushOutDeclared) rules.pushOutShooter = rules.activePlayer;
}

bool NineBallRules::canDeclarePushOut(const RulesState& rules) const {
    return rules.pushOutAvailable && !rules.pushOutDeclared && rules.phase == TurnPhase::Aiming;
}

void NineBallRules::registerFoul(RulesState& rules, TableState& table, const std::string& reason,
                                 bool kitchenOnly) const {
    const int striker = rules.activePlayer;
    // Free Practice has one player and no opponent: a practice foul never loses the rack.
    if (!rules.practice) ++rules.consecutiveFouls[striker];
    if (rules.consecutiveFouls[striker] >= 3) {
        rules.lastFoul = {true, 0, striker, reason};
        rules.frameWinner = 1 - striker;
        rules.phase = TurnPhase::FrameOver;
        rules.statusBanner = reason + " - third consecutive foul: Player " +
                             std::to_string(2 - striker) + " wins the rack";
        return;
    }
    pool::awardBallInHand(geom_, rules, table, reason, kitchenOnly);
    if (rules.consecutiveFouls[striker] == 2) {
        rules.statusBanner += " | WARNING: Player " + std::to_string(striker + 1) +
                              " is on two fouls";
    }
}

void NineBallRules::evaluateShot(RulesState& rules, TableState& table,
                                 const ShotTelemetry& tel) const {
    const int striker = rules.activePlayer;
    const int opponent = 1 - striker;
    const bool breakShot = rules.isBreakShot;
    const bool pushOut = rules.pushOutDeclared;
    const int ballOn = rules.ballOnId;
    const int nineId = nineBallId(table);

    rules.isBreakShot = false;
    rules.pushOutDeclared = false;
    rules.pushOutAvailable = false;
    rules.lastFoul = FoulRecord{};

    bool ninePotted = false;
    int objectPots = 0;
    for (int id : tel.pocketedBallIds) {
        if (id == kCueBallId) continue;
        ++objectPots;
        if (id == nineId) ninePotted = true;
    }

    std::string foulReason;
    auto foul = [&](const std::string& reason) {
        if (foulReason.empty()) foulReason = reason;
    };
    if (tel.cueBallPocketed) foul("Scratch - cue ball potted");
    if (tel.ballOffTable) foul("Ball jumped off the table");

    if (!pushOut) {
        const int first = tel.firstHitBallId;
        if (first < 0) {
            foul("No ball contacted");
        } else if (first != ballOn) {
            foul("Wrong ball first - the " + std::to_string(table.balls[ballOn].number) +
                 " was on");
        } else if (!breakShot && objectPots == 0 && !tel.cushionHitAfterFirstContact) {
            foul("No rail after contact");
        }
        if (breakShot && foulReason.empty() && objectPots == 0 &&
            pool::countBits(tel.objectBallsHitRailMask) < 4) {
            foul("Illegal break - fewer than 4 balls reached a rail");
        }
    }

    if (!foulReason.empty()) {
        if (ninePotted) pool::spotBall(geom_, table, nineId);
        registerFoul(rules, table, foulReason);
        return;
    }
    rules.consecutiveFouls[striker] = 0;

    if (pushOut) {
        if (ninePotted) pool::spotBall(geom_, table, nineId);
        rules.pushOutShooter = striker;
        rules.activePlayer = opponent;
        rules.phase = TurnPhase::PushOutDecision;
        rules.statusBanner = "Push-out played - Player " + std::to_string(opponent + 1) +
                             ": play from here or pass it back?";
        return;
    }

    if (ninePotted) {
        rules.frameWinner = striker;
        rules.phase = TurnPhase::FrameOver;
        rules.statusBanner = "9-ball potted - Player " + std::to_string(striker + 1) +
                             " wins the rack!";
        return;
    }

    rules.scores[striker] += objectPots;
    if (breakShot) rules.pushOutAvailable = true; // Next shot (either player) may be a push-out

    if (objectPots > 0) {
        rules.phase = TurnPhase::Aiming;
        rules.statusBanner = "Player " + std::to_string(striker + 1) + " continues - " +
                             ballOnLabel(rules, table);
    } else {
        rules.activePlayer = opponent;
        rules.phase = TurnPhase::Aiming;
        rules.statusBanner = "Player " + std::to_string(opponent + 1) + " to shoot - " +
                             ballOnLabel(rules, table);
    }
}

void NineBallRules::applyTimeFoul(RulesState& rules, TableState& table) const {
    // No shot was played: an unbroken rack stays unbroken and is broken from the kitchen.
    rules.pushOutDeclared = false;
    rules.pushOutAvailable = false;
    registerFoul(rules, table, "Shot clock expired", rules.isBreakShot);
}

void NineBallRules::applyPushOutChoice(RulesState& rules, TableState&, bool playFromHere) const {
    if (rules.phase != TurnPhase::PushOutDecision) return;
    if (!playFromHere && rules.pushOutShooter >= 0) {
        rules.activePlayer = rules.pushOutShooter;
    }
    rules.phase = TurnPhase::Aiming;
    rules.statusBanner = "Player " + std::to_string(rules.activePlayer + 1) + " to shoot";
}

std::vector<int> NineBallRules::legalTargets(const RulesState&, const TableState& table) const {
    const int id = lowestBallId(table);
    if (id < 0) return {};
    return {id};
}

std::string NineBallRules::ballOnLabel(const RulesState& rules, const TableState& table) const {
    if (rules.isBreakShot) return "Break";
    const int id = lowestBallId(table);
    if (id < 0) return "-";
    return "Lowest: " + std::to_string(table.balls[id].number);
}

} // namespace snooker
