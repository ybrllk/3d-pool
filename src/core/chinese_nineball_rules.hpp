#pragma once

#include "core/ruleset.hpp"

namespace snooker {

// Chinese tournament 9-ball, scored in points towards a target.
// - Rack: 9 on the foot spot, 2 at the back. The breaker plays from a box behind the head string.
// - Legal break: the 1 is hit first, 4 balls reach a cushion and there are 3 "crossings" of the head
//   string (a ball that gets past it counts one, a potted ball one more). Too few crossings is a
//   weak break: no foul, but the opponent decides who carries on, or who breaks again.
// - Lowest ball first, no calling, no push-out; any foul gives ball in hand anywhere.
// - Big Gold 10: the breaker clears the table straight from the break. Small Gold 7: the 9 on the
//   break, the 9 early in that same visit, or a later visit that starts with the 1 and the 9 up and
//   clears the table. Any other win 4.
// - A foul gives the opponent 1 point; a player's third in the rack gives 2 and loses the rack.
class ChineseNineBallRules final : public IRuleset {
public:
    static constexpr int kBigGold = 10, kSmallGold = 7, kWin = 4;
    static constexpr int kFoul = 1, kLastFoul = 2, kFoulsPerRack = 3;
    static constexpr int kBreakRails = 4, kBreakCrossings = 3;
    static constexpr double kBreakBoxSideGap = 0.42; // m from both side cushions

    explicit ChineseNineBallRules(const TableGeometry& geometry) : geom_(geometry) {}

    GameRulesetType type() const override { return GameRulesetType::ChineseNineBall; }
    const TableGeometry& geometry() const override { return geom_; }

    void startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed, bool practice) const override;
    void prepareShot(RulesState& rules, const TableState& table) const override;
    void evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& telemetry) const override;
    void applyTimeFoul(RulesState& rules, TableState& table) const override;
    void applyBreakChoice(RulesState& rules, TableState& table, BreakChoice choice) const override;
    std::vector<int> legalTargets(const RulesState& rules, const TableState& table) const override;
    BallOn ballOn(const RulesState& rules, const TableState& table) const override;

    bool scoresPoints() const override { return true; }
    int nextBreaker(int, int rackWinner) const override { return rackWinner; }
    void applyConcede(RulesState& rules, const TableState& table, int loser) const override;
    int clearancePoints(const RulesState& rules) const override;
    int plainWinPoints() const override { return kWin; }
    int combinationBall(const RulesState& rules, const TableState& table) const override;

private:
    const TableGeometry& geom_;

    void rack(RulesState& rules, TableState& table, int breaker) const;
    void judgeBreak(RulesState& rules, TableState& table, const ShotTelemetry& tel, int pots, bool ninePotted) const;
    void beginVisit(RulesState& rules, const TableState& table, int player) const;
    void winRack(RulesState& rules, int winner, RackResult result) const;
    // Records a foul by the active player and its points. True when it was the one that ends the rack.
    bool countFoul(RulesState& rules, FoulCause cause) const;
    void foulBallInHand(RulesState& rules, TableState& table, FoulCause cause) const;
    void offerBreakChoices(RulesState& rules, uint32_t choices) const;
};

} // namespace snooker
