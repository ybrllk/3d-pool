#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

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
    s.balls[kCueBallId].orientation = {1, 0, 0, 0};
    s.balls[kCueBallId].pocketIndex = -1;
    s.balls[kCueBallId].dropAnim = 0.0;
    s.balls[kCueBallId].pocketEntryVel = {0, 0, 0};
    return s;
}

void placeBall(TableState& s, const TableGeometry& geom, int id, Vec2 pos) {
    s.balls[id].inTable = true;
    s.balls[id].pocketed = false;
    s.balls[id].pos = {pos.x, geom.spec().ballRadius, pos.z};
    s.balls[id].vel = {0, 0, 0};
    s.balls[id].angVel = {0, 0, 0};
    s.balls[id].orientation = {1, 0, 0, 0};
    s.balls[id].pocketIndex = -1;
    s.balls[id].dropAnim = 0.0;
    s.balls[id].pocketEntryVel = {0, 0, 0};
}

void checkAllFinite(const TableState& state) {
    REQUIRE(std::isfinite(state.simTime));
    for (const auto& b : state.balls) {
        REQUIRE(std::isfinite(b.pos.x));
        REQUIRE(std::isfinite(b.pos.y));
        REQUIRE(std::isfinite(b.pos.z));
        REQUIRE(std::isfinite(b.vel.x));
        REQUIRE(std::isfinite(b.vel.y));
        REQUIRE(std::isfinite(b.vel.z));
        REQUIRE(std::isfinite(b.angVel.x));
        REQUIRE(std::isfinite(b.angVel.y));
        REQUIRE(std::isfinite(b.angVel.z));
        REQUIRE(std::isfinite(b.orientation.w));
        REQUIRE(std::isfinite(b.orientation.x));
        REQUIRE(std::isfinite(b.orientation.y));
        REQUIRE(std::isfinite(b.orientation.z));
        REQUIRE(std::isfinite(b.dropAnim));
    }
}
} // namespace

// ===========================================================================
// Existing WPBSA 12-ft Snooker Physics & Geometry Tests
// ===========================================================================

TEST_CASE("WPBSA Official Table Dimensions and Spots", "[geometry]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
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

TEST_CASE("Heyball table pockets: 85 mm corners, wider 88 mm waist pockets", "[physics][geometry]") {
    const TableSpec spec = TableSpec::joyQ8Heyball();
    CHECK(spec.cornerMouthWidth == Approx(0.085));
    CHECK(spec.middleMouthWidth == Approx(0.088));
    CHECK(spec.middleMouthWidth > spec.cornerMouthWidth); // Chinese tables open the waist pocket wider
    CHECK(spec.playLength == Approx(2.540));
}

TEST_CASE("Straight screw (backspin) shot reverses cue ball after head-on impact", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
    PhysicsSolver solver(geom);

    // Line up straight into Top-Right corner pocket so the red pots cleanly instead of rebounding off top rail
    const Vec2 pk = geom.pockets()[1].mouthCenter;
    const Vec2 inDir{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 redPos = pk + inDir * 0.55;
    const Vec2 cuePos = redPos + inDir * 0.38;

    TableState state = emptyTableWithCue(geom, cuePos);
    placeBall(state, geom, kFirstRedId, redPos);

    const Vec2 aim = (redPos - cuePos).normalized();
    ShotInput shot{};
    shot.aimYaw = std::atan2(aim.x, -aim.z);
    shot.cueSpeed = 2.6;
    shot.tipOffsetY = -0.50; // Strong screw / draw

    auto telemetry = solver.simulateShotToRest(state, shot);
    REQUIRE(telemetry.firstHitBallId == kFirstRedId);
    // Red pots forward into corner pocket; cue ball draws backward behind its impact point
    REQUIRE(state.balls[kFirstRedId].pocketed);
    const Vec2 cueFinal{state.cueBall().pos.x, state.cueBall().pos.z};
    const double signedForward = (cueFinal - redPos).dot(aim);
    REQUIRE(signedForward < -0.25);
}

TEST_CASE("Topspin (follow) shot carries cue ball forward past impact point", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
    PhysicsSolver solver(geom);

    // Line up straight into Top-Right corner pocket so red pots cleanly without rebounding into cue ball
    const Vec2 pk = geom.pockets()[1].mouthCenter;
    const Vec2 inDir{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
    const Vec2 redPos = pk + inDir * 0.75;
    const Vec2 cuePos = redPos + inDir * 0.38;

    TableState state = emptyTableWithCue(geom, cuePos);
    placeBall(state, geom, kFirstRedId, redPos);

    const Vec2 aim = (redPos - cuePos).normalized();
    ShotInput shot{};
    shot.aimYaw = std::atan2(aim.x, -aim.z);
    shot.cueSpeed = 2.0;
    shot.tipOffsetY = +0.50; // Strong follow / topspin

    auto telemetry = solver.simulateShotToRest(state, shot);
    REQUIRE(telemetry.firstHitBallId == kFirstRedId);
    REQUIRE(state.balls[kFirstRedId].pocketed);
    const Vec2 cueFinal{state.cueBall().pos.x, state.cueBall().pos.z};
    const double signedForward = (cueFinal - redPos).dot(aim);
    REQUIRE(signedForward > 0.25);
}

TEST_CASE("Sidespin produces running/check side rebound off top cushion", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
    PhysicsSolver solver(geom);

    // Hit top cushion straight-on with right-hand side (+tipOffsetX)
    TableState rightSide = emptyTableWithCue(geom, {0.0, -1.0});
    ShotInput shotR{};
    shotR.aimYaw = 0.0;
    shotR.cueSpeed = 2.5;
    shotR.tipOffsetX = +0.50;
    solver.simulateShotToRest(rightSide, shotR);

    // Hit top cushion straight-on with left-hand side (-tipOffsetX)
    TableState leftSide = emptyTableWithCue(geom, {0.0, -1.0});
    ShotInput shotL{};
    shotL.aimYaw = 0.0;
    shotL.cueSpeed = 2.5;
    shotL.tipOffsetX = -0.50;
    solver.simulateShotToRest(leftSide, shotL);

    // Right side rebounds to the right (+X), left side rebounds to the left (-X)
    REQUIRE(rightSide.cueBall().pos.x > 0.10);
    REQUIRE(leftSide.cueBall().pos.x < -0.10);
}

TEST_CASE("Spin-induced throw deflects straight-on object ball opposite to cue side", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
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
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
    PhysicsSolver solver(geom);

    TableState state = emptyTableWithCue(geom, {0.0, 0.8});
    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.elevationDeg = 35.0;
    shot.cueSpeed = 2.0;
    shot.tipOffsetX = +0.50; // Right side + elevation curves ball back to the RIGHT (+X)

    solver.simulateShotToRest(state, shot);
    REQUIRE(state.cueBall().pos.x > 0.03);
}

TEST_CASE("Full-power 15-red break shot has zero tunneling or overlap", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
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
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());

    // Cue ball tight on the right cushion, aiming straight left (butt over right cushion)
    TableState nearRail = emptyTableWithCue(geom, {geom.spec().halfWidth() - geom.spec().ballRadius - 0.002, 0.0});
    double elev = geom.computeMinCueElevationDeg(nearRail, -3.1415926535 / 2.0); // Aiming -X
    REQUIRE(elev > 5.0);

    // Cue ball unobstructed in open center
    TableState openCenter = emptyTableWithCue(geom, {0.0, 0.0});
    REQUIRE(geom.computeMinCueElevationDeg(openCenter, 0.0) == Approx(0.0));
}

TEST_CASE("Center-pocket pot drops cleanly into top-right corner pocket", "[physics]") {
    TableGeometry geom(TableSpec::wpbsa12ftSnooker());
    PhysicsSolver solver(geom);

    // Align cue -> red -> corner pocket drop center exactly along 45 deg diagonal
    const Vec2 drop = geom.pockets()[1].dropCenter;
    Vec2 diag = Vec2{-1.0, +1.0}.normalized();
    Vec2 redPos = drop + diag * 0.25;
    Vec2 cuePos = drop + diag * 0.60;
    TableState state = emptyTableWithCue(geom, cuePos);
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

// ===========================================================================
// Milestone M1: JOY Q8 Geometry, Swept TOI CCD, Pockets, Spin, Determinism
// ===========================================================================

TEST_CASE("JOY Q8 9-ft dimensions, non-overlapping pocket jaws on all 4 presets, and racks", "[geometry][joyq8]") {
    TableGeometry geom; // Default = TableSpec::joyQ8Heyball()
    const auto& spec = geom.spec();

    REQUIRE(spec.isJoyQ8);
    REQUIRE(spec.playWidth == Approx(1.260));
    REQUIRE(spec.playLength == Approx(2.540));
    REQUIRE(spec.outerWidth == Approx(1.540));
    REQUIRE(spec.outerLength == Approx(2.820));
    REQUIRE(spec.totalHeight == Approx(0.850));
    REQUIRE(spec.ballRadius * 2.0 == Approx(0.05715));
    REQUIRE(spec.cornerMouthWidth == Approx(0.085));
    REQUIRE(spec.middleMouthWidth == Approx(0.088));
    REQUIRE(spec.headStringZ == Approx(+0.635));
    REQUIRE(spec.footSpotZ == Approx(-0.635));

    REQUIRE(geom.rails().size() == 6);
    REQUIRE(geom.knuckles().size() == 12);
    REQUIRE(geom.throatWalls().size() == 12);
    REQUIRE(geom.pocketBackArcs().size() == 6);
    REQUIRE(geom.pockets().size() == 6);

    // Verify strictly non-overlapping knuckle exclusion circles vs drop circles (+4.0 mm clearance)
    // and cabinet containment across ALL 4 presets!
    const std::array<TableSpec, 5> presets = {{
        TableSpec::joyQ8Heyball(),
        TableSpec::joyQ8NineBall(),
        TableSpec::americanNineFoot(),
        TableSpec::joyQ8Snooker(),
        TableSpec::wpbsa12ftSnooker()
    }};
    for (const auto& preset : presets) {
        TableGeometry g(preset);
        const double R = preset.ballRadius;
        for (int p = 0; p < 6; ++p) {
            const auto& pk = g.pockets()[p];
            const auto& k0 = g.knuckles()[2 * p + 0];
            const auto& k1 = g.knuckles()[2 * p + 1];
            const double mouthGap = (k0.center - k1.center).length() - 2.0 * k0.radius;
            const double expectedW = pk.isCorner ? preset.cornerMouthWidth : preset.middleMouthWidth;
            REQUIRE(mouthGap == Approx(expectedW).margin(1e-5));

            // Shelf: from the mouth line to the hole edge, along the pocket axis (WPA: corner
            // 25-57 mm, side 0-9.5 mm). Corners measure from the line through the knuckle
            // centres; side pockets from the cushion nose line.
            const Vec2 axis = pk.outwardDir;
            const Vec2 kMid = (k0.center + k1.center) * 0.5;
            const double holeEdge = (pk.dropCenter - kMid).dot(axis) - pk.dropRadius;
            if (pk.isCorner) {
                const double d0 = (k0.center - pk.dropCenter).length();
                const double d1 = (k1.center - pk.dropCenter).length();
                const double sumR = (k0.radius + R) + pk.dropRadius;
                REQUIRE(d0 >= sumR + 0.0039);
                REQUIRE(d1 >= sumR + 0.0039);
                CHECK(holeEdge >= 0.025);
                CHECK(holeEdge <= 0.057);
            } else {
                // Knuckle centres sit rk behind the nose line. Pool: WPA 0-9.5 mm. Snooker's big
                // rounded side jaws need a little more room for the jaw facings.
                const double shelf = holeEdge + k0.radius;
                CHECK(shelf >= 0.0);
                CHECK(shelf <= (preset.ballRadius < 0.027 ? 0.020 : 0.0095));
            }
            // Jaw facings run from the knuckle back into the pocket (never inverted) and the
            // back-liner arc meets them
            for (int w = 0; w < 2; ++w) {
                const auto& wall = g.throatWalls()[static_cast<std::size_t>(2 * p + w)];
                CHECK((wall.b - wall.a).dot(axis) > 0.002);
                const auto& arcW = g.pocketBackArcs()[p];
                CHECK((wall.b - arcW.center).length() == Approx(arcW.radius).margin(1e-6));
            }

            // Back-liner arc must be watertight inside drop circle and inside outer cabinet
            const auto& arc = g.pocketBackArcs()[p];
            REQUIRE(arc.radius - R < pk.dropRadius);
            const Vec2 backApex = arc.center + arc.outwardDir * arc.radius;
            REQUIRE(std::abs(backApex.x) <= 0.5 * preset.outerWidth + 1e-4);
            REQUIRE(std::abs(backApex.z) <= 0.5 * preset.outerLength + 1e-4);
        }
    }

    // Verify Heyball rack: 16 active balls, 8-ball at center, 1 solid + 1 stripe on rear corners, apex on footSpotZ
    TableState heyball = geom.createHeyballRack(42);
    int activeHeyball = 0;
    for (int i = 0; i < kMaxBalls; ++i) {
        if (heyball.balls[i].inTable && !heyball.balls[i].pocketed) ++activeHeyball;
    }
    REQUIRE(activeHeyball == 16);
    REQUIRE(geom.isBehindHeadString({heyball.cueBall().pos.x, heyball.cueBall().pos.z}));
    REQUIRE(heyball.balls[8].group == BallGroup::Eight);
    const double spacing = 2.0 * spec.ballRadius + 0.0002;
    const double rowDz = 0.5 * std::sqrt(3.0) * spacing;
    REQUIRE(heyball.balls[8].pos.x == Approx(0.0).margin(1e-6));
    REQUIRE(heyball.balls[8].pos.z == Approx(spec.footSpotZ - 2.0 * rowDz).margin(1e-6));

    // Check rear corners have 1 solid and 1 stripe
    int leftCornerId = -1;
    int rightCornerId = -1;
    const Vec2 leftCornerPos{-2.0 * spacing, spec.footSpotZ - 4.0 * rowDz};
    const Vec2 rightCornerPos{+2.0 * spacing, spec.footSpotZ - 4.0 * rowDz};
    for (int i = 1; i <= 15; ++i) {
        Vec2 p{heyball.balls[i].pos.x, heyball.balls[i].pos.z};
        if ((p - leftCornerPos).length() < 1e-4) leftCornerId = i;
        if ((p - rightCornerPos).length() < 1e-4) rightCornerId = i;
    }
    REQUIRE(leftCornerId != -1);
    REQUIRE(rightCornerId != -1);
    const bool oneSolidOneStripe =
        (heyball.balls[leftCornerId].group == BallGroup::Solid &&
         heyball.balls[rightCornerId].group == BallGroup::Stripe) ||
        (heyball.balls[leftCornerId].group == BallGroup::Stripe &&
         heyball.balls[rightCornerId].group == BallGroup::Solid);
    REQUIRE(oneSolidOneStripe);

    // Verify 9-Ball diamond rack: 10 active balls, 1 at apex, 9 at center
    TableState nineBall = geom.createNineBallRack(42);
    int activeNine = 0;
    for (int i = 0; i < kMaxBalls; ++i) {
        if (nineBall.balls[i].inTable && !nineBall.balls[i].pocketed) ++activeNine;
    }
    REQUIRE(activeNine == 10);
    REQUIRE(nineBall.balls[1].pos.x == Approx(0.0).margin(1e-6));
    REQUIRE(nineBall.balls[1].pos.z == Approx(spec.footSpotZ).margin(1e-6));
    REQUIRE(nineBall.balls[9].group == BallGroup::Nine);
    REQUIRE(nineBall.balls[9].pos.x == Approx(0.0).margin(1e-6));
    REQUIRE(nineBall.balls[9].pos.z == Approx(spec.footSpotZ - 2.0 * rowDz).margin(1e-6));

    // Verify head-string clamp & BIH spot finder
    Vec2 clamped = geom.clampBehindHeadString({5.0, -5.0});
    REQUIRE(geom.isBehindHeadString(clamped));
    Vec2 bihSpot = geom.findValidCueBallSpot(true, false, heyball);
    REQUIRE(geom.isBehindHeadString(bihSpot));
    REQUIRE(geom.isPositionFree(heyball, bihSpot, kCueBallId));
}

TEST_CASE("High-velocity 10 m/s JOY Q8 15-ball break shot has zero tunneling, overlap, or NaN", "[physics][joyq8][ccd]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);

    TableState state = geom.createHeyballRack(1337);
    ShotInput breakShot{};
    breakShot.aimYaw = 0.008; // Tiny asymmetry into apex ball
    breakShot.cueSpeed = 10.0; // Full 10 m/s tournament power break
    breakShot.tipOffsetY = 0.15;

    auto tel = solver.simulateShotToRest(state, breakShot);

    REQUIRE_FALSE(tel.timedOut);
    REQUIRE_FALSE(tel.ballOffTable);
    REQUIRE(tel.firstHitBallId != -1);
    REQUIRE(tel.cushionHitAfterFirstContact);
    REQUIRE(tel.simulatedSeconds > 0.5);
    REQUIRE(tel.simulatedSeconds < 35.0);
    REQUIRE(solver.isAtRest(state));
    checkAllFinite(state);

    const double R = geom.spec().ballRadius;
    const double maxX = geom.spec().halfWidth() - R + 0.001;
    const double maxZ = geom.spec().halfLength() - R + 0.001;
    const double minDist = 2.0 * R - 0.0005;

    for (int i = 0; i < kMaxBalls; ++i) {
        const auto& a = state.balls[i];
        if (!a.inTable || a.pocketed) continue;
        REQUIRE(std::abs(a.pos.x) <= maxX);
        REQUIRE(std::abs(a.pos.z) <= maxZ);
        for (int j = i + 1; j < kMaxBalls; ++j) {
            const auto& b = state.balls[j];
            if (!b.inTable || b.pocketed) continue;
            const double dx = a.pos.x - b.pos.x;
            const double dz = a.pos.z - b.pos.z;
            REQUIRE(std::sqrt(dx * dx + dz * dz) >= minDist);
        }
    }
}

TEST_CASE("Ball-ball elastic conservation and rail-sandwiched cluster separation", "[physics][ccd]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    const double e = geom.spec().eBallBall;

    // Part A: Head-on elastic impulse transfer
    {
        TableState state = emptyTableWithCue(geom, {0.0, 0.25});
        placeBall(state, geom, 1, {0.0, 0.0});
        const double v0 = 3.0;
        state.cueBall().vel = {0.0, 0.0, -v0};
        // Set pure roll so cloth friction is minimal before contact
        state.cueBall().angVel = {-v0 / R, 0.0, 0.0};

        ShotTelemetry tel{};
        // Step just past impact (distance = 0.25 - 2R ~= 0.193 m -> ~0.064 s; run 20 ticks = 0.083 s)
        for (int i = 0; i < 20; ++i) {
            solver.stepFixed(state, tel);
            if (tel.firstHitBallId == 1) break;
        }
        REQUIRE(tel.firstHitBallId == 1);
        const double vObj = -state.balls[1].vel.z;
        const double expectedObj = 0.5 * (1.0 + e) * v0;
        REQUIRE(vObj == Approx(expectedObj).margin(0.08));
    }

    // Part B: 4-ball train pressed tight against top rail struck at 8 m/s
    {
        TableState state = emptyTableWithCue(geom, {0.0, -0.50});
        const double hl = geom.spec().halfLength();
        const double twoR = 2.0 * R;
        // 4 balls stacked tightly from the top cushion (-hl + R) inward along +Z
        for (int k = 0; k < 4; ++k) {
            placeBall(state, geom, k + 1, {0.0, -hl + R + k * (twoR + 0.0001)});
        }

        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 8.0;
        auto tel = solver.simulateShotToRest(state, shot);

        REQUIRE_FALSE(tel.ballOffTable);
        REQUIRE_FALSE(tel.timedOut);
        checkAllFinite(state);

        for (int i = 0; i < kMaxBalls; ++i) {
            const auto& a = state.balls[i];
            if (!a.inTable || a.pocketed) continue;
            REQUIRE(a.pos.z >= -hl + R - 0.0005);
            REQUIRE(std::abs(a.pos.x) <= geom.spec().halfWidth() - R + 0.0005);
            for (int j = i + 1; j < kMaxBalls; ++j) {
                const auto& b = state.balls[j];
                if (!b.inTable || b.pocketed) continue;
                const double dx = a.pos.x - b.pos.x;
                const double dz = a.pos.z - b.pos.z;
                REQUIRE(std::sqrt(dx * dx + dz * dz) >= twoR - 0.0002);
            }
        }
    }
}

TEST_CASE("JOY Q8 rounded pocket jaws pocket center-line shots and reject severe off-center jaw clips", "[physics][joyq8][pockets]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);

    // 1. Corner pocket (85 mm) straight center-line shot -> pots cleanly with preserved entry velocity
    {
        const auto& pk = geom.pockets()[1]; // Top-Right corner
        Vec2 inDir{-pk.outwardDir.x, -pk.outwardDir.z};
        Vec2 objPos = pk.mouthCenter + inDir * 0.28;
        Vec2 cuePos = pk.mouthCenter + inDir * 0.65;
        TableState state = emptyTableWithCue(geom, cuePos);
        placeBall(state, geom, 1, objPos);

        Vec2 aim = (objPos - cuePos).normalized();
        ShotInput shot{};
        shot.aimYaw = std::atan2(aim.x, -aim.z);
        shot.cueSpeed = 2.4;

        auto tel = solver.simulateShotToRest(state, shot);
        REQUIRE(state.balls[1].pocketed);
        REQUIRE(state.balls[1].pocketIndex == 1);
        REQUIRE(state.balls[1].pocketEntryVel.length() > 0.1);
        REQUIRE_FALSE(tel.cueBallPocketed);
    }

    // 2. Side pocket (88 mm) straight center-line shot -> pots cleanly into pocket 3
    {
        const auto& pk = geom.pockets()[3]; // Middle-Right side pocket
        Vec2 inDir{-pk.outwardDir.x, -pk.outwardDir.z}; // (-1, 0)
        Vec2 objPos = pk.mouthCenter + inDir * 0.26;
        Vec2 cuePos = pk.mouthCenter + inDir * 0.62;
        TableState state = emptyTableWithCue(geom, cuePos);
        placeBall(state, geom, 1, objPos);

        Vec2 aim = (objPos - cuePos).normalized();
        ShotInput shot{};
        shot.aimYaw = std::atan2(aim.x, -aim.z);
        shot.cueSpeed = 2.2;

        auto tel = solver.simulateShotToRest(state, shot);
        REQUIRE(state.balls[1].pocketed);
        REQUIRE(state.balls[1].pocketIndex == 3);
        REQUIRE(state.balls[1].pocketEntryVel.length() > 0.1);
        REQUIRE_FALSE(tel.cueBallPocketed);
    }

    // 3. Severe off-center fast jaw clip into corner pocket -> hits jaw, rattles, and rejects onto cloth
    {
        const auto& pk = geom.pockets()[1];
        Vec2 u = pk.outwardDir;
        Vec2 v{-u.z, u.x}; // Transverse pocket axis
        // Offset by +28 mm off pocket centerline so ball clips the rounded knuckle jaw hard
        Vec2 startPos = pk.mouthCenter - u * 0.35 + v * 0.028;
        TableState state = emptyTableWithCue(geom, startPos);
        state.cueBall().vel = {u.x * 4.5, 0.0, u.z * 4.5};

        ShotTelemetry tel{};
        for (int i = 0; i < 4000; ++i) {
            if (!solver.stepFixed(state, &tel)) break;
        }
        bool hadJawHit = std::any_of(tel.events.begin(), tel.events.end(), [](const ImpactEvent& ev) {
            return ev.type == ImpactType::BallJaw;
        });
        REQUIRE(hadJawHit);
        REQUIRE_FALSE(state.cueBall().pocketed);
        REQUIRE(std::abs(state.cueBall().pos.x) <= geom.spec().halfWidth());
        REQUIRE(std::abs(state.cueBall().pos.z) <= geom.spec().halfLength());
    }

    // 4. Severe off-center fast jaw clip into side pocket -> hits jaw, rattles, and rejects onto cloth
    {
        const auto& pk = geom.pockets()[3];
        Vec2 u = pk.outwardDir; // (+1, 0)
        Vec2 v{0.0, 1.0};
        // Severe +35 mm lateral offset clips the rounded 30 mm side knuckle above critical rejection angle
        Vec2 startPos = pk.mouthCenter - u * 0.35 + v * 0.035;
        TableState state = emptyTableWithCue(geom, startPos);
        state.cueBall().vel = {u.x * 4.2, 0.0, u.z * 4.2};

        ShotTelemetry tel{};
        for (int i = 0; i < 4000; ++i) {
            if (!solver.stepFixed(state, &tel)) break;
        }
        bool hadJawHit = std::any_of(tel.events.begin(), tel.events.end(), [](const ImpactEvent& ev) {
            return ev.type == ImpactType::BallJaw;
        });
        REQUIRE(hadJawHit);
        REQUIRE_FALSE(state.cueBall().pocketed);
        REQUIRE(std::abs(state.cueBall().pos.x) <= geom.spec().halfWidth());
        REQUIRE(std::abs(state.cueBall().pos.z) <= geom.spec().halfLength());
    }
}

TEST_CASE("JOY Q8 full spin suite: follow, draw, rail English deflection, throw, swerve, and cushion passivity", "[physics][joyq8][spin]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);

    // Draw reversal (straight into Top-Right corner pocket so object ball pots cleanly)
    {
        const Vec2 pk = geom.pockets()[1].mouthCenter;
        const Vec2 inDir{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
        const Vec2 objPos = pk + inDir * 0.50;
        const Vec2 cuePos = objPos + inDir * 0.35;
        TableState s = emptyTableWithCue(geom, cuePos);
        placeBall(s, geom, 1, objPos);
        const Vec2 aim = (objPos - cuePos).normalized();
        ShotInput shot{};
        shot.aimYaw = std::atan2(aim.x, -aim.z);
        shot.cueSpeed = 2.8;
        shot.tipOffsetY = -0.50;
        solver.simulateShotToRest(s, shot);
        REQUIRE(s.balls[1].pocketed);
        const Vec2 cueFinal{s.cueBall().pos.x, s.cueBall().pos.z};
        REQUIRE((cueFinal - objPos).dot(aim) < -0.25);
    }

    // Follow carry (straight into Top-Right corner pocket so object ball pots cleanly without double-kiss)
    {
        const Vec2 pk = geom.pockets()[1].mouthCenter;
        const Vec2 inDir{-geom.pockets()[1].outwardDir.x, -geom.pockets()[1].outwardDir.z};
        const Vec2 objPos = pk + inDir * 0.65;
        const Vec2 cuePos = objPos + inDir * 0.35;
        TableState s = emptyTableWithCue(geom, cuePos);
        placeBall(s, geom, 1, objPos);
        const Vec2 aim = (objPos - cuePos).normalized();
        ShotInput shot{};
        shot.aimYaw = std::atan2(aim.x, -aim.z);
        shot.cueSpeed = 2.0;
        shot.tipOffsetY = +0.50;
        solver.simulateShotToRest(s, shot);
        REQUIRE(s.balls[1].pocketed);
        const Vec2 cueFinal{s.cueBall().pos.x, s.cueBall().pos.z};
        REQUIRE((cueFinal - objPos).dot(aim) > 0.25);
    }

    // Rail English deflection + energy passivity
    {
        // Lateral velocity right after the FIRST cushion contact (final rest after several
        // cushions does not isolate English).
        auto lateralAfterFirstRail = [&](double tipX) {
            TableState st = emptyTableWithCue(geom, {0.0, -0.75});
            ShotInput sh{};
            sh.aimYaw = 0.0;
            sh.cueSpeed = 2.8;
            sh.tipOffsetX = tipX;
            ShotTelemetry t{};
            t.reset();
            solver.applyCueStrike(st, sh, &t.events);
            for (int i = 0; i < 2400; ++i) {
                const std::size_t before = t.events.size();
                solver.stepFixed(st, t);
                for (std::size_t k = before; k < t.events.size(); ++k)
                    if (t.events[k].type == ImpactType::BallCushion) return st.cueBall().vel.x;
            }
            return 0.0;
        };
        REQUIRE(lateralAfterFirstRail(+0.50) > 0.08);
        REQUIRE(lateralAfterFirstRail(-0.50) < -0.08);

        // Energy passivity on stun cushion rebound
        TableState sPass = emptyTableWithCue(geom, {0.0, -geom.spec().halfLength() + geom.spec().ballRadius + 0.02});
        sPass.cueBall().vel = {0.0, 0.0, -5.0};
        sPass.cueBall().angVel = {0.0, 0.0, 0.0};
        const double m = geom.spec().ballMass;
        const double I = geom.spec().ballInertia();
        const double keBefore = 0.5 * m * sPass.cueBall().vel.lengthSq() +
                                0.5 * I * sPass.cueBall().angVel.lengthSq();
        ShotTelemetry tel{};
        for (int i = 0; i < 4; ++i) solver.stepFixed(sPass, tel);
        REQUIRE(sPass.cueBall().vel.z > 0.0); // Rebounded
        const double keAfter = 0.5 * m * sPass.cueBall().vel.lengthSq() +
                               0.5 * I * sPass.cueBall().angVel.lengthSq();
        REQUIRE(keAfter <= keBefore + 1e-9);
    }

    // Spin-induced throw
    {
        TableState s = emptyTableWithCue(geom, {0.0, 0.14});
        placeBall(s, geom, 1, {0.0, 0.0});
        s.cueBall().vel = {0.0, 0.0, -1.8};
        s.cueBall().angVel = {0.0, +45.0, 0.0};
        ShotTelemetry tel{};
        for (int i = 0; i < 4000; ++i) {
            if (!solver.stepFixed(s, &tel)) break;
        }
        REQUIRE(tel.firstHitBallId == 1);
        REQUIRE(s.balls[1].pos.x < -0.008);
    }

    // Elevated-cue swerve
    {
        TableState s = emptyTableWithCue(geom, {0.0, 0.65});
        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.elevationDeg = 35.0;
        shot.cueSpeed = 2.0;
        shot.tipOffsetX = +0.50;
        solver.simulateShotToRest(s, shot);
        REQUIRE(s.cueBall().pos.x > 0.025);
    }
}

TEST_CASE("Fixed-step 1/240s accumulator produces identical results at 60Hz, 120Hz, and 144Hz", "[physics][determinism]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);

    auto runWithFrameHz = [&](double hz) -> TableState {
        TableState state = geom.createHeyballRack(99);
        ShotInput shot{};
        shot.aimYaw = 0.01;
        shot.cueSpeed = 8.5;
        shot.tipOffsetY = 0.2;

        ShotTelemetry tel{};
        solver.applyCueStrike(state, shot, &tel.events);

        const double frameDt = 1.0 / hz;
        double accum = 0.0;
        for (int frame = 0; frame < static_cast<int>(hz * 20.0); ++frame) {
            accum += frameDt;
            while (accum >= PhysicsSolver::kFixedDt - 1e-12) {
                solver.stepFixed(state, tel);
                accum -= PhysicsSolver::kFixedDt;
            }
            if (state.simTime > 0.1 && solver.isAtRest(state)) break;
        }
        return state;
    };

    TableState s60  = runWithFrameHz(60.0);
    TableState s120 = runWithFrameHz(120.0);
    TableState s144 = runWithFrameHz(144.0);

    for (int i = 0; i < kMaxBalls; ++i) {
        REQUIRE(s60.balls[i].pocketed == s120.balls[i].pocketed);
        REQUIRE(s60.balls[i].pocketed == s144.balls[i].pocketed);
        REQUIRE((s60.balls[i].pos - s120.balls[i].pos).length() < 1e-9);
        REQUIRE((s60.balls[i].pos - s144.balls[i].pos).length() < 1e-9);
    }
}

TEST_CASE("PhysicsSolver::interpolate performs linear position lerp and shortest-arc Quat slerp", "[physics][interpolation]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    TableState prev = emptyTableWithCue(geom, {0.0, 0.0});
    TableState curr = prev;

    prev.simTime = 1.0;
    curr.simTime = 2.0;

    // Smooth ball 0 movement + 90 deg rotation around +Y with negated (antipodal) quaternion sign
    curr.cueBall().pos = {0.10, geom.spec().ballRadius, -0.20};
    curr.cueBall().dropAnim = 0.8;
    Quat q90 = Quat::fromAxisAngle({0.0, 1.0, 0.0}, 3.14159265358979323846 * 0.5);
    curr.cueBall().orientation = {-q90.w, -q90.x, -q90.y, -q90.z}; // Antipodal equivalent

    TableState mid = PhysicsSolver::interpolate(prev, curr, 0.5);
    REQUIRE(mid.simTime == Approx(1.5));
    REQUIRE(mid.cueBall().pos.x == Approx(0.05));
    REQUIRE(mid.cueBall().pos.z == Approx(-0.10));
    REQUIRE(mid.cueBall().dropAnim == Approx(0.4));

    // Midpoint of shortest-arc 90-deg rotation must be 45 deg around +Y (cos(22.5 deg), sin(22.5 deg))
    Quat expected45 = Quat::fromAxisAngle({0.0, 1.0, 0.0}, 3.14159265358979323846 * 0.25);
    double dot = std::abs(mid.cueBall().orientation.w * expected45.w +
                          mid.cueBall().orientation.x * expected45.x +
                          mid.cueBall().orientation.y * expected45.y +
                          mid.cueBall().orientation.z * expected45.z);
    REQUIRE(dot == Approx(1.0).margin(1e-9));

    // Teleport / respot snap guard (> 0.25 m jump snaps to curr instead of lerping across slate)
    placeBall(prev, geom, 1, {0.0, 0.50});
    placeBall(curr, geom, 1, {0.0, -0.50});
    TableState snapped = PhysicsSolver::interpolate(prev, curr, 0.5);
    REQUIRE(snapped.balls[1].pos.z == Approx(-0.50));
}

TEST_CASE("computeAimPreview hits touching ball when aiming into it and clears when aiming away", "[physics][aim]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const double twoR = 2.0 * geom.spec().ballRadius;

    TableState state = emptyTableWithCue(geom, {0.0, 0.0});
    placeBall(state, geom, 1, {0.0, -twoR}); // Exactly touching along -Z

    // Aim straight into touching ball (-Z, aimYaw = 0)
    AimPreview into = solver.computeAimPreview(state, 0.0);
    REQUIRE(into.hitBall);
    REQUIRE(into.hitBallId == 1);
    REQUIRE(into.distance == Approx(0.0).margin(1e-9));

    // Aim directly away (+Z, aimYaw = pi)
    AimPreview away = solver.computeAimPreview(state, 3.14159265358979323846);
    REQUIRE_FALSE(away.hitBall);
    REQUIRE(away.hitCushion);
    REQUIRE(away.distance > 0.5);
}

namespace {
// Object ball 0.6 m out from corner pocket 1 on its bisector, cue ball 0.6 m back from the
// ghost-ball position at the given cut angle. Returns the ghost-ball aim yaw.
double setupCut(TableState& s, const TableGeometry& geom, double cutDeg, Vec2& obPos, Vec2& pocketDir) {
    const double R = geom.spec().ballRadius;
    const auto& P = geom.pockets()[1];
    pocketDir = Vec2{P.outwardDir.x, P.outwardDir.z};
    obPos = P.mouthCenter - pocketDir * 0.6;
    const Vec2 ghost = obPos - pocketDir * (2.0 * R);
    const double a = cutDeg * 3.14159265358979323846 / 180.0;
    const Vec2 cueDir{pocketDir.x * std::cos(a) - pocketDir.z * std::sin(a),
                      pocketDir.x * std::sin(a) + pocketDir.z * std::cos(a)};
    const Vec2 cuePos = ghost - cueDir * 0.6;
    s = emptyTableWithCue(geom, cuePos);
    placeBall(s, geom, 1, obPos);
    const Vec2 aim = (ghost - cuePos).normalized();
    return std::atan2(aim.x, -aim.z);
}

double signedAngle(Vec2 from, Vec2 to) { return std::atan2(from.x * to.z - from.z * to.x, from.dot(to)); }

// Object ball launch direction after the cue ball first reaches it.
Vec2 simulatedObjectDir(const PhysicsSolver& solver, TableState s, const ShotInput& shot) {
    solver.applyCueStrike(s, shot);
    for (int i = 0; i < 240 * 4 && s.balls[1].vel.lengthSq() < 1e-12; ++i) solver.step(s, PhysicsSolver::kFixedDt);
    return Vec2{s.balls[1].vel.x, s.balls[1].vel.z}.normalized();
}
} // namespace

TEST_CASE("Ball-ball friction falls with sliding speed (Alciatore)", "[physics][throw]") {
    const TableSpec s = TableSpec::joyQ8Heyball();
    CHECK(s.muBallBall(0.0) == Approx(0.118).margin(0.002));
    CHECK(s.muBallBall(0.5) == Approx(0.072).margin(0.003));
    CHECK(s.muBallBall(2.0) == Approx(0.022).margin(0.002));
    CHECK(s.muBallBall(5.0) < 0.011);

    // So a stun cut throws less when hit harder
    TableGeometry geom(s);
    PhysicsSolver solver(geom);
    TableState st;
    Vec2 obPos, pocketDir;
    const double yaw = setupCut(st, geom, 30.0, obPos, pocketDir);
    ShotInput slow{};
    slow.aimYaw = yaw;
    slow.cueSpeed = 1.0;
    ShotInput fast = slow;
    fast.cueSpeed = 5.0;
    const double throwSlow = std::fabs(signedAngle(pocketDir, simulatedObjectDir(solver, st, slow)));
    const double throwFast = std::fabs(signedAngle(pocketDir, simulatedObjectDir(solver, st, fast)));
    CHECK(throwSlow > throwFast);
    CHECK(throwFast * 180.0 / 3.14159265358979323846 < 1.5); // ~1 degree on a firm 30-degree cut
}

TEST_CASE("Shot-aware aim preview includes throw and following it pots the ball", "[physics][aim][throw]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    for (double cut : {15.0, 30.0, 45.0}) {
        for (double side : {-0.4, 0.0, 0.4}) {
            CAPTURE(cut, side);
            TableState st;
            Vec2 obPos, pocketDir;
            ShotInput shot{};
            shot.aimYaw = setupCut(st, geom, cut, obPos, pocketDir);
            shot.cueSpeed = 2.5;
            shot.tipOffsetX = side;

            // The preview's object line is the ball's real launch line
            const AimPreview pv = solver.computeAimPreview(st, shot);
            REQUIRE(pv.hitBall);
            REQUIRE(pv.hitBallId == 1);
            const Vec2 real = simulatedObjectDir(solver, st, shot);
            CHECK(std::fabs(signedAngle(pv.objectTargetDir, real)) < 1e-6);
            // The ghost ball touches the object ball where the real cue ball does
            CHECK((pv.ghostCenter - obPos).length() == Approx(2.0 * geom.spec().ballRadius).margin(1e-6));
            {
                TableState t = st;
                solver.applyCueStrike(t, shot);
                Vec2 prev{t.balls[0].pos.x, t.balls[0].pos.z}, prevVel{};
                for (int i = 0; i < 240 * 4 && t.balls[1].vel.lengthSq() < 1e-12; ++i) {
                    prev = {t.balls[0].pos.x, t.balls[0].pos.z};
                    prevVel = {t.balls[0].vel.x, t.balls[0].vel.z};
                    solver.step(t, PhysicsSolver::kFixedDt);
                }
                // On the cue ball's path within the step that made contact
                const Vec2 along = pv.ghostCenter - prev;
                CHECK(along.length() <= prevVel.length() * PhysicsSolver::kFixedDt + 1e-6);
                CHECK(std::fabs(along.x * prevVel.z - along.z * prevVel.x) < 1e-4 * prevVel.length());
            }
            // ... and it differs from the plain ghost-ball line by the throw
            const AimPreview geo = solver.computeAimPreview(st, shot.aimYaw);
            CHECK(std::fabs(signedAngle(geo.objectTargetDir, pv.objectTargetDir)) > 0.002);

            // A player who lines the preview up with the pocket pots the ball
            auto err = [&](double y) {
                ShotInput t = shot;
                t.aimYaw = y;
                const AimPreview p = solver.computeAimPreview(st, t);
                return signedAngle(pocketDir, p.objectTargetDir);
            };
            double y0 = shot.aimYaw - 0.01, y1 = shot.aimYaw + 0.01, e0 = err(y0), e1 = err(y1);
            for (int it = 0; it < 30 && std::fabs(e1) > 1e-8; ++it) {
                const double y2 = y1 - e1 * (y1 - y0) / (e1 - e0);
                y0 = y1;
                e0 = e1;
                y1 = y2;
                e1 = err(y1);
            }
            REQUIRE(std::fabs(e1) < 1e-6);
            TableState run = st;
            ShotInput aimed = shot;
            aimed.aimYaw = y1;
            solver.simulateShotToRest(run, aimed);
            CHECK(run.balls[1].pocketed);
            CHECK(run.balls[1].pocketIndex == 1);
        }
    }
}

TEST_CASE("Shot-aware aim preview stays geometric for a bank shot", "[physics][aim]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    // Aim straight into the side rail with heavy check side: the cue ball comes back toward a ball
    // behind it. The geometric preview finds no ball, and the shot-aware one must not report a hit.
    TableState st = emptyTableWithCue(geom, {0.40, 0.30});
    placeBall(st, geom, 1, {0.40, 0.42});
    ShotInput shot{};
    shot.aimYaw = 3.14159265358979323846 / 2.0; // Toward +x, the right side rail
    shot.cueSpeed = 3.0;
    shot.tipOffsetX = -0.50;
    const AimPreview pv = solver.computeAimPreview(st, shot);
    CHECK_FALSE(pv.hitBall);
    CHECK(pv.hitCushion);
}

TEST_CASE("Shot-aware aim preview falls back to the ghost ball when the cue ball stops short", "[physics][aim]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    TableState st;
    Vec2 obPos, pocketDir;
    ShotInput shot{};
    shot.aimYaw = setupCut(st, geom, 0.0, obPos, pocketDir);
    shot.cueSpeed = 0.15; // Dies long before the object ball
    const AimPreview pv = solver.computeAimPreview(st, shot);
    const AimPreview geo = solver.computeAimPreview(st, shot.aimYaw);
    REQUIRE(pv.hitBall);
    CHECK(pv.ghostCenter.x == Approx(geo.ghostCenter.x));
    CHECK(pv.ghostCenter.z == Approx(geo.ghostCenter.z));
    CHECK(pv.objectTargetDir.x == Approx(geo.objectTargetDir.x));
}

TEST_CASE("ShotTelemetry accurately tracks objectBallsHitRailMask, cushionHitAfterFirstContact, and reset() capacity", "[physics][telemetry]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);

    // 1. Cushion hit BEFORE first ball contact must NOT set cushionHitAfterFirstContact or objectBallsHitRailMask
    {
        TableState state = emptyTableWithCue(geom, {0.0, -0.95});
        ShotInput shot{};
        shot.aimYaw = 0.0; // Hits top cushion, no object balls on table
        shot.cueSpeed = 2.0;
        auto tel = solver.simulateShotToRest(state, shot);
        REQUIRE(tel.firstHitBallId == -1);
        REQUIRE_FALSE(tel.cushionHitAfterFirstContact);
        REQUIRE(tel.objectBallsHitRailMask == 0u);
    }

    // 2. Object ball driven to top rail AFTER first contact sets mask bit (1 << 5) and cushionHitAfterFirstContact
    {
        TableState state = emptyTableWithCue(geom, {0.0, -0.40});
        placeBall(state, geom, 5, {0.0, -0.90});
        ShotInput shot{};
        shot.aimYaw = 0.0;
        shot.cueSpeed = 3.0;
        auto tel = solver.simulateShotToRest(state, shot);

        REQUIRE(tel.firstHitBallId == 5);
        REQUIRE(tel.cushionHitAfterFirstContact);
        REQUIRE((tel.objectBallsHitRailMask & (1u << 5)) != 0u);
        REQUIRE((tel.objectBallsHitRailMask & (1u << kCueBallId)) == 0u);

        // Verify reset() clears entries while retaining allocated vector capacity
        const std::size_t evCap = tel.events.capacity();
        REQUIRE(evCap > 0);
        tel.reset();
        REQUIRE(tel.events.empty());
        REQUIRE(tel.events.capacity() == evCap);
        REQUIRE(tel.firstHitBallId == -1);
        REQUIRE(tel.objectBallsHitRailMask == 0u);
        REQUIRE_FALSE(tel.cushionHitAfterFirstContact);
        REQUIRE(tel.simulatedSeconds == 0.0);
        REQUIRE(tel.duration == 0.0);
        REQUIRE_FALSE(tel.timedOut);
        REQUIRE_FALSE(tel.ballOffTable);
    }
}

namespace {
struct RailBounce {
    double inDeg = 0.0, outDeg = 0.0, rollDeg = 0.0;
    double bounceRatio = 0.0, rollRatio = 0.0;
    bool leftRail = false;
};

// Rolling (or spun) cue ball into the +x side rail at `thetaDeg` from the rail normal.
RailBounce bounceOffSideRail(const TableGeometry& geom, double speed, double thetaDeg, const Vec3& extraSpin = {}) {
    const PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    const double hw = geom.spec().halfWidth();
    const double th = thetaDeg * 3.14159265358979323846 / 180.0;
    TableState st = emptyTableWithCue(geom, {hw - R - 0.03 * std::cos(th), 0.55 + 0.03 * std::sin(th)});
    BallState& c = st.balls[kCueBallId];
    c.vel = Vec3{std::cos(th), 0.0, -std::sin(th)} * speed;
    c.angVel = Vec3{0.0, 1.0, 0.0}.cross(c.vel) * (1.0 / R) + extraSpin;
    ShotTelemetry tel;
    tel.reset();
    RailBounce out{};
    Vec3 pre{};
    int hit = -1;
    for (int i = 0; i < 240 * 2; ++i) {
        const Vec3 vp = st.balls[kCueBallId].vel;
        solver.stepFixed(st, tel);
        const BallState& b = st.balls[kCueBallId];
        if (hit < 0 && vp.x > 0.0 && b.vel.x < 0.0) {
            hit = i;
            pre = vp;
            out.leftRail = true;
            out.inDeg = std::atan2(std::abs(pre.z), pre.x) * 180.0 / 3.14159265358979323846;
            out.outDeg = std::atan2(std::abs(b.vel.z), -b.vel.x) * 180.0 / 3.14159265358979323846;
            out.bounceRatio = std::hypot(b.vel.x, b.vel.z) / std::hypot(pre.x, pre.z);
            continue;
        }
        if (hit >= 0) {
            const double sx = b.vel.x + R * b.angVel.z, sz = b.vel.z - R * b.angVel.x;
            if (std::hypot(sx, sz) < 1e-3 || i - hit > 240) {
                out.rollDeg = std::atan2(std::abs(b.vel.z), -b.vel.x) * 180.0 / 3.14159265358979323846;
                out.rollRatio = std::hypot(b.vel.x, b.vel.z) / std::hypot(pre.x, pre.z);
                break;
            }
        }
    }
    return out;
}
} // namespace

TEST_CASE("Rolling ball comes off a side cushion wider than it went in, like a real rail", "[physics][cushion]") {
    for (const TableSpec& spec : {TableSpec::joyQ8Heyball(), TableSpec::joyQ8Snooker()}) {
        const TableGeometry geom(spec);
        for (double v : {0.5, 1.5}) {
            // Head-on: lively off the rubber, then the old topspin drags it back.
            const RailBounce straight = bounceOffSideRail(geom, v, 0.5);
            REQUIRE(straight.leftRail);
            CHECK(straight.bounceRatio > 0.76);
            CHECK(straight.bounceRatio < 0.93);
            CHECK(straight.rollRatio > 0.45);
            CHECK(straight.rollRatio < 0.65);
            CHECK(straight.rollDeg < 2.0);
            for (double th : {30.0, 45.0, 60.0}) {
                const RailBounce b = bounceOffSideRail(geom, v, th);
                REQUIRE(b.leftRail);
                INFO("v=" << v << " in=" << b.inDeg << " rolling out=" << b.rollDeg);
                // Once rolling again the path is wider than the mirror angle (natural-roll rebound)
                CHECK(b.rollDeg > b.inDeg + 4.0);
                CHECK(b.rollDeg < b.inDeg + 16.0);
                // A shallow ball keeps more speed than a square one
                CHECK(b.rollRatio > straight.rollRatio);
            }
        }
    }
}

TEST_CASE("Cushion impacts always release the ball and never add energy, whatever the spin", "[physics][cushion]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    const double m = geom.spec().ballMass;
    const double I = geom.spec().ballInertia();
    const double hw = geom.spec().halfWidth();
    int cases = 0, rehits = 0;
    for (double v : {0.3, 1.2, 3.0, 6.0})
        for (double th : {0.0, 40.0, 75.0})
            for (double sx : {-80.0, 0.0, 80.0})
                for (double sy : {-60.0, 0.0, 60.0})
                    for (double sz : {-80.0, 0.0, 80.0}) {
                        const double t = th * 3.14159265358979323846 / 180.0;
                        TableState st = emptyTableWithCue(geom, {hw - R - 0.0005, 0.55});
                        BallState& c = st.balls[kCueBallId];
                        c.vel = Vec3{std::cos(t), 0.0, -std::sin(t)} * v;
                        c.angVel = {sx, sy, sz};
                        ShotTelemetry tel;
                        tel.reset();
                        INFO("v=" << v << " th=" << th << " w=(" << sx << "," << sy << "," << sz << ")");
                        bool everAway = false, penetrated = false, gained = false, lifted = false;
                        int railHits = 0;
                        for (int i = 0; i < 120; ++i) {
                            const BallState& a = st.balls[kCueBallId];
                            if (a.pocketed) break;
                            const double e0 = 0.5 * m * a.vel.lengthSq() + 0.5 * I * a.angVel.lengthSq();
                            const std::size_t ev0 = tel.events.size();
                            solver.stepFixed(st, tel);
                            const BallState& b = st.balls[kCueBallId];
                            if (b.pocketed) break;
                            for (std::size_t k = ev0; k < tel.events.size(); ++k)
                                if (tel.events[k].type == ImpactType::BallCushion) ++railHits;
                            const double e1 = 0.5 * m * b.vel.lengthSq() + 0.5 * I * b.angVel.lengthSq();
                            everAway = everAway || b.vel.x < -1e-6;
                            penetrated = penetrated || (std::abs(b.pos.z) < geom.spec().halfLength() - 0.2 && b.pos.x > hw - R + 1e-6);
                            gained = gained || e1 > e0 * 1.0001 + 1e-9;
                            lifted = lifted || std::abs(b.vel.y) > 1e-9;
                        }
                        CHECK(railHits >= 1);
                        CHECK(everAway);   // The rail always sends the ball back out
                        CHECK_FALSE(penetrated);
                        CHECK_FALSE(gained); // Every step is passive, rail hits included
                        CHECK_FALSE(lifted);
                        if (railHits > 1) ++rehits;
                        ++cases;
                    }
    CHECK(cases == 324);
    CHECK(rehits > 0); // Heavy running spin makes some balls hug the rail and hit it again
}

TEST_CASE("Jump shots: a level stroke stays on the slate, an elevated one hops and lands", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    auto maxHop = [&](double elevationDeg, double speed) {
        TableState s = emptyTableWithCue(geom, {0.0, 0.8});
        ShotInput shot{};
        shot.cueSpeed = speed;
        shot.elevationDeg = elevationDeg;
        solver.applyCueStrike(s, shot);
        double hop = 0.0;
        for (int i = 0; i < 240 * 20 && solver.stepFixed(s, nullptr); ++i) hop = std::max(hop, s.cueBall().pos.y - R);
        REQUIRE(solver.isAtRest(s));
        CHECK(s.cueBall().pos.y == Approx(R).margin(1e-12)); // Settled back on the slate
        return hop;
    };
    CHECK(maxHop(0.0, 6.0) == Approx(0.0).margin(1e-12));
    CHECK(maxHop(5.0, 2.0) == Approx(0.0).margin(1e-12)); // Ordinary cueing does not leave the slate
    const double jump = maxHop(45.0, 4.0);
    CHECK(jump > 0.05); // A ball height or more, as with a jump cue
    CHECK(jump < 0.12);
    CHECK(maxHop(55.0, 4.0) > jump); // Steeper cue, higher hop
}

TEST_CASE("Jump shots: a steep stroke clears a blocking ball, a level one hits it", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    for (double elev : {0.0, 55.0}) {
        CAPTURE(elev);
        TableState s = emptyTableWithCue(geom, {0.0, 0.8});
        placeBall(s, geom, 2, {0.0, 0.65}); // 15 cm ahead
        placeBall(s, geom, 1, {0.0, 0.20});
        ShotInput shot{};
        shot.cueSpeed = 4.0;
        shot.elevationDeg = elev;
        const ShotTelemetry tel = solver.simulateShotToRest(s, shot);
        REQUIRE_FALSE(tel.timedOut);
        if (elev > 0.0) {
            CHECK(tel.firstHitBallId == 1);
        } else {
            CHECK(tel.firstHitBallId == 2);
        }
        for (const auto& b : s.balls) {
            if (b.inTable && !b.pocketed) CHECK(b.pos.y == Approx(geom.spec().ballRadius).margin(1e-12));
        }
    }
}

TEST_CASE("Jump shots: a ball that clears the rail leaves the table", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const auto& spec = geom.spec();
    // 20 cm from the right rail, between the diamonds, driven steeply and hard at it
    TableState s = emptyTableWithCue(geom, {spec.halfWidth() - 0.20, -0.40});
    ShotInput shot{};
    shot.aimYaw = 3.14159265358979323846 / 2.0;
    shot.cueSpeed = 7.0;
    shot.elevationDeg = 55.0;
    const ShotTelemetry tel = solver.simulateShotToRest(s, shot);
    CHECK(tel.ballOffTable);
    CHECK_FALSE(tel.timedOut);
}

TEST_CASE("Jump shots: ordinary elevated strokes never leave the slate", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    // Below the jump elevation, even a 10 m/s break or the automatic lift over a rail stays down.
    for (double elev : {10.0, 20.0, 24.0}) {
        for (double speed : {3.0, 10.0}) {
            CAPTURE(elev, speed);
            TableState s = geom.createStandardRack();
            ShotInput shot{};
            shot.cueSpeed = speed;
            shot.elevationDeg = elev;
            solver.applyCueStrike(s, shot);
            CHECK(s.cueBall().vel.y == 0.0);
            for (int i = 0; i < 240 * 3; ++i) {
                solver.stepFixed(s, nullptr);
                for (const auto& b : s.balls)
                    if (b.inTable && !b.pocketed) REQUIRE(b.pos.y == R);
            }
        }
    }
}

TEST_CASE("Jump shots are deterministic", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    auto run = [&]() {
        TableState s = emptyTableWithCue(geom, {0.0, 0.8});
        placeBall(s, geom, 2, {0.0, 0.65});
        placeBall(s, geom, 1, {0.01, 0.20});
        ShotInput shot{};
        shot.cueSpeed = 4.5;
        shot.elevationDeg = 50.0;
        shot.tipOffsetX = 0.2;
        solver.simulateShotToRest(s, shot);
        return s;
    };
    const TableState a = run(), b = run();
    for (int i = 0; i < kMaxBalls; ++i) {
        CHECK(a.balls[i].pos.x == b.balls[i].pos.x);
        CHECK(a.balls[i].pos.y == b.balls[i].pos.y);
        CHECK(a.balls[i].pos.z == b.balls[i].pos.z);
    }
}

TEST_CASE("Jump shots: a ball dropping onto a cushion bounces off it, never through it", "[physics][jump]") {
    TableGeometry geom(TableSpec::joyQ8Heyball());
    PhysicsSolver solver(geom);
    const auto& spec = geom.spec();
    const double R = spec.ballRadius;
    // Underside just above the rail top, falling fast while moving at the right rail
    for (double vy : {-1.0, -2.5}) {
        CAPTURE(vy);
        TableState s = emptyTableWithCue(geom, {spec.halfWidth() - R - 0.03, -0.40});
        s.cueBall().pos.y = R + spec.railTopY + 0.001;
        s.cueBall().vel = {2.5, vy, 0.0};
        ShotTelemetry tel;
        for (int i = 0; i < 240 * 6 && solver.stepFixed(s, &tel); ++i) {}
        const auto& c = s.cueBall();
        CHECK(c.pos.y == Approx(R).margin(1e-12));
        if (!tel.ballOffTable) {
            CHECK(c.pos.x <= spec.halfWidth() - R + 1e-6); // Back in play, not inside the rail
        }
    }
}

// ------------------------------------------------------------------ Pocket sizes & rounded edge
namespace {
// Straight centre-line pot of ball 1 into pocket `p`; returns whether it dropped there.
bool centreLinePot(const TableGeometry& geom, int p, double offset) {
    PhysicsSolver solver(geom);
    const auto& pk = geom.pockets()[p];
    const Vec2 inDir{-pk.outwardDir.x, -pk.outwardDir.z};
    const Vec2 side{-inDir.z, inDir.x};
    const Vec2 objPos = pk.mouthCenter + inDir * 0.30 + side * offset;
    const Vec2 cuePos = objPos + inDir * 0.35;
    TableState state = emptyTableWithCue(geom, cuePos);
    placeBall(state, geom, 1, objPos);
    // Aim the object ball parallel to the centre line (full hit along the line)
    const Vec2 aim = (objPos - cuePos).normalized();
    ShotInput shot{};
    shot.aimYaw = std::atan2(aim.x, -aim.z);
    shot.cueSpeed = 1.6;
    solver.simulateShotToRest(state, shot);
    return state.balls[1].pocketed && state.balls[1].pocketIndex == p;
}
} // namespace

TEST_CASE("American 9-ball has its own table; Chinese games keep theirs", "[geometry][pockets]") {
    const auto at = [](GameRulesetType g, PocketSize p) { return tableSpecFor(g, TableSizeOption::JoyQ8_9ft, p); };
    using enum PocketSize;
    const TableSpec wpa = at(GameRulesetType::NineBall, Standard), club = at(GameRulesetType::NineBall, Club), pro = at(GameRulesetType::NineBall, Pro);
    CHECK(wpa.kind == TableKind::American);
    CHECK(wpa.playWidth == Approx(1.270)); // 50 x 100 in
    CHECK(wpa.playLength == Approx(2.540));
    CHECK(wpa.cornerMouthWidth == Approx(0.1143)); // 4.5 in and 5 in
    CHECK(wpa.middleMouthWidth == Approx(0.1270));
    CHECK(pro.cornerMouthWidth == Approx(0.1016)); // 4 in
    CHECK(pro.cornerMouthWidth < club.cornerMouthWidth);
    CHECK(club.cornerMouthWidth < wpa.cornerMouthWidth);
    for (const TableSpec& s : {wpa, club, pro}) {
        CHECK(s.cornerJawFlareDeg == Approx(-7.0)); // Straight American jaws in every size, never the rounded Chinese cut
        CHECK(s.cornerKnuckleRadius < 0.02);
        CHECK(s.middleMouthWidth > s.cornerMouthWidth);
        const TableGeometry g(s);
        for (const auto& pk : g.pockets()) { // The holes stay inside the cabinet
            CHECK(std::abs(pk.dropCenter.x) + pk.dropRadius < s.outerWidth * 0.5);
            CHECK(std::abs(pk.dropCenter.z) + pk.dropRadius < s.outerLength * 0.5);
        }
    }
    for (const GameRulesetType g : {GameRulesetType::Heyball, GameRulesetType::ChineseNineBall}) {
        CHECK(at(g, Pro).kind == TableKind::Chinese);
        CHECK(at(g, Pro).cornerMouthWidth == Approx(0.085));
    }
    CHECK(tableSpecFor(GameRulesetType::Snooker, tournamentSize(GameRulesetType::Snooker), Pro).playLength == Approx(3.569));
    CHECK(tournamentSize(GameRulesetType::Heyball) == TableSizeOption::JoyQ8_9ft);
}

TEST_CASE("Pocket sizes: Pro keeps the JOY cut, Standard is the WPA pool table", "[geometry][pockets]") {
    const TableSpec pro = tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Pro);
    CHECK(pro.cornerMouthWidth == Approx(0.085));
    CHECK(pro.middleMouthWidth == Approx(0.088));
    CHECK(pro.cornerJawFlareDeg > 0.0);

    const TableSpec std_ = tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard);
    CHECK(std_.cornerMouthWidth == Approx(0.1143)); // 4.5 in
    CHECK(std_.middleMouthWidth == Approx(0.1270)); // 5 in
    CHECK(std_.cornerJawFlareDeg == Approx(-7.0));  // 142 deg corner cut
    CHECK(std_.middleJawFlareDeg == Approx(-14.0)); // 104 deg side cut

    const TableSpec club = tableSpecFor(GameRulesetType::ChineseNineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Club);
    CHECK(club.cornerMouthWidth > pro.cornerMouthWidth);
    CHECK(club.cornerMouthWidth < std_.cornerMouthWidth);

    // Snooker balls are smaller, so the openings scale with them; never below the table's own
    const TableSpec snk = tableSpecFor(GameRulesetType::Snooker, TableSizeOption::WPBSA_12ft, PocketSize::Standard);
    CHECK(snk.cornerMouthWidth == Approx(0.1143 * 0.0525 / 0.05715));
    CHECK(snk.cornerMouthWidth >= TableSpec::wpbsa12ftSnooker().cornerMouthWidth);

    // Every size builds a sane pocket: knuckle gap equals the mouth, the jaws narrow into the
    // throat, and the hole sits behind the mouth line inside the throat.
    for (PocketSize ps : {PocketSize::Club, PocketSize::Standard}) {
        for (GameRulesetType m : {GameRulesetType::Heyball, GameRulesetType::Snooker}) {
            const TableSpec spec = tableSpecFor(m, TableSizeOption::JoyQ8_9ft, ps);
            TableGeometry g(spec);
            for (int p = 0; p < 6; ++p) {
                const auto& pk = g.pockets()[p];
                const auto& k0 = g.knuckles()[2 * p];
                const auto& k1 = g.knuckles()[2 * p + 1];
                const double gap = (k0.center - k1.center).length() - k0.radius - k1.radius;
                CHECK(gap == Approx(pk.isCorner ? spec.cornerMouthWidth : spec.middleMouthWidth).margin(1e-9));
                const Vec2 u{pk.outwardDir.x, pk.outwardDir.z};
                // Shelf from the mouth line (corners) or the cushion nose line (sides) to the hole
                const Vec2 lineAt = pk.isCorner ? pk.mouthCenter : pk.mouthCenter - u * k0.radius;
                const double shelf = (pk.dropCenter - lineAt).dot(u) - pk.dropRadius;
                CHECK(shelf >= 0.0);
                CHECK(shelf <= 0.06);
                for (int w = 0; w < 2; ++w) {
                    const auto& tw = g.throatWalls()[2 * p + w];
                    CHECK((tw.b - tw.a).dot(u) > 0.0); // Runs back into the pocket
                    CHECK(tw.normal.dot(u) < 0.0);     // Faces the table: the throat narrows
                }
                CHECK(g.pocketBackArcs()[p].radius > spec.ballRadius);
            }
        }
    }
}

TEST_CASE("Standard pockets take shots the tight Pro pockets reject", "[physics][pockets]") {
    const TableGeometry pro(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Pro));
    const TableGeometry wpa(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    // Widest miss off the centre line (both sides, 1 mm steps) that still drops
    auto window = [](const TableGeometry& g, int p) {
        double ok = -1.0;
        for (int mm = 0; mm <= 60; ++mm) {
            const double off = 0.001 * mm;
            if (!centreLinePot(g, p, off) || !centreLinePot(g, p, -off)) break;
            ok = off;
        }
        return ok;
    };
    const TableGeometry club(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Club));
    // Measured at 1.6 m/s from 0.30 m (corner/side): Pro 21/26 mm, Club 25/31 mm,
    // Standard 33/41 mm. Each step up must open the window by at least 4 mm.
    for (int p : {1, 3}) {
        const double proWin = window(pro, p), clubWin = window(club, p), wpaWin = window(wpa, p);
        INFO("pocket " << p << ": Pro " << proWin * 1000 << " mm, Club " << clubWin * 1000
                       << " mm, Standard " << wpaWin * 1000 << " mm");
        CHECK(proWin >= 0.015);
        CHECK(clubWin >= proWin + 0.004);
        CHECK(wpaWin >= clubWin + 0.004);
    }
}

TEST_CASE("A ball resting on the rounded pocket edge rolls into the hole", "[physics][pockets]") {
    for (PocketSize ps : {PocketSize::Pro, PocketSize::Club, PocketSize::Standard}) {
        const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, ps));
        PhysicsSolver solver(geom);
        const TableSpec& spec = geom.spec();
        const double rho = spec.pocketEdgeRadius;
        REQUIRE(rho > 0.0);
        // A ball can only rest where the curve is flatter than rolling resistance holds:
        // (5/7) g sin(t) <= muRoll g, under a millimetre from where the curve starts.
        const double holdDepth = (7.0 / 5.0) * spec.muRoll * (spec.ballRadius + rho);
        REQUIRE(holdDepth < 0.001);
        for (int p = 0; p < 6; ++p) {
            const auto& pk = geom.pockets()[p];
            const Vec2 inDir{-pk.outwardDir.x, -pk.outwardDir.z};
            // Centre anywhere over the curve past that: it rolls in by itself, however shallow
            for (double depth : {0.001, 0.002, 0.003, 0.005, 0.008}) {
                INFO("pockets " << pocketSizeName(ps) << ", pocket " << p << ", " << depth * 1000 << " mm onto the curve");
                TableState s = emptyTableWithCue(geom, {0.0, 0.5});
                placeBall(s, geom, 1, pk.dropCenter + inDir * (pk.dropRadius + rho - depth));
                CHECK_FALSE(solver.isAtRest(s)); // The edge will not hold it
                ShotTelemetry tel{};
                for (int i = 0; i < 240 * 4 && !s.balls[1].pocketed; ++i) solver.stepFixed(s, tel);
                CHECK(s.balls[1].pocketed);
                CHECK(s.balls[1].pocketIndex == p);
                CHECK_FALSE(s.balls[0].pocketed);
            }
            // Barely touching the curve, inside the holding depth: it stays perched
            {
                TableState s = emptyTableWithCue(geom, {0.0, 0.5});
                placeBall(s, geom, 1, pk.dropCenter + inDir * (pk.dropRadius + rho - 0.5 * holdDepth));
                CHECK(solver.isAtRest(s));
            }
            // On the flat slate just clear of the curve: it stays put
            {
                TableState s = emptyTableWithCue(geom, {0.0, 0.5});
                const Vec2 at = pk.dropCenter + inDir * (pk.dropRadius + rho + 0.002);
                placeBall(s, geom, 1, at);
                ShotTelemetry tel{};
                for (int i = 0; i < 240 * 2; ++i) solver.stepFixed(s, tel);
                CHECK_FALSE(s.balls[1].pocketed);
                CHECK(s.balls[1].pos.x == Approx(at.x).margin(1e-9));
                CHECK(s.balls[1].pos.z == Approx(at.z).margin(1e-9));
                CHECK(solver.isAtRest(s));
            }
        }
        // Ball-in-hand placement never puts a ball on the curve
        const auto& pk = geom.pockets()[0];
        const Vec2 inDir{-pk.outwardDir.x, -pk.outwardDir.z};
        CHECK_FALSE(geom.isValidTablePosition(pk.dropCenter + inDir * (pk.dropRadius + 0.5 * rho)));
    }
}

TEST_CASE("Rounded pocket edge keeps the solver deterministic", "[physics][pockets][determinism]") {
    const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    PhysicsSolver solver(geom);
    auto run = [&]() {
        TableState s = geom.createHeyballRack(7);
        ShotInput shot{};
        shot.aimYaw = 0.01;
        shot.cueSpeed = 9.0;
        solver.simulateShotToRest(s, shot);
        return s;
    };
    const TableState a = run(), b = run();
    for (int i = 0; i < kMaxBalls; ++i) {
        CHECK(a.balls[i].pos.x == b.balls[i].pos.x);
        CHECK(a.balls[i].pos.z == b.balls[i].pos.z);
        CHECK(a.balls[i].pocketed == b.balls[i].pocketed);
    }
}

TEST_CASE("Club and Standard pockets hold every ball: no tunnelling through the WPA jaws", "[physics][pockets][ccd]") {
    for (PocketSize ps : {PocketSize::Club, PocketSize::Standard}) {
        for (GameRulesetType m : {GameRulesetType::Heyball, GameRulesetType::Snooker}) {
            const TableGeometry geom(tableSpecFor(m, TableSizeOption::JoyQ8_9ft, ps));
            PhysicsSolver solver(geom);
            const TableSpec& spec = geom.spec();
            const double R = spec.ballRadius;
            int pots = 0, shots = 0;
            for (int p = 0; p < 6; ++p) {
                const auto& pk = geom.pockets()[p];
                const Vec2 out{pk.outwardDir.x, pk.outwardDir.z};
                const Vec2 side{-out.z, out.x};
                for (int angDeg = -60; angDeg <= 60; angDeg += 30) {
                    const double a = angDeg * 3.14159265358979323846 / 180.0;
                    const Vec2 dir = out * std::cos(a) + side * std::sin(a); // Travel direction
                    for (double off : {-0.04, -0.02, 0.0, 0.02, 0.04}) {
                        for (double speed : {0.8, 3.0, 10.0}) {
                            // Start 0.25 m back along the travel line, aimed off the mouth by `off`
                            Vec2 start = pk.mouthCenter + side * off - dir * 0.25;
                            start.x = std::clamp(start.x, -(spec.halfWidth() - R - 0.01), spec.halfWidth() - R - 0.01);
                            start.z = std::clamp(start.z, -(spec.halfLength() - R - 0.01), spec.halfLength() - R - 0.01);
                            if (!geom.isValidTablePosition(start)) continue;
                            TableState s = emptyTableWithCue(geom, start);
                            ShotInput shot{};
                            shot.aimYaw = std::atan2(dir.x, -dir.z);
                            shot.cueSpeed = speed;
                            const ShotTelemetry tel = solver.simulateShotToRest(s, shot);
                            ++shots;
                            const BallState& b = s.balls[kCueBallId];
                            INFO(pocketSizeName(ps) << " " << rulesetDisplayName(m) << " pocket " << p << " angle "
                                                    << angDeg << " offset " << off << " speed " << speed);
                            REQUIRE(std::isfinite(b.pos.x));
                            REQUIRE(std::isfinite(b.pos.z));
                            CHECK_FALSE(tel.ballOffTable);
                            CHECK_FALSE(tel.timedOut);
                            if (b.pocketed) {
                                ++pots;
                                continue;
                            }
                            // A slow ball may stop in the jaws, past the cushion line but short
                            // of the hole; anywhere else it must be on the bed of the table.
                            const Vec2 c{b.pos.x, b.pos.z};
                            bool inJaws = false;
                            for (const auto& q : geom.pockets())
                                if ((c - q.dropCenter).length() < q.dropRadius + spec.pocketEdgeRadius + 2.0 * R) inJaws = true;
                            if (!inJaws) {
                                CHECK(std::abs(b.pos.x) <= spec.halfWidth() - R + 1e-6);
                                CHECK(std::abs(b.pos.z) <= spec.halfLength() - R + 1e-6);
                            }
                            for (const auto& k : geom.knuckles())
                                CHECK((Vec2{b.pos.x, b.pos.z} - k.center).length() >= k.radius + R - 0.002);
                        }
                    }
                }
            }
            CHECK(shots > 300);
            CHECK(pots > shots / 4); // Plenty go in; the rest stay on the table
        }
    }
}

TEST_CASE("Raising the cue adds no spin of its own: a centre hit stays a centre hit", "[physics][spin][elevation]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius;
    for (double elev : {0.0, 5.0, 10.0, 18.0, 24.0}) {
        CAPTURE(elev);
        TableState s = emptyTableWithCue(geom, {0.0, 0.5});
        ShotInput shot{};
        shot.cueSpeed = 3.0;
        shot.elevationDeg = elev;
        solver.applyCueStrike(s, shot);
        CHECK(s.cueBall().angVel.length() * R < 1e-9 * s.cueBall().vel.length() + 1e-12);
    }
}

TEST_CASE("A level and a raised cue give the same follow, draw and side for the same tip offset", "[physics][spin][elevation]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    auto strike = [&](double elev, double x, double y) {
        TableState s = emptyTableWithCue(geom, {0.0, 0.5});
        ShotInput shot{};
        shot.cueSpeed = 3.0;
        shot.elevationDeg = elev;
        shot.tipOffsetX = x;
        shot.tipOffsetY = y;
        solver.applyCueStrike(s, shot);
        return s.cueBall();
    };
    for (double y : {-0.5, -0.2, 0.2, 0.5}) {
        CAPTURE(y);
        const double level = strike(0.0, 0.0, y).angVel.x;
        CHECK(strike(15.0, 0.0, y).angVel.x == Approx(level).epsilon(1e-9)); // -z shot: spin about x
        CHECK(level * y < 0.0);                                             // Topspin and draw keep their sign
    }
    // Side: the spin axis tilts back with the cue, which is what makes the ball swerve.
    const BallState right = strike(20.0, 0.5, 0.0);
    CHECK(right.angVel.z < -1.0); // Right side curls a -z shot to the right
    CHECK(right.angVel.y * strike(0.0, 0.5, 0.0).angVel.y > 0.0);
    CHECK(right.angVel.x == Approx(0.0).margin(1.0)); // Squirt turns the axis a touch, nothing more
}

TEST_CASE("Played near a rail, a soft centre-ball stop shot does not draw back", "[physics][spin][elevation]") {
    // Near the head rail the cue must rise over it by itself.
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const auto strike = [&](double gap) {
        TableState s = emptyTableWithCue(geom, {0.0, geom.spec().halfLength() - geom.spec().ballRadius - gap});
        REQUIRE(geom.computeMinCueElevationDeg(s, 0.0) > 15.0);
        ShotInput shot{};
        shot.cueSpeed = 2.0;
        solver.applyCueStrike(s, shot);
        return s.cueBall().angVel;
    };
    CHECK(strike(0.03).length() < 1e-9);
    CHECK(strike(0.002).x < -1.0); // Against it the middle is out of reach: a little follow, never draw
}

TEST_CASE("A shot reports which balls got past the head string", "[physics][telemetry]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(geom);
    const double R = geom.spec().ballRadius, line = geom.spec().headStringZ;
    // One ball rolls up the table from `start` at `speed`; the cue ball rests out of the way
    const auto roll = [&](double start, double speed) {
        TableState t = emptyTableWithCue(geom, {-0.4, line + 0.3}); // Behind the line: the cue ball never counts
        BallState& b = t.balls[3];
        b.id = 3;
        b.inTable = true;
        b.pocketed = false;
        b.pos = {0.1, R, start};
        b.vel = {0.0, 0.0, speed};
        ShotTelemetry tel{};
        for (int i = 0; i < 240 * 20 && solver.stepFixed(t, &tel); ++i) {}
        return std::pair{tel.pastHeadStringMask, t.balls[3].pos.z};
    };
    const auto [stopped, z1] = roll(0.0, 0.35);
    REQUIRE(z1 < line);
    CHECK(stopped == 0u);
    const auto [back, z2] = roll(0.0, 3.0); // Over the line, off the head cushion and back down
    REQUIRE(z2 < line);
    CHECK(back == (1u << 3));
    ShotTelemetry tel{};
    tel.pastHeadStringMask = tel.offTableMask = 5;
    tel.reset();
    CHECK(tel.pastHeadStringMask == 0u);
    CHECK(tel.offTableMask == 0u);
}

TEST_CASE("The break box keeps the cue ball away from the side cushions", "[physics][geometry]") {
    TableSpec s = TableSpec::joyQ8NineBall();
    REQUIRE(TableGeometry(s).isBehindHeadString({0.4, 0.8})); // No box by default
    s.breakBoxSideGap = 0.42;
    const TableGeometry geom(s);
    CHECK(geom.isBehindHeadString({0.21, 0.8}));
    CHECK(geom.isBehindHeadString({-0.21, 0.8}));
    CHECK_FALSE(geom.isBehindHeadString({0.215, 0.8}));
    CHECK_FALSE(geom.isBehindHeadString({0.0, 0.6}));
    for (const Vec2 p : {Vec2{0.6, 1.2}, Vec2{-0.6, 0.0}, Vec2{0.3, 0.9}}) CHECK(geom.isBehindHeadString(geom.clampBehindHeadString(p)));
    CHECK(geom.isBehindHeadString(geom.findValidCueBallSpot(true, false, geom.createNineBallRack(1, true))));
}

TEST_CASE("The Chinese 9-ball rack has the 9 on the spot and the 2 at the back", "[physics][geometry]") {
    const TableGeometry geom(TableSpec::joyQ8NineBall());
    const double R = geom.spec().ballRadius;
    std::set<double> threeAt;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        const TableState t = geom.createNineBallRack(seed, true);
        CHECK(t.balls[9].pos.x == Approx(0.0).margin(1e-12));
        CHECK(t.balls[9].pos.z == Approx(geom.spec().footSpotZ));
        for (int a = 1; a <= 9; ++a) {
            if (a != 1) CHECK(t.balls[a].pos.z < t.balls[1].pos.z);
            if (a != 2) CHECK(t.balls[a].pos.z > t.balls[2].pos.z);
            for (int b = a + 1; b <= 9; ++b) CHECK((t.balls[a].pos - t.balls[b].pos).length() >= 2.0 * R);
        }
        threeAt.insert(t.balls[3].pos.z * 10.0 + t.balls[3].pos.x);
        CHECK(geom.createNineBallRack(seed).balls[1].pos.z == Approx(geom.spec().footSpotZ)); // American: the 1 is on it
    }
    CHECK(threeAt.size() > 3);
}

TEST_CASE("One steady aim line pots cuts at a firm pace, with and without spin", "[physics][aim][throw]") {
    // The app draws the line at one speed (StrokeController::kAimLineSpeed) and never moves it with the power
    constexpr double kLineSpeed = 3.0, kRad = 3.14159265358979323846 / 180.0;
    TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    PhysicsSolver solver(geom);
    const double r = geom.spec().ballRadius;
    const Vec2 ball{0.10, -0.65};
    const Vec2 toPocket = (geom.pockets()[1].mouthCenter - ball).normalized();
    const Vec2 ghost = ball - toPocket * (2.0 * r);
    const double wanted = std::atan2(toPocket.x, -toPocket.z);
    for (const double cutDeg : {-30.0, 0.0, 30.0}) {
        const double c = std::cos(cutDeg * kRad), s = std::sin(cutDeg * kRad);
        const Vec2 white = ghost - Vec2{toPocket.x * c - toPocket.z * s, toPocket.x * s + toPocket.z * c} * 0.6;
        TableState table = geom.createHeyballRack();
        for (auto& b : table.balls) {
            b.inTable = b.id <= 1;
            b.pocketed = b.id > 1;
        }
        table.balls[0].pos = {white.x, r, white.z};
        table.balls[1].pos = {ball.x, r, ball.z};
        for (const Vec2 tip : {Vec2{0.0, 0.0}, Vec2{0.3, 0.0}, Vec2{0.0, -0.4}}) {
            ShotInput shot{};
            shot.tipOffsetX = tip.x;
            shot.tipOffsetY = tip.z;
            shot.cueSpeed = kLineSpeed;
            shot.aimYaw = std::atan2(ghost.x - white.x, -(ghost.z - white.z));
            for (int i = 0; i < 12; ++i) { // Line the shown line up with the pocket
                const AimPreview p = solver.computeAimPreview(table, shot);
                REQUIRE(p.hitBall);
                const double off = std::atan2(p.objectTargetDir.x, -p.objectTargetDir.z) - wanted;
                shot.aimYaw += std::remainder(off, 360.0 * kRad) * 2.0 * r / 0.6 * 0.8;
            }
            for (const double speed : {3.0, 3.5, 4.0}) {
                CAPTURE(cutDeg, tip.x, tip.z, speed);
                shot.cueSpeed = speed;
                TableState t = table;
                const auto told = solver.simulateShotToRest(t, shot);
                CHECK(std::find(told.pocketedBallIds.begin(), told.pocketedBallIds.end(), 1) != told.pocketedBallIds.end());
            }
        }
    }
}
