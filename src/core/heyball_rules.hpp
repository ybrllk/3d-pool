#pragma once

#include "core/ruleset.hpp"

namespace snooker {

// WPA Heyball (Chinese 8-ball) on the JOY Q8 9-ft table.
// - Break from behind the head string. Legal break: a ball is potted or 4+ object balls reach a
//   rail. Illegal break or break scratch: opponent gets ball in hand behind the head string.
// - The table stays open after the break; the first legal pot afterwards decides the groups.
// - Flukes count for group balls (no called shots). Fouls give the opponent ball in hand anywhere.
// - The 8 is a called-pocket shot: once your group is cleared you name a pocket for the 8.
//   Potting it there on a legal shot wins; potting it early, with a foul, or in any other pocket
//   loses. An 8 potted on the break is spotted and play continues.
class HeyballRules final : public IRuleset {
public:
    explicit HeyballRules(const TableGeometry& geometry) : geom_(geometry) {}

    GameRulesetType type() const override { return GameRulesetType::Heyball; }
    const TableGeometry& geometry() const override { return geom_; }

    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                    bool practice) const override;
    void prepareShot(RulesState& rules, const TableState& table) const override;
    void evaluateShot(RulesState& rules, TableState& table,
                      const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState& rules, TableState& table) const override;
    std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const override;
    std::string ballOnLabel(const RulesState& rules, const TableState& table) const override;
    bool needsCalledPocket(const RulesState& rules, const TableState& table) const override;

    static const char* groupName(BallGroup g);

private:
    const TableGeometry& geom_;
};

} // namespace snooker
