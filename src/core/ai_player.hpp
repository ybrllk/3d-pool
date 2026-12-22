#pragma once

#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"
#include "core/types.hpp"

#include <cstdint>
#include <vector>

namespace snooker {

// Seeded, deterministic AI opponent shared by all modes.
//
// Planning: build candidate shots (ghost-ball pots into every pocket with clear lines, plus
// safeties at the legal balls, plus kicks off the cushions when snookered), simulate each one headlessly with the real PhysicsSolver, judge the
// result with the real IRuleset on copies of the state, and keep the best. Difficulty sets how many
// candidates are simulated, how much the AI cares about position and safety, and how much aim and
// pace error is added when the chosen shot is played.
class AIPlayer {
public:
    // Lookahead simulations use the same cap as the live 35 s shot safety timeout.
    static constexpr double kMaxSimSeconds = 35.0;

    struct Profile {
        int potCandidates;      // Ghost-ball pots simulated
        int potVariants;        // Pace/spin variants per pot
        int safetyTargets;      // Legal balls tried for safeties
        int safetyOffsets;      // Thin/full contact variants per safety target
        int kickProbes;         // Directions searched off the cushions when every direct shot fouls
        int kickCandidates;     // Kick shots simulated in full
        int placementSamples;   // Ball-in-hand spots scored
        double aimSigmaRad;     // Execution error (1 sigma)
        double speedSigmaFrac;
        double positionWeight;  // How much the next shot matters
        double thinkSeconds;    // Visible "thinking" pause before acting
    };

    AIPlayer() { configure(AIDifficulty::Medium, 1); }

    void configure(AIDifficulty difficulty, uint64_t seed);
    AIDifficulty difficulty() const { return difficulty_; }
    const Profile& profile() const { return profile_; }
    double thinkSeconds() const { return profile_.thinkSeconds; }

    // calledPocketOut (optional) receives the pocket the chosen shot plays the object ball into
    // when the ruleset needs a called pocket, else -1.
    ShotInput planShot(const IRuleset& ruleset, const PhysicsSolver& physics, const RulesState& rules,
                       const TableState& table, int* calledPocketOut = nullptr);
    Vec2 planCuePlacement(const IRuleset& ruleset, const RulesState& rules, const TableState& table);
    FoulChoice chooseFoulChoice(const IRuleset& ruleset, const RulesState& rules,
                                const TableState& table) const;
    bool choosePlayAfterPushOut(const IRuleset& ruleset, const RulesState& rules,
                                const TableState& table) const;

    // Heuristic 0..~2: how good the best pot is for the active player from the cue ball position.
    static double bestPotOpportunity(const IRuleset& ruleset, const RulesState& rules,
                                     const TableState& table);

private:
    AIDifficulty difficulty_ = AIDifficulty::Medium;
    Profile profile_{};
    uint64_t rng_ = 1;

    double uniform01();
    double gaussian();

    double scoreOutcome(const IRuleset& ruleset, const RulesState& before, const RulesState& after,
                        const TableState& tableAfter, int me) const;
};

} // namespace snooker
