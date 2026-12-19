#pragma once

#include "core/ruleset.hpp"

namespace snooker {

// WPA 9-Ball.
// - The lowest numbered ball must be contacted first. Any legally potted ball continues the turn.
// - Legal break: the 1 is hit first and a ball is potted or 4+ object balls reach a rail.
// - Any foul (break included) gives the opponent ball in hand anywhere.
// - Potting the 9 on a legal shot (break and combinations included) wins; on a foul it is spotted.
// - Right after a legal break the shooter may declare a push-out; the opponent then chooses to
//   play from there or hand the shot back.
// - Three consecutive fouls by the same player lose the rack.
class NineBallRules final : public IRuleset {
public:
    explicit NineBallRules(const TableGeometry& geometry) : geom_(geometry) {}

    GameRulesetType type() const override { return GameRulesetType::NineBall; }
    const TableGeometry& geometry() const override { return geom_; }

    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                    bool practice) const override;
    void prepareShot(RulesState& rules, const TableState& table) const override;
    void evaluateShot(RulesState& rules, TableState& table,
                      const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState& rules, TableState& table) const override;
    void applyPushOutChoice(RulesState& rules, TableState& table, bool playFromHere) const override;
    bool canDeclarePushOut(const RulesState& rules) const override;
    std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const override;
    std::string ballOnLabel(const RulesState& rules, const TableState& table) const override;

    static int lowestBallId(const TableState& table);

private:
    const TableGeometry& geom_;

    int nineBallId(const TableState& table) const;
    void registerFoul(RulesState& rules, TableState& table, const std::string& reason,
                      bool kitchenOnly = false) const;
};

} // namespace snooker
