#include "core/drill_rules.hpp"

namespace snooker {

void DrillRules::startFrame(RulesState& rules, TableState& table, int, uint64_t, bool) const { startDrill(rules, table); }

void DrillRules::prepareShot(RulesState& rules, const TableState&) const { rules.lastFoul = {}; }

void DrillRules::evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& t) const {
    if (t.cueBallPocketed || t.ballOffTable) {
        rules.lastFoul.occurred = true;
        rules.lastFoul.offender = 0;
        rules.lastFoul.cause.code = t.cueBallPocketed ? FoulCode::CueBallPotted : FoulCode::BallOffTable;
    }
    for (const int id : t.pocketedBallIds)
        if (id != kCueBallId) ++rules.scores[0];
    if (!pool::isOnTable(table.cueBall())) pool::returnCueBallForPlacement(geom_, table, false);
    rules.phase = TurnPhase::Aiming;
}

std::vector<int> DrillRules::legalTargets(const RulesState&, const TableState& table) const {
    std::vector<int> out;
    for (const auto& b : table.balls)
        if (b.id != kCueBallId && pool::isOnTable(b)) out.push_back(b.id);
    return out;
}

} // namespace snooker
