#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"

#include <cmath>

using namespace snooker;
using Catch::Approx;

namespace {
TableState emptyTableWithCue(const TableGeometry& geom, Vec2 cuePos) {
    TableState s = geom.createStandardRack();
    for (auto& b : s.balls) {
        b.inTable = false;
        b.pocketed = true;
    }
    s.balls[kCueBallId].inTable = true;
    s.balls[kCueBallId].pocketed = false;
    s.balls[kCueBallId].pos = {cuePos.x, geom.spec().ballRadius, cuePos.z};
    s.balls[kCueBallId].vel = {0, 0, 0};
    s.balls[kCueBallId].angVel = {0, 0, 0};
    return s;
}

void placeBall(TableState& s, const TableGeometry& geom, int id, Vec2 pos) {
    s.balls[id].inTable = true;
    s.balls[id].pocketed = false;
    s.balls[id].pos = {pos.x, geom.spec().ballRadius, pos.z};
    s.balls[id].vel = {0, 0, 0};
    s.balls[id].angVel = {0, 0, 0};
}
} // namespace

TEST_CASE("WPBSA Official Table Dimensions and Spots", "[geometry]") {
    TableGeometry geom;
    const auto& spec = geom.spec();

    REQUIRE(spec.playWidth == Approx(1.778));
    REQUIRE(spec.playLength == Approx(3.569));
    REQUIRE(spec.ballRadius * 2.0 == Approx(0.0525));

    // Official spots
    REQUIRE(geom.spotForColor(BallColor::Blue).x == Approx(0.0));
    REQUIRE(geom.spotForColor(BallColor::Blue).z == Approx(0.0));
    REQUIRE(geom.spotForColor(BallColor::Brown).z == Approx(1.0475));
    REQUIRE(geom.spotForColor(BallColor::Yellow).x == Approx(+0.292));
    REQUIRE(geom.spotForColor(BallColor::Green).x == Approx(-0.292));
    REQUIRE(geom.spotForColor(BallColor::Black).z == Approx(-1.4605));

    // D validation
    REQUIRE(geom.isInsideD({0.0, 1.0475}));
    REQUIRE(geom.isInsideD({0.15, 1.20}));
    REQUIRE_FALSE(geom.isInsideD({0.0, 0.90}));  // Above baulk line
    REQUIRE_FALSE(geom.isInsideD({0.35, 1.10})); // Outside D radius

    // Corner & Middle pocket mouth widths match WPBSA tournament specs
    const auto& knuckles = geom.knuckles();
    double cornerDist = (knuckles[0].center - knuckles[1].center).length() - 2.0 * spec.cornerKnuckleRadius;
    REQUIRE(cornerDist == Approx(spec.cornerMouthWidth).margin(0.0005));

    double midDist = (knuckles[4].center - knuckles[5].center).length() - 2.0 * spec.middleKnuckleRadius;
    REQUIRE(midDist == Approx(spec.middleMouthWidth).margin(0.0005));
}

TEST_CASE("Straight screw (backspin) shot reverses cue ball after head-on impact", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    TableState state = emptyTableWithCue(geom, {0.0, 0.40});
    placeBall(state, geom, kFirstRedId, {0.0, 0.0});

    ShotInput shot{};
    shot.aimYaw = 0.0;        // Straight toward -Z
    shot.cueSpeed = 2.6;
    shot.tipOffsetY = -0.65;  // Strong screw / draw

    auto telemetry = solver.simulateShotToRest(state, shot);
    REQUIRE(telemetry.firstHitBallId == kFirstRedId);
    // Red should travel forward (-Z), cue ball should draw backward past its impact point (z > 0.15)
    REQUIRE(state.balls[kFirstRedId].pos.z < -0.5);
    REQUIRE(state.cueBall().pos.z > 0.20);
}

TEST_CASE("Topspin (follow) shot carries cue ball forward past impact point", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    TableState state = emptyTableWithCue(geom, {0.0, 0.40});
    placeBall(state, geom, kFirstRedId, {0.0, 0.0});

    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.cueSpeed = 2.2;
    shot.tipOffsetY = +0.65; // Strong follow / topspin

    solver.simulateShotToRest(state, shot);
    REQUIRE(state.cueBall().pos.z < -0.25);
}

TEST_CASE("Sidespin produces running/check side rebound off top cushion", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    // Hit top cushion straight-on with right-hand side (+tipOffsetX)
    TableState rightSide = emptyTableWithCue(geom, {0.0, -1.0});
    ShotInput shotR{};
    shotR.aimYaw = 0.0;
    shotR.cueSpeed = 2.5;
    shotR.tipOffsetX = +0.65;
    solver.simulateShotToRest(rightSide, shotR);

    // Hit top cushion straight-on with left-hand side (-tipOffsetX)
    TableState leftSide = emptyTableWithCue(geom, {0.0, -1.0});
    ShotInput shotL{};
    shotL.aimYaw = 0.0;
    shotL.cueSpeed = 2.5;
    shotL.tipOffsetX = -0.65;
    solver.simulateShotToRest(leftSide, shotL);

    // Right side rebounds to the right (+X), left side rebounds to the left (-X)
    REQUIRE(rightSide.cueBall().pos.x > 0.10);
    REQUIRE(leftSide.cueBall().pos.x < -0.10);
}

TEST_CASE("Spin-induced throw deflects straight-on object ball opposite to cue side", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    // Compensate for squirt by setting direct impact with pure right side
    TableState state = emptyTableWithCue(geom, {0.0, 0.12});
    placeBall(state, geom, kFirstRedId, {0.0, 0.0});
    state.cueBall().vel = {0.0, 0.0, -1.8};
    state.cueBall().angVel = {0.0, +45.0, 0.0}; // Strong right-hand side (CCW from above)

    ShotTelemetry tel{};
    for (int i = 0; i < 6000; ++i) {
        if (!solver.step(state, 0.001, &tel)) break;
    }

    // Right-hand side throws the straight-on object ball slightly to the LEFT (-X)
    REQUIRE(tel.firstHitBallId == kFirstRedId);
    REQUIRE(state.balls[kFirstRedId].pos.x < -0.008);
}

TEST_CASE("Elevated cue with side spin swerves cue ball laterally", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    TableState state = emptyTableWithCue(geom, {0.0, 0.8});
    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.elevationDeg = 35.0;
    shot.cueSpeed = 2.0;
    shot.tipOffsetX = +0.60; // Right side + elevation curves ball back to the RIGHT (+X)

    solver.simulateShotToRest(state, shot);
    REQUIRE(state.cueBall().pos.x > 0.03);
}

TEST_CASE("Full-power 15-red break shot has zero tunneling or overlap", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    TableState state = geom.createStandardRack();
    // Place cue ball lined up into the red pack
    state.cueBall().pos = {0.15, geom.spec().ballRadius, 1.05};

    ShotInput breakShot{};
    breakShot.aimYaw = -0.07; // Aim straight into pack
    breakShot.cueSpeed = 5.5; // Powerful break
    breakShot.tipOffsetY = 0.2;

    auto tel = solver.simulateShotToRest(state, breakShot);
    REQUIRE(tel.firstHitBallId != -1);

    const double minDist = 2.0 * geom.spec().ballRadius - 0.001;
    for (int i = 0; i < kMaxBalls; ++i) {
        const auto& a = state.balls[i];
        if (!a.inTable || a.pocketed) continue;
        // Must stay inside table cushion bounds
        REQUIRE(std::abs(a.pos.x) <= geom.spec().halfWidth() + 0.01);
        REQUIRE(std::abs(a.pos.z) <= geom.spec().halfLength() + 0.01);
        for (int j = i + 1; j < kMaxBalls; ++j) {
            const auto& b = state.balls[j];
            if (!b.inTable || b.pocketed) continue;
            double dx = a.pos.x - b.pos.x;
            double dz = a.pos.z - b.pos.z;
            REQUIRE(std::sqrt(dx * dx + dz * dz) >= minDist);
        }
    }
}

TEST_CASE("Auto cue elevation raises cue when tight to cushion or behind blocking ball", "[geometry]") {
    TableGeometry geom;

    // Cue ball tight on the right cushion, aiming straight left (butt over right cushion)
    TableState nearRail = emptyTableWithCue(geom, {geom.spec().halfWidth() - geom.spec().ballRadius - 0.002, 0.0});
    double elev = geom.computeMinCueElevationDeg(nearRail, -3.1415926535 / 2.0); // Aiming -X
    REQUIRE(elev > 5.0);

    // Cue ball unobstructed in open center
    TableState openCenter = emptyTableWithCue(geom, {0.0, 0.0});
    REQUIRE(geom.computeMinCueElevationDeg(openCenter, 0.0) == Approx(0.0));
}

TEST_CASE("Center-pocket pot drops cleanly into top-right corner pocket", "[physics]") {
    TableGeometry geom;
    PhysicsSolver solver(geom);

    // Place a red lined up directly into Top-Right corner pocket (+hw, -hl)
    const Vec2 pocketMouth = geom.pockets()[1].mouthCenter;
    TableState state = emptyTableWithCue(geom, {0.40, -1.25});
    placeBall(state, geom, kFirstRedId, {0.65, -1.55});

    Vec2 toRed{0.65 - 0.40, -1.55 - (-1.25)};
    (void)pocketMouth;
    // Actually align cue -> red -> corner pocket drop center exactly along 45 deg diagonal
    const Vec2 drop = geom.pockets()[1].dropCenter;
    Vec2 diag = Vec2{-1.0, +1.0}.normalized();
    Vec2 redPos = drop + diag * 0.25;
    Vec2 cuePos = drop + diag * 0.60;
    state = emptyTableWithCue(geom, cuePos);
    placeBall(state, geom, kFirstRedId, redPos);

    Vec2 aim = (redPos - cuePos).normalized();
    ShotInput shot{};
    shot.aimYaw = std::atan2(aim.x, -aim.z);
    shot.cueSpeed = 1.6;

    auto tel = solver.simulateShotToRest(state, shot);
    REQUIRE(state.balls[kFirstRedId].pocketed);
    REQUIRE(state.balls[kFirstRedId].pocketIndex == 1);
    REQUIRE_FALSE(tel.cueBallPocketed);
}
