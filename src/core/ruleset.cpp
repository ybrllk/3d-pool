#include "core/ruleset.hpp"

#include "core/heyball_rules.hpp"
#include "core/nineball_rules.hpp"
#include "core/snooker_ruleset.hpp"

namespace snooker {

std::unique_ptr<IRuleset> makeRuleset(GameRulesetType type, const TableGeometry& geometry) {
    switch (type) {
        case GameRulesetType::Heyball:  return std::make_unique<HeyballRules>(geometry);
        case GameRulesetType::NineBall: return std::make_unique<NineBallRules>(geometry);
        case GameRulesetType::Snooker:  return std::make_unique<SnookerRuleset>(geometry);
    }
    return std::make_unique<HeyballRules>(geometry);
}

TableSpec tableSpecFor(GameRulesetType type, TableSizeOption size) {
    switch (type) {
        case GameRulesetType::Heyball:  return TableSpec::joyQ8Heyball();
        case GameRulesetType::NineBall: return TableSpec::joyQ8NineBall();
        case GameRulesetType::Snooker:
            return size == TableSizeOption::WPBSA_12ft ? TableSpec::wpbsa12ftSnooker()
                                                      : TableSpec::joyQ8Snooker();
    }
    return TableSpec::joyQ8Heyball();
}

namespace pool {

int countBits(uint32_t mask) {
    int n = 0;
    while (mask) {
        mask &= mask - 1;
        ++n;
    }
    return n;
}

bool isOnTable(const BallState& b) { return b.inTable && !b.pocketed; }

int countOnTable(const TableState& table, BallGroup group) {
    int n = 0;
    for (const auto& b : table.balls) {
        if (b.id != kCueBallId && isOnTable(b) && b.group == group) ++n;
    }
    return n;
}

void restoreToSlate(BallState& b, const Vec2& pos, double radius) {
    b.pos = {pos.x, radius, pos.z};
    b.vel = {0.0, 0.0, 0.0};
    b.angVel = {0.0, 0.0, 0.0};
    b.pocketed = false;
    b.inTable = true;
    b.pocketIndex = -1;
    b.dropAnim = 0.0;
    b.pocketEntryVel = {0.0, 0.0, 0.0};
}

void spotBall(const TableGeometry& geom, TableState& table, int ballId) {
    const TableSpec& s = geom.spec();
    const double R = s.ballRadius;
    const double step = 0.25 * R;
    // Behind the foot spot toward the foot cushion first, then in front of it.
    for (int dir : {-1, +1}) {
        for (double d = 0.0; d < s.playLength; d += step) {
            const Vec2 p{0.0, s.footSpotZ + dir * d};
            if (std::abs(p.z) > s.halfLength() - R - 0.002) break;
            if (geom.isValidTablePosition(p) && geom.isPositionFree(table, p, ballId)) {
                restoreToSlate(table.balls[ballId], p, R);
                return;
            }
        }
    }
    restoreToSlate(table.balls[ballId], {0.0, s.footSpotZ}, R); // Unreachable on a sane table
}

void returnCueBallForPlacement(const TableGeometry& geom, TableState& table, bool kitchenOnly) {
    BallState& cue = table.cueBall();
    if (isOnTable(cue)) return;
    const Vec2 spot = geom.findValidCueBallSpot(kitchenOnly, false, table);
    restoreToSlate(cue, spot, geom.spec().ballRadius);
}

void awardBallInHand(const TableGeometry& geom, RulesState& rules, TableState& table,
                     const std::string& reason, bool kitchenOnly) {
    const int offender = rules.activePlayer;
    rules.calledPocket = -1; // The turn changes hands: no call carries over
    rules.lastFoul.occurred = true;
    rules.lastFoul.offender = offender;
    rules.lastFoul.penaltyPoints = 0;
    rules.lastFoul.reason = reason;
    rules.activePlayer = 1 - offender;
    returnCueBallForPlacement(geom, table, kitchenOnly);
    rules.phase = kitchenOnly ? TurnPhase::BallInHandBehindHeadString : TurnPhase::BallInHandAnywhere;
    rules.statusBanner = reason + " - Player " + std::to_string(rules.activePlayer + 1) +
                         (kitchenOnly ? " has ball in hand behind the head string"
                                      : " has ball in hand");
}

} // namespace pool

} // namespace snooker
