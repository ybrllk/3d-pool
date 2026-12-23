#pragma once

#include "core/ai_stroke.hpp"
#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"
#include "core/types.hpp"

#include <cstdint>
#include <vector>

namespace snooker {

// Seeded, deterministic AI opponent shared by all modes.
//
// Planning: build candidate shots (ghost-ball pots into every pocket with clear lines, plus
// safeties at the legal balls, plus jumps and kicks off the cushions when snookered), simulate each one headlessly with the real PhysicsSolver, judge the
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
        double thinkSeconds;    // Pause before placing the cue ball or making a choice

        double breakPace;       // Power break, as a fraction of the table's top cue speed
        int tactics;            // 0 none, 1 asks for replays after a foul & a miss, 2 also passes shots back
        // Style (see AIStyle); the defaults are a balanced player
        double safetyWeight = 0.0;  // How much a safety's leave matters
        double paceScale = 1.0;     // Harder or softer pots
        double minPotChance = 0.0;  // Below this chance of making it, a good safety is preferred
        bool plansForError = false; // Judges a pot by how it leaves the table when hit slightly off, too
        double breakAimScale = 1.0; // Break accuracy relative to other shots
        double wildChance = 0.0;    // Share of shots played with wildScale times the error;
        double wildScale = 1.0;     // the rest use steadyScale
        double steadyScale = 1.0;
        bool tricks = false;        // Side spin, jump shots and push-outs: Medium and up, and rivals near it
        StrokeManner manner{};      // How it looks at the table; no effect on the shot
    };

    AIPlayer() { configure(AIDifficulty::Medium, 1); }

    void configure(AIDifficulty difficulty, uint64_t seed);
    // Career rivals. Skill is playing strength: 0 is about Easy, 0.5 Medium, 1 Pro, whatever the
    // style. A style that wins more than its aim deserves gets a shakier aim to make up for it,
    // so only such styles reach beyond 1 (to about 1.2).
    void configure(double skill, AIStyle style, uint64_t seed);
    const Profile& profile() const { return profile_; }
    double thinkSeconds() const { return profile_.thinkSeconds; }

    struct ShotPlan {
        ShotInput shot{};
        int calledPocket = -1; // Where the ruleset needs one: the pocket the object ball is played into
        bool pushOut = false;  // To be declared before the shot
        double ease = 0.5;     // 1 a shot nobody misses, 0 the hardest, whoever plays it
    };
    ShotPlan plan(const IRuleset& ruleset, const PhysicsSolver& physics, const RulesState& rules,
                  const TableState& table) {
        return search(ruleset, physics, rules, table, true);
    }
    // plan() without push-outs, for callers that only want a shot. calledPocketOut (optional) receives the pocket the chosen shot plays the object ball into
    // when the ruleset needs a called pocket, else -1.
    ShotInput planShot(const IRuleset& ruleset, const PhysicsSolver& physics, const RulesState& rules,
                       const TableState& table, int* calledPocketOut = nullptr);
    Vec2 planCuePlacement(const IRuleset& ruleset, const RulesState& rules, const TableState& table);
    FoulChoice chooseFoulChoice(const IRuleset& ruleset, const RulesState& rules,
                                const TableState& table) const;
    bool choosePlayAfterPushOut(const IRuleset& ruleset, const RulesState& rules,
                                const TableState& table) const;
    // After a break that does not stand; always one of RulesState::breakChoices.
    BreakChoice chooseBreakChoice(const IRuleset& ruleset, const RulesState& rules,
                                  const TableState& table) const;
    // Chance that this player pots `balls` balls in a row, as a rough average over positions.
    double clearChance(const TableSpec& spec, int balls) const;

    // Chance (0..1) that a pot drops when it is aimed with this error: how far the object ball may
    // stray and still fit the pocket, against how far the error sends it.
    static double potChance(double aimSigmaRad, double cueDist, double objDist, double cutCos,
                            double mouthWidth, double ballRadius);

    // What to do about the pots found: play the best one, a less promising but surer one, or look
    // for a safety first. Scores are scoreOutcome()'s; sureScore belongs to the best pot whose
    // chance reaches minChance.
    enum class PotPlan { PlayBest, PlaySure, TrySafety };
    static PotPlan weighPots(double bestScore, double bestChance, double sureScore, double minChance);
    // After TrySafety: a risky pot beats a safety that fouls or leaves the opponent a good chance.
    static bool potBeatsSafety(double safetyScore) { return safetyScore < 0.0; }

    // Heuristic 0..~2: how good the best pot is for the active player from the cue ball position.
    static double bestPotOpportunity(const IRuleset& ruleset, const RulesState& rules,
                                     const TableState& table);

private:
    ShotPlan search(const IRuleset& ruleset, const PhysicsSolver& physics, const RulesState& rules,
                    const TableState& table, bool mayPushOut);

    Profile profile_{};
    uint64_t rng_ = 1;

    double uniform01();
    double gaussian();

    double scoreOutcome(const IRuleset& ruleset, const RulesState& before, const RulesState& after,
                        const TableState& tableAfter, int me, double playOn) const; // playOn: chance of clearing the table
};

} // namespace snooker
