#include "core/ai_player.hpp"
#include "core/match_controller.hpp"
#include "core/miscue.hpp"
#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace snooker;
using Catch::Approx;

namespace {

ShotInput tipShot(double speed, double ox, double oy) {
    ShotInput s{};
    s.cueSpeed = speed;
    s.tipOffsetX = ox;
    s.tipOffsetY = oy;
    return s;
}

struct Lab {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    PhysicsSolver solver{geom};
    double top = geom.spec().maxCueSpeed;

    // The cue ball just after the strike
    BallState struck(const ShotInput& s) const {
        TableState t{};
        for (int i = 0; i < kMaxBalls; ++i) t.balls[static_cast<std::size_t>(i)].inTable = false;
        BallState& c = t.cueBall();
        c.inTable = true;
        c.pocketed = false;
        c.pos = {0.0, geom.spec().ballRadius, 0.4};
        solver.applyCueStrike(t, s);
        return t.cueBall();
    }
};

double yawOf(const BallState& b) { return std::atan2(b.vel.x, -b.vel.z); }

} // namespace

TEST_CASE("The safe circle is half the ball at full power and a little more on a soft shot", "[miscue]") {
    CHECK(tipLimit(0.0, 10.0) == Approx(0.60));
    CHECK(tipLimit(5.0, 10.0) == Approx(0.55));
    CHECK(tipLimit(10.0, 10.0) == Approx(0.50));
    CHECK(tipLimit(99.0, 10.0) == Approx(0.50));
    CHECK(tipLimit(-1.0, 10.0) == Approx(0.60));
    for (double v = 0.0; v < 10.0; v += 0.5) CHECK(tipLimit(v + 0.5, 10.0) < tipLimit(v, 10.0));
}

TEST_CASE("The tip slips only outside the circle, whichever way it is moved", "[miscue]") {
    for (const double speed : {0.5, 3.0, 10.0}) {
        const double limit = tipLimit(speed, 10.0);
        for (double a = 0.0; a < 6.28; a += 0.3) {
            const double x = std::cos(a), y = std::sin(a);
            CHECK_FALSE(isMiscue(tipShot(speed, x * (limit - 0.001), y * (limit - 0.001)), 10.0));
            CHECK(isMiscue(tipShot(speed, x * (limit + 0.001), y * (limit + 0.001)), 10.0));
            const ShotInput held = withinTipLimit(tipShot(speed, x * 0.75, y * 0.75), 10.0);
            CHECK_FALSE(isMiscue(held, 10.0));
            CHECK(std::hypot(held.tipOffsetX, held.tipOffsetY) == Approx(limit));
            CHECK(held.tipOffsetX * y == Approx(held.tipOffsetY * x).margin(1e-9)); // Same direction
        }
    }
    const ShotInput inside = withinTipLimit(tipShot(3.0, 0.2, -0.3), 10.0);
    CHECK(inside.tipOffsetX == 0.2);
    CHECK(inside.tipOffsetY == -0.3);
}

TEST_CASE("The same tip position holds on a soft shot and slips on a hard one", "[miscue]") {
    Lab lab;
    const BallState soft = lab.struck(tipShot(1.0, 0.0, -0.55));
    CHECK(soft.angVel.x * lab.geom.spec().ballRadius > 1.2 * std::abs(soft.vel.z)); // Real backspin
    CHECK(isMiscue(tipShot(lab.top, 0.0, -0.55), lab.top));
}

TEST_CASE("A miscue leaves the cue ball slow, off line and nearly without spin", "[miscue]") {
    Lab lab;
    const double R = lab.geom.spec().ballRadius;
    for (const double speed : {1.5, 4.0, lab.top}) {
        const BallState clean = lab.struck(tipShot(speed, 0.0, 0.0));
        for (const auto& [ox, oy] : {std::pair{0.0, -0.7}, {0.0, 0.7}, {0.7, 0.0}, {-0.7, 0.0}, {0.5, -0.5}}) {
            const BallState held = lab.struck(withinTipLimit(tipShot(speed, ox, oy), lab.top));
            const BallState slip = lab.struck(tipShot(speed, ox, oy));
            CAPTURE(speed, ox, oy);
            CHECK(slip.vel.length() < 0.55 * clean.vel.length());
            CHECK(slip.vel.length() > 0.15 * clean.vel.length());
            CHECK(slip.angVel.length() * R < 0.5 * held.angVel.length() * R);
            CHECK(std::abs(yawOf(slip)) > 0.03); // At least 2 degrees
            CHECK(std::abs(yawOf(slip)) < 0.70);
            CHECK(slip.vel.y == 0.0);
        }
    }
    // The ball is pushed away from the side the tip slipped off
    CHECK(yawOf(lab.struck(tipShot(3.0, 0.7, 0.0))) < -0.15);
    CHECK(yawOf(lab.struck(tipShot(3.0, -0.7, 0.0))) > 0.15);
}

TEST_CASE("Every miscue leaves the line, wherever on the ball it is", "[miscue]") {
    Lab lab;
    for (double a = 0.0; a < 6.2832; a += 0.05)
        for (const double r : {0.61, 0.68, 0.75})
            for (const double speed : {0.8, 3.078, 6.0, 10.0}) {
                const ShotInput s = tipShot(speed, r * std::cos(a), r * std::sin(a));
                CAPTURE(a, r, speed);
                REQUIRE(isMiscue(s, lab.top));
                CHECK(std::abs(yawOf(lab.struck(s))) > 0.03);
            }
}

TEST_CASE("A miscue with the cue raised does not jump", "[miscue]") {
    Lab lab;
    for (const double elevation : {25.0, 30.0, 45.0, 60.0})
        for (const double speed : {3.0, 5.0, lab.top}) {
            ShotInput s = tipShot(speed, 0.0, -0.7);
            s.elevationDeg = elevation;
            CAPTURE(elevation, speed);
            CHECK(lab.struck(s).vel.y == 0.0);
        }
    ShotInput jump = tipShot(6.0, 0.0, 0.0); // A clean one still does
    jump.elevationDeg = 45.0;
    CHECK(lab.struck(jump).vel.y > 0.5);
}

TEST_CASE("A miscue is the same every time the same shot is played", "[miscue]") {
    Lab lab;
    int left = 0;
    for (int i = 0; i < 200; ++i) {
        ShotInput s = tipShot(3.0, 0.0, -0.7);
        s.aimYaw = 0.0; // The aim is in the ball's direction, so read the slip on its own
        s.cueSpeed = 3.0 + 0.01 * i;
        const TipSlip a = slipOf(s, lab.top), b = slipOf(s, lab.top);
        CHECK(a.yaw == b.yaw);
        CHECK(a.push == b.push);
        left += a.yaw < 0.0 ? 1 : 0;
    }
    CHECK(left > 60); // Off the bottom of the ball it goes to either side
    CHECK(left < 140);
}

TEST_CASE("The aim line does not give a miscue away", "[miscue]") {
    Lab lab;
    TableState t{};
    for (int i = 0; i < kMaxBalls; ++i) {
        t.balls[static_cast<std::size_t>(i)].id = i;
        t.balls[static_cast<std::size_t>(i)].inTable = false;
    }
    const double R = lab.geom.spec().ballRadius;
    for (const auto& [id, z] : {std::pair{0, 0.4}, {1, -0.2}}) {
        BallState& b = t.balls[static_cast<std::size_t>(id)];
        b.inTable = true;
        b.pocketed = false;
        b.pos = {id == 1 ? 0.02 : 0.0, R, z};
    }
    const ShotInput wild = tipShot(4.0, 0.3, -0.65);
    const AimPreview a = lab.solver.computeAimPreview(t, wild);
    const AimPreview b = lab.solver.computeAimPreview(t, withinTipLimit(wild, lab.top));
    REQUIRE(a.hitBall);
    CHECK(a.ghostCenter.x == b.ghostCenter.x);
    CHECK(a.objectTargetDir.x == b.objectTargetDir.x);
}

TEST_CASE("The shot reports whether it was a miscue", "[miscue]") {
    MatchController mc;
    MatchConfig cfg{};
    cfg.playMode = PlayMode::FreePractice;
    mc.startMatch(cfg);
    if (mc.phase() != TurnPhase::Aiming) mc.placeCueBall({0.0, 0.8});
    const auto finish = [&] {
        for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    };
    for (const bool slip : {true, false, true}) {
        REQUIRE(mc.phase() == TurnPhase::Aiming);
        const ShotInput s = tipShot(2.0, 0.0, slip ? -0.7 : -0.3);
        REQUIRE(mc.executeShot(s));
        CHECK(mc.lastTelemetry().miscue == slip);
        CHECK(mc.lastShot().tipOffsetY == s.tipOffsetY);
        finish();
        CHECK(mc.lastTelemetry().miscue == slip); // Still known when the balls stop
        const Vec3 end = mc.table().cueBall().pos;
        REQUIRE(mc.retryPracticeShot()); // The same shot slips the same way again
        CHECK(mc.lastTelemetry().miscue == slip);
        finish();
        CHECK(mc.table().cueBall().pos.x == end.x);
        CHECK(mc.table().cueBall().pos.z == end.z);
        REQUIRE(mc.undoPracticeShot());
    }
}

TEST_CASE("The computer player never chooses a tip position that slips", "[miscue][ai]") {
    MatchController mc;
    for (const auto level : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Pro}) {
        MatchConfig cfg{};
        cfg.playMode = PlayMode::VsAI;
        cfg.aiDifficulty = level;
        cfg.rngSeed = 11;
        mc.startMatch(cfg);
        int played = 0;
        for (int i = 0; i < 60 * 240 && played < 5 && mc.phase() < TurnPhase::FrameOver; ++i) {
            if (mc.isHumanTurn()) {
                if (mc.phase() <= TurnPhase::BallInHandAnywhere) mc.placeCueBall({0.0, 0.8});
                if (mc.phase() == TurnPhase::Aiming) mc.executeShot(tipShot(0.3, 0.0, 0.0)); // Hands the table over
            }
            const bool waiting = mc.phase() == TurnPhase::Aiming && mc.isAITurn();
            mc.update(1.0 / 60.0);
            if (waiting && mc.phase() == TurnPhase::Simulating) {
                ++played;
                CHECK_FALSE(mc.lastTelemetry().miscue);
            }
        }
        CHECK(played >= 3);
    }
}
