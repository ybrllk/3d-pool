#include "core/american_eightball_rules.hpp"

namespace snooker {

namespace {

constexpr uint32_t bit(BreakChoice c) { return uint32_t{1} << static_cast<int>(c); }

} // namespace

void AmericanEightBallRules::startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed, bool practice) const {
    HeyballRules::startFrame(rules, table, breaker, seed, practice);
    rules.rackSeed = seed;
}

void AmericanEightBallRules::evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& tel) const {
    if (!rules.isBreakShot) {
        HeyballRules::evaluateShot(rules, table, tel);
        return;
    }
    int eight = -1, others = 0;
    for (const int id : tel.pocketedBallIds) {
        if (id == kCueBallId) continue;
        if (table.balls[static_cast<std::size_t>(id)].group == BallGroup::Eight) eight = id;
        else ++others;
    }
    const bool missed = tel.firstHitBallId < 0;
    const int rails = pool::countBits(tel.objectBallsHitRailMask);
    const bool weak = eight < 0 && others == 0 && rails < kBreakRails;
    if (eight < 0 && !weak) { // The break stands: a pot, a dry break or a plain foul
        HeyballRules::evaluateShot(rules, table, tel);
        return;
    }

    const int striker = rules.activePlayer, opponent = 1 - striker;
    FoulCause cause;
    if (missed) cause = {FoulCode::BreakMissedRack};
    else if (tel.cueBallPocketed) cause = {FoulCode::CueBallPotted};
    else if (tel.ballOffTable) cause = {FoulCode::BallOffTable};
    const bool foul = cause.any();

    rules.calledPocket = -1;
    rules.isBreakShot = false;
    rules.lastFoul = FoulRecord{};
    if (foul) rules.lastFoul = {.occurred = true, .offender = striker, .cause = cause};
    ++rules.weakBreaks;
    if (eight >= 0) pool::spotBall(geometry(), table, eight);
    pool::returnCueBallForPlacement(geometry(), table, true);
    rules.phase = TurnPhase::BreakDecision;

    if (eight >= 0) {
        if (!foul) rules.scores[static_cast<std::size_t>(striker)] += others;
        rules.activePlayer = foul ? opponent : striker;
        rules.breakChoices = bit(BreakChoice::Play) | bit(BreakChoice::Rebreak);
        rules.notice = {.id = NoticeId::EightOnBreak, .player = rules.activePlayer, .foul = cause};
        return;
    }
    rules.activePlayer = opponent;
    rules.breakChoices = bit(BreakChoice::Rebreak) | bit(BreakChoice::MakeBreakerRebreak);
    if (!missed) rules.breakChoices |= bit(BreakChoice::Play); // Else there is nothing to play on with
    if (foul) rules.notice = {.id = NoticeId::BreakFoulChoice, .player = opponent, .foul = cause};
    else rules.notice = {.id = NoticeId::ShortBreak, .player = opponent, .a = rails};
}

void AmericanEightBallRules::applyBreakChoice(RulesState& rules, TableState& table, BreakChoice choice) const {
    if (rules.phase != TurnPhase::BreakDecision || (rules.breakChoices & bit(choice)) == 0) return;
    const int chooser = rules.activePlayer; // The breaker, when only the 8 went wrong
    rules.breakChoices = 0;
    if (choice == BreakChoice::Rebreak || choice == BreakChoice::MakeBreakerRebreak) {
        ++rules.reracks; // Every rack of a frame is a new, repeatable shuffle
        table = geometry().createHeyballRack(rules.rackSeed + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(rules.reracks));
        rules.activePlayer = choice == BreakChoice::Rebreak ? chooser : rules.breaker;
        rules.breaker = rules.activePlayer;
        rules.scores = {0, 0};
        rules.shotClock.extensionUsed = {false, false}; // A new rack
        rules.isBreakShot = true;
        rules.phase = TurnPhase::BallInHandBehindHeadString;
        rules.notice = {.id = NoticeId::ToBreak, .player = rules.breaker};
        return;
    }
    if (rules.lastFoul.occurred) {
        rules.phase = TurnPhase::BallInHandBehindHeadString;
        rules.notice = {.id = NoticeId::BallInHand, .player = chooser, .kitchen = true};
        return;
    }
    rules.phase = TurnPhase::Aiming;
    rules.notice = {.id = chooser == rules.breaker ? NoticeId::Continues : NoticeId::ToShoot, .player = chooser, .on = {BallOnKind::OpenTable}};
}

void AmericanEightBallRules::applyTimeFoul(RulesState& rules, TableState& table) const {
    HeyballRules::applyTimeFoul(rules, table);
    if (rules.isBreakShot) rules.breaker = rules.activePlayer; // The rack stands, and the other player breaks it
}

} // namespace snooker
