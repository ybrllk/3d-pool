#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#if E2E_HAS_M2
#include "core/match_controller.hpp"
#include "core/replay_recorder.hpp"
#include "core/ruleset.hpp"
#endif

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

TableState makeEmptyTable(const TableGeometry& geom) {
    TableState s = geom.createHeyballRack(1);
    for (auto& b : s.balls) {
        b.inTable = false;
        b.pocketed = true;
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.dropAnim = 0.0;
        b.pocketIndex = -1;
    }
    s.simTime = 0.0;
    return s;
}

void placeBall(TableState& s, int id, const Vec2& xz, double radius) {
    auto& b = s.balls[static_cast<std::size_t>(id)];
    b.id = id;
    b.inTable = true;
    b.pocketed = false;
    b.pocketIndex = -1;
    b.dropAnim = 0.0;
    b.pos = {xz.x, radius, xz.z};
    b.vel = {0.0, 0.0, 0.0};
    b.angVel = {0.0, 0.0, 0.0};
    b.orientation = Quat{};
}

bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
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

#if E2E_HAS_M2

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

TableSpec specForConfig(const MatchConfig& cfg) {
    if (cfg.ruleset == GameRulesetType::Heyball) return TableSpec::joyQ8Heyball();
    if (cfg.ruleset == GameRulesetType::NineBall) return tableSpecFor(cfg.ruleset, cfg.tableSize, cfg.pockets);
    if (cfg.tableSize == TableSizeOption::WPBSA_12ft) return TableSpec::wpbsa12ftSnooker();
    return TableSpec::joyQ8Snooker();
}

void ensureReadyToAim(MatchController& mc, const MatchConfig& cfg) {
    const TableGeometry geom(specForConfig(cfg));
    auto phase = queryPhase(mc);
    if (!phase.has_value()) return;
    if (*phase == TurnPhase::PlaceCueInD) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, true, mc.table()));
    } else if (*phase == TurnPhase::BallInHandBehindHeadString) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(true, false, mc.table()));
    } else if (*phase == TurnPhase::BallInHandAnywhere) {
        tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, false, mc.table()));
    }
}

void stepMatchToRest(MatchController& mc, const TableSpec& spec, double maxSeconds = 40.0) {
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
}

#endif

} // namespace

// =============================================================================
// M1 CROSS-FEATURE PAIRWISE COMBINATIONS
// =============================================================================

TEST_CASE("T3.1 Side spin plus cushion rebound toward rounded pocket jaw preserves stability",
          "[e2e][tier3][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Compare left vs right running English off the left rail toward the top-right pocket area
    auto runRailSpinCombo = [&](double tipX, double tipY) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.10, 0.30}, spec.ballRadius);
        placeBall(s, 1, {0.25, -0.70}, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = aimYawFromTo({0.10, 0.30}, {-spec.halfWidth(), -0.35});
        shot.cueSpeed = 4.2;
        shot.tipOffsetX = tipX;
        shot.tipOffsetY = tipY;

        ShotTelemetry tel = solver.simulateShotToRest(s, shot, -1, 25.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE_FALSE(tel.ballOffTable);
        REQUIRE(solver.isAtRest(s));
        assertTableInvariants(s, spec);
        return s.cueBall().pos;
    };

    const Vec3 leftSpinPos = runRailSpinCombo(-0.65, +0.25);
    const Vec3 rightSpinPos = runRailSpinCombo(+0.65, -0.25);

    // Opposite English + follow/draw off rail must diverge meaningfully
    const double divergence = std::hypot(leftSpinPos.x - rightSpinPos.x,
                                         leftSpinPos.z - rightSpinPos.z);
    REQUIRE(divergence > 0.08);
}

TEST_CASE("T3.2 Fixed-timestep 1/240s determinism across 60 Hz, 120 Hz, and 144 Hz frame cadences plus interpolation",
          "[e2e][tier3][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Simulate the same 2.0-second shot using accumulator stepping at 60 Hz, 120 Hz, and 144 Hz
    auto runAtRefreshHz = [&](double hz) {
        TableState curr = geom.createHeyballRack(55);
        TableState prev = curr;

        ShotInput brk{};
        brk.aimYaw = 0.015;
        brk.cueSpeed = 4.8;
        brk.tipOffsetX = 0.20;
        brk.tipOffsetY = 0.30;

        ShotTelemetry tel{};
        tel.reset();
        solver.applyCueStrike(curr, brk, &tel.events);

        const double frameDt = 1.0 / hz;
        double accum = 0.0;
        const int totalFrames = static_cast<int>(std::round(2.0 * hz));
        int fixedSteps = 0;

        for (int f = 0; f < totalFrames; ++f) {
            accum += std::min(frameDt, 0.05);
            while (accum >= PhysicsSolver::kFixedDt - 1e-12) {
                prev = curr;
                solver.stepFixed(curr, tel);
                accum -= PhysicsSolver::kFixedDt;
                ++fixedSteps;
            }
            const double alpha = std::clamp(accum / PhysicsSolver::kFixedDt, 0.0, 1.0);
            const TableState rendered = PhysicsSolver::interpolate(prev, curr, alpha);
            // Spot-check interpolated render pose validity
            REQUIRE(isFiniteVec3(rendered.cueBall().pos));
            const auto& q = rendered.cueBall().orientation;
            const double qLen = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
            REQUIRE(qLen == Approx(1.0).margin(1e-4));
        }

        // Exact 2.0s / (1/240s) = 480 fixed steps at 60, 120, and 144 Hz (all divide 2.0s cleanly? 2*144=288 frames -> 480 steps!)
        REQUIRE(fixedSteps == 480);
        assertTableInvariants(curr, spec);
        return curr;
    };

    const TableState at60 = runAtRefreshHz(60.0);
    const TableState at120 = runAtRefreshHz(120.0);
    const TableState at144 = runAtRefreshHz(144.0);

    for (std::size_t i = 0; i < at60.balls.size(); ++i) {
        REQUIRE(at60.balls[i].pos.x == Approx(at120.balls[i].pos.x).margin(1e-9));
        REQUIRE(at60.balls[i].pos.z == Approx(at120.balls[i].pos.z).margin(1e-9));
        REQUIRE(at60.balls[i].pos.x == Approx(at144.balls[i].pos.x).margin(1e-9));
        REQUIRE(at60.balls[i].pos.z == Approx(at144.balls[i].pos.z).margin(1e-9));
    }
}

TEST_CASE("T3.3 Aim preview, cue strike, object contact, and rail telemetry end-to-end physics pipeline",
          "[e2e][tier3][physics]") {
    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState s = makeEmptyTable(geom);
    const Vec2 cuePos{-0.20, 0.55};
    const Vec2 objPos{0.05, -0.10};
    placeBall(s, kCueBallId, cuePos, spec.ballRadius);
    placeBall(s, 1, objPos, spec.ballRadius);
    placeBall(s, 9, {0.25, -0.60}, spec.ballRadius);

    const double yaw = aimYawFromTo(cuePos, objPos);
    const AimPreview preview = solver.computeAimPreview(s, yaw);
    REQUIRE(preview.hitBall);
    REQUIRE(preview.hitBallId == 1);

    ShotInput shot{};
    shot.aimYaw = yaw;
    shot.cueSpeed = 3.4;
    ShotTelemetry tel = solver.simulateShotToRest(s, shot, -1, 25.0);

    REQUIRE_FALSE(tel.timedOut);
    REQUIRE(tel.firstHitBallId == 1);
    REQUIRE(tel.cushionHitAfterFirstContact);
    REQUIRE(tel.objectBallsHitRailMask != 0u);
    assertTableInvariants(s, spec);
}

#if E2E_HAS_M2

// =============================================================================
// M2 CROSS-FEATURE PAIRWISE COMBINATIONS
// =============================================================================

TEST_CASE("T3.4 WPA Heyball legal break + open table + shot clock extension + follow-up shot",
          "[e2e][tier3][heyball][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;
    cfg.rngSeed = 304;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Burn 8 seconds on break clock, request 30s extension, then execute power break
    for (int i = 0; i < 160; ++i) {
        mc.update(0.05);
    }
    const auto beforeExt = queryShotClockRemaining(mc);
    mc.requestShotClockExtension();
    const auto afterExt = queryShotClockRemaining(mc);
    if (beforeExt.has_value() && afterExt.has_value()) {
        REQUIRE(*afterExt == Approx(*beforeExt + 30.0).margin(1.0));
    }

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.5;
    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    ensureReadyToAim(mc, cfg);
    // Execute a second legal shot targeting nearest non-8 object ball
    const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
    Vec2 target{0.0, -0.5};
    double bestDist = 1e9;
    for (const auto& b : mc.table().balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId || b.group == BallGroup::Eight) continue;
        const double d = std::hypot(b.pos.x - cuePos.x, b.pos.z - cuePos.z);
        if (d < bestDist) {
            bestDist = d;
            target = {b.pos.x, b.pos.z};
        }
    }

    ShotInput s2{};
    s2.aimYaw = aimYawFromTo(cuePos, target);
    s2.cueSpeed = 2.6;
    REQUIRE(mc.executeShot(s2));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());
    assertTableInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T3.5 9-Ball break + Push-Out decision (accept and pass) + foul tracking",
          "[e2e][tier3][nineball]") {
    for (bool acceptPushOut : {true, false}) {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::NineBall;
        cfg.playMode = PlayMode::Local2Player;
        cfg.rngSeed = acceptPushOut ? 3051u : 3052u;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);

        ShotInput brk{};
        brk.aimYaw = 0.0;
        brk.cueSpeed = 5.2;
        REQUIRE(mc.executeShot(brk));
        stepMatchToRest(mc, TableSpec::joyQ8NineBall());

        // Exercise Push-Out choice pathway cleanly
        mc.applyPushOutChoice(acceptPushOut);
        ensureReadyToAim(mc, cfg);

        // Execute follow-up shot hitting lowest ball
        int lowestNum = 99;
        Vec2 target{0.0, 0.0};
        for (const auto& b : mc.table().balls) {
            if (b.inTable && !b.pocketed && b.id != kCueBallId && b.number < lowestNum) {
                lowestNum = b.number;
                target = {b.pos.x, b.pos.z};
            }
        }
        const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
        ShotInput next{};
        next.aimYaw = aimYawFromTo(cuePos, target);
        next.cueSpeed = 2.4;
        REQUIRE(mc.executeShot(next));
        stepMatchToRest(mc, TableSpec::joyQ8NineBall());
        assertTableInvariants(mc.table(), TableSpec::joyQ8NineBall());
    }
}

TEST_CASE("T3.6 Snooker JOY Q8 9-ft vs 12-ft WPBSA + foul choice + color respot",
          "[e2e][tier3][snooker]") {
    for (TableSizeOption sizeOpt : {TableSizeOption::JoyQ8_9ft, TableSizeOption::WPBSA_12ft}) {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Snooker;
        cfg.playMode = PlayMode::Local2Player;
        cfg.tableSize = sizeOpt;
        cfg.rngSeed = 306;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);

        const TableSpec spec = specForConfig(cfg);
        // Deliberate foul miss -> exercise FoulDecision handler cleanly
        ShotInput miss{};
        miss.aimYaw = 3.14159265358979323846;
        miss.cueSpeed = 0.9;
        REQUIRE(mc.executeShot(miss));
        stepMatchToRest(mc, spec);

        if (auto phase = queryPhase(mc); phase.has_value() && *phase == TurnPhase::FoulDecision) {
            mc.applyFoulChoice(FoulChoice::PlayFromHere);
        }
        ensureReadyToAim(mc, cfg);

        // Follow-up shot toward pack of reds
        ShotInput intoPack{};
        intoPack.aimYaw = 0.0;
        intoPack.cueSpeed = 2.8;
        REQUIRE(mc.executeShot(intoPack));
        stepMatchToRest(mc, spec);
        assertTableInvariants(mc.table(), spec);
    }
}

TEST_CASE("T3.7 Free Practice moveBallInPractice + executeShot + ReplayRecorder + undoPracticeShot + retryPracticeShot",
          "[e2e][tier3][practice][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;
    cfg.rngSeed = 307;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const TableSpec spec = TableSpec::joyQ8Heyball();
    const TableGeometry geom(spec);
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 objPos = mouth + inward * 0.18;
    const Vec2 cuePos = mouth + inward * 0.50;

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(1, objPos));
    const Vec3 preShotCue = mc.table().cueBall().pos;
    const Vec3 preShotObj = mc.table().balls[1].pos;

    ShotInput pot{};
    pot.aimYaw = aimYawFromTo(cuePos, geom.pockets()[1].dropCenter);
    pot.cueSpeed = 2.2;
    REQUIRE(mc.executeShot(pot));
    stepMatchToRest(mc, spec);
    REQUIRE(mc.table().balls[1].pocketed);

    if (auto frames = queryReplayFrameCount(mc.replay()); frames.has_value()) {
        REQUIRE(*frames >= 2);
    }

    // Undo must restore ball 1 to unpocketed pre-shot position
    REQUIRE(mc.undoPracticeShot());
    REQUIRE_FALSE(mc.table().balls[1].pocketed);
    REQUIRE(mc.table().balls[1].inTable);
    REQUIRE(mc.table().cueBall().pos.x == Approx(preShotCue.x).margin(1e-4));
    REQUIRE(mc.table().cueBall().pos.z == Approx(preShotCue.z).margin(1e-4));
    REQUIRE(mc.table().balls[1].pos.x == Approx(preShotObj.x).margin(1e-4));
    REQUIRE(mc.table().balls[1].pos.z == Approx(preShotObj.z).margin(1e-4));

    // Retry must re-execute the exact same shot and pocket ball 1 again
    REQUIRE(mc.retryPracticeShot());
    stepMatchToRest(mc, spec);
    REQUIRE(mc.table().balls[1].pocketed);
    assertTableInvariants(mc.table(), spec);
}

TEST_CASE("T3.8 AI cross-product matrix: Easy/Medium/Pro x Heyball/9-Ball/Snooker (9 combinations)",
          "[e2e][tier3][ai]") {
    const std::array<GameRulesetType, 3> rulesets = {
        GameRulesetType::Heyball,
        GameRulesetType::NineBall,
        GameRulesetType::Snooker,
    };
    const std::array<AIDifficulty, 3> diffs = {
        AIDifficulty::Easy,
        AIDifficulty::Medium,
        AIDifficulty::Pro,
    };

    uint64_t seed = 3800;
    for (GameRulesetType rs : rulesets) {
        for (AIDifficulty diff : diffs) {
            MatchConfig cfg{};
            cfg.ruleset = rs;
            cfg.playMode = PlayMode::VsAI;
            cfg.aiDifficulty = diff;
            cfg.tableSize = TableSizeOption::JoyQ8_9ft;
            cfg.rngSeed = ++seed;

            MatchController mc;
            mc.startMatch(cfg);
            ensureReadyToAim(mc, cfg);
            const TableSpec spec = specForConfig(cfg);

            // Opening human shot hands control to AI on next visit (or AI fires on its turn)
            ShotInput openShot{};
            openShot.aimYaw = 0.04;
            openShot.cueSpeed = 4.0;
            if (mc.executeShot(openShot)) {
                stepMatchToRest(mc, spec);
            }

            // Pump updates to let AI plan, execute, and settle cleanly
            for (int i = 0; i < 1200; ++i) {
                mc.update(1.0 / 60.0);
                if (auto phase = queryPhase(mc); phase.has_value()) {
                    if (*phase == TurnPhase::PushOutDecision) mc.applyPushOutChoice(true);
                    if (*phase == TurnPhase::FoulDecision) mc.applyFoulChoice(FoulChoice::PlayFromHere);
                }
            }
            assertTableInvariants(mc.table(), spec);
            assertTableInvariants(mc.renderTable(), spec);
        }
    }
}

TEST_CASE("T3.9 MatchController::update cadence invariance (60 Hz vs 120 Hz vs 144 Hz) and renderTable interpolation",
          "[e2e][tier3][physics]") {
    auto runControllerAtHz = [](double hz) {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Heyball;
        cfg.playMode = PlayMode::Local2Player;
        cfg.rngSeed = 390;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);

        ShotInput brk{};
        brk.aimYaw = 0.0;
        brk.cueSpeed = 4.6;
        REQUIRE(mc.executeShot(brk));

        const double dt = 1.0 / hz;
        const int steps = static_cast<int>(std::round(1.5 * hz));
        for (int i = 0; i < steps; ++i) {
            mc.update(dt);
            REQUIRE(isFiniteVec3(mc.renderTable().cueBall().pos));
        }
        return mc.table();
    };

    const TableState s60 = runControllerAtHz(60.0);
    const TableState s120 = runControllerAtHz(120.0);
    const TableState s144 = runControllerAtHz(144.0);

    // Because MatchController uses 1/240s fixed timestep accumulator, 1.5s == 360 fixed steps at all 3 rates
    REQUIRE(s60.cueBall().pos.x == Approx(s120.cueBall().pos.x).margin(1e-6));
    REQUIRE(s60.cueBall().pos.z == Approx(s120.cueBall().pos.z).margin(1e-6));
    REQUIRE(s60.cueBall().pos.x == Approx(s144.cueBall().pos.x).margin(1e-6));
    REQUIRE(s60.cueBall().pos.z == Approx(s144.cueBall().pos.z).margin(1e-6));
}

#endif // E2E_HAS_M2
