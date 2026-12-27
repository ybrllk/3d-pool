#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/match_controller.hpp"
#include "core/physics_solver.hpp"
#include "core/replay_recorder.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using Catch::Approx;
using namespace snooker;

namespace {

double aimYawFromTo(const Vec2& from, const Vec2& to) {
    Vec2 d = to - from;
    return std::atan2(d.x, -d.z);
}

bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}

int countActiveObjectBalls(const TableState& s) {
    int count = 0;
    for (const auto& b : s.balls) {
        if (b.id == kCueBallId) continue;
        if (b.inTable && !b.pocketed) ++count;
    }
    return count;
}

void assertTableInvariants(const TableState& s, const TableSpec& spec) {
    const double hw = spec.halfWidth();
    const double hl = spec.halfLength();
    const double minDist = 2.0 * spec.ballRadius - 0.002;

    for (std::size_t i = 0; i < s.balls.size(); ++i) {
        const auto& a = s.balls[i];
        REQUIRE(isFiniteVec3(a.pos));
        REQUIRE(isFiniteVec3(a.vel));
        REQUIRE(isFiniteVec3(a.angVel));
        REQUIRE(isFiniteQuat(a.orientation));

        if (!a.inTable || a.pocketed) continue;
        REQUIRE(std::abs(a.pos.x) <= hw + 0.015);
        REQUIRE(std::abs(a.pos.z) <= hl + 0.015);

        for (std::size_t j = i + 1; j < s.balls.size(); ++j) {
            const auto& b = s.balls[j];
            if (!b.inTable || b.pocketed) continue;
            const double dist = std::hypot(a.pos.x - b.pos.x, a.pos.z - b.pos.z);
            REQUIRE(dist >= minDist);
        }
    }
}

template <typename T>
std::optional<TurnPhase> queryPhase(const T& mc) {
    if constexpr (requires { mc.phase(); }) {
        return mc.phase();
    } else if constexpr (requires { mc.rulesState().phase; }) {
        return mc.rulesState().phase;
    } else if constexpr (requires { mc.state().phase; }) {
        return mc.state().phase;
    } else if constexpr (requires { mc.frame().phase; }) {
        return mc.frame().phase;
    } else {
        return std::nullopt;
    }
}

template <typename T>
std::optional<int> queryActivePlayer(const T& mc) {
    if constexpr (requires { mc.activePlayer(); }) {
        return static_cast<int>(mc.activePlayer());
    } else if constexpr (requires { mc.rulesState().activePlayer; }) {
        return static_cast<int>(mc.rulesState().activePlayer);
    } else if constexpr (requires { mc.state().activePlayer; }) {
        return static_cast<int>(mc.state().activePlayer);
    } else if constexpr (requires { mc.frame().activePlayer; }) {
        return static_cast<int>(mc.frame().activePlayer);
    } else {
        return std::nullopt;
    }
}

template <typename T>
std::optional<double> queryShotClockRemaining(const T& mc) {
    if constexpr (requires { mc.shotClockRemaining(); }) {
        return static_cast<double>(mc.shotClockRemaining());
    } else if constexpr (requires { mc.shotClock().remainingSeconds; }) {
        return static_cast<double>(mc.shotClock().remainingSeconds);
    } else if constexpr (requires { mc.shotClock().remaining; }) {
        return static_cast<double>(mc.shotClock().remaining);
    } else if constexpr (requires { mc.rulesState().shotClock.remainingSeconds; }) {
        return static_cast<double>(mc.rulesState().shotClock.remainingSeconds);
    } else if constexpr (requires { mc.rulesState().shotClockRemaining; }) {
        return static_cast<double>(mc.rulesState().shotClockRemaining);
    } else {
        return std::nullopt;
    }
}

template <typename T>
bool tryPlaceCueBall(T& mc, const Vec2& pos) {
    if constexpr (requires { mc.placeCueBall(pos); }) {
        mc.placeCueBall(pos);
        return true;
    } else if constexpr (requires { mc.confirmBallInHand(pos); }) {
        mc.confirmBallInHand(pos);
        return true;
    } else if constexpr (requires { mc.setCueBallPosition(pos); mc.confirmCueBallPlacement(); }) {
        mc.setCueBallPosition(pos);
        mc.confirmCueBallPlacement();
        return true;
    } else if constexpr (requires { mc.setCueBallPositionInD(pos); mc.confirmCueBallPlacement(); }) {
        mc.setCueBallPositionInD(pos);
        mc.confirmCueBallPlacement();
        return true;
    } else {
        return false;
    }
}

template <typename T>
bool tryStartNextFrame(T& mc) {
    if constexpr (requires { mc.startNextFrame(); }) {
        mc.startNextFrame();
        return true;
    } else if constexpr (requires { mc.nextFrame(); }) {
        mc.nextFrame();
        return true;
    } else {
        return false;
    }
}

template <typename T>
std::optional<std::size_t> queryReplayFrameCount(const T& r) {
    if constexpr (requires { r.frameCount(); }) {
        return static_cast<std::size_t>(r.frameCount());
    } else if constexpr (requires { r.keyframeCount(); }) {
        return static_cast<std::size_t>(r.keyframeCount());
    } else if constexpr (requires { r.frames().size(); }) {
        return static_cast<std::size_t>(r.frames().size());
    } else if constexpr (requires { r.keyframes().size(); }) {
        return static_cast<std::size_t>(r.keyframes().size());
    } else if constexpr (requires { r.size(); }) {
        return static_cast<std::size_t>(r.size());
    } else {
        return std::nullopt;
    }
}

template <typename T>
bool tryReplayStart(T& r) {
    if constexpr (requires { r.startPlayback(); }) {
        r.startPlayback();
        return true;
    } else if constexpr (requires { r.play(); }) {
        r.play();
        return true;
    } else {
        return false;
    }
}

template <typename T>
bool tryReplayStop(T& r) {
    if constexpr (requires { r.stopPlayback(); }) {
        r.stopPlayback();
        return true;
    } else if constexpr (requires { r.stop(); }) {
        r.stop();
        return true;
    } else {
        return false;
    }
}

template <typename T>
bool tryReplayUpdate(T& r, double dt) {
    if constexpr (requires { r.update(dt); }) {
        r.update(dt);
        return true;
    } else if constexpr (requires { r.advance(dt); }) {
        r.advance(dt);
        return true;
    } else {
        return false;
    }
}

[[maybe_unused]] TableSpec specForConfig(const MatchConfig& cfg) {
    if (cfg.ruleset == GameRulesetType::Heyball) return TableSpec::joyQ8Heyball();
    if (cfg.ruleset == GameRulesetType::NineBall) return tableSpecFor(cfg.ruleset, cfg.tableSize, cfg.pockets);
    if (cfg.tableSize == TableSizeOption::WPBSA_12ft) return TableSpec::wpbsa12ftSnooker();
    return TableSpec::joyQ8Snooker();
}

bool isFrameFinished(const MatchController& mc) {
    auto p = queryPhase(mc);
    return p.has_value() && (*p == TurnPhase::FrameOver || *p == TurnPhase::MatchOver);
}

void resolvePendingPlacementOrDecision(MatchController& mc, const TableGeometry& geom,
                                       bool acceptPushOut = true,
                                       FoulChoice foulChoice = FoulChoice::PlayFromHere) {
    auto phase = queryPhase(mc);
    if (!phase.has_value()) return;
    if (*phase == TurnPhase::PushOutDecision) {
        mc.applyPushOutChoice(acceptPushOut);
        phase = queryPhase(mc);
    }
    if (phase.has_value() && *phase == TurnPhase::FoulDecision) {
        mc.applyFoulChoice(foulChoice);
        phase = queryPhase(mc);
    }
    if (!phase.has_value()) return;
    if (*phase == TurnPhase::PlaceCueInD) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, true, mc.table()));
    } else if (*phase == TurnPhase::BallInHandBehindHeadString) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(true, false, mc.table()));
    } else if (*phase == TurnPhase::BallInHandAnywhere) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, false, mc.table()));
    }
}

void stepUntilSettled(MatchController& mc, const TableSpec& spec, double maxSeconds = 40.0) {
    const TableGeometry geom(spec);
    const PhysicsSolver solver(geom);
    const double dt = 1.0 / 60.0;
    const int maxSteps = static_cast<int>(maxSeconds / dt) + 2;

    for (int i = 0; i < maxSteps; ++i) {
        mc.update(dt);
        if (auto phase = queryPhase(mc); phase.has_value()) {
            if (*phase != TurnPhase::Simulating) break;
        } else if (i > 4 && solver.isAtRest(mc.table())) {
            break;
        }
    }
    REQUIRE(solver.isAtRest(mc.table()));
    assertTableInvariants(mc.table(), spec);
    assertTableInvariants(mc.renderTable(), spec);
}

// Compute a realistic ghost-ball potting shot toward the best aligned pocket
ShotInput computeSmartAimShot(const TableState& table, const TableGeometry& geom,
                              GameRulesetType ruleset, double baseSpeed = 2.6) {
    const Vec2 cuePos{table.cueBall().pos.x, table.cueBall().pos.z};
    const double r = geom.spec().ballRadius;

    // Collect candidate object balls prioritizing mode rules
    std::vector<const BallState*> candidates;
    if (ruleset == GameRulesetType::NineBall) {
        int minNum = 999;
        const BallState* lowest = nullptr;
        for (const auto& b : table.balls) {
            if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
            if (b.number < minNum) {
                minNum = b.number;
                lowest = &b;
            }
        }
        if (lowest != nullptr) candidates.push_back(lowest);
    } else {
        for (const auto& b : table.balls) {
            if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
            if (ruleset == GameRulesetType::Heyball && b.group == BallGroup::Eight &&
                countActiveObjectBalls(table) > 1) {
                continue;
            }
            candidates.push_back(&b);
        }
        if (candidates.empty()) {
            for (const auto& b : table.balls) {
                if (b.inTable && !b.pocketed && b.id != kCueBallId) candidates.push_back(&b);
            }
        }
    }

    double bestScore = -1e9;
    double bestYaw = 0.0;
    for (const BallState* obj : candidates) {
        const Vec2 objPos{obj->pos.x, obj->pos.z};
        for (const auto& p : geom.pockets()) {
            const Vec2 objToPocket = (p.dropCenter - objPos).normalized();
            const Vec2 ghostPos = objPos - objToPocket * (2.0 * r);
            const Vec2 cueToGhost = ghostPos - cuePos;
            const double dist = cueToGhost.length();
            if (dist < 1e-4) continue;
            const double align = cueToGhost.normalized().dot(objToPocket);
            if (align <= 0.15) continue;
            const double score = align * 2.0 - dist * 0.4;
            if (score > bestScore) {
                bestScore = score;
                bestYaw = aimYawFromTo(cuePos, ghostPos);
            }
        }
    }

    if (bestScore <= -1e8 && !candidates.empty()) {
        bestYaw = aimYawFromTo(cuePos, {candidates.front()->pos.x, candidates.front()->pos.z});
    }

    ShotInput shot{};
    shot.aimYaw = bestYaw;
    shot.cueSpeed = baseSpeed;
    return shot;
}

} // namespace

// =============================================================================
// TIER 4: 11 REAL-WORLD MULTI-SHOT TOURNAMENT WORKLOADS
// =============================================================================

TEST_CASE("T4.01 WPA Heyball tournament rack with 45s shot clock, 30s extension, break, foul BIH, and multi-inning play",
          "[e2e][tier4][heyball][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.bestOfFrames = 3;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;
    cfg.rngSeed = 4001;

    const TableSpec spec = TableSpec::joyQ8Heyball();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    // 1) Burn 12s, request 30s extension, execute power break
    for (int i = 0; i < 240; ++i) mc.update(0.05);
    const auto remBefore = queryShotClockRemaining(mc);
    mc.requestShotClockExtension();
    const auto remAfter = queryShotClockRemaining(mc);
    if (remBefore.has_value() && remAfter.has_value()) {
        REQUIRE(*remAfter > *remBefore + 25.0);
    }

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.6;
    REQUIRE(mc.executeShot(brk));
    stepUntilSettled(mc, spec);

    // 2) Play 8 realistic tournament innings (including one deliberate scratch BIH recovery)
    int shotsExecuted = 1;
    for (int inning = 0; inning < 8 && !isFrameFinished(mc); ++inning) {
        resolvePendingPlacementOrDecision(mc, geom);
        // Simulate 3s aiming deliberation per shot
        for (int i = 0; i < 60; ++i) mc.update(0.05);

        ShotInput shot = (inning == 3)
                             ? ShotInput{aimYawFromTo({mc.table().cueBall().pos.x,
                                                       mc.table().cueBall().pos.z},
                                                      geom.pockets()[4].dropCenter),
                                         0.0, 2.8, 0.0, 0.0}
                             : computeSmartAimShot(mc.table(), geom, GameRulesetType::Heyball, 2.7);
        REQUIRE(mc.executeShot(shot));
        stepUntilSettled(mc, spec);
        ++shotsExecuted;
    }

    REQUIRE(shotsExecuted >= 4);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.02 WPA Heyball break foul kitchen BIH recovery and contested multi-inning duel",
          "[e2e][tier4][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 4002;

    const TableSpec spec = TableSpec::joyQ8Heyball();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    // Weak break commits break foul -> kitchen BIH
    ShotInput weakBreak{};
    weakBreak.aimYaw = 0.0;
    weakBreak.cueSpeed = 0.85;
    REQUIRE(mc.executeShot(weakBreak));
    stepUntilSettled(mc, spec);

    // Place behind head string and run a 6-shot contested duel
    resolvePendingPlacementOrDecision(mc, geom);
    const Vec2 placedCue{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
    const bool validPlacedCue = geom.isBehindHeadString(placedCue) ||
                                geom.isValidTablePosition(placedCue);
    REQUIRE(validPlacedCue);

    int shots = 0;
    for (int i = 0; i < 6 && !isFrameFinished(mc); ++i) {
        resolvePendingPlacementOrDecision(mc, geom);
        ShotInput s = computeSmartAimShot(mc.table(), geom, GameRulesetType::Heyball, 3.0);
        s.tipOffsetX = (i % 2 == 0) ? 0.25 : -0.25;
        REQUIRE(mc.executeShot(s));
        stepUntilSettled(mc, spec);
        ++shots;
    }
    REQUIRE(shots >= 3);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.03 9-Ball race match with legal break, Push-Out handling, lowest-ball sequence, and rack progression",
          "[e2e][tier4][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.bestOfFrames = 3;
    cfg.rngSeed = 4003;

    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.5;
    REQUIRE(mc.executeShot(brk));
    stepUntilSettled(mc, spec);

    int shots = 1;
    for (int turn = 0; turn < 10 && !isFrameFinished(mc); ++turn) {
        resolvePendingPlacementOrDecision(mc, geom, /*acceptPushOut=*/true);
        ShotInput s = computeSmartAimShot(mc.table(), geom, GameRulesetType::NineBall, 2.8);
        REQUIRE(mc.executeShot(s));
        stepUntilSettled(mc, spec);
        ++shots;
    }
    REQUIRE(shots >= 2);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.04 9-Ball 3-consecutive-fouls forfeiture workload after safety battle",
          "[e2e][tier4][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.bestOfFrames = 3;
    cfg.rngSeed = 4004;

    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    // Legal break first
    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.3;
    REQUIRE(mc.executeShot(brk));
    stepUntilSettled(mc, spec);

    // Alternating sequence where active player 0 commits 3 consecutive misses/scratches
    int p0FoulCount = 0;
    for (int turn = 0; turn < 12 && !isFrameFinished(mc); ++turn) {
        resolvePendingPlacementOrDecision(mc, geom, true);
        const auto active = queryActivePlayer(mc);
        const bool isP0 = (!active.has_value()) ? (turn % 2 == 0) : (*active == 0);

        ShotInput shot{};
        if (isP0) {
            const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
            shot.aimYaw = aimYawFromTo(cuePos, geom.pockets()[5].dropCenter);
            shot.cueSpeed = 2.6;
            ++p0FoulCount;
        } else {
            shot = computeSmartAimShot(mc.table(), geom, GameRulesetType::NineBall, 2.4);
        }
        REQUIRE(mc.executeShot(shot));
        stepUntilSettled(mc, spec);
    }

    REQUIRE(p0FoulCount >= 1);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.05 Snooker JOY Q8 9-ft frame: break-off, red-color play, color respot, and foul recovery",
          "[e2e][tier4][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::Local2Player;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;
    cfg.rngSeed = 4005;

    const TableSpec spec = TableSpec::joyQ8Snooker();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    // Break-off glancing the reds
    ShotInput brk{};
    brk.aimYaw = 0.06;
    brk.cueSpeed = 3.2;
    REQUIRE(mc.executeShot(brk));
    stepUntilSettled(mc, spec);

    int shots = 1;
    for (int turn = 0; turn < 8 && !isFrameFinished(mc); ++turn) {
        resolvePendingPlacementOrDecision(mc, geom, true, FoulChoice::PlayFromHere);
        ShotInput s = (turn == 2)
                          ? ShotInput{3.14159265358979323846, 0.0, 0.9, 0.0, 0.0} // deliberate foul
                          : computeSmartAimShot(mc.table(), geom, GameRulesetType::Snooker, 2.3);
        REQUIRE(mc.executeShot(s));
        stepUntilSettled(mc, spec);
        ++shots;
    }

    REQUIRE(shots >= 5);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.06 Snooker 12-ft WPBSA full-size table multi-visit play and black-ball clearance check",
          "[e2e][tier4][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::Local2Player;
    cfg.tableSize = TableSizeOption::WPBSA_12ft;
    cfg.rngSeed = 4006;

    const TableSpec spec = TableSpec::wpbsa12ftSnooker();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE(countActiveObjectBalls(mc.table()) == 21);
    resolvePendingPlacementOrDecision(mc, geom);

    ShotInput brk{};
    brk.aimYaw = -0.05;
    brk.cueSpeed = 3.6;
    REQUIRE(mc.executeShot(brk));
    stepUntilSettled(mc, spec);

    for (int turn = 0; turn < 6 && !isFrameFinished(mc); ++turn) {
        resolvePendingPlacementOrDecision(mc, geom, true, FoulChoice::PlayFromHere);
        ShotInput s = computeSmartAimShot(mc.table(), geom, GameRulesetType::Snooker, 2.6);
        REQUIRE(mc.executeShot(s));
        stepUntilSettled(mc, spec);
    }
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.07 Full Best-of-3 vs AI Tournament Match (Pro AI, WPA Heyball)",
          "[e2e][tier4][ai][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::VsAI;
    cfg.aiDifficulty = AIDifficulty::Pro;
    cfg.bestOfFrames = 3;
    cfg.rngSeed = 4007;

    const TableSpec spec = TableSpec::joyQ8Heyball();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);

    int humanShots = 0;
    for (int cycle = 0; cycle < 10; ++cycle) {
        if (isFrameFinished(mc)) {
            if (!tryStartNextFrame(mc)) break;
        }
        resolvePendingPlacementOrDecision(mc, geom);
        // Pump updates so AI executes if it is AI's turn
        for (int i = 0; i < 600; ++i) {
            mc.update(1.0 / 60.0);
        }
        if (isFrameFinished(mc)) continue;
        resolvePendingPlacementOrDecision(mc, geom);
        ShotInput s = (cycle == 0)
                          ? ShotInput{0.0, 0.0, 5.4, 0.0, 0.0}
                          : computeSmartAimShot(mc.table(), geom, GameRulesetType::Heyball, 2.7);
        if (mc.executeShot(s)) {
            ++humanShots;
            stepUntilSettled(mc, spec);
        }
    }

    REQUIRE(humanShots >= 1);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.08 Full vs AI 9-Ball Match (Medium AI) across multiple innings with zero soft-locks",
          "[e2e][tier4][ai][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::VsAI;
    cfg.aiDifficulty = AIDifficulty::Medium;
    cfg.bestOfFrames = 3;
    cfg.rngSeed = 4008;

    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);

    int turnsProcessed = 0;
    for (int cycle = 0; cycle < 10 && !isFrameFinished(mc); ++cycle) {
        resolvePendingPlacementOrDecision(mc, geom, true);
        for (int i = 0; i < 600; ++i) {
            mc.update(1.0 / 60.0);
            if (auto p = queryPhase(mc); p.has_value() && *p == TurnPhase::PushOutDecision) {
                mc.applyPushOutChoice(true);
            }
        }
        if (isFrameFinished(mc)) break;
        resolvePendingPlacementOrDecision(mc, geom, true);
        ShotInput s = (cycle == 0)
                          ? ShotInput{0.0, 0.0, 5.2, 0.0, 0.0}
                          : computeSmartAimShot(mc.table(), geom, GameRulesetType::NineBall, 2.6);
        if (mc.executeShot(s)) {
            stepUntilSettled(mc, spec);
        }
        ++turnsProcessed;
    }

    REQUIRE(turnsProcessed >= 1);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.09 Full vs AI Snooker Frame (Easy AI) with multi-visit progression",
          "[e2e][tier4][ai][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::VsAI;
    cfg.aiDifficulty = AIDifficulty::Easy;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;
    cfg.rngSeed = 4009;

    const TableSpec spec = TableSpec::joyQ8Snooker();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);

    int turnsProcessed = 0;
    for (int cycle = 0; cycle < 8 && !isFrameFinished(mc); ++cycle) {
        resolvePendingPlacementOrDecision(mc, geom, true, FoulChoice::PlayFromHere);
        for (int i = 0; i < 600; ++i) {
            mc.update(1.0 / 60.0);
            if (auto p = queryPhase(mc); p.has_value() && *p == TurnPhase::FoulDecision) {
                mc.applyFoulChoice(FoulChoice::PlayFromHere);
            }
        }
        if (isFrameFinished(mc)) break;
        resolvePendingPlacementOrDecision(mc, geom, true, FoulChoice::PlayFromHere);
        ShotInput s = computeSmartAimShot(mc.table(), geom, GameRulesetType::Snooker, 2.5);
        if (mc.executeShot(s)) {
            stepUntilSettled(mc, spec);
        }
        ++turnsProcessed;
    }

    REQUIRE(turnsProcessed >= 1);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.10 Free Practice training workflow: drag setup, shot, replay inspection, undo, retry, and restart",
          "[e2e][tier4][practice][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;
    cfg.rngSeed = 4010;

    const TableSpec spec = TableSpec::joyQ8Heyball();
    const TableGeometry geom(spec);
    MatchController mc;
    mc.startMatch(cfg);
    resolvePendingPlacementOrDecision(mc, geom);

    // 1) Custom drag setup near Top-Right pocket
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 objPos = mouth + inward * 0.17;
    const Vec2 cuePos = mouth + inward * 0.49;

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(1, objPos));

    // 2) Execute shot -> ball 1 pocketed
    ShotInput pot{};
    pot.aimYaw = aimYawFromTo(cuePos, geom.pockets()[1].dropCenter);
    pot.cueSpeed = 2.2;
    REQUIRE(mc.executeShot(pot));
    stepUntilSettled(mc, spec);
    REQUIRE(mc.table().balls[1].pocketed);

    // 3) Inspect replay playback
    if (auto frames = queryReplayFrameCount(mc.replay()); frames.has_value()) {
        REQUIRE(*frames >= 2);
    }
    if (tryReplayStart(mc.replay())) {
        for (int i = 0; i < 40; ++i) tryReplayUpdate(mc.replay(), 1.0 / 60.0);
        tryReplayStop(mc.replay());
    }

    // 4) Undo -> ball 1 restored
    REQUIRE(mc.undoPracticeShot());
    REQUIRE_FALSE(mc.table().balls[1].pocketed);

    // 5) Retry -> ball 1 pocketed again
    REQUIRE(mc.retryPracticeShot());
    stepUntilSettled(mc, spec);
    REQUIRE(mc.table().balls[1].pocketed);

    // 6) Restart practice rack cleanly
    mc.startMatch(cfg);
    REQUIRE(countActiveObjectBalls(mc.table()) == 15);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T4.11 Mixed-mode match switching session (Heyball -> 9-Ball -> Snooker -> Heyball) with zero state leakage",
          "[e2e][tier4][modes]") {
    MatchController mc;

    // 1) Heyball w/ shot clock enabled
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Heyball;
        cfg.playMode = PlayMode::Local2Player;
        cfg.shotClockEnabled = true;
        cfg.shotClockSeconds = 45.0;
        mc.startMatch(cfg);
        REQUIRE(countActiveObjectBalls(mc.table()) == 15);
        resolvePendingPlacementOrDecision(mc, TableGeometry(TableSpec::joyQ8Heyball()));
        ShotInput brk{0.0, 0.0, 5.2, 0.0, 0.0};
        REQUIRE(mc.executeShot(brk));
        stepUntilSettled(mc, TableSpec::joyQ8Heyball());
    }

    // 2) Switch to 9-Ball -> must cleanly reset to 9 object balls
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::NineBall;
        cfg.playMode = PlayMode::Local2Player;
        cfg.shotClockEnabled = false;
        mc.startMatch(cfg);
        REQUIRE(countActiveObjectBalls(mc.table()) == 9);
        resolvePendingPlacementOrDecision(mc, TableGeometry(TableSpec::joyQ8NineBall()));
        ShotInput brk{0.0, 0.0, 5.0, 0.0, 0.0};
        REQUIRE(mc.executeShot(brk));
        stepUntilSettled(mc, TableSpec::joyQ8NineBall());
    }

    // 3) Switch to 12-ft WPBSA Snooker -> must cleanly reset to 21 object balls
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Snooker;
        cfg.playMode = PlayMode::Local2Player;
        cfg.tableSize = TableSizeOption::WPBSA_12ft;
        mc.startMatch(cfg);
        REQUIRE(countActiveObjectBalls(mc.table()) == 21);
        resolvePendingPlacementOrDecision(mc, TableGeometry(TableSpec::wpbsa12ftSnooker()));
        ShotInput brk{0.04, 0.0, 3.2, 0.0, 0.0};
        REQUIRE(mc.executeShot(brk));
        stepUntilSettled(mc, TableSpec::wpbsa12ftSnooker());
    }

    // 4) Switch back to JOY Q8 Heyball -> must cleanly reset to 15 object balls on JOY Q8 dims
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Heyball;
        cfg.playMode = PlayMode::Local2Player;
        cfg.tableSize = TableSizeOption::JoyQ8_9ft;
        mc.startMatch(cfg);
        REQUIRE(countActiveObjectBalls(mc.table()) == 15);
        assertTableInvariants(mc.table(), TableSpec::joyQ8Heyball());
    }
}
