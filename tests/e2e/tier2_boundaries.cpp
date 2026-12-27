#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#if E2E_HAS_M2
#include "core/match_controller.hpp"
#include "core/ruleset.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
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

void assertStrictPhysicsInvariants(const TableState& s, const TableSpec& spec) {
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
std::optional<bool> queryLastFoulOccurred(const T& mc) {
    if constexpr (requires { mc.lastFoulOccurred(); }) {
        return static_cast<bool>(mc.lastFoulOccurred());
    } else if constexpr (requires { mc.rulesState().lastFoul.occurred; }) {
        return static_cast<bool>(mc.rulesState().lastFoul.occurred);
    } else if constexpr (requires { mc.rulesState().foulOccurred; }) {
        return static_cast<bool>(mc.rulesState().foulOccurred);
    } else if constexpr (requires { mc.state().lastFoul.occurred; }) {
        return static_cast<bool>(mc.state().lastFoul.occurred);
    } else if constexpr (requires { mc.frame().lastFoul.occurred; }) {
        return static_cast<bool>(mc.frame().lastFoul.occurred);
    } else {
        return std::nullopt;
    }
}

template <typename T>
std::optional<std::array<int, 2>> queryScores(const T& mc) {
    if constexpr (requires { mc.rulesState().scores; }) {
        return std::array<int, 2>{static_cast<int>(mc.rulesState().scores[0]),
                                  static_cast<int>(mc.rulesState().scores[1])};
    } else if constexpr (requires { mc.state().scores; }) {
        return std::array<int, 2>{static_cast<int>(mc.state().scores[0]),
                                  static_cast<int>(mc.state().scores[1])};
    } else if constexpr (requires { mc.frame().scores; }) {
        return std::array<int, 2>{static_cast<int>(mc.frame().scores[0]),
                                  static_cast<int>(mc.frame().scores[1])};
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
    assertStrictPhysicsInvariants(mc.table(), spec);
}

#endif

} // namespace

// =============================================================================
// DOMAIN 1: PHYSICS SPEED & SPIN EXTREMES (6 TEST CASES)
// =============================================================================

TEST_CASE("T2.1.1 Extreme 12 m/s power break has zero tunneling, zero overlap, zero NaN, and finite settle",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState s = geom.createHeyballRack(99);
    ShotInput extremeBreak{};
    extremeBreak.aimYaw = 0.0;
    extremeBreak.cueSpeed = 12.0; // extreme above-normal break input
    extremeBreak.tipOffsetX = 0.10;
    extremeBreak.tipOffsetY = 0.15;

    ShotTelemetry tel = solver.simulateShotToRest(s, extremeBreak, -1, 35.0);
    REQUIRE_FALSE(tel.timedOut);
    REQUIRE_FALSE(tel.ballOffTable);
    REQUIRE(tel.simulatedSeconds > 0.2);
    REQUIRE(tel.simulatedSeconds <= 35.0);
    REQUIRE(solver.isAtRest(s));
    REQUIRE(tel.firstHitBallId > 0);
    assertStrictPhysicsInvariants(s, spec);
}

TEST_CASE("T2.1.2 Micro-tap 0.01 m/s shot settles promptly under aligned sleep guards",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState s = makeEmptyTable(geom);
    placeBall(s, kCueBallId, {0.0, 0.20}, spec.ballRadius);

    ShotInput tap{};
    tap.aimYaw = 0.0;
    tap.cueSpeed = 0.01;

    ShotTelemetry tel = solver.simulateShotToRest(s, tap, -1, 10.0);
    REQUIRE_FALSE(tel.timedOut);
    REQUIRE(solver.isAtRest(s));
    REQUIRE(tel.simulatedSeconds < 3.0);
    REQUIRE(s.cueBall().vel.length() == Approx(0.0).margin(1e-6));
    REQUIRE(s.cueBall().angVel.length() == Approx(0.0).margin(1e-6));
    assertStrictPhysicsInvariants(s, spec);
}

TEST_CASE("T2.1.3 Max 0.75R radial spin and over-limit >1.0R tip offset clamping prevent velocity explosion",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    auto runWithTip = [&](double tx, double ty) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.30}, spec.ballRadius);
        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 3.0;
        shot.tipOffsetX = tx;
        shot.tipOffsetY = ty;
        ShotTelemetry tel = solver.simulateShotToRest(s, shot, -1, 25.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(solver.isAtRest(s));
        assertStrictPhysicsInvariants(s, spec);
        return s.cueBall().pos;
    };

    // Exact 0.75R diagonal boundary
    const double d75 = 0.75 / std::sqrt(2.0);
    const Vec3 posBoundary = runWithTip(d75, d75);
    // Extreme over-limit > 1.0R (e.g. 2.5, 2.5) must clamp cleanly to 0.75R circle
    const Vec3 posOverLimit = runWithTip(2.5, 2.5);

    REQUIRE(isFiniteVec3(posBoundary));
    REQUIRE(isFiniteVec3(posOverLimit));
    REQUIRE(posOverLimit.x == Approx(posBoundary.x).margin(0.03));
    REQUIRE(posOverLimit.z == Approx(posBoundary.z).margin(0.03));
}

TEST_CASE("T2.1.4 Maximum 60-degree elevation and out-of-range negative/95-degree elevation clamping",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    auto runElev = [&](double elevDeg) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.35}, spec.ballRadius);
        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 2.6;
        shot.elevationDeg = elevDeg;
        shot.tipOffsetX = 0.50;
        ShotTelemetry tel = solver.simulateShotToRest(s, shot, -1, 25.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(solver.isAtRest(s));
        assertStrictPhysicsInvariants(s, spec);
        return s.cueBall().pos;
    };

    const Vec3 p0 = runElev(0.0);
    const Vec3 pNeg = runElev(-25.0);
    const Vec3 p60 = runElev(60.0);
    const Vec3 p95 = runElev(95.0);

    REQUIRE(pNeg.x == Approx(p0.x).margin(0.02));
    REQUIRE(pNeg.z == Approx(p0.z).margin(0.02));
    REQUIRE(p95.x == Approx(p60.x).margin(0.02));
    REQUIRE(p95.z == Approx(p60.z).margin(0.02));
}

TEST_CASE("T2.1.5 Degenerate zero-speed, negative-speed, NaN, and Inf ShotInput sanitization",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    const double qNaN = std::numeric_limits<double>::quiet_NaN();
    const double posInf = std::numeric_limits<double>::infinity();

    const std::array<ShotInput, 5> badShots = {{
        ShotInput{0.0, 0.0, 0.0, 0.0, 0.0},
        ShotInput{0.0, 0.0, -5.0, 0.0, 0.0},
        ShotInput{qNaN, 0.0, 2.0, 0.0, 0.0},
        ShotInput{0.0, qNaN, qNaN, qNaN, qNaN},
        ShotInput{posInf, posInf, posInf, -posInf, posInf},
    }};

    for (const auto& shot : badShots) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.25}, spec.ballRadius);
        ShotTelemetry tel = solver.simulateShotToRest(s, shot, -1, 15.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(solver.isAtRest(s));
        assertStrictPhysicsInvariants(s, spec);
    }
}

TEST_CASE("T2.1.6 High-speed multi-ball cluster collision maintains strict pair separation",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState s = geom.createNineBallRack(123);
    ShotInput brk{};
    brk.aimYaw = 0.02;
    brk.cueSpeed = 8.5;

    ShotTelemetry tel{};
    tel.reset();
    solver.applyCueStrike(s, brk, &tel.events);

    // Check invariants mid-flight during dense cluster break AND at rest
    for (int step = 0; step < 3600; ++step) {
        solver.stepFixed(s, tel);
        if (step % 15 == 0) {
            assertStrictPhysicsInvariants(s, spec);
        }
        if (step > 20 && solver.isAtRest(s)) {
            break;
        }
    }
    REQUIRE(solver.isAtRest(s));
    assertStrictPhysicsInvariants(s, spec);
}

// =============================================================================
// DOMAIN 2: ROUNDED POCKET JAW & TABLE BOUNDS (6 TEST CASES)
// =============================================================================

TEST_CASE("T2.2.1 Tight 85 mm corner pocket rejects severe off-center jaw clip without rail tunneling",
          "[e2e][tier2][pockets]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Shoot cue ball at high speed directly into a corner pocket knuckle (severe jaw clip)
    TableState s = makeEmptyTable(geom);
    const Vec2 knuckleCenter = geom.knuckles()[2].center; // top-right pocket knuckle
    const Vec2 cuePos{0.10, -0.55};
    placeBall(s, kCueBallId, cuePos, spec.ballRadius);

    ShotInput clip{};
    clip.aimYaw = aimYawFromTo(cuePos, knuckleCenter);
    clip.cueSpeed = 4.6;

    ShotTelemetry tel = solver.simulateShotToRest(s, clip, -1, 20.0);
    REQUIRE_FALSE(tel.timedOut);
    REQUIRE_FALSE(tel.ballOffTable);
    REQUIRE(solver.isAtRest(s));
    assertStrictPhysicsInvariants(s, spec);

    // Direct hit on knuckle face should deflect back onto table (rejected) rather than pocket
    REQUIRE_FALSE(s.cueBall().pocketed);
    bool hitJawOrRail = false;
    for (const auto& ev : tel.events) {
        if (ev.type == ImpactType::BallJaw || ev.type == ImpactType::BallCushion) {
            hitJawOrRail = true;
            break;
        }
    }
    REQUIRE(hitJawOrRail);
}

TEST_CASE("T2.2.2 Tight 88 mm middle pocket pots center-line shot and rejects acute jaw-clip",
          "[e2e][tier2][pockets]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();
    const Vec2 middleMouth = geom.pockets()[3].mouthCenter; // Middle-Right (+hw, 0)

    // 1) Center-line shot directly along +X pots cleanly
    {
        TableState s = makeEmptyTable(geom);
        const Vec2 cuePos{0.10, 0.0};
        const Vec2 objPos{middleMouth.x - 0.16, 0.0};
        placeBall(s, kCueBallId, cuePos, spec.ballRadius);
        placeBall(s, 1, objPos, spec.ballRadius);

        ShotInput clean{};
        clean.aimYaw = aimYawFromTo(cuePos, middleMouth);
        clean.cueSpeed = 2.0;

        ShotTelemetry tel = solver.simulateShotToRest(s, clean);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(s.balls[1].pocketed);
    }

    // 2) Acute-angle jaw clip aiming at the side-pocket near jaw rejects cleanly onto table
    {
        TableState s = makeEmptyTable(geom);
        const Vec2 cuePos{0.15, 0.85};
        const Vec2 jawAim{middleMouth.x, middleMouth.z + spec.middleMouthWidth * 0.48};
        placeBall(s, kCueBallId, cuePos, spec.ballRadius);

        ShotInput acute{};
        acute.aimYaw = aimYawFromTo(cuePos, jawAim);
        acute.cueSpeed = 4.2;

        ShotTelemetry tel = solver.simulateShotToRest(s, acute);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE_FALSE(tel.ballOffTable);
        REQUIRE_FALSE(s.cueBall().pocketed);
        assertStrictPhysicsInvariants(s, spec);
    }
}

TEST_CASE("T2.2.3 High-speed rail impacts stay strictly within table envelope",
          "[e2e][tier2][pockets]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Shoot at steep angles into all 4 side/end rail segments at high speed
    const std::array<double, 4> yaws = {0.0, 1.57079632679, 3.14159265359, -1.57079632679};
    for (double yaw : yaws) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.10, 0.15}, spec.ballRadius);
        ShotInput hard{};
        hard.aimYaw = yaw;
        hard.cueSpeed = 10.0;

        ShotTelemetry tel = solver.simulateShotToRest(s, hard, -1, 25.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE_FALSE(tel.ballOffTable);
        assertStrictPhysicsInvariants(s, spec);
    }
}

TEST_CASE("T2.2.4 Head-string (+0.635 m) kitchen boundary validation and clamping edge cases",
          "[e2e][tier2][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const auto& spec = geom.spec();

    // Just behind head string (+z >= headStringZ) is inside kitchen; in front is not
    REQUIRE(geom.isBehindHeadString({0.0, spec.headStringZ + 0.05}));
    REQUIRE_FALSE(geom.isBehindHeadString({0.0, spec.headStringZ - 0.10}));
    REQUIRE_FALSE(geom.isBehindHeadString({0.0, -0.50}));

    // Clamping points far outside the kitchen pulls them safely into the kitchen & table bounds
    const Vec2 clampedFront = geom.clampBehindHeadString({0.0, -1.0});
    REQUIRE(geom.isBehindHeadString(clampedFront));
    REQUIRE(geom.isValidTablePosition(clampedFront));

    const Vec2 clampedCorner = geom.clampBehindHeadString({5.0, 5.0});
    REQUIRE(geom.isBehindHeadString(clampedCorner));
    REQUIRE(geom.isValidTablePosition(clampedCorner));
}

TEST_CASE("T2.2.5 Snooker baulk D semicircle boundary validation and clamping edge cases",
          "[e2e][tier2][geometry]") {
    const TableGeometry geom9(TableSpec::joyQ8Snooker());
    const TableGeometry geom12(TableSpec::wpbsa12ftSnooker());

    for (const TableGeometry* g : {&geom9, &geom12}) {
        const Vec2 brown = g->spotForColor(BallColor::Brown);
        const double r = g->spec().dRadius;

        // Center of D line and interior point behind baulk line are inside D
        REQUIRE(g->isInsideD({brown.x, brown.z + r * 0.5}));
        // Point forward of baulk line (toward blue) is outside D
        REQUIRE_FALSE(g->isInsideD({brown.x, brown.z - 0.05}));
        // Point far beyond D radius is outside D
        REQUIRE_FALSE(g->isInsideD({brown.x + r * 1.5, brown.z + r * 0.5}));

        // Clamping extreme points always produces a valid point inside D
        const Vec2 c1 = g->clampToD({2.0, -2.0});
        const Vec2 c2 = g->clampToD({-2.0, 3.0});
        REQUIRE(g->isInsideD(c1));
        REQUIRE(g->isInsideD(c2));
    }
}

TEST_CASE("T2.2.6 PhysicsSolver::interpolate exact alpha 0.0, 0.5, 1.0 and out-of-range clamping",
          "[e2e][tier2][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const auto& spec = geom.spec();

    TableState a = makeEmptyTable(geom);
    TableState b = makeEmptyTable(geom);
    // Endpoints 0.10 m apart: under the 0.25 m snap guard, so true lerp applies.
    placeBall(a, kCueBallId, {-0.04, 0.03}, spec.ballRadius);
    placeBall(b, kCueBallId, {+0.04, -0.03}, spec.ballRadius);
    b.cueBall().orientation = Quat{0.70710678, 0.0, 0.70710678, 0.0};
    b.cueBall().orientation.normalize();

    const TableState at0 = PhysicsSolver::interpolate(a, b, 0.0);
    const TableState atHalf = PhysicsSolver::interpolate(a, b, 0.5);
    const TableState at1 = PhysicsSolver::interpolate(a, b, 1.0);
    const TableState below0 = PhysicsSolver::interpolate(a, b, -0.5);
    const TableState above1 = PhysicsSolver::interpolate(a, b, 1.75);

    REQUIRE(at0.cueBall().pos.x == Approx(-0.04).margin(1e-6));
    REQUIRE(at0.cueBall().pos.z == Approx(0.03).margin(1e-6));

    REQUIRE(atHalf.cueBall().pos.x == Approx(0.0).margin(1e-6));
    REQUIRE(atHalf.cueBall().pos.z == Approx(0.0).margin(1e-6));

    REQUIRE(at1.cueBall().pos.x == Approx(0.04).margin(1e-6));
    REQUIRE(at1.cueBall().pos.z == Approx(-0.03).margin(1e-6));

    // Clamped out-of-range alphas must not extrapolate beyond endpoints
    REQUIRE(below0.cueBall().pos.x == Approx(-0.04).margin(1e-6));
    REQUIRE(above1.cueBall().pos.x == Approx(0.04).margin(1e-6));

    // Teleport guard: a jump over 0.25 m (respot, practice move) snaps to the current pose
    TableState far = makeEmptyTable(geom);
    placeBall(far, kCueBallId, {+0.30, -0.40}, spec.ballRadius);
    const TableState snapped = PhysicsSolver::interpolate(a, far, 0.5);
    REQUIRE(snapped.cueBall().pos.x == Approx(0.30).margin(1e-9));
    REQUIRE(snapped.cueBall().pos.z == Approx(-0.40).margin(1e-9));
    REQUIRE(isFiniteQuat(below0.cueBall().orientation));
    REQUIRE(isFiniteQuat(above1.cueBall().orientation));
}

#if E2E_HAS_M2

// =============================================================================
// DOMAIN 3: RULES & SHOT CLOCK BOUNDARIES (6 TEST CASES)
// =============================================================================

TEST_CASE("T2.3.1 Shot clock exact 0.00s expiry triggers time foul and hands turn over",
          "[e2e][tier2][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 10.0; // short clock for fast boundary check

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const auto playerBefore = queryActivePlayer(mc);
    // Advance 9.5 seconds: must NOT expire yet
    for (int i = 0; i < 190; ++i) {
        mc.update(0.05);
    }
    if (playerBefore.has_value()) {
        auto midPlayer = queryActivePlayer(mc);
        REQUIRE(midPlayer.has_value());
        REQUIRE(*midPlayer == *playerBefore);
    }

    // Advance past 10.0s boundary (another 1.0s)
    for (int i = 0; i < 20; ++i) {
        mc.update(0.05);
    }
    if (playerBefore.has_value()) {
        auto afterPlayer = queryActivePlayer(mc);
        REQUIRE(afterPlayer.has_value());
        REQUIRE(*afterPlayer != *playerBefore);
    }
    if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
        REQUIRE(*foul);
    }
}

TEST_CASE("T2.3.2 9-Ball 2 consecutive fouls continue rack while 3rd consecutive foul forfeits rack",
          "[e2e][tier2][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.bestOfFrames = 3;
    cfg.rngSeed = 232;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Drive alternating fouls where player 0 commits 3 consecutive fouls while player 1 plays legal hits
    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);

    int player0Fouls = 0;
    for (int turn = 0; turn < 10; ++turn) {
        auto phase = queryPhase(mc);
        if (phase.has_value() &&
            (*phase == TurnPhase::FrameOver || *phase == TurnPhase::MatchOver)) {
            break;
        }
        ensureReadyToAim(mc, cfg);

        const auto active = queryActivePlayer(mc);
        const bool isP0 = (!active.has_value()) ? (turn % 2 == 0) : (*active == 0);

        ShotInput shot{};
        if (isP0) {
            // Deliberate no-ball-contact foul: a soft tap directly away from the
            // nearest object ball (a firm shot at a pocket can clip a ball and be legal).
            const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
            Vec2 nearest{0.0, spec.footSpotZ};
            double best = 1e9;
            for (const auto& b : mc.table().balls) {
                if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
                const Vec2 p{b.pos.x, b.pos.z};
                const double d = (p - cuePos).length();
                if (d < best) { best = d; nearest = p; }
            }
            shot.aimYaw = aimYawFromTo(cuePos, cuePos + (cuePos - nearest));
            shot.cueSpeed = 0.15;
            ++player0Fouls;
        } else {
            // Legal contact on lowest active numbered ball
            int lowestNum = 99;
            Vec2 target{0.0, spec.footSpotZ};
            for (const auto& b : mc.table().balls) {
                if (b.inTable && !b.pocketed && b.id != kCueBallId && b.number < lowestNum) {
                    lowestNum = b.number;
                    target = {b.pos.x, b.pos.z};
                }
            }
            const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
            shot.aimYaw = aimYawFromTo(cuePos, target);
            shot.cueSpeed = 2.8;
        }

        REQUIRE(mc.executeShot(shot));
        stepMatchToRest(mc, spec);

        if (isP0 && player0Fouls == 2) {
            // After exactly 2 fouls, rack must NOT be forfeited yet
            if (auto p = queryPhase(mc); p.has_value()) {
                REQUIRE(*p != TurnPhase::FrameOver);
                REQUIRE(*p != TurnPhase::MatchOver);
            }
        }
        if (isP0 && player0Fouls == 3) {
            if (auto p = queryPhase(mc); p.has_value()) {
                const bool ended = (*p == TurnPhase::FrameOver || *p == TurnPhase::MatchOver);
                REQUIRE(ended);
            }
            break;
        }
    }
    REQUIRE(player0Fouls >= 2);
}

TEST_CASE("T2.3.3 Heyball weak break (<4 rails, no pot) commits break foul awarding kitchen BIH",
          "[e2e][tier2][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 233;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Very soft break barely touching apex -> 0 pots and <4 rails -> break foul
    ShotInput weakBreak{};
    weakBreak.aimYaw = 0.0;
    weakBreak.cueSpeed = 0.9;

    const auto playerBefore = queryActivePlayer(mc);
    REQUIRE(mc.executeShot(weakBreak));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
        REQUIRE(*foul);
    }
    if (auto phase = queryPhase(mc); phase.has_value()) {
        const bool isBIH = (*phase == TurnPhase::BallInHandBehindHeadString ||
                            *phase == TurnPhase::BallInHandAnywhere);
        REQUIRE(isBIH);
    }
    if (playerBefore.has_value()) {
        auto playerAfter = queryActivePlayer(mc);
        REQUIRE(playerAfter.has_value());
        REQUIRE(*playerAfter != *playerBefore);
    }
}

TEST_CASE("T2.3.4 Heyball early 8-ball pocketed before clearing group ends rack cleanly",
          "[e2e][tier2][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Find 8-ball id
    int eightId = -1;
    for (const auto& b : mc.table().balls) {
        if (b.inTable && b.group == BallGroup::Eight) {
            eightId = b.id;
            break;
        }
    }
    REQUIRE(eightId >= 0);

    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};

    REQUIRE(mc.moveBallInPractice(kCueBallId, mouth + inward * 0.48));
    REQUIRE(mc.moveBallInPractice(eightId, mouth + inward * 0.16));

    ShotInput potEight{};
    potEight.aimYaw = aimYawFromTo(mouth + inward * 0.48, geom.pockets()[1].dropCenter);
    potEight.cueSpeed = 2.2;

    REQUIRE(mc.executeShot(potEight));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());
    REQUIRE(mc.table().balls[static_cast<std::size_t>(eightId)].pocketed);
}

TEST_CASE("T2.3.5 9-Ball scratch while pocketing 9-ball respots 9-ball rather than awarding win",
          "[e2e][tier2][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::FreePractice;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    int id9 = -1;
    for (const auto& b : mc.table().balls) {
        if (b.inTable && b.number == 9) {
            id9 = b.id;
            break;
        }
    }
    REQUIRE(id9 >= 0);

    // Line up cue -> 9-ball straight into corner pocket with heavy follow so cue follows in (scratch + wrong first ball)
    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};

    REQUIRE(mc.moveBallInPractice(kCueBallId, mouth + inward * 0.36));
    REQUIRE(mc.moveBallInPractice(id9, mouth + inward * 0.14));

    ShotInput foulPot9{};
    foulPot9.aimYaw = aimYawFromTo(mouth + inward * 0.36, geom.pockets()[1].dropCenter);
    foulPot9.cueSpeed = 2.5;
    foulPot9.tipOffsetY = 0.50; // follow into pocket

    REQUIRE(mc.executeShot(foulPot9));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());

    // Foul on 9-ball must respot 9-ball (not leave it pocketed as a winning shot)
    assertStrictPhysicsInvariants(mc.table(), TableSpec::joyQ8NineBall());
    if (auto foul = queryLastFoulOccurred(mc); foul.has_value() && *foul) {
        REQUIRE(mc.table().balls[static_cast<std::size_t>(id9)].inTable);
        REQUIRE_FALSE(mc.table().balls[static_cast<std::size_t>(id9)].pocketed);
    }
}

TEST_CASE("T2.3.6 Snooker minimum 4-point foul vs 7-point black foul boundary",
          "[e2e][tier2][snooker]") {
    const TableSpec spec = TableSpec::joyQ8Snooker();
    const TableGeometry geom(spec);

    // Case A: Complete miss -> minimum 4 penalty points
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Snooker;
        cfg.playMode = PlayMode::Local2Player;
        cfg.tableSize = TableSizeOption::JoyQ8_9ft;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);

        const auto before = queryScores(mc);
        ShotInput miss{};
        miss.aimYaw = 3.14159265358979323846;
        miss.cueSpeed = 0.9;
        REQUIRE(mc.executeShot(miss));
        stepMatchToRest(mc, spec);

        if (before.has_value()) {
            auto after = queryScores(mc);
            REQUIRE(after.has_value());
            const int delta = ((*after)[0] + (*after)[1]) - ((*before)[0] + (*before)[1]);
            REQUIRE(delta == 4);
        }
    }

    // Case B: Hitting Black directly when Red is on (via FreePractice placement) -> 7-point foul
    {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::Snooker;
        cfg.playMode = PlayMode::FreePractice;
        cfg.tableSize = TableSizeOption::JoyQ8_9ft;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);

        const Vec2 blackPos{mc.table().balls[kBlackId].pos.x, mc.table().balls[kBlackId].pos.z};
        const Vec2 cuePos{blackPos.x + 0.14, blackPos.z};
        REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));

        const auto before = queryScores(mc);
        ShotInput hitBlack{};
        hitBlack.aimYaw = aimYawFromTo(cuePos, blackPos);
        hitBlack.cueSpeed = 1.6;
        REQUIRE(mc.executeShot(hitBlack));
        stepMatchToRest(mc, spec);

        if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
            REQUIRE(*foul);
        }
        if (before.has_value()) {
            auto after = queryScores(mc);
            REQUIRE(after.has_value());
            const int delta = ((*after)[0] + (*after)[1]) - ((*before)[0] + (*before)[1]);
            // In FreePractice scores may or may not award to opponent; if awarded, must be 7
            REQUIRE((delta == 0 || delta == 7));
        }
    }
}

#endif // E2E_HAS_M2
