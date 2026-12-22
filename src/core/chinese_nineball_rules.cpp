#include "core/chinese_nineball_rules.hpp"

#include "core/nineball_rules.hpp"

namespace snooker {

namespace {

constexpr int kOneId = 1, kNineId = 9; // The 9-ball rack numbers its balls by id

std::string player(int i) { return "Player " + std::to_string(i + 1); }

bool isUp(const TableState& table, int id) { return pool::isOnTable(table.balls[static_cast<std::size_t>(id)]); }

} // namespace

void ChineseNineBallRules::startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                                      bool practice) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.ruleset = type();
    rules.shotClock = clock;
    rules.shotClock.extensionUsed = {false, false};
    rules.shotClock.remainingSeconds = clock.limitSeconds;
    rules.practice = practice;
    rules.tableOpen = false;
    rules.rackSeed = seed;
    rack(rules, table, breaker);
}

void ChineseNineBallRules::rack(RulesState& rules, TableState& table, int breaker) const {
    // Every re-rack of a frame is a new, repeatable shuffle
    table = geom_.createNineBallRack(rules.rackSeed + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(rules.reracks), true);
    rules.breaker = rules.activePlayer = breaker;
    rules.isBreakShot = true;
    rules.goldRun = rules.fullTableVisit = false;
    rules.breakChoices = 0;
    rules.breakCrossings = 0;
    rules.ballOnId = kOneId;
    rules.phase = TurnPhase::BallInHandBehindHeadString;
    rules.statusBanner = player(breaker) + " to break - place the cue ball behind the head string";
}

void ChineseNineBallRules::prepareShot(RulesState& rules, const TableState& table) const {
    rules.lastFoul = FoulRecord{};
    rules.ballOnId = NineBallRules::lowestBallId(table);
}

void ChineseNineBallRules::beginVisit(RulesState& rules, const TableState& table, int who) const {
    rules.activePlayer = who;
    rules.goldRun = false;
    rules.fullTableVisit = isUp(table, kOneId) && isUp(table, kNineId);
}

void ChineseNineBallRules::winRack(RulesState& rules, int winner, RackResult result) const {
    rules.frameWinner = winner;
    rules.rackResult = result;
    rules.phase = TurnPhase::FrameOver;
    rules.breakChoices = 0;
    int points = 0;
    const char* what = "";
    switch (result) {
        case RackResult::BigGold: points = kBigGold; what = "Big Gold"; break;
        case RackResult::SmallGold: points = kSmallGold; what = "Small Gold"; break;
        case RackResult::Win: points = kWin; what = "Win"; break;
        case RackResult::ThreeFouls: what = "Three fouls"; break; // Paid with the foul itself
        case RackResult::Conceded: what = "Conceded"; break;      // Paid by applyConcede
        case RackResult::None: break;
    }
    if (!rules.practice) rules.rackPoints[static_cast<std::size_t>(winner)] += points;
    rules.resultPoints = points;
    rules.statusBanner = std::string(what) + " - " + player(winner) + " wins the rack";
}

bool ChineseNineBallRules::countFoul(RulesState& rules, const std::string& reason) const {
    const int offender = rules.activePlayer, opponent = 1 - offender;
    rules.lastFoul = FoulRecord{};
    rules.lastFoul.occurred = true;
    rules.lastFoul.offender = offender;
    rules.lastFoul.reason = reason;
    rules.goldRun = rules.fullTableVisit = false;
    if (rules.practice) return false; // One player and no opponent: nothing to lose
    const int fouls = ++rules.rackFouls[static_cast<std::size_t>(offender)];
    const bool last = fouls >= kFoulsPerRack;
    rules.lastFoul.penaltyPoints = last ? kLastFoul : kFoul;
    rules.rackPoints[static_cast<std::size_t>(opponent)] += rules.lastFoul.penaltyPoints;
    if (last) {
        winRack(rules, opponent, RackResult::ThreeFouls);
        rules.resultPoints = kLastFoul;
    }
    return last;
}

void ChineseNineBallRules::foulBallInHand(RulesState& rules, TableState& table, const std::string& reason) const {
    if (countFoul(rules, reason)) return;
    const FoulRecord foul = rules.lastFoul;
    pool::awardBallInHand(geom_, rules, table, reason, false);
    rules.lastFoul = foul;
    rules.isBreakShot = false;
    beginVisit(rules, table, rules.activePlayer);
}

void ChineseNineBallRules::offerBreakChoices(RulesState& rules, uint32_t choices) const {
    rules.breakChoices = choices;
    rules.activePlayer = 1 - rules.breaker;
    rules.phase = TurnPhase::BreakDecision;
}

void ChineseNineBallRules::evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& tel) const {
    // Balls that left the table stay off, except the 9 (and the cue ball, which comes back in hand)
    bool offTable = tel.ballOffTable;
    for (auto& b : table.balls) {
        if ((tel.offTableMask & (uint32_t{1} << b.id)) == 0) continue;
        offTable = true;
        if (b.id == kCueBallId || b.id == kNineId || !b.inTable) continue;
        b.pocketed = true;
        b.inTable = false;
    }
    const bool nineOff = (tel.offTableMask & (uint32_t{1} << kNineId)) != 0;

    int pots = 0;
    bool ninePotted = false;
    for (int id : tel.pocketedBallIds) {
        if (id == kCueBallId) continue;
        ++pots;
        if (id == kNineId) ninePotted = true;
    }
    if (nineOff) pool::spotBall(geom_, table, kNineId);

    std::string foul;
    if (tel.cueBallPocketed) foul = "Scratch - cue ball potted";
    else if (offTable) foul = "Ball jumped off the table";
    else if (tel.firstHitBallId < 0) foul = "No ball contacted";
    else if (tel.firstHitBallId != rules.ballOnId)
        foul = "Wrong ball first - the " + std::to_string(rules.ballOnId) + " was on";

    const bool missedAll = tel.firstHitBallId < 0;
    if (rules.isBreakShot && !(foul.empty() || missedAll)) {
        if (ninePotted) pool::spotBall(geom_, table, kNineId);
        foulBallInHand(rules, table, foul);
        return;
    }
    if (rules.isBreakShot) {
        judgeBreak(rules, table, tel, pots, ninePotted);
        return;
    }

    if (foul.empty() && pots == 0 && !tel.cushionHitAfterFirstContact) foul = "No rail after contact";
    if (!foul.empty()) {
        if (ninePotted) pool::spotBall(geom_, table, kNineId);
        foulBallInHand(rules, table, foul);
        return;
    }
    if (ninePotted) {
        const bool cleared = rules.ballOnId == kNineId;
        const RackResult result = cleared ? (rules.goldRun          ? RackResult::BigGold
                                             : rules.fullTableVisit ? RackResult::SmallGold
                                                                    : RackResult::Win)
                                          : (rules.goldRun ? RackResult::SmallGold : RackResult::Win);
        winRack(rules, rules.activePlayer, result);
        return;
    }
    rules.phase = TurnPhase::Aiming;
    if (pots == 0) beginVisit(rules, table, 1 - rules.activePlayer);
    rules.statusBanner = player(rules.activePlayer) + (pots > 0 ? " continues - " : " to shoot - ") + ballOnLabel(rules, table);
}

void ChineseNineBallRules::judgeBreak(RulesState& rules, TableState& table, const ShotTelemetry& tel, int pots,
                                      bool ninePotted) const {
    const auto bit = [](BreakChoice c) { return uint32_t{1} << static_cast<int>(c); };
    const uint32_t again = bit(BreakChoice::Rebreak) | bit(BreakChoice::MakeBreakerRebreak);
    const int striker = rules.activePlayer;

    if (tel.firstHitBallId < 0) { // The rack was missed, so there is nothing to play on with
        if (countFoul(rules, "The break missed the rack")) return;
        pool::returnCueBallForPlacement(geom_, table, true);
        offerBreakChoices(rules, again);
        rules.statusBanner = "The break missed the rack - " + player(1 - striker) + " to choose";
        return;
    }
    uint32_t atRail = tel.objectBallsHitRailMask;
    for (int id : tel.pocketedBallIds)
        if (id != kCueBallId) atRail |= uint32_t{1} << id;
    const int rails = pool::countBits(atRail);
    if (rails < kBreakRails) {
        if (ninePotted) pool::spotBall(geom_, table, kNineId);
        if (countFoul(rules, "Only " + std::to_string(rails) + " of 4 balls reached a cushion")) return;
        offerBreakChoices(rules, bit(BreakChoice::Play) | again);
        rules.statusBanner = rules.lastFoul.reason + " - " + player(1 - striker) + " to choose";
        return;
    }
    rules.breakCrossings = pool::countBits(tel.pastHeadStringMask) + pots;
    if (rules.breakCrossings < kBreakCrossings) {
        ++rules.weakBreaks;
        if (ninePotted) pool::spotBall(geom_, table, kNineId);
        offerBreakChoices(rules, bit(BreakChoice::Play) | bit(BreakChoice::MakeBreakerPlay) | again);
        rules.statusBanner = "Weak break: " + std::to_string(rules.breakCrossings) + " of 3 - " + player(1 - striker) + " to choose";
        return;
    }
    rules.isBreakShot = false;
    if (ninePotted) {
        winRack(rules, striker, RackResult::SmallGold);
        return;
    }
    rules.phase = TurnPhase::Aiming;
    if (pots > 0) rules.goldRun = true;
    else beginVisit(rules, table, 1 - striker);
    rules.statusBanner = player(rules.activePlayer) + (pots > 0 ? " continues - " : " to shoot - ") + ballOnLabel(rules, table);
}

void ChineseNineBallRules::applyBreakChoice(RulesState& rules, TableState& table, BreakChoice choice) const {
    if (rules.phase != TurnPhase::BreakDecision) return;
    if ((rules.breakChoices & (uint32_t{1} << static_cast<int>(choice))) == 0) return;
    const int breaker = rules.breaker, chooser = 1 - breaker;
    if (choice == BreakChoice::Rebreak || choice == BreakChoice::MakeBreakerRebreak) {
        ++rules.reracks;
        rack(rules, table, choice == BreakChoice::Rebreak ? chooser : breaker);
        return;
    }
    const bool inHand = rules.lastFoul.occurred;
    rules.breakChoices = 0;
    rules.isBreakShot = false;
    beginVisit(rules, table, choice == BreakChoice::Play ? chooser : breaker);
    rules.phase = inHand ? TurnPhase::BallInHandAnywhere : TurnPhase::Aiming;
    rules.statusBanner = player(rules.activePlayer) + (inHand ? " has ball in hand" : " to shoot - " + ballOnLabel(rules, table));
}

void ChineseNineBallRules::applyTimeFoul(RulesState& rules, TableState& table) const {
    const std::string reason = "Shot clock expired";
    if (!rules.isBreakShot) {
        foulBallInHand(rules, table, reason);
        return;
    }
    // Nothing was struck: the rack stands and the other player breaks it
    if (countFoul(rules, reason)) return;
    rules.breaker = rules.activePlayer = 1 - rules.activePlayer;
    rules.phase = TurnPhase::BallInHandBehindHeadString;
    pool::returnCueBallForPlacement(geom_, table, true);
    rules.statusBanner = reason + " - " + player(rules.activePlayer) + " has ball in hand behind the head string";
}

void ChineseNineBallRules::applyConcede(RulesState& rules, const TableState& table, int loser) const {
    winRack(rules, 1 - loser, RackResult::Conceded);
    rules.resultPoints = isUp(table, kOneId) ? kSmallGold : kWin;
    if (!rules.practice) rules.rackPoints[static_cast<std::size_t>(1 - loser)] += rules.resultPoints;
}

int ChineseNineBallRules::clearancePoints(const RulesState& rules) const {
    return rules.goldRun ? kBigGold : rules.fullTableVisit ? kSmallGold : kWin;
}

int ChineseNineBallRules::combinationBall(const RulesState&, const TableState& table) const {
    return isUp(table, kNineId) && NineBallRules::lowestBallId(table) != kNineId ? kNineId : -1;
}

std::vector<int> ChineseNineBallRules::legalTargets(const RulesState&, const TableState& table) const {
    const int id = NineBallRules::lowestBallId(table);
    if (id < 0) return {};
    return {id};
}

std::string ChineseNineBallRules::ballOnLabel(const RulesState& rules, const TableState& table) const {
    if (rules.isBreakShot) return "Break";
    const int id = NineBallRules::lowestBallId(table);
    return id < 0 ? "-" : "Lowest: " + std::to_string(id);
}

} // namespace snooker
