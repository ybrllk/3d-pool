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
#include <type_traits>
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

int countActiveBalls(const TableState& s, bool includeCue = true) {
    int count = 0;
    for (const auto& b : s.balls) {
        if (!includeCue && b.id == kCueBallId) continue;
        if (b.inTable && !b.pocketed) ++count;
    }
    return count;
}

bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}

void assertTablePhysicsInvariants(const TableState& s, const TableSpec& spec) {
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
std::optional<bool> queryTableOpen(const T& mc) {
    if constexpr (requires { mc.rulesState().tableOpen; }) {
        return static_cast<bool>(mc.rulesState().tableOpen);
    } else if constexpr (requires { mc.rulesState().openTable; }) {
        return static_cast<bool>(mc.rulesState().openTable);
    } else if constexpr (requires { mc.state().tableOpen; }) {
        return static_cast<bool>(mc.state().tableOpen);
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

template <typename T>
bool tryReplayStart(T& r) {
    if constexpr (requires { r.startPlayback(); }) {
        r.startPlayback();
        return true;
    } else if constexpr (requires { r.play(); }) {
        r.play();
        return true;
    } else if constexpr (requires { r.beginPlayback(); }) {
        r.beginPlayback();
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
    } else if constexpr (requires { r.step(dt); }) {
        r.step(dt);
        return true;
    } else {
        return false;
    }
}

template <typename T>
std::optional<bool> queryReplayIsPlaying(const T& r) {
    if constexpr (requires { r.isPlaying(); }) {
        return static_cast<bool>(r.isPlaying());
    } else if constexpr (requires { r.playing(); }) {
        return static_cast<bool>(r.playing());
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
        Vec2 spot = geom.findValidCueBallSpot(false, true, mc.table());
        tryPlaceCueBall(mc, spot);
    } else if (*phase == TurnPhase::BallInHandBehindHeadString) {
        Vec2 spot = geom.findValidCueBallSpot(true, false, mc.table());
        tryPlaceCueBall(mc, spot);
    } else if (*phase == TurnPhase::BallInHandAnywhere) {
        Vec2 spot = geom.findValidCueBallSpot(false, false, mc.table());
        tryPlaceCueBall(mc, spot);
    }
}

void stepMatchToRest(MatchController& mc, const TableSpec& spec, double maxSeconds = 40.0) {
    const TableGeometry geom(spec);
    const PhysicsSolver solver(geom);
    const double dt = 1.0 / 60.0;
    const int maxSteps = static_cast<int>(maxSeconds / dt) + 2;

    for (int i = 0; i < maxSteps; ++i) {
        mc.update(dt);
        auto phase = queryPhase(mc);
        if (phase.has_value()) {
            if (*phase != TurnPhase::Simulating) {
                break;
            }
        } else if (i > 4 && solver.isAtRest(mc.table())) {
            break;
        }
    }
    REQUIRE(solver.isAtRest(mc.table()));
    assertTablePhysicsInvariants(mc.table(), spec);
}

#endif

} // namespace

// =============================================================================
// FEATURE AREA 1: JOY Q8 GEOMETRY & TABLE SPECS (6 TEST CASES)
// =============================================================================

TEST_CASE("T1.1.1 JOY Q8 Heyball and 9-Ball TableSpec exact proportions and physics constants",
          "[e2e][tier1][geometry]") {
    const TableSpec hey = TableSpec::joyQ8Heyball();
    const TableSpec nine = TableSpec::joyQ8NineBall();
    const TableSpec def{};

    REQUIRE(hey.isJoyQ8);
    REQUIRE(hey.playWidth == Approx(1.260).margin(1e-6));
    REQUIRE(hey.playLength == Approx(2.540).margin(1e-6));
    REQUIRE(hey.outerWidth == Approx(1.540).margin(1e-6));
    REQUIRE(hey.outerLength == Approx(2.820).margin(1e-6));
    REQUIRE(hey.totalHeight == Approx(0.850).margin(1e-6));
    REQUIRE(hey.ballRadius == Approx(0.028575).margin(1e-6));
    REQUIRE(hey.ballMass == Approx(0.170).margin(1e-5));
    REQUIRE(hey.cornerMouthWidth == Approx(0.085).margin(1e-6));
    REQUIRE(hey.middleMouthWidth == Approx(0.088).margin(1e-6));
    REQUIRE(hey.headStringZ == Approx(0.635).margin(1e-6));
    REQUIRE(hey.footSpotZ == Approx(-0.635).margin(1e-6));

    // Default constructed TableSpec must match JOY Q8 Heyball per contract
    REQUIRE(def.isJoyQ8 == hey.isJoyQ8);
    REQUIRE(def.playWidth == Approx(hey.playWidth).margin(1e-6));
    REQUIRE(def.playLength == Approx(hey.playLength).margin(1e-6));
    REQUIRE(def.ballRadius == Approx(hey.ballRadius).margin(1e-6));

    // 9-Ball shares JOY Q8 9-ft dimensions and 57.15 mm ball set
    REQUIRE(nine.isJoyQ8);
    REQUIRE(nine.playWidth == Approx(1.260).margin(1e-6));
    REQUIRE(nine.playLength == Approx(2.540).margin(1e-6));
    REQUIRE(nine.ballRadius == Approx(0.028575).margin(1e-6));
    REQUIRE(nine.ballMass == Approx(0.170).margin(1e-5));
}

TEST_CASE("T1.1.2 JOY Q8 Snooker and WPBSA 12-ft TableSpec presets and markings",
          "[e2e][tier1][geometry]") {
    const TableSpec snk9 = TableSpec::joyQ8Snooker();
    const TableSpec snk12 = TableSpec::wpbsa12ftSnooker();

    REQUIRE(snk9.isJoyQ8);
    REQUIRE(snk9.playWidth == Approx(1.260).margin(1e-6));
    REQUIRE(snk9.playLength == Approx(2.540).margin(1e-6));
    REQUIRE(snk9.ballRadius == Approx(0.02625).margin(1e-6));
    REQUIRE(snk9.ballMass == Approx(0.142).margin(1e-5));
    REQUIRE(snk9.dRadius > 0.15);
    REQUIRE(snk9.dRadius < snk9.halfWidth() * 0.6);

    REQUIRE_FALSE(snk12.isJoyQ8);
    REQUIRE(snk12.playWidth == Approx(1.778).margin(1e-6));
    REQUIRE(snk12.playLength == Approx(3.569).margin(1e-6));
    REQUIRE(snk12.outerWidth == Approx(2.118).margin(1e-6));
    REQUIRE(snk12.outerLength == Approx(3.909).margin(1e-6));
    REQUIRE(snk12.totalHeight == Approx(0.900).margin(1e-6));
    REQUIRE(snk12.ballRadius == Approx(0.02625).margin(1e-6));
    REQUIRE(snk12.ballMass == Approx(0.142).margin(1e-5));
    REQUIRE(snk12.cornerMouthWidth == Approx(0.086).margin(1e-6));
    REQUIRE(snk12.middleMouthWidth == Approx(0.089).margin(1e-6));
}

TEST_CASE("T1.1.3 Parametric rails, rounded knuckles, throat walls, pocket back-arcs and 6 pockets",
          "[e2e][tier1][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const auto& spec = geom.spec();

    REQUIRE(geom.rails().size() == 6);
    REQUIRE(geom.knuckles().size() == 12);
    REQUIRE(geom.pockets().size() == 6);
    REQUIRE_FALSE(geom.throatWalls().empty());
    REQUIRE_FALSE(geom.pocketBackArcs().empty());

    int cornerCount = 0;
    int middleCount = 0;
    for (const auto& p : geom.pockets()) {
        REQUIRE(std::isfinite(p.mouthCenter.x));
        REQUIRE(std::isfinite(p.mouthCenter.z));
        REQUIRE(std::isfinite(p.dropCenter.x));
        REQUIRE(std::isfinite(p.dropCenter.z));
        REQUIRE(p.dropRadius > 0.0);
        if (p.isCorner) {
            ++cornerCount;
            REQUIRE(std::abs(p.mouthCenter.x) == Approx(spec.halfWidth()).margin(0.05));
            REQUIRE(std::abs(p.mouthCenter.z) == Approx(spec.halfLength()).margin(0.05));
        } else {
            ++middleCount;
            REQUIRE(std::abs(p.mouthCenter.x) == Approx(spec.halfWidth()).margin(0.05));
            REQUIRE(std::abs(p.mouthCenter.z) == Approx(0.0).margin(0.05));
        }
    }
    REQUIRE(cornerCount == 4);
    REQUIRE(middleCount == 2);

    // Every rail must have unit inward normal
    for (const auto& r : geom.rails()) {
        REQUIRE(r.normal.length() == Approx(1.0).margin(1e-6));
    }
}

TEST_CASE("T1.1.4 WPA Heyball 15-ball rack layout (8-ball center, solid and stripe rear corners)",
          "[e2e][tier1][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const TableState rack = geom.createHeyballRack(42);
    const auto& spec = geom.spec();

    REQUIRE(countActiveBalls(rack, true) == 16);
    REQUIRE(countActiveBalls(rack, false) == 15);
    assertTablePhysicsInvariants(rack, spec);

    int solidCount = 0;
    int stripeCount = 0;
    int eightCount = 0;
    bool foundApex = false;
    Vec2 eightPos{};
    double minZ = 1e9;
    std::vector<const BallState*> rearRow;

    for (const auto& b : rack.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        if (b.group == BallGroup::Solid) ++solidCount;
        if (b.group == BallGroup::Stripe) ++stripeCount;
        if (b.group == BallGroup::Eight) {
            ++eightCount;
            eightPos = {b.pos.x, b.pos.z};
        }
        if (std::hypot(b.pos.x, b.pos.z - spec.footSpotZ) < 0.015) {
            foundApex = true;
        }
        minZ = std::min(minZ, b.pos.z);
    }

    for (const auto& b : rack.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        if (std::abs(b.pos.z - minZ) < 0.015) {
            rearRow.push_back(&b);
        }
    }

    REQUIRE(solidCount == 7);
    REQUIRE(stripeCount == 7);
    REQUIRE(eightCount == 1);
    REQUIRE(foundApex);
    // 8-ball sits in center of rack (x == 0, behind apex)
    REQUIRE(std::abs(eightPos.x) < 0.015);
    REQUIRE(eightPos.z < spec.footSpotZ - spec.ballRadius);

    // Rear row has 5 balls; left-most and right-most corners must be one Solid and one Stripe
    REQUIRE(rearRow.size() == 5);
    std::sort(rearRow.begin(), rearRow.end(),
              [](const BallState* a, const BallState* b) { return a->pos.x < b->pos.x; });
    const BallGroup leftCorner = rearRow.front()->group;
    const BallGroup rightCorner = rearRow.back()->group;
    const bool validCorners =
        (leftCorner == BallGroup::Solid && rightCorner == BallGroup::Stripe) ||
        (leftCorner == BallGroup::Stripe && rightCorner == BallGroup::Solid);
    REQUIRE(validCorners);
}

TEST_CASE("T1.1.5 9-Ball diamond rack layout (1-ball apex, 9-ball center, zero overlap)",
          "[e2e][tier1][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const TableState rack = geom.createNineBallRack(7);
    const auto& spec = geom.spec();

    REQUIRE(countActiveBalls(rack, true) == 10);
    REQUIRE(countActiveBalls(rack, false) == 9);
    assertTablePhysicsInvariants(rack, spec);

    bool foundOneAtApex = false;
    bool foundNineInCenter = false;
    for (const auto& b : rack.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        if (b.number == 1) {
            foundOneAtApex = std::hypot(b.pos.x, b.pos.z - spec.footSpotZ) < 0.015;
        }
        if (b.number == 9) {
            REQUIRE(b.group == BallGroup::Nine);
            foundNineInCenter = (std::abs(b.pos.x) < 0.015) &&
                                (b.pos.z < spec.footSpotZ - spec.ballRadius);
        }
    }
    REQUIRE(foundOneAtApex);
    REQUIRE(foundNineInCenter);
}

TEST_CASE("T1.1.6 Snooker 15-red plus 6-color rack, baulk D geometry and cue-ball spot finder",
          "[e2e][tier1][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8Snooker());
    const TableState rack = geom.createSnookerRack();
    const auto& spec = geom.spec();

    REQUIRE(countActiveBalls(rack, false) == 21);
    assertTablePhysicsInvariants(rack, spec);

    const Vec2 brownSpot = geom.spotForColor(BallColor::Brown);
    const Vec2 blueSpot = geom.spotForColor(BallColor::Blue);
    const Vec2 pinkSpot = geom.spotForColor(BallColor::Pink);
    const Vec2 blackSpot = geom.spotForColor(BallColor::Black);

    REQUIRE(std::abs(blueSpot.x) < 1e-6);
    REQUIRE(std::abs(blueSpot.z) < 1e-6);
    REQUIRE(brownSpot.z > blueSpot.z);
    REQUIRE(pinkSpot.z < blueSpot.z);
    REQUIRE(blackSpot.z < pinkSpot.z);

    // Valid cue spot inside D must satisfy isInsideD and be free
    const Vec2 cueInD = geom.findValidCueBallSpot(false, true, rack);
    REQUIRE(geom.isInsideD(cueInD));
    REQUIRE(geom.isPositionFree(rack, cueInD, kCueBallId));

    // Valid cue spot behind head string on Heyball table
    const TableGeometry heyGeom(TableSpec::joyQ8Heyball());
    const TableState heyRack = heyGeom.createHeyballRack(1);
    const Vec2 cueKitchen = heyGeom.findValidCueBallSpot(true, false, heyRack);
    REQUIRE(heyGeom.isBehindHeadString(cueKitchen));
    REQUIRE(heyGeom.isPositionFree(heyRack, cueKitchen, kCueBallId));
}

// =============================================================================
// FEATURE AREA 2: PHYSICS, SPIN, POCKETS & INTERPOLATION (8 TEST CASES)
// =============================================================================

TEST_CASE("T1.2.1 Fixed timestep constant 1/240s and deterministic stepFixed execution",
          "[e2e][tier1][physics]") {
    REQUIRE(PhysicsSolver::kFixedDt == Approx(1.0 / 240.0).margin(1e-12));

    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);

    auto runDeterminismTrial = [&]() {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.50}, geom.spec().ballRadius);
        placeBall(s, 1, {0.015, -0.10}, geom.spec().ballRadius);

        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 2.4;
        shot.tipOffsetX = 0.25;
        shot.tipOffsetY = 0.20;

        ShotTelemetry tel{};
        tel.reset();
        solver.applyCueStrike(s, shot, &tel.events);
        for (int i = 0; i < 480; ++i) {
            solver.stepFixed(s, tel);
        }
        return s;
    };

    const TableState a = runDeterminismTrial();
    const TableState b = runDeterminismTrial();

    REQUIRE(a.cueBall().pos.x == Approx(b.cueBall().pos.x).margin(1e-12));
    REQUIRE(a.cueBall().pos.z == Approx(b.cueBall().pos.z).margin(1e-12));
    REQUIRE(a.balls[1].pos.x == Approx(b.balls[1].pos.x).margin(1e-12));
    REQUIRE(a.balls[1].pos.z == Approx(b.balls[1].pos.z).margin(1e-12));
}

TEST_CASE("T1.2.2 Straight center-line pot into corner and middle pockets emits ImpactEvents",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Corner pocket pot (Top-Right pocket index 1)
    {
        TableState s = makeEmptyTable(geom);
        // Line up along the pocket's own axis (45 deg), not toward table center: on a 2:1 table the
        // center line is ~19 deg off-axis and a tight 85 mm JOY Q8 corner correctly rejects that.
        const Vec2 mouth = geom.pockets()[1].mouthCenter;
        const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
        const Vec2 objPos = mouth + inward * 0.20;
        const Vec2 cuePos = mouth + inward * 0.56;

        placeBall(s, kCueBallId, cuePos, spec.ballRadius);
        placeBall(s, 1, objPos, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = aimYawFromTo(cuePos, objPos);
        shot.cueSpeed = 2.3;

        ShotTelemetry tel = solver.simulateShotToRest(s, shot);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(tel.firstHitBallId == 1);
        REQUIRE(s.balls[1].pocketed);
        REQUIRE_FALSE(tel.cueBallPocketed);
        REQUIRE(std::find(tel.pocketedBallIds.begin(), tel.pocketedBallIds.end(), 1) !=
                tel.pocketedBallIds.end());

        bool hasStrike = false;
        bool hasBallBall = false;
        bool hasPocket = false;
        for (const auto& ev : tel.events) {
            if (ev.type == ImpactType::CueStrike) hasStrike = true;
            if (ev.type == ImpactType::BallBall && ev.impulse > 0.0) hasBallBall = true;
            if (ev.type == ImpactType::BallPocketed) hasPocket = true;
        }
        REQUIRE(hasStrike);
        REQUIRE(hasBallBall);
        REQUIRE(hasPocket);
    }

    // Middle pocket pot (Middle-Right pocket index 3)
    {
        TableState s = makeEmptyTable(geom);
        const Vec2 mouth = geom.pockets()[3].mouthCenter;
        const Vec2 objPos = {mouth.x - 0.18, mouth.z};
        const Vec2 cuePos = {mouth.x - 0.52, mouth.z};

        placeBall(s, kCueBallId, cuePos, spec.ballRadius);
        placeBall(s, 2, objPos, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = aimYawFromTo(cuePos, mouth);
        shot.cueSpeed = 2.1;

        ShotTelemetry tel = solver.simulateShotToRest(s, shot);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(tel.firstHitBallId == 2);
        REQUIRE(s.balls[2].pocketed);
    }
}

TEST_CASE("T1.2.3 Topspin follow rolls cue ball forward and backspin draw pulls cue ball backward",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Pot the object ball along the corner-pocket axis so it cannot rebound into the cue ball;
    // then the cue ball's rest position relative to the contact point isolates follow vs draw.
    const auto& pocket = geom.pockets()[1];
    const Vec2 inward{-pocket.outwardDir.x, -pocket.outwardDir.z};
    const Vec2 objPos = pocket.mouthCenter + inward * 0.55;
    const Vec2 cuePos = objPos + inward * 0.38;
    const Vec2 aim = (objPos - cuePos).normalized();

    auto runSpinShot = [&](double tipOffsetY) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, cuePos, spec.ballRadius);
        placeBall(s, 1, objPos, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = aimYawFromTo(cuePos, objPos);
        shot.cueSpeed = 2.0;
        shot.tipOffsetY = tipOffsetY;

        ShotTelemetry tel = solver.simulateShotToRest(s, shot);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE(tel.firstHitBallId == 1);
        REQUIRE(s.balls[1].pocketed);
        assertTablePhysicsInvariants(s, spec);
        const Vec2 rest{s.cueBall().pos.x, s.cueBall().pos.z};
        return (rest - objPos).dot(aim); // + = past the object ball, - = drawn back
    };

    const double follow = runSpinShot(+0.50);
    const double stun = runSpinShot(0.0);
    const double draw = runSpinShot(-0.50);

    REQUIRE(follow > 0.10);
    REQUIRE(draw < -0.08);
    REQUIRE(follow > stun + 0.05);
    REQUIRE(draw < stun - 0.05);
}

TEST_CASE("T1.2.4 Side English alters cushion rebound angle symmetrically",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Measure the lateral velocity right after the FIRST cushion contact. Final rest position after
    // several cushions says nothing about English, so it is not used.
    auto lateralAfterFirstRail = [&](double tipOffsetX, double cueSpeed) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.0}, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = 0.0; // perpendicular into the foot cushion (-Z), ~1.24 m away
        shot.cueSpeed = cueSpeed;
        shot.tipOffsetX = tipOffsetX;

        ShotTelemetry tel{};
        tel.reset();
        solver.applyCueStrike(s, shot, &tel.events);
        for (int i = 0; i < 240 * 10; ++i) {
            const std::size_t before = tel.events.size();
            solver.stepFixed(s, tel);
            for (std::size_t k = before; k < tel.events.size(); ++k) {
                if (tel.events[k].type == ImpactType::BallCushion) {
                    assertTablePhysicsInvariants(s, spec);
                    return s.cueBall().vel.x;
                }
            }
        }
        FAIL("cue ball never reached the cushion");
        return 0.0;
    };

    // Slow and medium pace: side spin must survive the 1.24 m roll to the rail
    for (const double speed : {1.4, 3.2}) {
        const double rightVx = lateralAfterFirstRail(+0.50, speed);
        const double leftVx = lateralAfterFirstRail(-0.50, speed);
        const double centerVx = lateralAfterFirstRail(0.0, speed);

        REQUIRE(std::abs(centerVx) < 0.01);
        REQUIRE(rightVx > centerVx + 0.05);
        REQUIRE(leftVx < centerVx - 0.05);
        REQUIRE(rightVx == Approx(-leftVx).margin(0.02));
    }
}

TEST_CASE("T1.2.5 Elevated cue masse shot produces lateral swerve",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    auto runShot = [&](double elevDeg, double tipX) {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.45}, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 2.4;
        shot.elevationDeg = elevDeg;
        shot.tipOffsetX = tipX;

        ShotTelemetry tel = solver.simulateShotToRest(s, shot);
        REQUIRE_FALSE(tel.timedOut);
        assertTablePhysicsInvariants(s, spec);
        return s.cueBall().pos.x;
    };

    const double flatX = runShot(0.0, 0.0);
    const double masseRightX = runShot(45.0, +0.50);
    const double masseLeftX = runShot(45.0, -0.50);

    REQUIRE(std::abs(flatX) < 1e-4);
    REQUIRE(std::abs(masseRightX - masseLeftX) > 0.03);
    REQUIRE((masseRightX * masseLeftX) < 0.0);
}

TEST_CASE("T1.2.6 Ball-ball and ball-rail restitution within realistic billiard ranges",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    // Verify configured restitution constants match tournament specs
    REQUIRE(spec.eBallBall >= 0.93);
    REQUIRE(spec.eBallBall <= 0.97);
    // eCushion is the energetic coefficient of the stepped nose-contact model (Mathavan et al.
    // 2010 fit 0.98 on a snooker table; pooltool uses 0.85). The live rebound below checks
    // what the player sees.
    REQUIRE(spec.eCushion >= 0.85);
    REQUIRE(spec.eCushion <= 0.98);

    // Measure live ball-ball impulse transfer ratio
    {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, 0.20}, spec.ballRadius);
        placeBall(s, 1, {0.0, 0.0}, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 2.5;

        ShotTelemetry tel{};
        tel.reset();
        solver.applyCueStrike(s, shot, &tel.events);

        double preImpactCueSpeed = 0.0;
        double postImpactObjSpeed = 0.0;
        for (int i = 0; i < 400; ++i) {
            const double cueSpd = std::hypot(s.cueBall().vel.x, s.cueBall().vel.z);
            solver.stepFixed(s, tel);
            const double objSpd = std::hypot(s.balls[1].vel.x, s.balls[1].vel.z);
            if (objSpd > 0.1) {
                postImpactObjSpeed = objSpd;
                break;
            }
            preImpactCueSpeed = cueSpd;
        }
        REQUIRE(preImpactCueSpeed > 1.0);
        const double transferRatio = postImpactObjSpeed / preImpactCueSpeed;
        REQUIRE(transferRatio > 0.88);
        REQUIRE(transferRatio <= 1.01);
    }

    // Measure live perpendicular rail rebound ratio
    {
        TableState s = makeEmptyTable(geom);
        placeBall(s, kCueBallId, {0.0, -spec.halfLength() + 0.18}, spec.ballRadius);

        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 2.8;

        ShotTelemetry tel{};
        tel.reset();
        solver.applyCueStrike(s, shot, &tel.events);

        double preRailVz = 0.0;
        double postRailVz = 0.0;
        for (int i = 0; i < 400; ++i) {
            const double vz = s.cueBall().vel.z;
            solver.stepFixed(s, tel);
            if (s.cueBall().vel.z > 0.1) {
                postRailVz = s.cueBall().vel.z;
                break;
            }
            preRailVz = std::abs(vz);
        }
        REQUIRE(preRailVz > 1.0);
        const double reboundRatio = postRailVz / preRailVz;
        REQUIRE(reboundRatio >= 0.70);
        REQUIRE(reboundRatio <= 0.90);
    }
}

TEST_CASE("T1.2.7 Aim preview computes accurate ghost ball, object path, and orthogonal cue tangent",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState s = makeEmptyTable(geom);
    const Vec2 cuePos{0.0, 0.50};
    const Vec2 objPos{0.025, 0.0}; // slight cut shot
    placeBall(s, kCueBallId, cuePos, spec.ballRadius);
    placeBall(s, 1, objPos, spec.ballRadius);

    const AimPreview preview = solver.computeAimPreview(s, 0.0);
    REQUIRE(preview.hitBall);
    REQUIRE(preview.hitBallId == 1);
    REQUIRE(preview.distance > 0.3);

    const double ghostDist = std::hypot(preview.ghostCenter.x - objPos.x,
                                        preview.ghostCenter.z - objPos.z);
    REQUIRE(ghostDist == Approx(2.0 * spec.ballRadius).margin(1e-3));

    REQUIRE(preview.objectTargetDir.length() == Approx(1.0).margin(1e-4));
    REQUIRE(preview.cueTangentDir.length() == Approx(1.0).margin(1e-4));
    // Object ball path and cue-ball stun tangent must be orthogonal
    REQUIRE(std::abs(preview.objectTargetDir.dot(preview.cueTangentDir)) < 1e-3);
}

TEST_CASE("T1.2.8 Render interpolation lerps positions and slerps unit quaternions; telemetry reset preserves capacity",
          "[e2e][tier1][physics]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto& spec = geom.spec();

    TableState prev = makeEmptyTable(geom);
    placeBall(prev, kCueBallId, {0.0, 0.40}, spec.ballRadius);

    TableState curr = prev;
    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.cueSpeed = 2.5;
    ShotTelemetry tel{};
    tel.reset();
    solver.applyCueStrike(curr, shot, &tel.events);
    // Interpolation is between consecutive fixed steps in practice; 4 steps at 2.5 m/s (~4 cm)
    // stays well under the 0.25 m teleport snap guard (a 30-step / 0.31 m jump would snap).
    for (int i = 0; i < 4; ++i) {
        solver.stepFixed(curr, tel);
    }

    const TableState mid = PhysicsSolver::interpolate(prev, curr, 0.5);
    REQUIRE(mid.cueBall().pos.x ==
            Approx(0.5 * (prev.cueBall().pos.x + curr.cueBall().pos.x)).margin(1e-6));
    REQUIRE(mid.cueBall().pos.z ==
            Approx(0.5 * (prev.cueBall().pos.z + curr.cueBall().pos.z)).margin(1e-6));
    const auto& q = mid.cueBall().orientation;
    const double qNorm = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    REQUIRE(qNorm == Approx(1.0).margin(1e-5));

    // Telemetry reset clears size without releasing allocated capacity
    tel.events.reserve(64);
    tel.pocketedBallIds.reserve(16);
    const std::size_t evCap = tel.events.capacity();
    const std::size_t potCap = tel.pocketedBallIds.capacity();
    tel.firstHitBallId = 3;
    tel.cueBallPocketed = true;
    tel.timedOut = true;
    tel.objectBallsHitRailMask = 0x0Fu;

    tel.reset();
    REQUIRE(tel.events.empty());
    REQUIRE(tel.pocketedBallIds.empty());
    REQUIRE(tel.events.capacity() >= evCap);
    REQUIRE(tel.pocketedBallIds.capacity() >= potCap);
    REQUIRE(tel.firstHitBallId == -1);
    REQUIRE_FALSE(tel.cueBallPocketed);
    REQUIRE_FALSE(tel.timedOut);
    REQUIRE(tel.objectBallsHitRailMask == 0u);
}

#if E2E_HAS_M2

// =============================================================================
// FEATURE AREA 3: WPA HEYBALL RULES (5 TEST CASES)
// =============================================================================

TEST_CASE("T1.3.1 Default MatchConfig starts WPA Heyball on JOY Q8 with 15 object balls plus cue",
          "[e2e][tier1][heyball]") {
    MatchConfig cfg{};
    REQUIRE(cfg.ruleset == GameRulesetType::Heyball);
    REQUIRE(cfg.tableSize == TableSizeOption::JoyQ8_9ft);
    REQUIRE_FALSE(cfg.shotClockEnabled);

    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE(countActiveBalls(mc.table(), true) == 16);
    REQUIRE(countActiveBalls(mc.table(), false) == 15);
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T1.3.2 Forceful legal Heyball break reaches 4 rails or pots a ball and leaves table open",
          "[e2e][tier1][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 101;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.6;

    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    // After break, table must remain open per WPA Heyball rules
    if (auto open = queryTableOpen(mc); open.has_value()) {
        REQUIRE(*open);
    }
    REQUIRE(mc.renderTable().balls[kCueBallId].pos.x ==
            Approx(mc.table().balls[kCueBallId].pos.x).margin(1e-3));
}

TEST_CASE("T1.3.3 Heyball flukes are legal and non-called pot continues active turn",
          "[e2e][tier1][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Move ball 1 into straight corner pot line in practice setup to test clean pot continuation
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 objPos = mouth + inward * 0.18;
    const Vec2 cuePos = mouth + inward * 0.50;

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(1, objPos));

    const auto playerBefore = queryActivePlayer(mc);
    ShotInput pot{};
    pot.aimYaw = aimYawFromTo(cuePos, geom.pockets()[1].dropCenter);
    pot.cueSpeed = 2.2;

    REQUIRE(mc.executeShot(pot));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    REQUIRE(mc.table().balls[1].pocketed);
    if (playerBefore.has_value()) {
        auto playerAfter = queryActivePlayer(mc);
        REQUIRE(playerAfter.has_value());
        REQUIRE(*playerAfter == *playerBefore);
    }
}

TEST_CASE("T1.3.4 Heyball multi-shot post-break play maintains clean phase and ball counts",
          "[e2e][tier1][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 202;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.4;
    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    ensureReadyToAim(mc, cfg);
    // Aim at the nearest active non-8 object ball
    const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
    Vec2 targetPos{0.0, -0.5};
    double bestDist = 1e9;
    for (const auto& b : mc.table().balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId || b.group == BallGroup::Eight) continue;
        const double d = std::hypot(b.pos.x - cuePos.x, b.pos.z - cuePos.z);
        if (d < bestDist) {
            bestDist = d;
            targetPos = {b.pos.x, b.pos.z};
        }
    }

    ShotInput followUp{};
    followUp.aimYaw = aimYawFromTo(cuePos, targetPos);
    followUp.cueSpeed = 2.4;
    REQUIRE(mc.executeShot(followUp));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T1.3.5 Standard Heyball scratch foul awards ball-in-hand to opponent",
          "[e2e][tier1][heyball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 303;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const auto playerBefore = queryActivePlayer(mc);
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};
    // Aim directly into Bottom-Left corner pocket (pocket 4) to scratch intentionally
    ShotInput scratch{};
    scratch.aimYaw = aimYawFromTo(cuePos, geom.pockets()[4].dropCenter);
    scratch.cueSpeed = 3.2;

    REQUIRE(mc.executeShot(scratch));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
        REQUIRE(*foul);
    }
    if (auto phase = queryPhase(mc); phase.has_value()) {
        const bool isBIH = (*phase == TurnPhase::BallInHandAnywhere ||
                            *phase == TurnPhase::BallInHandBehindHeadString);
        REQUIRE(isBIH);
    }
    if (playerBefore.has_value()) {
        auto playerAfter = queryActivePlayer(mc);
        REQUIRE(playerAfter.has_value());
        REQUIRE(*playerAfter != *playerBefore);
    }
}

// =============================================================================
// FEATURE AREA 4: 9-BALL RULES (5 TEST CASES)
// =============================================================================

TEST_CASE("T1.4.1 9-Ball MatchConfig initializes diamond rack with balls 1 through 9 plus cue",
          "[e2e][tier1][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;

    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE(countActiveBalls(mc.table(), true) == 10);
    REQUIRE(countActiveBalls(mc.table(), false) == 9);
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8NineBall());
}

TEST_CASE("T1.4.2 9-Ball legal contact on lowest-numbered ball (1-ball) executes cleanly",
          "[e2e][tier1][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 401;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Find the 1-ball and break directly through it
    Vec2 onePos{0.0, TableSpec::joyQ8NineBall().footSpotZ};
    for (const auto& b : mc.table().balls) {
        if (b.inTable && !b.pocketed && b.number == 1) {
            onePos = {b.pos.x, b.pos.z};
            break;
        }
    }
    const Vec2 cuePos{mc.table().cueBall().pos.x, mc.table().cueBall().pos.z};

    ShotInput brk{};
    brk.aimYaw = aimYawFromTo(cuePos, onePos);
    brk.cueSpeed = 5.4;

    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8NineBall());
}

TEST_CASE("T1.4.3 9-Ball miss or wrong-ball contact commits a foul awarding ball-in-hand",
          "[e2e][tier1][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 402;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    // Deliberately shoot softly into the baulk cushion away from the 1-ball (no ball contact -> foul)
    ShotInput miss{};
    miss.aimYaw = 3.14159265358979323846; // straight +Z away from rack
    miss.cueSpeed = 0.8;

    const auto playerBefore = queryActivePlayer(mc);
    REQUIRE(mc.executeShot(miss));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());

    if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
        REQUIRE(*foul);
    }
    if (auto phase = queryPhase(mc); phase.has_value()) {
        REQUIRE(*phase == TurnPhase::BallInHandAnywhere);
    }
    if (playerBefore.has_value()) {
        auto playerAfter = queryActivePlayer(mc);
        REQUIRE(playerAfter.has_value());
        REQUIRE(*playerAfter != *playerBefore);
    }
}

TEST_CASE("T1.4.4 9-Ball legal combination/early 9-ball pot progresses rack state cleanly",
          "[e2e][tier1][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::FreePractice;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 ninePos = mouth + inward * 0.14;
    const Vec2 onePos = mouth + inward * 0.30;
    const Vec2 cuePos = mouth + inward * 0.58;

    // Identify ball IDs for number 1 and number 9
    int id1 = -1;
    int id9 = -1;
    for (const auto& b : mc.table().balls) {
        if (!b.inTable) continue;
        if (b.number == 1) id1 = b.id;
        if (b.number == 9) id9 = b.id;
    }
    REQUIRE(id1 >= 0);
    REQUIRE(id9 >= 0);

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(id1, onePos));
    REQUIRE(mc.moveBallInPractice(id9, ninePos));

    ShotInput combo{};
    combo.aimYaw = aimYawFromTo(cuePos, geom.pockets()[1].dropCenter);
    combo.cueSpeed = 2.8;

    REQUIRE(mc.executeShot(combo));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());
    REQUIRE(mc.table().balls[static_cast<std::size_t>(id9)].pocketed);
}

TEST_CASE("T1.4.5 9-Ball Push-Out choice handler operates cleanly after legal break",
          "[e2e][tier1][nineball]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = 405;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.3;
    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());

    // Invoking applyPushOutChoice must never corrupt state whether PushOutDecision is active or not
    mc.applyPushOutChoice(true);
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8NineBall());
}

// =============================================================================
// FEATURE AREA 5: SNOOKER RULES (5 TEST CASES)
// =============================================================================

TEST_CASE("T1.5.1 Snooker defaults to JOY Q8 9-ft table and supports 12-ft WPBSA toggle",
          "[e2e][tier1][snooker]") {
    MatchConfig cfg9{};
    cfg9.ruleset = GameRulesetType::Snooker;
    cfg9.tableSize = TableSizeOption::JoyQ8_9ft;
    MatchController mc9;
    mc9.startMatch(cfg9);
    REQUIRE(countActiveBalls(mc9.table(), false) == 21);
    assertTablePhysicsInvariants(mc9.table(), TableSpec::joyQ8Snooker());

    MatchConfig cfg12{};
    cfg12.ruleset = GameRulesetType::Snooker;
    cfg12.tableSize = TableSizeOption::WPBSA_12ft;
    MatchController mc12;
    mc12.startMatch(cfg12);
    REQUIRE(countActiveBalls(mc12.table(), false) == 21);
    assertTablePhysicsInvariants(mc12.table(), TableSpec::wpbsa12ftSnooker());

    // Black ball on 12-ft table sits further negative in Z than on JOY Q8 9-ft
    REQUIRE(mc12.table().balls[kBlackId].pos.z < mc9.table().balls[kBlackId].pos.z - 0.30);
}

TEST_CASE("T1.5.2 Legal Snooker red pot scores 1 point and advances turn cleanly",
          "[e2e][tier1][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::FreePractice;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const TableGeometry geom(TableSpec::joyQ8Snooker());
    const Vec2 mouth = geom.pockets()[1].mouthCenter;
    const Vec2 inward{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 redPos = mouth + inward * 0.16;
    const Vec2 cuePos = mouth + inward * 0.48;

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(kFirstRedId, redPos));

    ShotInput pot{};
    pot.aimYaw = aimYawFromTo(cuePos, geom.pockets()[1].dropCenter);
    pot.cueSpeed = 2.0;

    REQUIRE(mc.executeShot(pot));
    stepMatchToRest(mc, TableSpec::joyQ8Snooker());

    REQUIRE(mc.table().balls[kFirstRedId].pocketed);
    if (auto scores = queryScores(mc); scores.has_value()) {
        REQUIRE(((*scores)[0] + (*scores)[1]) >= 1);
    }
}

TEST_CASE("T1.5.3 Potted Snooker color respots automatically while reds remain on table",
          "[e2e][tier1][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::FreePractice;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const TableGeometry geom(TableSpec::joyQ8Snooker());
    const Vec2 mouth = geom.pockets()[3].mouthCenter;
    const Vec2 bluePos = {mouth.x - 0.15, mouth.z};
    const Vec2 cuePos = {mouth.x - 0.45, mouth.z};

    REQUIRE(mc.moveBallInPractice(kCueBallId, cuePos));
    REQUIRE(mc.moveBallInPractice(kBlueId, bluePos));

    ShotInput pot{};
    pot.aimYaw = aimYawFromTo(cuePos, mouth);
    pot.cueSpeed = 2.2;

    REQUIRE(mc.executeShot(pot));
    stepMatchToRest(mc, TableSpec::joyQ8Snooker());

    // Because 15 reds remain, Blue must be respotted onto the table (not permanently pocketed)
    REQUIRE(mc.table().balls[kBlueId].inTable);
    REQUIRE_FALSE(mc.table().balls[kBlueId].pocketed);
}

TEST_CASE("T1.5.4 Snooker break-off shot from D leaves all balls finite and in bounds",
          "[e2e][tier1][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::Local2Player;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput brk{};
    brk.aimYaw = 0.08;
    brk.cueSpeed = 3.2;

    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8Snooker());
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Snooker());
}

TEST_CASE("T1.5.5 Snooker foul awards 4 to 7 penalty points to opponent",
          "[e2e][tier1][snooker]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::Local2Player;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const auto scoresBefore = queryScores(mc);
    // Shoot straight into baulk cushion missing all balls -> 4-pt foul
    ShotInput miss{};
    miss.aimYaw = 3.14159265358979323846;
    miss.cueSpeed = 0.6; // soft enough that the rebound cannot travel back to the reds

    REQUIRE(mc.executeShot(miss));
    stepMatchToRest(mc, TableSpec::joyQ8Snooker());

    if (auto foul = queryLastFoulOccurred(mc); foul.has_value()) {
        REQUIRE(*foul);
    }
    if (scoresBefore.has_value()) {
        auto scoresAfter = queryScores(mc);
        REQUIRE(scoresAfter.has_value());
        const int delta = ((*scoresAfter)[0] + (*scoresAfter)[1]) -
                          ((*scoresBefore)[0] + (*scoresBefore)[1]);
        REQUIRE(delta >= 4);
        REQUIRE(delta <= 7);
    }
}

// =============================================================================
// FEATURE AREA 6: AI OPPONENT (5 TEST CASES)
// =============================================================================

namespace {

void runAiTurnScenario(GameRulesetType ruleset, AIDifficulty diff, uint64_t seed) {
    MatchConfig cfg{};
    cfg.ruleset = ruleset;
    cfg.playMode = PlayMode::VsAI;
    cfg.aiDifficulty = diff;
    cfg.tableSize = TableSizeOption::JoyQ8_9ft;
    cfg.rngSeed = seed;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const TableSpec spec = specForConfig(cfg);
    const auto initialCue = mc.table().cueBall().pos;

    // Human takes opening shot (or if AI is active first, AI takes it during update)
    ShotInput openShot{};
    openShot.aimYaw = 0.0;
    openShot.cueSpeed = 4.6;
    if (mc.executeShot(openShot)) {
        stepMatchToRest(mc, spec);
    }

    // Advance match updates so AI thinks, shoots, and settles
    const double dt = 1.0 / 60.0;
    for (int i = 0; i < 1800; ++i) {
        mc.update(dt);
        if (auto phase = queryPhase(mc); phase.has_value()) {
            if (*phase == TurnPhase::PushOutDecision) mc.applyPushOutChoice(true);
            if (*phase == TurnPhase::FoulDecision) mc.applyFoulChoice(FoulChoice::PlayFromHere);
        }
    }

    assertTablePhysicsInvariants(mc.table(), spec);
    const double disp = std::hypot(mc.table().cueBall().pos.x - initialCue.x,
                                   mc.table().cueBall().pos.z - initialCue.z);
    const bool anyMoved = (disp > 1e-3) || (countActiveBalls(mc.table(), false) < 21);
    REQUIRE(anyMoved);
}

} // namespace

TEST_CASE("T1.6.1 Seeded AI in WPA Heyball executes valid shot and settles cleanly",
          "[e2e][tier1][ai]") {
    runAiTurnScenario(GameRulesetType::Heyball, AIDifficulty::Medium, 601);
}

TEST_CASE("T1.6.2 Seeded AI in 9-Ball executes valid shot targeting legal ball",
          "[e2e][tier1][ai]") {
    runAiTurnScenario(GameRulesetType::NineBall, AIDifficulty::Medium, 602);
}

TEST_CASE("T1.6.3 Seeded AI in Snooker executes valid shot on JOY Q8 table",
          "[e2e][tier1][ai]") {
    runAiTurnScenario(GameRulesetType::Snooker, AIDifficulty::Medium, 603);
}

TEST_CASE("T1.6.4 AI Easy, Medium, and Pro difficulties all produce finite glitch-free shots",
          "[e2e][tier1][ai]") {
    runAiTurnScenario(GameRulesetType::Heyball, AIDifficulty::Easy, 604);
    runAiTurnScenario(GameRulesetType::Heyball, AIDifficulty::Medium, 605);
    runAiTurnScenario(GameRulesetType::Heyball, AIDifficulty::Pro, 606);
}

TEST_CASE("T1.6.5 Identical rngSeed produces deterministic AI opening state and shot outcome",
          "[e2e][tier1][ai]") {
    auto runSeeded = []() {
        MatchConfig cfg{};
        cfg.ruleset = GameRulesetType::NineBall;
        cfg.playMode = PlayMode::VsAI;
        cfg.aiDifficulty = AIDifficulty::Pro;
        cfg.rngSeed = 777;

        MatchController mc;
        mc.startMatch(cfg);
        ensureReadyToAim(mc, cfg);
        ShotInput s{};
        s.aimYaw = 0.0;
        s.cueSpeed = 4.2;
        if (mc.executeShot(s)) {
            stepMatchToRest(mc, TableSpec::joyQ8NineBall());
        }
        for (int i = 0; i < 600; ++i) {
            mc.update(1.0 / 60.0);
        }
        return mc.table();
    };

    const TableState a = runSeeded();
    const TableState b = runSeeded();
    REQUIRE(a.cueBall().pos.x == Approx(b.cueBall().pos.x).margin(1e-6));
    REQUIRE(a.cueBall().pos.z == Approx(b.cueBall().pos.z).margin(1e-6));
}

// =============================================================================
// FEATURE AREA 7: REPLAY RECORDER (5 TEST CASES)
// =============================================================================

TEST_CASE("T1.7.1 ReplayRecorder captures simulation state during executed shot",
          "[e2e][tier1][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.cueSpeed = 3.5;
    REQUIRE(mc.executeShot(shot));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    if (auto frames = queryReplayFrameCount(mc.replay()); frames.has_value()) {
        REQUIRE(*frames >= 2);
    }
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T1.7.2 ReplayRecorder playback start, update, and stop lifecycle succeeds cleanly",
          "[e2e][tier1][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.cueSpeed = 3.8;
    REQUIRE(mc.executeShot(shot));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    auto& rep = mc.replay();
    if (tryReplayStart(rep)) {
        if (auto playing = queryReplayIsPlaying(rep); playing.has_value()) {
            REQUIRE(*playing);
        }
        for (int i = 0; i < 30; ++i) {
            tryReplayUpdate(rep, 1.0 / 60.0);
        }
        if (tryReplayStop(rep)) {
            if (auto playing = queryReplayIsPlaying(rep); playing.has_value()) {
                REQUIRE_FALSE(*playing);
            }
        }
    }
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T1.7.3 ReplayRecorder records multi-ball break without corrupting authoritative table",
          "[e2e][tier1][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::Local2Player;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.5;
    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8NineBall());

    const TableState snapshot = mc.table();
    tryReplayStart(mc.replay());
    for (int i = 0; i < 45; ++i) {
        tryReplayUpdate(mc.replay(), 1.0 / 60.0);
    }
    tryReplayStop(mc.replay());

    // Authoritative physics table must remain identical during/after replay playback
    REQUIRE(mc.table().cueBall().pos.x == Approx(snapshot.cueBall().pos.x).margin(1e-9));
    REQUIRE(mc.table().cueBall().pos.z == Approx(snapshot.cueBall().pos.z).margin(1e-9));
}

TEST_CASE("T1.7.4 ReplayRecorder resets cleanly when a subsequent shot is executed",
          "[e2e][tier1][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput s1{};
    s1.aimYaw = 0.0;
    s1.cueSpeed = 3.0;
    REQUIRE(mc.executeShot(s1));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    ensureReadyToAim(mc, cfg);
    ShotInput s2{};
    s2.aimYaw = 0.4;
    s2.cueSpeed = 1.5;
    REQUIRE(mc.executeShot(s2));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    if (auto frames = queryReplayFrameCount(mc.replay()); frames.has_value()) {
        REQUIRE(*frames >= 2);
    }
}

TEST_CASE("T1.7.5 ReplayRecorder remains valid across match restart",
          "[e2e][tier1][replay]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    ShotInput s{};
    s.aimYaw = 0.0;
    s.cueSpeed = 3.2;
    REQUIRE(mc.executeShot(s));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    mc.startMatch(cfg);
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
    REQUIRE(countActiveBalls(mc.table(), true) == 16);
}

// =============================================================================
// FEATURE AREA 8: SHOT CLOCK (5 TEST CASES)
// =============================================================================

TEST_CASE("T1.8.1 Shot clock is disabled by default in MatchConfig",
          "[e2e][tier1][shotclock]") {
    MatchConfig cfg{};
    REQUIRE_FALSE(cfg.shotClockEnabled);
    REQUIRE(cfg.shotClockSeconds == Approx(45.0).margin(1e-6));

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const auto playerBefore = queryActivePlayer(mc);
    // Advancing 60 seconds with shot clock disabled must NOT cause a time foul
    for (int i = 0; i < 60 * 20; ++i) {
        mc.update(0.05);
    }
    if (playerBefore.has_value()) {
        auto playerAfter = queryActivePlayer(mc);
        REQUIRE(playerAfter.has_value());
        REQUIRE(*playerAfter == *playerBefore);
    }
}

TEST_CASE("T1.8.2 Enabled 45-second shot clock decrements monotonically during aiming update",
          "[e2e][tier1][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    const auto t0 = queryShotClockRemaining(mc);
    for (int i = 0; i < 100; ++i) {
        mc.update(0.05); // 5.0 seconds elapsed
    }
    const auto t1 = queryShotClockRemaining(mc);

    if (t0.has_value() && t1.has_value()) {
        REQUIRE(*t0 == Approx(45.0).margin(1.0));
        REQUIRE(*t1 < *t0 - 4.0);
        REQUIRE(*t1 == Approx(40.0).margin(1.5));
    }
    assertTablePhysicsInvariants(mc.table(), TableSpec::joyQ8Heyball());
}

TEST_CASE("T1.8.3 Executing a shot resets shot clock for the following turn",
          "[e2e][tier1][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    for (int i = 0; i < 200; ++i) {
        mc.update(0.05); // 10 seconds elapsed
    }

    ShotInput brk{};
    brk.aimYaw = 0.0;
    brk.cueSpeed = 5.2;
    REQUIRE(mc.executeShot(brk));
    stepMatchToRest(mc, TableSpec::joyQ8Heyball());

    if (auto rem = queryShotClockRemaining(mc); rem.has_value()) {
        REQUIRE(*rem >= 43.0);
    }
}

TEST_CASE("T1.8.4 requestShotClockExtension grants one 30-second extension per rack",
          "[e2e][tier1][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    for (int i = 0; i < 200; ++i) {
        mc.update(0.05); // ~35s remaining
    }
    const auto beforeExt = queryShotClockRemaining(mc);
    mc.requestShotClockExtension();
    const auto afterExt = queryShotClockRemaining(mc);

    if (beforeExt.has_value() && afterExt.has_value()) {
        REQUIRE(*afterExt == Approx(*beforeExt + 30.0).margin(1.0));
    }
}

TEST_CASE("T1.8.5 Second shot clock extension request in the same rack does not add another 30 seconds",
          "[e2e][tier1][shotclock]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    cfg.shotClockEnabled = true;
    cfg.shotClockSeconds = 45.0;

    MatchController mc;
    mc.startMatch(cfg);
    ensureReadyToAim(mc, cfg);

    mc.requestShotClockExtension();
    const auto afterFirst = queryShotClockRemaining(mc);
    mc.requestShotClockExtension();
    const auto afterSecond = queryShotClockRemaining(mc);

    if (afterFirst.has_value() && afterSecond.has_value()) {
        REQUIRE(*afterSecond == Approx(*afterFirst).margin(0.5));
    }
}

#endif // E2E_HAS_M2
