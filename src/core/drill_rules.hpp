#pragma once

#include "core/ruleset.hpp"

namespace snooker {

// The rules of a training exercise in pool: any ball may be hit, nobody's turn ends and nothing is
// won. What a shot was worth is for core/training.hpp to say.
class DrillRules final : public IRuleset {
public:
    DrillRules(GameRulesetType type, const TableGeometry& geometry) : type_(type), geom_(geometry) {}

    GameRulesetType type() const override { return type_; } // Which balls are on the table
    const TableGeometry& geometry() const override { return geom_; }
    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed, bool practice) const override;
    void prepareShot(RulesState& rules, const TableState& table) const override;
    void evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState&, TableState&) const override {}
    std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const override;
    BallOn ballOn(const RulesState&, const TableState&) const override { return {}; }

private:
    GameRulesetType type_;
    const TableGeometry& geom_;
};

} // namespace snooker
