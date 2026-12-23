#pragma once

#include "core/match_controller.hpp"

namespace snooker {

// The lag: before the match each player rolls a ball from the head string up to the foot cushion and
// back, and whose stops nearer the head cushion breaks. Played as a match of its own, one player after
// the other, whose winner is the match's first breaker.
class LagRules final : public IRuleset {
public:
    // RulesState::lagGap: how far from the head cushion a ball stopped (m), or one of these
    static constexpr double kNotPlayed = -1.0, kNoGood = -2.0;
    static constexpr double kEven = 0.002; // Closer than this to each other: again

    LagRules(GameRulesetType type, const TableGeometry& geometry) : type_(type), geom_(geometry) {}

    GameRulesetType type() const override { return type_; }
    const TableGeometry& geometry() const override { return geom_; }
    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed, bool practice) const override;
    void prepareShot(RulesState&, const TableState&) const override {}
    void evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState&, TableState&) const override {}
    std::vector<int> legalTargets(const RulesState&, const TableState&) const override { return {}; }
    BallOn ballOn(const RulesState&, const TableState&) const override { return {}; }
    bool usesPowerBreak() const override { return false; }
    std::optional<ShotInput> onlyShot(const PhysicsSolver& physics, const TableState& table) const override;

private:
    GameRulesetType type_;
    const TableGeometry& geom_;
};

// The two balls on the head string, each in its own half.
TableState lagTable(const TableGeometry& geometry);
// How well a shot from there did: the gap, or LagRules::kNoGood. No good is a ball that did not touch the
// foot cushion exactly once, touched another cushion before it, a side cushion or a pocket's jaws, left its
// half or the table, stopped in the mouth of a pocket, or went down.
double lagGap(const TableGeometry& geometry, const BallState& ball, const ShotTelemetry& telemetry, double startX);
// The lag for a match with these settings.
MatchConfig lagFor(const MatchConfig& match);
// Whether a computer that has won the choice breaks itself. It leaves the soft break-off of snooker, which
// wins nothing and may open the reds, to the other player.
bool computerBreaks(const MatchConfig& match);

} // namespace snooker
