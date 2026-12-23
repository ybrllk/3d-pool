// What stands behind the cue ball: how far the cue rises over it, and what it leaves of the ball to hit.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/stroke_controller.hpp"
#include "core/cue_room.hpp"
#include "core/match_controller.hpp"
#include "core/miscue.hpp"

#include <cmath>

using namespace snooker;
using Catch::Approx;

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;
const TableSpec kSpec = TableSpec::joyQ8Heyball();
const double R = kSpec.ballRadius;

// Only the cue ball, in the middle, aimed up the table (yaw 0)
TableState alone(double z = 0.0) {
    TableState t{};
    for (std::size_t i = 0; i < t.balls.size(); ++i) t.balls[i].id = static_cast<int>(i), t.balls[i].inTable = false;
    t.cueBall().inTable = true;
    t.cueBall().pos = {0.0, R, z};
    return t;
}

TableState withBallBehind(double gap, double side = 0.0) {
    TableState t = alone();
    t.balls[5].inTable = true;
    t.balls[5].pos = {side, R, 2.0 * R + gap};
    return t;
}

TableState offTheRail(double gap) { return alone(kSpec.halfLength() - R - gap); }

ShotInput hit(double x, double y, double speed = 2.0, double raised = 0.0) {
    ShotInput s{};
    s.cueSpeed = speed, s.tipOffsetX = x, s.tipOffsetY = y, s.elevationDeg = raised;
    return s;
}

} // namespace

TEST_CASE("Nothing behind the cue ball leaves all of it open", "[cueroom]") {
    for (const TableState& t : {alone(), withBallBehind(-0.4), withBallBehind(0.05, 0.12), withBallBehind(-0.4, 0.2)}) {
        const CueRoom room(kSpec, t, 0.0);
        CHECK(room.neededDeg(0.0, -0.5) == 0.0);
        CHECK(room.reach(0.0, 0.0) < -kMaxTipOffset);
        const auto h = room.hold(hit(0.3, -0.5));
        CHECK(h.shot.tipOffsetY == -0.5);
        CHECK(h.elevationDeg == 0.0);
        CHECK(h.steepDeg == 0.0);
    }
    // A jump shot in the open keeps the full safe circle
    CHECK(CueRoom(kSpec, alone(), 0.0).hold(hit(0.0, 0.0, 5.0, 45.0)).steepDeg == 0.0);
}

TEST_CASE("The cue clears what stands behind at the angle asked for", "[cueroom]") {
    const double up = kSpec.railTopY - R;
    for (const double tipY : {-0.6, -0.3, 0.0, 0.3, 0.6}) {
        for (const double tipX : {-0.4, 0.0, 0.4}) {
            for (const double gap : {0.0, 0.01, 0.03, 0.08, 0.2, 0.5}) {
                CAPTURE(tipX, tipY, gap);
                // Along the cue from the tip: how near its side comes to the ball
                const auto toBall = [&](double deg) {
                    const double e = deg * kDeg, depth = R * std::sqrt(1.0 - tipX * tipX - tipY * tipY);
                    double nearest = 1.0;
                    for (double l = 0.0; l <= kCueLength; l += 0.002) {
                        const double along = depth + l;
                        const double z = along * std::cos(e) - tipY * R * std::sin(e), y = along * std::sin(e) + tipY * R * std::cos(e);
                        nearest = std::min(nearest, std::hypot(tipX * R, y, z - 2.0 * R - gap) - R - cueRadiusAt(l));
                    }
                    return nearest;
                };
                const double b = CueRoom(kSpec, withBallBehind(gap), 0.0).clearDeg(tipX, tipY);
                if (b < CueRoom::kSteepest) {
                    CHECK(toBall(b) > 0.0);
                    CHECK(toBall(b - 4.0) < 0.0); // And no steeper than it has to be
                }
                // Over a cushion: the cue's underside above the nose, and above the rail behind it
                const double c = CueRoom(kSpec, offTheRail(gap), 0.0).clearDeg(tipX, tipY);
                if (c < CueRoom::kSteepest) {
                    const double e = c * kDeg, run = R + gap;
                    const auto under = [&](double at) { return at * std::tan(e) + (tipY * R - cueRadiusAt(at)) / std::cos(e); };
                    CHECK(under(run) > kSpec.cushionHeight - R);
                    CHECK(under(run + 0.045) > up);
                }
            }
        }
    }
}

TEST_CASE("A ball touching the cue ball's side does not get in the way", "[cueroom]") {
    for (double behind = -0.02; behind <= 0.0061; behind += 0.0005) {
        for (const double side : {-1.0, 1.0}) {
            TableState t = alone();
            t.balls[5].inTable = true;
            t.balls[5].pos = {side * std::sqrt(4.0 * R * R - behind * behind), R, behind};
            const CueRoom room(kSpec, t, 0.0);
            for (const double x : {-0.6, -0.3, 0.0, 0.3, 0.6}) {
                CAPTURE(behind, side, x);
                CHECK(room.hold(hit(x, -0.4)).elevationDeg == 0.0);
                CHECK(room.hold(hit(x, -0.4)).shot.tipOffsetY == -0.4);
            }
            // Side spin right at that ball: the tip has no room, but never a wild angle
            CHECK(room.hold(hit(side * 0.75, -0.2)).elevationDeg < 30.0);
        }
    }
}

TEST_CASE("In a corner the cue clears both rails", "[cueroom]") {
    const double hw = kSpec.halfWidth(), hl = kSpec.halfLength();
    for (const double dx : {0.05, 0.068, 0.2, 0.395})
        for (const double dz : {0.05, 0.068, 0.2, 0.395})
            for (double yaw = 4.75; yaw < 6.25; yaw += 0.05) { // The butt over the near right corner
                TableState t = alone();
                t.cueBall().pos = {hw - dx, R, hl - dz};
                const double bx = -std::sin(yaw), bz = std::cos(yaw), deg = CueRoom(kSpec, t, yaw).clearDeg(0.0, 0.0);
                if (deg >= CueRoom::kSteepest) continue;
                CAPTURE(dx, dz, yaw, deg);
                for (double at = R; at < 1.2; at += 0.002) {
                    if (std::max(at * bx - dx, at * bz - dz) < 0.045) continue;
                    const double e = std::max(deg, 0.0) * kDeg;
                    if (at * std::tan(e) - cueRadiusAt(at) / std::cos(e) < kSpec.railTopY - R) FAIL_CHECK("in the rail at " << at);
                }
            }
}

TEST_CASE("Close behind, a low hit is blocked and raising the cue opens it", "[cueroom]") {
    for (const TableState& t : {withBallBehind(0.01), offTheRail(0.01)}) {
        const CueRoom room(kSpec, t, 0.0);
        const auto level = room.hold(hit(0.0, -0.5));
        CHECK(level.shot.tipOffsetY > 0.0);              // No low shot, not even the middle
        CHECK(level.shot.tipOffsetY < 0.35);             // ...but the ball can always be hit
        CHECK(level.elevationDeg < 30.0);
        double before = level.shot.tipOffsetY;
        for (const double raised : {32.0, 38.0, 45.0, 52.0}) {
            const auto h = room.hold(hit(0.0, -0.5, 2.0, raised));
            CHECK(h.elevationDeg == raised);
            CHECK(h.shot.tipOffsetY < before);
            before = h.shot.tipOffsetY;
        }
        CHECK(before == Approx(-0.5));
        CHECK(room.hold(hit(0.0, 0.5)).shot.tipOffsetY == 0.5); // A high one is not touched
    }
    // Further away the cue rises over it by itself, for a low hit too
    for (const TableState& t : {withBallBehind(0.25), offTheRail(0.2)}) {
        const auto h = CueRoom(kSpec, t, 0.0).hold(hit(0.0, -0.5));
        CHECK(h.shot.tipOffsetY == Approx(-0.5));
        CHECK(h.elevationDeg > 4.0);
        CHECK(h.elevationDeg < 15.0);
    }
}

TEST_CASE("What is held stays as it is when it is held again", "[cueroom]") {
    for (double gap = 0.001; gap < 0.9; gap *= 1.35)
        for (const TableState& t : {withBallBehind(gap), withBallBehind(gap, 0.03), offTheRail(gap)})
            for (const double x : {-0.5, 0.0, 0.3})
                for (const double y : {-0.6, -0.2, 0.0, 0.4})
                    for (const double raised : {0.0, 20.0, 45.0}) {
                        CAPTURE(gap, x, y, raised);
                        const CueRoom room(kSpec, t, 0.0);
                        const auto once = room.hold(hit(x, y, 2.0, raised)), twice = room.hold(once.shot);
                        CHECK(twice.shot.tipOffsetY == Approx(once.shot.tipOffsetY).margin(1e-9));
                        CHECK(twice.elevationDeg == Approx(once.elevationDeg).margin(1e-6));
                        CHECK(once.shot.tipOffsetY == Approx(std::max(y, room.reach(x, raised))).margin(1e-9));
                    }
}

TEST_CASE("Bridging over a ball or a cushion makes the safe circle smaller", "[cueroom][miscue]") {
    const double open = tipLimit(3.0, kSpec.maxCueSpeed);
    CHECK(tipLimit(3.0, kSpec.maxCueSpeed, 8.0) == open);
    CHECK(tipLimit(3.0, kSpec.maxCueSpeed, 25.0) < open);
    CHECK(tipLimit(3.0, kSpec.maxCueSpeed, 40.0) == Approx(open * (1.0 - kSteepLoss)));
    CHECK(tipLimit(3.0, kSpec.maxCueSpeed, 60.0) == tipLimit(3.0, kSpec.maxCueSpeed, 40.0));

    const TableGeometry geom(kSpec);
    const PhysicsSolver solver(geom);
    const ShotInput high = hit(0.0, 0.52);
    CHECK_FALSE(solver.slips(alone(), high));
    CHECK(solver.slips(withBallBehind(0.005), high));
    CHECK(solver.slips(offTheRail(0.002), hit(0.0, 0.54)));
    // With miscues off the tip is kept where it holds, never under the edge
    for (const TableState& t : {withBallBehind(0.002), offTheRail(0.0)})
        for (const double x : {-0.7, 0.0, 0.5})
            for (const double y : {-0.7, 0.0, 0.7})
                for (const double raised : {0.0, 35.0, 60.0})
                    for (const double speed : {1.0, kSpec.maxCueSpeed}) {
                        CAPTURE(x, y, raised, speed);
                        const auto h = CueRoom(kSpec, t, 0.0).holdFirm(hit(x, y, speed, raised), kSpec.maxCueSpeed);
                        CHECK_FALSE(solver.slips(t, h.shot));
                    }
}

TEST_CASE("The strike follows the cue: no draw through a ball, less draw over it", "[cueroom][physics]") {
    const TableGeometry geom(kSpec);
    const PhysicsSolver solver(geom);
    const auto struck = [&](TableState t, const ShotInput& s) {
        solver.applyCueStrike(t, s);
        return t.cueBall();
    };
    const auto draw = [](const BallState& b) { return b.angVel.x * R; }; // Yaw 0: + is backspin
    const double open = draw(struck(alone(), hit(0.0, -0.5)));
    REQUIRE(open > 0.5);
    CHECK(draw(struck(withBallBehind(0.01), hit(0.0, -0.5))) < 0.0);
    CHECK(draw(struck(offTheRail(0.01), hit(0.0, -0.5))) < 0.0);
    CHECK(struck(withBallBehind(0.01), hit(0.0, -0.5)).vel.y == 0.0); // It rose by itself: no hop
    const BallState raised = struck(withBallBehind(0.06), hit(0.0, -0.4, 2.0, 32.0));
    CHECK(draw(raised) > 0.0);
    CHECK(draw(raised) < open);
    CHECK(raised.vel.y > 0.0); // The price of a steep cue
    // The match says what was really hit
    MatchConfig c{};
    c.playMode = PlayMode::FreePractice;
    MatchController mc;
    mc.startMatch(c);
    REQUIRE(mc.placeCueBall({0.0, kSpec.halfLength() - R - 0.004}));
    if (mc.phase() != TurnPhase::Aiming) mc.confirmCueBallPlacement();
    REQUIRE(mc.executeShot(hit(0.0, -0.5)));
    CHECK(mc.lastShot().tipOffsetY > 0.0);
    CHECK(mc.lastTipLimit() < tipLimit(2.0, kSpec.maxCueSpeed));
}

TEST_CASE("The dial's tip stops at the blocked part and comes down as the cue is raised", "[cueroom][stroke]") {
    using namespace snooker::input;
    const TableGeometry geom(kSpec);
    app::AppSettings settings{};
    const TableState t = withBallBehind(0.01);
    StrokeController stroke;
    stroke.resetForNewTurn(0.0);
    const auto frame = [&](const StrokeInput& in = {}, double dt = 1.0 / 60.0) { stroke.update(in, settings, t, geom, true, dt); };
    frame();
    stroke.setTipOffset(0.0, -0.45);
    frame();
    const double stopped = stroke.tipOffsetY();
    CHECK(stopped > 0.0);
    CHECK(stroke.tipBlocked());
    CHECK(stroke.previewShot().tipOffsetY == stopped);
    CHECK(stroke.safeTip() < tipLimit(0.0, kSpec.maxCueSpeed));
    // The first touch of the key already raises it: it starts from where the cue rose to by itself
    StrokeInput up{};
    up.scroll = 1.0, up.shift = true;
    const double was = stroke.effectiveElevationDeg();
    frame(up), frame();
    CHECK(stroke.effectiveElevationDeg() > was);
    CHECK(stroke.tipOffsetY() < stopped);
    stroke.setManualElevationDeg(55.0);
    frame();
    CHECK(stroke.tipOffsetY() == -0.45);
    CHECK_FALSE(stroke.tipBlocked());
    // Side spin alone does not forget how low it was set
    stroke.setManualElevationDeg(0.0);
    StrokeInput sideways{};
    sideways.spinStickX = 0.5;
    frame(sideways), frame();
    CHECK(stroke.tipOffsetY() > 0.0);
    // A cue that rose by itself does not jump, however hard the shot
    TableState played = t;
    ShotInput hard = stroke.previewShot();
    hard.cueSpeed = 5.0;
    REQUIRE(stroke.effectiveElevationDeg() > 24.0);
    PhysicsSolver(geom).applyCueStrike(played, hard);
    CHECK(played.cueBall().vel.y == 0.0);
    // Aimed another way there is nothing behind, and the hit asked for is back
    stroke.setAimYaw(1.5);
    frame();
    CHECK(stroke.tipOffsetY() == -0.45);
}

TEST_CASE("The computer plays by the same cue", "[cueroom][ai]") {
    for (const auto level : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Pro}) {
        MatchConfig c{};
        c.playMode = PlayMode::Local2Player;
        c.rngSeed = 5;
        MatchController mc;
        mc.startMatch(c);
        AIPlayer ai;
        ai.configure(level, 3);
        int shots = 0;
        for (int i = 0; i < 40 && shots < 12 && !isFrameEndPhase(mc.phase()); ++i) {
            if (isPlacementPhase(mc.phase())) {
                mc.placeCueBall(ai.planCuePlacement(mc.ruleset(), mc.rulesState(), mc.table()));
                continue;
            }
            if (mc.phase() == TurnPhase::FoulDecision) { mc.applyFoulChoice(ai.chooseFoulChoice(mc.ruleset(), mc.rulesState(), mc.table())); continue; }
            if (mc.phase() == TurnPhase::BreakDecision) { mc.applyBreakChoice(ai.chooseBreakChoice(mc.ruleset(), mc.rulesState(), mc.table())); continue; }
            const auto plan = ai.plan(mc.ruleset(), mc.physics(), mc.rulesState(), mc.table());
            mc.setCalledPocket(plan.calledPocket);
            const CueRoom room(mc.geometry().spec(), mc.table(), plan.shot.aimYaw);
            REQUIRE(mc.executeShot(plan.shot));
            CHECK(mc.lastShot().tipOffsetY >= room.reach(plan.shot.tipOffsetX, plan.shot.elevationDeg) - 1e-9);
            ++shots;
            while (mc.phase() == TurnPhase::Simulating) mc.update(0.25);
        }
        CHECK(shots > 5);
    }
}
