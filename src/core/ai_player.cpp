#include "core/ai_player.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kFoulScore = -2000.0;            // Before the points a foul gives away
constexpr double kFouled = 0.5 * kFoulScore;      // Any outcome below this is a foul or a lost frame

double yawFromTo(const Vec2& from, const Vec2& to) {
    const Vec2 d = to - from;
    return std::atan2(d.x, -d.z);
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
            const Vec2 aimPoint = p.mouthCenter + p.outwardDir * (0.5 * R);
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

double potPace(const PotLine& line, double maxSpeed) {
    // Enough pace for the object ball to reach the pocket with margin, more for thin cuts.
    const double needed = 0.9 + 0.55 * line.cueDist + 0.9 * line.objDist / std::sqrt(line.cutCos);
    return std::clamp(needed, 1.1, std::min(5.5, maxSpeed));
}

} // namespace

void AIPlayer::configure(AIDifficulty difficulty, uint64_t seed) {
    difficulty_ = difficulty;
    rng_ = seed ? seed : 0x9E3779B97F4A7C15ULL;
    switch (difficulty) {
        case AIDifficulty::Easy:
            profile_ = {3, 1, 2, 3, 48, 2, 12, 0.0110, 0.08, 0.15, 1.2};
            break;
        case AIDifficulty::Medium:
            profile_ = {6, 2, 3, 3, 144, 5, 30, 0.0045, 0.045, 0.45, 1.0};
            break;
        case AIDifficulty::Pro:
            profile_ = {9, 4, 4, 5, 288, 10, 60, 0.0012, 0.015, 1.0, 0.8};
            break;
    }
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
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2);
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
                              const RulesState& after, const TableState& tableAfter, int me) const {
    const int opp = 1 - me;
    if (isFrameEndPhase(after.phase) || after.frameWinner >= 0) {
        return after.frameWinner == me ? 1e5 : -1e5;
    }
    double s = 0.0;
    const bool fouled = after.lastFoul.occurred && after.lastFoul.offender == me;
    if (fouled) s += kFoulScore - 60.0 * after.lastFoul.penaltyPoints;

    const bool keepTurn = !fouled && after.activePlayer == me && after.phase == TurnPhase::Aiming;
    const double opportunity = bestPotOpportunity(ruleset, after, tableAfter);
    if (keepTurn) {
        s += 1000.0 + 300.0 * profile_.positionWeight * opportunity;
    } else if (!fouled) {
        // Safety value: the less the opponent can pot, the better.
        s += 150.0 - 250.0 * profile_.positionWeight * opportunity;
    }
    s += 25.0 * ((after.scores[me] - before.scores[me]) - (after.scores[opp] - before.scores[opp]));
    return s;
}

ShotInput AIPlayer::planShot(const IRuleset& ruleset, const PhysicsSolver& physics,
                             const RulesState& rules, const TableState& table,
                             int* calledPocketOut) {
    if (calledPocketOut) *calledPocketOut = -1;
    const bool mustCall = ruleset.needsCalledPocket(rules, table);
    const TableGeometry& geom = ruleset.geometry();
    const TableSpec& spec = geom.spec();
    const int me = rules.activePlayer;
    const Vec2 cue = xz(table.cueBall().pos);
    const auto targets = ruleset.legalTargets(rules, table);

    auto applyNoise = [&](ShotInput s) {
        s.aimYaw += gaussian() * profile_.aimSigmaRad;
        s.cueSpeed = std::clamp(s.cueSpeed * (1.0 + gaussian() * profile_.speedSigmaFrac), 0.3,
                                spec.maxCueSpeed);
        return s;
    };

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
        brk.cueSpeed = spec.maxCueSpeed * (difficulty_ == AIDifficulty::Easy ? 0.72 : 0.85);
        brk.tipOffsetY = -0.12;
        return applyNoise(brk);
    }

    struct Candidate {
        ShotInput shot;
        int pocket = -1;
        double score = -1e18;
    };
    Candidate best;
    const int touching = ruleset.touchingBallId(rules);
    const Vec2 touchPos = touching >= 0 ? xz(table.balls[touching].pos) : Vec2{};

    auto evaluate = [&](const ShotInput& shot, int pocket) {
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
        const double sc = scoreOutcome(ruleset, rules, r, sim, me);
        if (sc > best.score) {
            best.score = sc;
            best.shot = shot;
            best.pocket = pocket;
        }
    };

    // 1) Pots
    const auto pots = enumeratePots(geom, table, targets);
    const int nPots = std::min<int>(profile_.potCandidates, static_cast<int>(pots.size()));
    static constexpr double kSpins[4] = {0.0, 0.35, -0.35, 0.15};
    static constexpr double kPaceScale[4] = {1.0, 1.0, 0.85, 1.25};
    for (int i = 0; i < nPots; ++i) {
        const double pace = potPace(pots[i], spec.maxCueSpeed);
        for (int v = 0; v < profile_.potVariants; ++v) {
            ShotInput s{};
            s.aimYaw = pots[i].yaw;
            s.cueSpeed = pace * kPaceScale[v];
            s.tipOffsetY = kSpins[v];
            evaluate(s, pots[i].pocket);
        }
    }

    // 2) Safeties / plain contacts (always when no pot kept the turn)
    if (best.score < 900.0) {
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
            const double halfAngle = std::asin(std::min(1.0, 2.0 * spec.ballRadius / d));
            for (int k = 0; k < profile_.safetyOffsets; ++k) {
                ShotInput s{};
                s.aimYaw = yawFromTo(cue, obj) + kOffsets[k] * halfAngle;
                s.cueSpeed = std::clamp(0.9 + 0.6 * d, 1.0, 3.2);
                evaluate(s, -1);
            }
        }
    }

    // 3) Snookered: every direct shot fouls. Send the cue ball round the cushions in a fan of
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
        ShotTelemetry probe{};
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
            evaluate(s, -1);
        }
    }

    if (best.score <= -1e17) {
        // Nothing simulated (no legal targets): roll the cue ball softly up the table.
        ShotInput s{};
        s.aimYaw = 0.0;
        s.cueSpeed = 1.5;
        return s;
    }
    if (calledPocketOut && mustCall) *calledPocketOut = best.pocket;
    return applyNoise(best.shot);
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
                p = {rad * std::cos(ang), spec.baulkLineZ() + rad * std::sin(ang)};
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
    double bestScore = -1.0;
    TableState probe = table;
    for (const Vec2& p : samples) {
        if (inD && !geom.isInsideD(p)) continue;
        if (kitchen && !geom.isBehindHeadString(p)) continue;
        if (!geom.isValidTablePosition(p) || !geom.isPositionFree(table, p, kCueBallId)) continue;
        pool::restoreToSlate(probe.cueBall(), p, R);
        const double sc = bestPotOpportunity(ruleset, rules, probe);
        if (sc > bestScore) {
            bestScore = sc;
            bestPos = p;
        }
    }
    return bestPos;
}

FoulChoice AIPlayer::chooseFoulChoice(const IRuleset& ruleset, const RulesState& rules,
                                      const TableState& table) const {
    if (difficulty_ != AIDifficulty::Easy && rules.lastFoul.replayAvailable &&
        bestPotOpportunity(ruleset, rules, table) < 0.4) {
        return FoulChoice::RestoreAndReplay;
    }
    if (bestPotOpportunity(ruleset, rules, table) < 0.15 && difficulty_ == AIDifficulty::Pro) {
        return FoulChoice::MakeOpponentPlay;
    }
    return FoulChoice::PlayFromHere;
}

bool AIPlayer::choosePlayAfterPushOut(const IRuleset& ruleset, const RulesState& rules,
                                      const TableState& table) const {
    RulesState asMe = rules;
    asMe.phase = TurnPhase::Aiming;
    return bestPotOpportunity(ruleset, asMe, table) >= 0.5 || difficulty_ == AIDifficulty::Easy;
}

} // namespace snooker
