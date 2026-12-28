#pragma once

#include "core/heyball_rules.hpp"

namespace snooker {

// American 8-ball. Everything after the break is judged as in the Chinese game: only the 8 is called.
// - A break with no pot and fewer than 4 balls to a cushion is weak. No foul, but the opponent plays on
//   from there, or has the balls racked again and says who breaks.
// - The 8 on the break is spotted: the breaker plays on or breaks again. With a foul the choice is the
//   opponent's, who plays on with the cue ball in hand behind the head string or breaks.
class AmericanEightBallRules final : public HeyballRules {
public:
    static constexpr int kBreakRails = 4;

    using HeyballRules::HeyballRules;

    GameRulesetType type() const override { return GameRulesetType::AmericanEightBall; }

    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed, bool practice) const override;
    void evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState& rules, TableState& table) const override;
    void applyBreakChoice(RulesState& rules, TableState& table, BreakChoice choice) const override;
};

} // namespace snooker
