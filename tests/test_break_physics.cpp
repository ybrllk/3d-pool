// Racks and other touching balls: they squash slightly and push on each other at once, so a hit
// spreads through the whole group instead of passing from ball to ball in list order.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/physics_solver.hpp"
#include "core/table_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <vector>

using namespace snooker;
using Catch::Approx;

namespace {

bool onCloth(const BallState& b) { return b.inTable && !b.pocketed; }
double speed(const BallState& b) { return std::hypot(b.vel.x, b.vel.z); }

double kinetic(const TableState& t, const TableSpec& s) {
    double e = 0.0;
    for (const auto& b : t.balls)
        if (onCloth(b)) e += 0.5 * s.ballMass * b.vel.lengthSq() + 0.5 * s.ballInertia() * b.angVel.lengthSq();
    return e;
}

// The table a moment after the cue ball has gone into the rack.
TableState justAfterBreak(const PhysicsSolver& solver, TableState t, double tipSpeed, ShotTelemetry& tel) {
    ShotInput s{};
    s.cueSpeed = tipSpeed;
    solver.applyCueStrike(t, s);
    while (tel.firstHitBallId < 0) solver.stepFixed(t, tel);
    solver.stepFixed(t, tel);
    return t;
}

// Only these balls on the table, in a line up the middle, then rolled back a little off cushions.
TableState only(const TableGeometry& g, std::initializer_list<Vec2> object, Vec2 cue) {
    TableState t = g.createHeyballRack(1);
    for (auto& b : t.balls) {
        b.inTable = false;
        b.pocketed = true;
    }
    const auto put = [&](int id, Vec2 p) {
        t.balls[static_cast<std::size_t>(id)].inTable = true;
        t.balls[static_cast<std::size_t>(id)].pocketed = false;
        t.balls[static_cast<std::size_t>(id)].pos = {p.x, g.spec().ballRadius, p.z};
    };
    put(kCueBallId, cue);
    int id = 1;
    for (const Vec2 p : object) put(id++, p);
    return t;
}

struct Spread {
    int rails = 0;       // Object balls that reached a cushion
    int bunch = 0;       // Largest group with a ball's width or less between neighbours
};

Spread breakSpread(const PhysicsSolver& solver, const TableGeometry& g, uint64_t seed, double offset, double tipSpeed) {
    TableState t = g.createHeyballRack(seed);
    auto& cue = t.cueBall();
    cue.pos.x = offset;
    ShotInput s{};
    s.cueSpeed = tipSpeed;
    s.aimYaw = std::atan2(-offset, cue.pos.z - g.spec().footSpotZ);
    const ShotTelemetry tel = solver.simulateShotToRest(t, s);
    Spread out{};
    for (uint32_t m = tel.objectBallsHitRailMask; m != 0; m &= m - 1) ++out.rails;
    std::vector<Vec2> p;
    for (const auto& b : t.balls)
        if (b.id != kCueBallId && onCloth(b)) p.push_back({b.pos.x, b.pos.z});
    std::vector<std::size_t> group(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) group[i] = i;
    for (std::size_t round = 0; round < p.size(); ++round)
        for (std::size_t i = 0; i < p.size(); ++i)
            for (std::size_t j = 0; j < p.size(); ++j)
                if (std::hypot(p[i].x - p[j].x, p[i].z - p[j].z) < 4.0 * g.spec().ballRadius)
                    group[i] = group[j] = std::min(group[i], group[j]);
    for (std::size_t i = 0; i < p.size(); ++i)
        out.bunch = std::max(out.bunch, static_cast<int>(std::count(group.begin(), group.end(), i)));
    return out;
}

} // namespace

TEST_CASE("A straight break is the same on the left as on the right", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    for (const double tip : {3.0, 7.5, 10.5}) {
        ShotTelemetry tel;
        const TableState rack = g.createHeyballRack(9);
        const TableState t = justAfterBreak(solver, rack, tip, tel);
        CHECK(t.cueBall().vel.x == Approx(0.0).margin(1e-3));
        for (const auto& a : rack.balls) {
            if (a.id == kCueBallId || !onCloth(a)) continue;
            for (const auto& b : rack.balls) {
                if (b.id == kCueBallId || !onCloth(b)) continue;
                if (std::abs(a.pos.x + b.pos.x) > 1e-9 || std::abs(a.pos.z - b.pos.z) > 1e-9) continue;
                const auto& va = t.balls[static_cast<std::size_t>(a.id)].vel;
                const auto& vb = t.balls[static_cast<std::size_t>(b.id)].vel;
                CHECK(va.x == Approx(-vb.x).margin(0.01));
                CHECK(va.z == Approx(vb.z).margin(0.01));
            }
        }
    }
}

TEST_CASE("The break shares out its speed as elastic contact says", "[physics][break]") {
    // Worked out separately by integrating Hertz contact (E 5.84 GPa, e 0.95, no friction) for this
    // rack with the cue ball at 9.55 m/s: the two back corners 5.23 m/s each, the middle of the
    // back row 2.13, the second row 1.03, and the cue ball back at 1.36.
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    ShotTelemetry tel;
    const TableState rack = g.createHeyballRack(100);
    const TableState t = justAfterBreak(solver, rack, 7.5, tel);
    const double R = g.spec().ballRadius;
    const auto at = [&](double x, double z) {
        const BallState* best = nullptr;
        for (const auto& b : rack.balls)
            if (b.id != kCueBallId && onCloth(b) &&
                (!best || std::hypot(b.pos.x - x, b.pos.z - z) < std::hypot(best->pos.x - x, best->pos.z - z)))
                best = &b;
        return speed(t.balls[static_cast<std::size_t>(best->id)]);
    };
    const double foot = g.spec().footSpotZ, row = R * std::sqrt(3.0);
    CHECK(at(-4.0 * R, foot - 4.0 * row) == Approx(5.2).margin(0.35));
    CHECK(at(4.0 * R, foot - 4.0 * row) == Approx(5.2).margin(0.35));
    CHECK(at(0.0, foot - 4.0 * row) == Approx(2.1).margin(0.35));
    CHECK(at(R, foot - row) == Approx(1.0).margin(0.2));
    CHECK(t.cueBall().vel.z == Approx(1.36).margin(0.3));
}

TEST_CASE("Touching balls: nothing is gained, and momentum is kept", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    for (const double tip : {0.6, 2.0, 6.0, 10.5}) {
        TableState t = g.createHeyballRack(3);
        t.cueBall().pos.x = 0.03; // Into the side of the front ball
        ShotInput s{};
        s.cueSpeed = tip;
        solver.applyCueStrike(t, s);
        ShotTelemetry tel;
        double before = kinetic(t, g.spec()), pz = t.cueBall().vel.z;
        while (tel.firstHitBallId < 0) {
            before = kinetic(t, g.spec());
            pz = t.cueBall().vel.z;
            solver.stepFixed(t, tel);
        }
        double after = 0.0;
        for (const auto& b : t.balls)
            if (onCloth(b)) after += b.vel.z;
        CHECK(kinetic(t, g.spec()) < before);
        CHECK(kinetic(t, g.spec()) > 0.55 * before);
        CHECK(after == Approx(pz).epsilon(0.03)); // The cloth takes a little during the step
    }
}

TEST_CASE("Three balls in a line: the last one goes, the others all but stop", "[physics][break]") {
    // Known result for equal elastic spheres touching in a line (Herrmann and Seitz 1982): the struck
    // end rebounds at 7% of the speed, the middle follows at 8% and the last leaves at 99%. A few
    // percent less here for the balls' own losses.
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    const double R = g.spec().ballRadius;
    TableState t = only(g, {{0.0, 0.0}, {0.0, -2.0 * R}}, {0.0, 2.0 * R + 0.002});
    t.cueBall().vel = {0.0, 0.0, -4.0};
    ShotTelemetry tel;
    solver.stepFixed(t, tel);
    CHECK(-t.balls[2].vel.z / 4.0 == Approx(0.95).margin(0.03));
    CHECK(-t.balls[1].vel.z / 4.0 == Approx(0.09).margin(0.04));
    CHECK(-t.cueBall().vel.z / 4.0 == Approx(-0.05).margin(0.04));
    CHECK(tel.firstHitBallId == 1);
}

TEST_CASE("Hitting two touching balls at once is a split hit, whichever is listed first", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    const double R = g.spec().ballRadius;
    TableState t = only(g, {{-R, 0.0}, {R, 0.0}}, {0.0, std::sqrt(3.0) * R + 0.002});
    t.cueBall().vel = {0.0, 0.0, -3.0};
    ShotTelemetry tel;
    for (int i = 0; i < 2; ++i) solver.stepFixed(t, tel);
    CHECK(t.balls[1].vel.x == Approx(-t.balls[2].vel.x).margin(0.01));
    CHECK(t.balls[1].vel.z == Approx(t.balls[2].vel.z).margin(0.01));
    CHECK(t.balls[1].vel.z < -1.0);
    CHECK(t.cueBall().vel.x == Approx(0.0).margin(0.01));
}

TEST_CASE("Brushing a touching pair does not hide the next ball", "[physics][break]") {
    // The cue ball slides along the side of two touching balls and meets a third in the same step.
    // The brush has to be over in one go, or the step runs out of collision checks.
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    const double R = g.spec().ballRadius;
    for (const double v : {3.0, 5.0, 8.0}) {
        TableState t = only(g, {{2.0 * R, 0.0}, {4.0 * R + 1e-6, 0.0}, {0.0, 2.0 * R + 0.008}}, {0.0, 0.0});
        t.cueBall().vel = {0.02, 0.0, v};
        ShotTelemetry tel;
        solver.stepFixed(t, tel);
        CHECK(tel.firstHitBallId == 1);
        CHECK(tel.events.size() <= 4);
        CHECK(t.balls[3].vel.z == Approx(0.5 * (1.0 + g.spec().eBallBall) * v).epsilon(0.02));
        // Struck after 8 mm, so it has rolled on for the rest of the step
        CHECK(t.balls[3].pos.z - (2.0 * R + 0.008) == Approx(0.975 * (v * PhysicsSolver::kFixedDt - 0.008)).margin(0.0005));
    }
}

TEST_CASE("Two balls alone still meet exactly as before", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    const double R = g.spec().ballRadius;
    // A third ball a millimetre away is not part of the hit
    TableState alone = only(g, {{0.0, 0.0}}, {0.0, 2.0 * R + 0.002});
    TableState near = only(g, {{0.0, 0.0}, {0.0, -2.0 * R - 0.02}}, {0.0, 2.0 * R + 0.002});
    alone.cueBall().vel = near.cueBall().vel = {0.0, 0.0, -2.0};
    ShotTelemetry ta, tb;
    solver.stepFixed(alone, ta);
    solver.stepFixed(near, tb);
    CHECK(alone.balls[1].vel.z == near.balls[1].vel.z);
    CHECK(alone.cueBall().vel.z == near.cueBall().vel.z);
    CHECK(-alone.balls[1].vel.z / 2.0 == Approx(0.5 * (1.0 + g.spec().eBallBall)).margin(0.01));
}

TEST_CASE("A firm break opens the rack", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    int rails = 0, bunch = 0;
    constexpr int kBreaks = 24;
    for (int i = 0; i < kBreaks; ++i) {
        const Spread s = breakSpread(solver, g, 200 + static_cast<uint64_t>(i), 0.002 * (i - kBreaks / 2), 7.5);
        rails += s.rails;
        bunch += s.bunch;
    }
    CHECK(static_cast<double>(rails) / kBreaks >= 9.0);  // Of 15
    CHECK(static_cast<double>(bunch) / kBreaks <= 3.5);
}

TEST_CASE("The same break plays out the same every time", "[physics][break]") {
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const PhysicsSolver solver(g);
    ShotInput s{};
    s.cueSpeed = 9.0;
    s.aimYaw = 0.004;
    TableState a = g.createHeyballRack(5), b = a;
    const auto ta = solver.simulateShotToRest(a, s), tb = solver.simulateShotToRest(b, s);
    CHECK(ta.events.size() == tb.events.size());
    for (std::size_t i = 0; i < a.balls.size(); ++i) {
        CHECK(a.balls[i].pos.x == b.balls[i].pos.x);
        CHECK(a.balls[i].pos.z == b.balls[i].pos.z);
    }
}
