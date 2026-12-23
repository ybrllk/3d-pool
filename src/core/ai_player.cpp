#include "core/ai_player.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kFoulScore = -2000.0;            // Before the points a foul gives away
constexpr double kFouled = 0.5 * kFoulScore;      // Any outcome below this is a foul or a lost frame
constexpr double kKeepsTurn = 900.0;              // Above this the player shoots again...
constexpr double kWinsFrame = 5e4;                // ...or has won
constexpr double kDeclinedWin = 800.0;            // A win worth less than playing on: still better than any safety

constexpr double kEaseSigma = 0.0035;              // The aim by which any player's shot is called easy or hard
constexpr double kBreakEase = 0.6;
constexpr double kSafetyEase = 0.4;
constexpr double kTrickSkill = 0.4;                // From here on: side spin, jumps and push-outs
constexpr double kSideSpin = 0.32;                 // In ball radii
constexpr double kSideAimScale = 1.3;              // Side is harder to hit straight
constexpr double kSideWorth = 25.0;                // What it must gain over the plain stroke...
constexpr double kTurnWorth = 1000.0;              // ...besides paying for the pots it misses
constexpr double kJumpSigmaDeg = 1.0;
constexpr int kPushOutDirections = 16;
constexpr double kPushOutLeave = 0.40;             // On bestPotOpportunity()'s scale, where 0.5 is worth taking on
constexpr double kPushOutSpread = 0.25;
constexpr double kPoorPotChance = 0.35;
constexpr double kSafetyScore = 150.0;             // For one that leaves the opponent nothing
constexpr double kPoorSafety = 60.0;               // For one that leaves a middling chance, to a player who minds

double yawFromTo(const Vec2& from, const Vec2& to) {
    const Vec2 d = to - from;
    return dm::atan2(d.x, -d.z);
}

Vec2 xz(const Vec3& v) { return {v.x, v.z}; }

double pointSegmentDistSq(const Vec2& p, const Vec2& a, const Vec2& b) {
    const Vec2 ab = b - a;
    const double len2 = ab.lengthSq();
    double t = len2 > 1e-12 ? (p - a).dot(ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    const Vec2 c = a + ab * t;
    return (p - c).lengthSq();
}

// True if a ball of radius R can travel from a to b without touching any other active ball.
bool pathClear(const TableState& table, const Vec2& a, const Vec2& b, double R, int ignoreA,
               int ignoreB) {
    const double minSq = (2.0 * R - 1e-4) * (2.0 * R - 1e-4);
    for (const auto& ball : table.balls) {
        if (!ball.inTable || ball.pocketed || ball.id == ignoreA || ball.id == ignoreB) continue;
        if (pointSegmentDistSq(xz(ball.pos), a, b) < minSq) return false;
    }
    return true;
}

struct PotLine {
    int target = -1;
    int pocket = -1;
    double yaw = 0.0;
    Vec2 toPocket{}; // The object ball's way, unit
    double heuristic = -1e9;
    double cueDist = 0.0;
    double objDist = 0.0;
    double cutCos = 0.0;
};

// Every geometrically sensible pot for `targets` from the cue ball, best first.
std::vector<PotLine> enumeratePots(const TableGeometry& geom, const TableState& table,
                                   const std::vector<int>& targets) {
    std::vector<PotLine> out;
    const double R = geom.spec().ballRadius;
    const Vec2 cue = xz(table.cueBall().pos);
    for (int id : targets) {
        const Vec2 obj = xz(table.balls[id].pos);
        for (const auto& p : geom.pockets()) {
            // Aim the object ball slightly inside the mouth, along the pocket axis.
            // A ball already hanging there has no useful line to that point: play it at the hole.
            const Vec2 mouth = p.mouthCenter + p.outwardDir * (0.5 * R);
            const Vec2 aimPoint = (mouth - obj).length() < 1.5 * R ? p.dropCenter : mouth;
            const Vec2 toPocket = aimPoint - obj;
            const double objDist = toPocket.length();
            if (objDist < 1e-4) continue;
            const Vec2 dirPocket = toPocket / objDist;
            // Approach angle relative to the pocket axis (tight JOY Q8 pockets reject steep entries).
            const double axisCos = dirPocket.dot(p.outwardDir);
            if (axisCos < (p.isCorner ? 0.55 : 0.35)) continue;

            const Vec2 ghost = obj - dirPocket * (2.0 * R);
            const Vec2 toGhost = ghost - cue;
            const double cueDist = toGhost.length();
            if (cueDist < 1e-4) continue;
            const double cutCos = (toGhost / cueDist).dot(dirPocket);
            if (cutCos < 0.26) continue; // > ~75 degrees cut
            if (!geom.isValidTablePosition(ghost)) continue;
            if (!pathClear(table, cue, ghost, R, kCueBallId, id)) continue;
            if (!pathClear(table, obj, aimPoint, R, kCueBallId, id)) continue;

            PotLine line;
            line.target = id;
            line.pocket = p.index;
            line.toPocket = dirPocket;
            line.yaw = yawFromTo(cue, ghost);
            line.cueDist = cueDist;
            line.objDist = objDist;
            line.cutCos = cutCos;
            line.heuristic = 1.4 * cutCos + 0.5 * axisCos - 0.22 * cueDist - 0.38 * objDist + 0.3;
            out.push_back(line);
        }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const PotLine& a, const PotLine& b) { return a.heuristic > b.heuristic; });
    return out;
}

// The first ball the cue ball touches, or -1 (none, or it dropped first). Stops there: far
// cheaper than playing the shot out.
int firstContact(const PhysicsSolver& physics, TableState table, const ShotInput& shot, int touching,
                 const Vec2& touchPos, ShotTelemetry& tel) {
    constexpr double kMaxSeconds = 6.0;
    tel.reset();
    physics.applyCueStrike(table, shot, &tel.events);
    const int maxSteps = static_cast<int>(kMaxSeconds / PhysicsSolver::kFixedDt);
    for (int i = 0; i < maxSteps && tel.firstHitBallId < 0 && !tel.cueBallPocketed; ++i) {
        if (!physics.stepFixed(table, &tel, touching, touchPos)) break;
    }
    return tel.firstHitBallId;
}

// Turns the aim until the object ball leaves for the pocket, with the squirt, swerve and throw that
// this shot's spin brings. False when it does not get there.
bool aimWithSpin(const PhysicsSolver& physics, const TableState& table, const PotLine& line, ShotInput& s) {
    constexpr double kGood = 0.002; // rad
    const auto miss = [&](double yaw, double& out) {
        s.aimYaw = yaw;
        const AimPreview p = physics.computeAimPreview(table, s);
        if (!p.hitBall || p.hitBallId != line.target) return false;
        out = dm::atan2(line.toPocket.x * p.objectTargetDir.z - line.toPocket.z * p.objectTargetDir.x,
                         line.toPocket.dot(p.objectTargetDir));
        return true;
    };
    double y0 = s.aimYaw, m0 = 0.0, m1 = 0.0;
    double y1 = y0 + 0.003;
    if (!miss(y0, m0)) return false;
    for (int i = 0; i < 6 && std::abs(m0) > kGood; ++i) {
        if (!miss(y1, m1)) return false;
        if (std::abs(m1 - m0) < 1e-9) return false;
        const double y2 = y1 - std::clamp(m1 * (y1 - y0) / (m1 - m0), -0.05, 0.05);
        y0 = y1, m0 = m1, y1 = y2;
    }
    s.aimYaw = y0;
    return std::abs(m0) <= kGood;
}

double potPace(const PotLine& line, double maxSpeed) {
    // Enough pace for the object ball to reach the pocket with margin, more for thin cuts.
    const double needed = 0.9 + 0.55 * line.cueDist + 0.9 * line.objDist / std::sqrt(line.cutCos);
    return std::clamp(needed, 1.1, std::min(5.5, maxSpeed));
}

} // namespace

namespace {

AIPlayer::Profile levelProfile(AIDifficulty difficulty) {
    AIPlayer::Profile p{};
    switch (difficulty) {
        case AIDifficulty::Easy:
            p = {3, 1, 2, 3, 48, 2, 12, 0.0110, 0.08, 0.15, 1.2, 0.72, 0};
            break;
        case AIDifficulty::Medium:
            p = {6, 2, 3, 3, 144, 5, 30, 0.0043, 0.045, 0.45, 1.0, 0.85, 1};
            break;
        case AIDifficulty::Pro:
            p = {9, 4, 4, 5, 288, 10, 60, 0.00114, 0.015, 1.0, 0.8, 0.85, 2};
            break;
    }
    p.safetyWeight = p.positionWeight;
    return p;
}

// Between two levels. Errors shrink by ratio, so each step up the ladder feels alike.
AIPlayer::Profile blend(const AIPlayer::Profile& a, const AIPlayer::Profile& b, double t) {
    const auto whole = [t](int x, int y) { return static_cast<int>(std::lround(x + (y - x) * t)); };
    const auto mix = [t](double x, double y) { return x + (y - x) * t; };
    const auto ratio = [t](double x, double y) { return x * dm::pow(y / x, t); };
    AIPlayer::Profile p{};
    p.potCandidates = whole(a.potCandidates, b.potCandidates);
    p.potVariants = whole(a.potVariants, b.potVariants);
    p.safetyTargets = whole(a.safetyTargets, b.safetyTargets);
    p.safetyOffsets = whole(a.safetyOffsets, b.safetyOffsets);
    p.kickProbes = whole(a.kickProbes, b.kickProbes);
    p.kickCandidates = whole(a.kickCandidates, b.kickCandidates);
    p.placementSamples = whole(a.placementSamples, b.placementSamples);
    p.aimSigmaRad = ratio(a.aimSigmaRad, b.aimSigmaRad);
    p.speedSigmaFrac = ratio(a.speedSigmaFrac, b.speedSigmaFrac);
    p.positionWeight = mix(a.positionWeight, b.positionWeight);
    p.thinkSeconds = mix(a.thinkSeconds, b.thinkSeconds);
    p.breakPace = mix(a.breakPace, b.breakPace);
    p.tactics = t < 1.0 ? a.tactics : b.tactics;
    p.safetyWeight = p.positionWeight;
    return p;
}

// How much stronger a style plays than a balanced player with the same aim, in skill. Measured over
// 90 racks of 8-ball for each of 20 rivals against Medium.
double styleEdge(AIStyle style) {
    switch (style) {
        case AIStyle::Balanced:       return 0.0;
        case AIStyle::Attacker:       return -0.07;
        case AIStyle::SafetyPlayer:   return 0.12;
        case AIStyle::BigBreaker:     return -0.12;
        case AIStyle::PositionPlayer: return 0.18;
        case AIStyle::Gambler:        return 0.05;
    }
    return 0.0;
}

void applyStyle(AIPlayer::Profile& p, AIStyle style) {
    switch (style) {
        case AIStyle::Balanced:
            break;
        case AIStyle::Attacker:
            p.potCandidates += 3;
            p.paceScale = 1.25;
            p.positionWeight = 0.0; // Any pot will do: the first and easiest one
            p.safetyWeight = 0.0;
            p.breakPace += 0.05;
            p.thinkSeconds *= 0.7;
            p.manner = {2.0, 4.0, 1, 0.35};
            break;
        case AIStyle::SafetyPlayer:
            p.minPotChance = 0.7;
            p.safetyWeight = std::max(0.6, 2.0 * p.safetyWeight);
            p.safetyTargets += 2;
            p.safetyOffsets = 5;
            p.breakPace -= 0.08;
            p.thinkSeconds *= 1.2;
            p.manner = {4.0, 8.0, 3, 0.65};
            break;
        case AIStyle::BigBreaker:
            p.breakPace = 1.0;
            p.breakAimScale = 0.4;
            p.aimSigmaRad *= 1.2;
            p.positionWeight *= 0.7;
            p.manner = {2.5, 5.0, 2, 0.4};
            break;
        case AIStyle::PositionPlayer:
            p.potVariants += 2;
            p.plansForError = true;
            p.positionWeight = std::max(0.6, 1.5 * p.positionWeight);
            p.speedSigmaFrac *= 0.7;
            p.thinkSeconds *= 1.3;
            p.manner = {3.0, 7.0, 2, 0.55};
            break;
        case AIStyle::Gambler:
            p.wildChance = 0.3;
            p.wildScale = 2.6;
            p.steadyScale = 0.55;
            p.paceScale = 1.15;
            p.manner = {2.2, 4.5, 1, 0.45};
            break;
    }
}

} // namespace

void AIPlayer::configure(AIDifficulty difficulty, uint64_t seed) {
    profile_ = levelProfile(difficulty);
    profile_.tricks = difficulty != AIDifficulty::Easy;
    rng_ = seed ? seed : 0x9E3779B97F4A7C15ULL;
}

void AIPlayer::configure(double skill, AIStyle style, uint64_t seed) {
    const double s = std::clamp(skill - styleEdge(style), 0.0, 1.0);
    configure(AIDifficulty::Medium, seed);
    profile_ = s < 0.5 ? blend(levelProfile(AIDifficulty::Easy), levelProfile(AIDifficulty::Medium), 2.0 * s)
                       : blend(levelProfile(AIDifficulty::Medium), levelProfile(AIDifficulty::Pro), 2.0 * s - 1.0);
    profile_.tricks = s >= kTrickSkill;
    applyStyle(profile_, style);
}

AIPlayer::PotPlan AIPlayer::weighPots(double bestScore, double bestChance, double sureScore, double minChance) {
    if (bestScore < kKeepsTurn) return PotPlan::TrySafety;
    if (bestScore >= kWinsFrame || bestChance >= minChance) return PotPlan::PlayBest;
    return sureScore >= kKeepsTurn ? PotPlan::PlaySure : PotPlan::TrySafety;
}

double AIPlayer::potChance(double aimSigmaRad, double cueDist, double objDist, double cutCos,
                           double mouthWidth, double ballRadius) {
    // A cue ball off line by e lands e * cueDist to the side at contact, which turns the object
    // ball by that over the contact distance, more on a thin cut.
    const double contact = 2.0 * ballRadius * std::max(cutCos, 0.1);
    const double stray = aimSigmaRad * cueDist / contact * objDist;
    const double room = 0.5 * mouthWidth - 0.6 * ballRadius; // A touch of the jaw still drops
    if (stray < 1e-9) return 1.0;
    return std::erf(std::max(0.0, room) / (std::sqrt(2.0) * stray));
}

double AIPlayer::uniform01() {
    // splitmix64
    uint64_t z = (rng_ += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
}

double AIPlayer::gaussian() {
    const double u1 = std::max(uniform01(), 1e-12);
    const double u2 = uniform01();
    return std::sqrt(-2.0 * dm::log(u1)) * dm::cos(2.0 * kPi * u2);
}

double AIPlayer::bestPotOpportunity(const IRuleset& ruleset, const RulesState& rules,
                                    const TableState& table) {
    const BallState& cue = table.cueBall();
    if (!cue.inTable || cue.pocketed) return 1.0; // Ball in hand: decent chance by default
    const auto targets = ruleset.legalTargets(rules, table);
    const auto pots = enumeratePots(ruleset.geometry(), table, targets);
    if (pots.empty()) return 0.0;
    return std::clamp(pots.front().heuristic, 0.0, 2.0);
}

double AIPlayer::scoreOutcome(const IRuleset& ruleset, const RulesState& before,
                              const RulesState& after, const TableState& tableAfter, int me, double playOn) const {
    const int opp = 1 - me;
    const auto mi = static_cast<std::size_t>(me);
    const auto reachesTarget = [&](int p) {
        const auto i = static_cast<std::size_t>(p);
        return after.targetPoints > 0 && after.carriedPoints[i] + after.rackPoints[i] >= after.targetPoints;
    };
    if (isFrameEndPhase(after.phase) || after.frameWinner >= 0) {
        if (after.frameWinner != me) return -1e5;
        // Where racks are worth points, an early win may cost a better one: leave it when clearing
        // the table is likely enough to pay more, unless it wins the match.
        const int clear = ruleset.clearancePoints(before);
        const int gain = after.rackPoints[mi] - before.rackPoints[mi];
        return clear > gain && !reachesTarget(me) && playOn * clear > gain ? kDeclinedWin : 1e5;
    }
    if (reachesTarget(opp)) return -1e5; // A foul point can lose the match
    double s = 0.0;
    const bool fouled = after.lastFoul.occurred && after.lastFoul.offender == me;
    if (fouled) s += kFoulScore - 60.0 * after.lastFoul.penaltyPoints;

    const bool keepTurn = !fouled && after.activePlayer == me && after.phase == TurnPhase::Aiming;
    const double opportunity = bestPotOpportunity(ruleset, after, tableAfter);
    if (keepTurn) {
        s += 1000.0 + 300.0 * profile_.positionWeight * opportunity;
    } else if (!fouled) {
        // Safety value: the less the opponent can pot, the better.
        s += kSafetyScore - 250.0 * profile_.safetyWeight * opportunity;
    }
    s += 25.0 * ((after.scores[me] - before.scores[me]) - (after.scores[opp] - before.scores[opp]));
    return s;
}

ShotInput AIPlayer::planShot(const IRuleset& ruleset, const PhysicsSolver& physics,
                             const RulesState& rules, const TableState& table,
                             int* calledPocketOut) {
    const ShotPlan p = search(ruleset, physics, rules, table, false);
    if (calledPocketOut) *calledPocketOut = p.calledPocket;
    return p.shot;
}

AIPlayer::ShotPlan AIPlayer::search(const IRuleset& ruleset, const PhysicsSolver& physics,
                                    const RulesState& rules, const TableState& table, bool mayPushOut) {
    const bool mustCall = ruleset.needsCalledPocket(rules, table);
    const TableGeometry& geom = ruleset.geometry();
    const TableSpec& spec = geom.spec();
    const int me = rules.activePlayer;
    const Vec2 cue = xz(table.cueBall().pos);
    const auto targets = ruleset.legalTargets(rules, table);

    auto applyNoise = [&](ShotInput s, double aimScale = 1.0) {
        double scale = 1.0;
        if (profile_.wildChance > 0.0)
            scale = uniform01() < profile_.wildChance ? profile_.wildScale : profile_.steadyScale;
        if (s.tipOffsetX != 0.0) aimScale *= kSideAimScale;
        s.aimYaw += gaussian() * profile_.aimSigmaRad * scale * aimScale;
        s.cueSpeed = std::clamp(s.cueSpeed * (1.0 + gaussian() * profile_.speedSigmaFrac * scale), 0.3,
                                spec.maxCueSpeed);
        if (s.elevationDeg > 0.0) s.elevationDeg += gaussian() * kJumpSigmaDeg;
        return s;
    };

    if (const auto only = ruleset.onlyShot(physics, table)) return {applyNoise(*only), -1, false, 0.5};

    // Pool power break straight at the head ball.
    if (rules.isBreakShot && ruleset.usesPowerBreak()) {
        Vec2 head{0.0, spec.footSpotZ};
        double bestZ = -1e9;
        for (int id : targets) {
            const Vec2 p = xz(table.balls[id].pos);
            if (p.z > bestZ) {
                bestZ = p.z;
                head = p;
            }
        }
        ShotInput brk{};
        brk.aimYaw = yawFromTo(cue, head);
        brk.cueSpeed = spec.maxCueSpeed * profile_.breakPace;
        brk.tipOffsetY = -0.12;
        return {applyNoise(brk, profile_.breakAimScale), -1, false, kBreakEase};
    }

    struct Candidate {
        ShotInput shot;
        int pocket = -1;
        double score = -1e18;
        double chance = 1.0; // Of making the pot
        double ease = kSafetyEase;
    };
    Candidate best;
    Candidate surePot; // Best one that keeps the turn and is safe enough for this player
    ShotTelemetry probe{};
    const int touching = ruleset.touchingBallId(rules);
    const Vec2 touchPos = touching >= 0 ? xz(table.balls[touching].pos) : Vec2{};

    const auto pots = enumeratePots(geom, table, targets);
    const int nPots = std::min<int>(profile_.potCandidates, static_cast<int>(pots.size()));
    const auto chanceFor = [&](const PotLine& p, double sigma) {
        const bool corner = geom.pockets()[static_cast<std::size_t>(p.pocket)].isCorner;
        return potChance(sigma, p.cueDist, p.objDist, p.cutCos,
                         corner ? spec.cornerMouthWidth : spec.middleMouthWidth, spec.ballRadius);
    };
    const auto chanceOf = [&](const PotLine& p) { return chanceFor(p, profile_.aimSigmaRad); };
    const auto easeOf = [&](const PotLine& p) { return chanceFor(p, kEaseSigma); };
    int bestLine = -1;
    // Chance of clearing the table from here, for rule sets that pay for it
    double playOn = 0.0;
    if (ruleset.clearancePoints(rules) > 0) {
        for (int i = 0; i < nPots; ++i) playOn = std::max(playOn, chanceOf(pots[static_cast<std::size_t>(i)]));
        int balls = 0;
        for (const auto& b : table.balls)
            if (b.id != kCueBallId && pool::isOnTable(b)) ++balls;
        playOn *= clearChance(spec, balls - 1);
    }

    auto outcome = [&](const ShotInput& shot, int pocket) {
        TableState sim = table;
        RulesState r = rules;
        r.calledPocket = mustCall ? pocket : -1;
        ruleset.prepareShot(r, sim);
        ShotTelemetry tel{};
        tel.reset();
        physics.applyCueStrike(sim, shot, &tel.events);
        const int maxSteps = static_cast<int>(kMaxSimSeconds / PhysicsSolver::kFixedDt);
        for (int i = 0; i < maxSteps; ++i) {
            if (!physics.stepFixed(sim, &tel, touching, touchPos)) break;
        }
        for (auto& b : sim.balls) {
            b.vel = {};
            b.angVel = {};
        }
        ruleset.evaluateShot(r, sim, tel);
        return scoreOutcome(ruleset, rules, r, sim, me, playOn);
    };
    // Plays the shot out in the mind; a score below `worth` changes nothing
    auto evaluate = [&](const ShotInput& shot, int pocket, double chance = 1.0, double ease = kSafetyEase,
                        double worth = -1e18) {
        double sc = outcome(shot, pocket);
        if (profile_.plansForError && pocket >= 0 && sc >= kKeepsTurn && sc < kWinsFrame) {
            for (const double e : {-1.0, 1.0}) {
                ShotInput off = shot;
                off.aimYaw += e * profile_.aimSigmaRad;
                off.cueSpeed = std::clamp(shot.cueSpeed * (1.0 + e * profile_.speedSigmaFrac), 0.3, spec.maxCueSpeed);
                sc += outcome(off, pocket);
            }
            sc /= 3.0;
        }
        if (sc < worth) return;
        if (pocket >= 0 && chance >= profile_.minPotChance && sc > surePot.score) surePot = {shot, pocket, sc, chance, ease};
        if (sc > best.score) best = {shot, pocket, sc, chance, ease};
    };

    // 1) Pots
    static constexpr int kVariants = 8; // Later ones are for players who study the next ball
    static constexpr double kSpins[kVariants] = {0.0, 0.35, -0.35, 0.15, 0.0, -0.45, 0.45, -0.2};
    static constexpr double kPaceScale[kVariants] = {1.0, 1.0, 0.85, 1.25, 1.5, 1.2, 0.85, 1.0};
    for (int i = 0; i < nPots; ++i) {
        const double pace = potPace(pots[i], spec.maxCueSpeed) * profile_.paceScale;
        const double chance = chanceOf(pots[i]), ease = easeOf(pots[i]);
        const double before = best.score;
        for (int v = 0; v < std::min(profile_.potVariants, kVariants); ++v) {
            ShotInput s{};
            s.aimYaw = pots[i].yaw;
            s.cueSpeed = pace * kPaceScale[v];
            s.tipOffsetY = kSpins[v];
            evaluate(s, pots[i].pocket, chance, ease);
        }
        if (best.score > before) bestLine = i;
    }

    // 1a) The same pot with side spin, when that leaves the next ball clearly better
    if (profile_.tricks && bestLine >= 0 && best.score >= kKeepsTurn && best.score < kWinsFrame) {
        const Candidate plain = best;
        const PotLine& line = pots[static_cast<std::size_t>(bestLine)];
        const double chance = chanceFor(line, profile_.aimSigmaRad * kSideAimScale);
        const double worth = plain.score + kSideWorth + kTurnWorth * (plain.chance - chance);
        for (const double side : {-kSideSpin, kSideSpin}) {
            ShotInput s = plain.shot;
            s.tipOffsetX = side;
            s.tipOffsetY = 0.7 * plain.shot.tipOffsetY; // Stays well inside what the chalk holds
            if (aimWithSpin(physics, table, line, s))
                evaluate(s, line.pocket, chance, line.cueDist > 1.2 ? 0.8 * plain.ease : plain.ease, worth);
        }
    }

    // 1b) The ball on into a ball that wins the rack early, when it is likely enough to drop
    if (const int gold = ruleset.combinationBall(rules, table); gold >= 0 && !targets.empty()) {
        constexpr double kMinComboChance = 0.5;
        const double R = spec.ballRadius;
        const int on = targets.front();
        const Vec2 onPos = xz(table.balls[static_cast<std::size_t>(on)].pos);
        const Vec2 goldPos = xz(table.balls[static_cast<std::size_t>(gold)].pos);
        for (const auto& p : geom.pockets()) {
            const Vec2 toPocket = p.dropCenter - goldPos;
            const Vec2 meet = goldPos - toPocket * (2.0 * R / toPocket.length()); // The ball on must arrive here
            const Vec2 toMeet = meet - onPos;
            if (toMeet.length() < 1e-3) continue;
            const Vec2 ghost = onPos - toMeet * (2.0 * R / toMeet.length());
            const Vec2 toGhost = ghost - cue;
            if (toGhost.length() < 1e-3) continue;
            const double cut1 = toGhost.dot(toMeet) / (toGhost.length() * toMeet.length());
            const double cut2 = toMeet.dot(toPocket) / (toMeet.length() * toPocket.length());
            if (cut1 < 0.35 || cut2 < 0.5) continue;
            if (!pathClear(table, cue, ghost, R, kCueBallId, on) || !pathClear(table, onPos, meet, R, on, gold) ||
                !pathClear(table, goldPos, p.dropCenter, R, gold, on))
                continue;
            // The ball on strays as in a pot, and the winning ball turns by that over its own contact
            const double stray = profile_.aimSigmaRad * toGhost.length() / (2.0 * R * cut1);
            const double chance = potChance(stray, toMeet.length(), toPocket.length(), cut2,
                                            p.isCorner ? spec.cornerMouthWidth : spec.middleMouthWidth, R);
            if (chance < kMinComboChance) continue;
            for (const double pace : {1.0, 1.5}) {
                ShotInput s{};
                s.aimYaw = yawFromTo(cue, ghost);
                s.cueSpeed = std::clamp(pace * (1.2 + 1.1 * (toGhost.length() + toMeet.length() + toPocket.length())) /
                                            std::sqrt(cut1 * cut2), 1.5, 0.6 * spec.maxCueSpeed);
                evaluate(s, p.index, chance, 0.2);
            }
        }
    }

    // 2) Safeties / plain contacts: when no pot kept the turn, or only pots too risky for this
    // player did. A risky pot is still played if every safety would leave a good chance.
    const PotPlan plan = weighPots(best.score, best.chance, surePot.score, profile_.minPotChance);
    const Candidate riskyPot = best;
    const bool tooRisky = plan == PotPlan::TrySafety && best.score >= kKeepsTurn;
    if (plan == PotPlan::PlaySure) best = surePot;
    if (tooRisky) best = Candidate{};
    if (plan == PotPlan::TrySafety) {
        std::vector<int> byDist = targets;
        std::stable_sort(byDist.begin(), byDist.end(), [&](int a, int b) {
            return (xz(table.balls[a].pos) - cue).lengthSq() < (xz(table.balls[b].pos) - cue).lengthSq();
        });
        const int nT = std::min<int>(profile_.safetyTargets, static_cast<int>(byDist.size()));
        static constexpr double kOffsets[5] = {0.0, 0.75, -0.75, 0.4, -0.4};
        for (int i = 0; i < nT; ++i) {
            const Vec2 obj = xz(table.balls[byDist[i]].pos);
            const double d = (obj - cue).length();
            if (d < 1e-4) continue;
            const double halfAngle = dm::asin(std::min(1.0, 2.0 * spec.ballRadius / d));
            for (int k = 0; k < profile_.safetyOffsets; ++k) {
                ShotInput s{};
                s.aimYaw = yawFromTo(cue, obj) + kOffsets[k] * halfAngle;
                s.cueSpeed = std::clamp(0.9 + 0.6 * d, 1.0, 3.2);
                evaluate(s, -1);
            }
        }
    }

    if (tooRisky && potBeatsSafety(best.score)) best = riskyPot;

    // 2b) American 9-ball, right after the break: rather than kick or leave an easy ball, roll the
    // cue ball to a middling shot that the opponent may well hand back.
    const bool poorPot = best.score >= kKeepsTurn && best.pocket >= 0 && best.chance < kPoorPotChance;
    const bool poorSafety = best.score < kPoorSafety * profile_.safetyWeight + kSafetyScore * (1.0 - profile_.safetyWeight);
    if (mayPushOut && profile_.tricks && (poorPot || poorSafety) && ruleset.canDeclarePushOut(rules)) {
        ShotInput roll{};
        double nearest = kPushOutSpread;
        for (int i = 0; i < kPushOutDirections; ++i) {
            for (const double speed : {0.6, 1.0, 1.6}) {
                ShotInput s{};
                s.aimYaw = i * 2.0 * kPi / kPushOutDirections;
                s.cueSpeed = speed;
                TableState sim = table;
                RulesState r = rules;
                r.pushOutDeclared = true;
                ruleset.prepareShot(r, sim);
                ruleset.evaluateShot(r, sim, physics.simulateShotToRest(sim, s, touching));
                if (r.lastFoul.occurred || r.phase != TurnPhase::PushOutDecision) continue;
                r.phase = TurnPhase::Aiming;
                const double off = std::abs(bestPotOpportunity(ruleset, r, sim) - kPushOutLeave);
                if (off < nearest) {
                    nearest = off;
                    roll = s;
                }
            }
        }
        if (nearest < kPushOutSpread) return {applyNoise(roll), -1, true, kSafetyEase};
    }

    // 3) Snookered: every direct shot fouls. Jump over what is in the way, if there is a line that
    // still works when it is hit a little off.
    if (best.score < kFouled && profile_.tricks && ruleset.allowsJumpShots()) {
        const auto lands = [&](ShotInput s, double off) {
            s.aimYaw += off;
            const int hit = firstContact(physics, table, s, touching, touchPos, probe);
            return std::find(targets.begin(), targets.end(), hit) != targets.end();
        };
        const double off = 1.5 * profile_.aimSigmaRad;
        const auto tryJump = [&](const Vec2& at, int pocket) {
            for (const double elevation : {35.0, 50.0}) {
                for (const double speed : {3.0, 4.2, 5.4}) {
                    ShotInput s{};
                    s.aimYaw = yawFromTo(cue, at);
                    s.elevationDeg = elevation;
                    s.cueSpeed = std::min(speed, spec.maxCueSpeed);
                    if (lands(s, 0.0) && lands(s, off) && lands(s, -off)) evaluate(s, pocket, 1.0, 0.0);
                }
            }
        };
        for (const int id : targets) {
            const Vec2 obj = xz(table.balls[static_cast<std::size_t>(id)].pos);
            for (const auto& p : geom.pockets()) { // Potting it, where the ball has a clear way in
                const Vec2 way = p.mouthCenter - obj;
                if (way.length() < spec.ballRadius || !pathClear(table, obj, p.mouthCenter, spec.ballRadius, kCueBallId, id)) continue;
                const Vec2 ghost = obj - way * (2.0 * spec.ballRadius / way.length());
                const Vec2 toGhost = ghost - cue;
                if (toGhost.dot(way) > 0.5 * toGhost.length() * way.length()) tryJump(ghost, p.index);
            }
            if (best.score < kFouled) tryJump(obj, -1);
            if (best.score >= kFouled) break;
        }
    }

    // 4) Or send the cue ball round the cushions in a fan of
    // directions, stopping each probe at its first ball, and play the widest gaps that reach a
    // ball on first.
    if (best.score < kFouled && !targets.empty()) {
        struct Kick {
            double yaw;
            double speed;
            int width; // Neighbouring directions that also work: room for error
        };
        std::vector<Kick> kicks;
        static constexpr double kKickSpeeds[2] = {2.6, 4.2};
        const int n = std::max(8, profile_.kickProbes / 2);
        const double stepYaw = 2.0 * kPi / n;
        std::vector<char> good(static_cast<std::size_t>(n));
        for (double speed : kKickSpeeds) {
            for (int i = 0; i < n; ++i) {
                ShotInput s{};
                s.aimYaw = i * stepYaw;
                s.cueSpeed = speed;
                const int hit = firstContact(physics, table, s, touching, touchPos, probe);
                good[static_cast<std::size_t>(i)] = std::find(targets.begin(), targets.end(), hit) != targets.end();
            }
            auto at = [&](int i) { return good[static_cast<std::size_t>((i % n + n) % n)] != 0; };
            if (std::find(good.begin(), good.end(), char{0}) == good.end()) kicks.push_back({0.0, speed, n});
            for (int i = 0; i < n; ++i) {
                if (!at(i) || at(i - 1)) continue; // Start of a run
                int width = 1;
                while (width < n && at(i + width)) ++width;
                kicks.push_back({(i + 0.5 * (width - 1)) * stepYaw, speed, width});
            }
        }
        std::stable_sort(kicks.begin(), kicks.end(), [](const Kick& a, const Kick& b) { return a.width > b.width; });
        const int nKicks = std::min<int>(profile_.kickCandidates, static_cast<int>(kicks.size()));
        for (int i = 0; i < nKicks; ++i) {
            ShotInput s{};
            s.aimYaw = kicks[static_cast<std::size_t>(i)].yaw;
            s.cueSpeed = kicks[static_cast<std::size_t>(i)].speed;
            evaluate(s, -1, 1.0, 0.0);
        }
    }

    if (best.score <= -1e17) {
        // Nothing simulated (no legal targets): roll the cue ball softly up the table.
        ShotInput s{};
        s.aimYaw = 0.0;
        s.cueSpeed = 1.5;
        return {s, -1, false, kSafetyEase};
    }
    return {applyNoise(best.shot), mustCall ? best.pocket : -1, false, best.ease};
}

Vec2 AIPlayer::planCuePlacement(const IRuleset& ruleset, const RulesState& rules,
                                const TableState& table) {
    const TableGeometry& geom = ruleset.geometry();
    const TableSpec& spec = geom.spec();
    const double R = spec.ballRadius;
    const bool inD = rules.phase == TurnPhase::PlaceCueInD;
    const bool kitchen = rules.phase == TurnPhase::BallInHandBehindHeadString;

    // Breaks: standard spot.
    if (rules.isBreakShot) return geom.findValidCueBallSpot(kitchen, inD, table);

    std::vector<Vec2> samples;
    const int n = std::max(4, profile_.placementSamples);
    const int cols = std::max(2, static_cast<int>(std::sqrt(static_cast<double>(n) * 0.5)));
    const int rows = std::max(2, n / cols);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const double u = (c + 0.5) / cols;
            const double v = (r + 0.5) / rows;
            Vec2 p{};
            if (inD) {
                const double ang = kPi * u;
                const double rad = spec.dRadius * (0.15 + 0.8 * v);
                p = {rad * dm::cos(ang), spec.baulkLineZ() + rad * dm::sin(ang)};
            } else if (kitchen) {
                const double z0 = spec.headStringZ + R + 0.01;
                const double z1 = spec.halfLength() - R - 0.02;
                p = {(u - 0.5) * (spec.playWidth - 4.0 * R), z0 + v * (z1 - z0)};
            } else {
                p = {(u - 0.5) * (spec.playWidth - 4.0 * R), (v - 0.5) * (spec.playLength - 4.0 * R)};
            }
            samples.push_back(p);
        }
    }

    Vec2 bestPos = geom.findValidCueBallSpot(kitchen, inD, table);
    double bestScore = -1e9;
    const auto targets = ruleset.legalTargets(rules, table);
    TableState probe = table;
    for (const Vec2& p : samples) {
        if (inD && !geom.isInsideD(p)) continue;
        if (kitchen && !geom.isBehindHeadString(p)) continue;
        if (!geom.isValidTablePosition(p) || !geom.isPositionFree(table, p, kCueBallId)) continue;
        pool::restoreToSlate(probe.cueBall(), p, R);
        double sc = bestPotOpportunity(ruleset, rules, probe);
        if (sc <= 0.0) {
            // No pot from here: at least stand close to a ball that can be hit
            double nearest = 1e3;
            for (int id : targets) {
                const Vec2 obj = xz(table.balls[id].pos);
                if (pathClear(table, p, obj, R, kCueBallId, id)) nearest = std::min(nearest, (obj - p).length());
            }
            sc = -nearest;
        }
        if (sc > bestScore) {
            bestScore = sc;
            bestPos = p;
        }
    }
    return bestPos;
}

FoulChoice AIPlayer::chooseFoulChoice(const IRuleset& ruleset, const RulesState& rules,
                                      const TableState& table) const {
    if (profile_.tactics >= 1 && rules.lastFoul.replayAvailable &&
        bestPotOpportunity(ruleset, rules, table) < 0.4) {
        return FoulChoice::RestoreAndReplay;
    }
    if (bestPotOpportunity(ruleset, rules, table) < 0.15 && profile_.tactics >= 2) {
        return FoulChoice::MakeOpponentPlay;
    }
    return FoulChoice::PlayFromHere;
}

bool AIPlayer::choosePlayAfterPushOut(const IRuleset& ruleset, const RulesState& rules,
                                      const TableState& table) const {
    RulesState asMe = rules;
    asMe.phase = TurnPhase::Aiming;
    return bestPotOpportunity(ruleset, asMe, table) >= 0.5 || profile_.tactics == 0;
}

BreakChoice AIPlayer::chooseBreakChoice(const IRuleset& ruleset, const RulesState& rules,
                                        const TableState& table) const {
    const bool canPlay = (rules.breakChoices & (uint32_t{1} << static_cast<int>(BreakChoice::Play))) != 0;
    if (!canPlay) return BreakChoice::Rebreak;
    // Ball in hand is worth having, and a second weak break in a rack is always played on
    if (rules.lastFoul.occurred || rules.weakBreaks > 1) return BreakChoice::Play;
    RulesState asMe = rules;
    asMe.phase = TurnPhase::Aiming;
    return bestPotOpportunity(ruleset, asMe, table) >= 0.5 ? BreakChoice::Play : BreakChoice::Rebreak;
}

double AIPlayer::clearChance(const TableSpec& spec, int balls) const {
    // A mid-length pot at a medium angle, with a fifth of them lost to poor position
    // (fits a measured run of 80 scattered positions each: Pro clears 2 / 3 / 5 / 8 balls in
    // 68 / 46 / 24 / 11%, Medium 34 / 14 / 1 / 1%).
    const double pot = potChance(profile_.aimSigmaRad, 0.8, 0.8, 0.85, spec.cornerMouthWidth, spec.ballRadius);
    return dm::pow(0.8 * pot, balls);
}

} // namespace snooker
