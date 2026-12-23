#pragma once

#include "core/ruleset.hpp"
#include "core/snooker_rules.hpp"

namespace snooker {

// IRuleset adapter over the full WPBSA SnookerRules engine (touching ball, free ball, foul and a
// miss, re-spotted black). Works on the JOY Q8 9-ft table (default) and the 12-ft WPBSA table.
class SnookerRuleset final : public IRuleset {
public:
    explicit SnookerRuleset(const TableGeometry& geometry) : geom_(geometry), engine_(geometry) {}

    GameRulesetType type() const override { return GameRulesetType::Snooker; }
    const TableGeometry& geometry() const override { return geom_; }
    const SnookerRules& engine() const { return engine_; }

    void startDrill(RulesState& rules, const TableState& table) const override;
    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                    bool practice) const override;
    void prepareShot(RulesState& rules, const TableState& table) const override;
    void evaluateShot(RulesState& rules, TableState& table,
                      const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState& rules, TableState& table) const override;
    void applyFoulChoice(RulesState& rules, TableState& table, FoulChoice choice) const override;
    std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const override;
    int touchingBallId(const RulesState& rules) const override;
    BallOn ballOn(const RulesState& rules, const TableState& table) const override;
    bool usesPowerBreak() const override { return false; }
    bool allowsJumpShots() const override { return false; }
    void onControllerEdit(RulesState& rules, const TableState& table) const override;

    // Mirrors the engine's FrameState into the shared RulesState fields.
    static void sync(RulesState& rules);

private:
    const TableGeometry& geom_;
    SnookerRules engine_;
};

} // namespace snooker
