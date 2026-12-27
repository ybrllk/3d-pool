#include <catch2/catch_test_macros.hpp>

#include "core/drill_rules.hpp"
#include "core/training.hpp"

#include <algorithm>
#include <cmath>

using namespace snooker;
using namespace snooker::training;

namespace {

constexpr double kRad = 3.14159265358979323846 / 180.0;

struct Bench {
    TableGeometry geom;
    PhysicsSolver solver;
    explicit Bench(int id)
        : geom(tableSpecFor(exercise(id).balls, tournamentSize(exercise(id).balls), PocketSize::Standard)), solver(geom) {}
    double top() const { return geom.spec().maxCueSpeed; }
};

Vec2 whiteOf(const TableState& t) { return {t.cueBall().pos.x, t.cueBall().pos.z}; }

int ballsLeft(const TableState& t) {
    return static_cast<int>(std::count_if(t.balls.begin(), t.balls.end(),
                                          [](const BallState& b) { return b.id != kCueBallId && pool::isOnTable(b); }));
}

double yawTo(const Vec2& from, const Vec2& to) { return std::atan2(to.x - from.x, -(to.z - from.z)); }

// The first shot of a fixed sweep that solves the exercise
bool solvable(int id, const Layout& l, const Bench& b) {
    const double yaw = yawTo(whiteOf(l.table), l.aimAt);
    const bool jump = exercise(id).goal.target;
    for (const double tipX : {0.0, 0.3})
        for (const double tipY : {0.0, -0.15, 0.2, -0.3, 0.4, -0.45})
            for (const double offDeg : {0.0, 0.4, -0.4})
                for (double v = 0.9; v < 10.0; v *= 1.18) {
                    ShotInput s{};
                    s.aimYaw = yaw + offDeg * kRad;
                    s.cueSpeed = v;
                    s.tipOffsetX = tipX;
                    s.tipOffsetY = tipY;
                    s.elevationDeg = std::max(jump ? 40.0 : 0.0, b.geom.computeMinCueElevationDeg(l.table, s.aimYaw));
                    TableState t = l.table;
                    const ShotTelemetry told = b.solver.simulateShotToRest(t, s);
                    if (isGood(id, l, s, told, t, false, b.top())) return true;
                }
    return false;
}

// Pots everything from here, one ball a shot, by any route a small search finds
bool canClear(const TableState& start, const Bench& b, int& budget) {
    if (ballsLeft(start) == 0) return true;
    const double r = b.geom.spec().ballRadius;
    const Vec2 white = whiteOf(start);
    for (const BallState& ball : start.balls) {
        if (ball.id == kCueBallId || !pool::isOnTable(ball)) continue;
        const Vec2 at{ball.pos.x, ball.pos.z};
        for (const auto& pocket : b.geom.pockets()) {
            const Vec2 line = (pocket.mouthCenter - at).normalized();
            const Vec2 hit = at - line * (2.0 * r);
            if ((hit - white).normalized().dot(line) < 0.5) continue;
            for (const double tipY : {0.0, -0.3, 0.3})
                for (const double v : {1.6, 2.6}) {
                    if (--budget < 0) return false;
                    ShotInput s{};
                    s.aimYaw = yawTo(white, hit);
                    s.cueSpeed = v;
                    s.tipOffsetY = tipY;
                    s.elevationDeg = b.geom.computeMinCueElevationDeg(start, s.aimYaw);
                    TableState t = start;
                    const ShotTelemetry told = b.solver.simulateShotToRest(t, s);
                    if (told.cueBallPocketed || told.miscue || told.pocketedBallIds.empty()) continue;
                    if (canClear(t, b, budget)) return true;
                }
        }
    }
    return false;
}

ShotTelemetry potted(int ball) {
    ShotTelemetry t{};
    t.firstHitBallId = ball;
    t.pocketedBallIds.push_back(ball);
    return t;
}

ImpactEvent hit(ImpactType type, int a, int b) {
    ImpactEvent e{};
    e.type = type;
    e.ballA = a;
    e.ballB = b;
    return e;
}

} // namespace

TEST_CASE("Every exercise starts from a legal position, the same each time", "[training]") {
    for (int id = 0; id < kExercises; ++id) {
        const Bench b(id);
        for (int k = 0; k < kTries; ++k) {
            CAPTURE(id, k);
            const Layout l = layoutOf(id, k, b.geom), again = layoutOf(id, k, b.geom);
            REQUIRE(pool::isOnTable(l.table.cueBall()));
            const double r = b.geom.spec().ballRadius;
            for (std::size_t i = 0; i < l.table.balls.size(); ++i) {
                const BallState& x = l.table.balls[i];
                CHECK((x.pos - again.table.balls[i].pos).length() == 0.0);
                if (!pool::isOnTable(x)) continue;
                CHECK(b.geom.isValidTablePosition({x.pos.x, x.pos.z}));
                for (std::size_t j = i + 1; j < l.table.balls.size(); ++j) {
                    const BallState& y = l.table.balls[j];
                    if (!pool::isOnTable(y)) continue;
                    CHECK((x.pos - y.pos).length() > 2.0 * r - 1e-4);
                }
            }
            CHECK(l.circle.has_value() == exercise(id).goal.circle);
            if (l.circle) {
                CHECK(std::abs(l.circle->centre.x) < b.geom.spec().halfWidth());
                CHECK(std::abs(l.circle->centre.z) < b.geom.spec().halfLength());
                if (id != 1 && id != 10) CHECK_FALSE(l.circle->holds(whiteOf(l.table))); // Not already won
            }
            CHECK(ballsLeft(l.table) >= (exercise(id).goal.pot ? 1 : 0));
        }
    }
}

TEST_CASE("Every lesson and every try of a drill can be done", "[training]") {
    for (int id = 0; id < kExercises; ++id) {
        if (exercise(id).balls == GameRulesetType::Snooker) continue; // Played out below, by its own rules
        const Bench b(id);
        const int tries = isLesson(id) || exercise(id).run ? 1 : kTries;
        for (int k = 0; k < tries; ++k) {
            CAPTURE(id, k);
            CHECK(solvable(id, layoutOf(id, k, b.geom), b));
        }
    }
}

TEST_CASE("The tip where a lesson points it works over a fair range of power", "[training]") {
    for (int id = 0; id < kLessons; ++id) {
        const Vec2 tip = exercise(id).tip;
        if (tip.lengthSq() == 0.0) continue;
        CAPTURE(id);
        const Bench b(id);
        const Layout l = layoutOf(id, 0, b.geom);
        int run = 0, best = 0;
        for (double v = 0.8; v < b.top(); v *= 1.05) {
            ShotInput s{};
            s.aimYaw = yawTo(whiteOf(l.table), l.aimAt);
            s.cueSpeed = v;
            s.tipOffsetX = tip.x;
            s.tipOffsetY = tip.z;
            s.elevationDeg = b.geom.computeMinCueElevationDeg(l.table, s.aimYaw);
            TableState t = l.table;
            const ShotTelemetry told = b.solver.simulateShotToRest(t, s);
            run = isGood(id, l, s, told, t, false, b.top()) ? run + 1 : 0;
            best = std::max(best, run);
        }
        CHECK(best >= 7); // The hardest that works is a third above the softest, or more
    }
}

TEST_CASE("The run-out drills can be cleared", "[training]") {
    for (const int id : {14, 15, 16}) {
        CAPTURE(id);
        const Bench b(id);
        const Layout l = layoutOf(id, 0, b.geom);
        CHECK(ballsLeft(l.table) == exercise(id).most);
        int budget = 4000;
        CHECK(canClear(l.table, b, budget));
    }
}

TEST_CASE("A good shot needs everything the exercise asks for", "[training]") {
    const Bench b(0);
    const double top = b.top();
    const Layout pot = layoutOf(0, 0, b.geom), stop = layoutOf(1, 0, b.geom);
    ShotInput shot{};
    shot.cueSpeed = 2.0;
    CHECK(isGood(0, pot, shot, potted(pot.target), pot.table, false, top));
    CHECK_FALSE(isGood(0, pot, shot, ShotTelemetry{}, pot.table, false, top));
    CHECK_FALSE(isGood(0, pot, shot, potted(pot.target), pot.table, true, top));
    for (const auto spoil : {&ShotTelemetry::miscue, &ShotTelemetry::cueBallPocketed, &ShotTelemetry::ballOffTable}) {
        ShotTelemetry t = potted(pot.target);
        t.*spoil = true;
        CHECK_FALSE(isGood(0, pot, shot, t, pot.table, false, top));
    }

    TableState after = stop.table;
    const auto stopAt = [&](Vec2 p) { after.cueBall().pos = {p.x, after.cueBall().pos.y, p.z}; };
    stopAt(stop.circle->centre + Vec2{stop.circle->radius * 0.99, 0.0});
    CHECK(isGood(1, stop, shot, potted(stop.target), after, false, top));
    stopAt(stop.circle->centre + Vec2{stop.circle->radius * 1.01, 0.0});
    CHECK_FALSE(isGood(1, stop, shot, potted(stop.target), after, false, top));

    // Off a cushion: a touch before the ball is met does not count
    const Layout off = layoutOf(12, 0, b.geom);
    after = off.table;
    stopAt(off.circle->centre);
    ShotTelemetry t = potted(off.target);
    t.events.push_back(hit(ImpactType::BallCushion, kCueBallId, -1));
    t.events.push_back(hit(ImpactType::BallBall, kCueBallId, off.target));
    CHECK_FALSE(isGood(12, off, shot, t, after, false, top));
    t.events.push_back(hit(ImpactType::BallCushion, off.target, -1));
    CHECK_FALSE(isGood(12, off, shot, t, after, false, top));
    t.events.push_back(hit(ImpactType::BallCushion, kCueBallId, -1));
    CHECK(isGood(12, off, shot, t, after, false, top));

    // Back towards the player, and off the cushion to the right
    const Layout back = layoutOf(2, 0, b.geom), side = layoutOf(4, 0, b.geom);
    const Vec2 toPlayer = (whiteOf(back.table) - back.aimAt).normalized();
    after = back.table;
    stopAt(back.aimAt + toPlayer * 0.16);
    CHECK(isGood(2, back, shot, potted(back.target), after, false, top));
    stopAt(back.aimAt + toPlayer * 0.14);
    CHECK_FALSE(isGood(2, back, shot, potted(back.target), after, false, top));
    ShotTelemetry rail{};
    rail.events.push_back(hit(ImpactType::BallCushion, kCueBallId, -1));
    rail.events.back().position = {whiteOf(side.table).x, 0.0, -1.24};
    shot.tipOffsetX = 0.3;
    after = side.table;
    stopAt(whiteOf(side.table) + Vec2{0.26, 0.4}); // The player looks up the table: right is +x
    CHECK(isGood(4, side, shot, rail, after, false, top));
    stopAt(whiteOf(side.table) + Vec2{-0.26, 0.4});
    CHECK_FALSE(isGood(4, side, shot, rail, after, false, top));
    // Rolled at the side cushion: right of where it started, but not by side spin
    ShotTelemetry across = rail;
    across.events.back().position = {0.60, 0.0, 0.1};
    stopAt(whiteOf(side.table) + Vec2{0.4, 0.0});
    CHECK_FALSE(isGood(4, side, shot, across, after, false, top));
    shot.tipOffsetX = 0.0;

    // The safe circle: low and with power
    const Layout low = layoutOf(5, 0, b.geom);
    shot.tipOffsetY = -0.35;
    shot.cueSpeed = 0.5 * top;
    CHECK(isGood(5, low, shot, potted(low.target), low.table, false, top));
    shot.cueSpeed = 0.3 * top;
    CHECK_FALSE(isGood(5, low, shot, potted(low.target), low.table, false, top));
    shot.cueSpeed = 0.5 * top;
    shot.tipOffsetY = 0.35;
    CHECK_FALSE(isGood(5, low, shot, potted(low.target), low.table, false, top));

    // Any spin will do where the exercise asks for none
    shot = {};
    shot.cueSpeed = 2.0;
    for (const Vec2 tip : {Vec2{0.0, 0.3}, Vec2{-0.3, 0.0}, Vec2{0.3, -0.3}}) {
        shot.tipOffsetX = tip.x;
        shot.tipOffsetY = tip.z;
        CHECK(isGood(0, pot, shot, potted(pot.target), pot.table, false, top));
    }

    // The jump: the ball in the way must not be touched first
    const Layout jump = layoutOf(6, 0, b.geom);
    ShotTelemetry clean{};
    clean.firstHitBallId = jump.target;
    CHECK(isGood(6, jump, {}, clean, jump.table, false, top));
    clean.firstHitBallId = 8;
    CHECK_FALSE(isGood(6, jump, {}, clean, jump.table, false, top));
    clean.firstHitBallId = jump.target; // Round it, off a cushion
    clean.events.push_back(hit(ImpactType::BallCushion, kCueBallId, -1));
    clean.events.push_back(hit(ImpactType::BallBall, kCueBallId, jump.target));
    CHECK_FALSE(isGood(6, jump, {}, clean, jump.table, false, top));
    clean.events.front().type = ImpactType::BallJaw; // ... or off the corner of a pocket
    CHECK_FALSE(isGood(6, jump, {}, clean, jump.table, false, top));
}

TEST_CASE("A lesson goes on until it works", "[training]") {
    Session s(0);
    CHECK(s.shotDone(false, 0, false) == Session::Next::SetUp);
    CHECK(s.shotDone(false, 0, false) == Session::Next::SetUp);
    CHECK(s.misses() == 2);
    CHECK_FALSE(s.finished());
    CHECK(s.shotDone(true, 1, true) == Session::Next::Finished);
    CHECK(s.finished());
    CHECK(starsFor(0, 1) == 0); // Lessons have a tick, not stars
}

TEST_CASE("A drill of five tries counts the good ones and gives stars", "[training]") {
    Session s(7);
    const bool tries[]{true, false, true, true, true};
    for (int i = 0; i < kTries; ++i) {
        CHECK(s.attempt() == i);
        CHECK(s.shotDone(tries[i], 1, true) == (i < 4 ? Session::Next::SetUp : Session::Next::Finished));
    }
    CHECK(s.score() == 4);
    CHECK(starsFor(7, s.score()) == 2);
    CHECK(s.shotDone(true, 1, true) == Session::Next::Finished); // Nothing counts after the end
    CHECK(s.score() == 4);
    CHECK(s.tries().size() == 5);
}

TEST_CASE("A run counts balls until a miss or a clear table", "[training]") {
    Session s(16);
    CHECK(s.shotDone(true, 1, false) == Session::Next::PlayOn);
    CHECK(s.shotDone(true, 2, false) == Session::Next::PlayOn);
    CHECK(s.shotDone(false, 1, false) == Session::Next::Finished); // Potted with the white: does not count
    CHECK(s.score() == 3);
    CHECK(starsFor(16, 3) == 1);
    Session clear(14);
    CHECK(clear.shotDone(true, 3, true) == Session::Next::Finished);
    CHECK(clear.score() == 3);
}

TEST_CASE("Stars can be reached and get harder", "[training]") {
    for (int id = kLessons; id < kExercises; ++id) {
        CAPTURE(id);
        const Exercise& e = exercise(id);
        CHECK(0 < e.starsAt[0]);
        CHECK(e.starsAt[0] < e.starsAt[1]);
        CHECK(e.starsAt[1] < e.starsAt[2]);
        CHECK(e.starsAt[2] <= e.most);
        CHECK(starsFor(id, 0) == 0);
        CHECK(starsFor(id, e.most) == 3);
    }
}

TEST_CASE("A drill plays by its own rules through the match controller", "[training][match]") {
    MatchController mc;
    mc.startMatch(matchFor(8, 1));
    CHECK(mc.phase() == TurnPhase::Aiming);
    CHECK_FALSE(mc.isPractice()); // No undo or moving balls about
    CHECK_FALSE(mc.rulesState().isBreakShot);
    const TableState start = mc.table();
    CHECK(ballsLeft(start) == 1);

    // The white goes straight into the nearest corner: noted as a foul, but the turn stays
    ShotInput s{};
    const Vec2 corner = mc.geometry().pockets()[4].mouthCenter;
    s.aimYaw = yawTo(whiteOf(start), corner);
    s.cueSpeed = 3.0;
    REQUIRE(mc.executeShot(s));
    for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    REQUIRE(mc.lastTelemetry().cueBallPocketed);
    CHECK(mc.rulesState().lastFoul.occurred);
    CHECK(mc.phase() == TurnPhase::Aiming);
    CHECK(mc.rulesState().activePlayer == 0);
    CHECK(pool::isOnTable(mc.table().cueBall()));

    mc.restartFrame(); // The balls go straight back
    for (std::size_t i = 0; i < start.balls.size(); ++i) CHECK((mc.table().balls[i].pos - start.balls[i].pos).length() == 0.0);
    CHECK_FALSE(mc.rulesState().lastFoul.occurred);
}

TEST_CASE("The snooker drills keep the order of the balls", "[training][snooker]") {
    MatchController lineUp, colours;
    lineUp.startMatch(matchFor(17, 0));
    CHECK(lineUp.rulesState().snooker.ballOn == BallOnType::Red);
    colours.startMatch(matchFor(18, 0));
    CHECK(colours.rulesState().snooker.ballOn == BallOnType::SpecificColor);
    CHECK(colours.rulesState().snooker.specificColorOn == BallColor::Yellow);
    CHECK(ballsLeft(colours.table()) == exercise(18).most);
    for (MatchController* mc : {&lineUp, &colours}) {
        CHECK(mc->phase() == TurnPhase::Aiming);
        CHECK(mc->rulesState().ruleset == GameRulesetType::Snooker);
    }
}

namespace {
// Plays on by the drill's own rules until `goal` balls have been potted without a miss
bool canRun(const IRuleset& rules, const RulesState& r0, const TableState& t0, const Bench& b, int potted, int goal, int& budget) {
    if (potted >= goal) return true;
    const Vec2 white = whiteOf(t0);
    for (const int id : rules.legalTargets(r0, t0)) {
        const Vec2 at{t0.balls[static_cast<std::size_t>(id)].pos.x, t0.balls[static_cast<std::size_t>(id)].pos.z};
        for (const auto& pocket : b.geom.pockets()) {
            const Vec2 line = (pocket.mouthCenter - at).normalized();
            const Vec2 hit = at - line * (2.0 * b.geom.spec().ballRadius);
            if ((hit - white).normalized().dot(line) < 0.4) continue;
            for (const double tipY : {0.0, -0.3, 0.3})
                for (const double v : {1.2, 1.8, 2.8}) {
                    if (--budget < 0) return false;
                    ShotInput s{};
                    s.aimYaw = yawTo(white, hit);
                    s.cueSpeed = v;
                    s.tipOffsetY = tipY;
                    s.elevationDeg = b.geom.computeMinCueElevationDeg(t0, s.aimYaw);
                    TableState t = t0;
                    RulesState r = r0;
                    rules.prepareShot(r, t);
                    const ShotTelemetry told = b.solver.simulateShotToRest(t, s);
                    if (told.firstHitBallId != id || told.pocketedBallIds.empty() || told.cueBallPocketed || told.miscue) continue;
                    rules.evaluateShot(r, t, told);
                    if (r.lastFoul.occurred || r.activePlayer != 0) continue;
                    const int now = potted + static_cast<int>(told.pocketedBallIds.size());
                    if (now >= goal || (r.phase == TurnPhase::Aiming && canRun(rules, r, t, b, now, goal, budget))) return true;
                }
        }
    }
    return false;
}
} // namespace

TEST_CASE("The snooker drills can be played for all three stars", "[training][snooker]") {
    for (const int id : {17, 18}) {
        CAPTURE(id);
        const Bench b(id);
        const auto rules = makeDrillRuleset(GameRulesetType::Snooker, b.geom);
        const TableState start = layoutOf(id, 0, b.geom).table;
        RulesState r{};
        rules->startDrill(r, start);
        int budget = 20000;
        CHECK(canRun(*rules, r, start, b, 0, exercise(id).starsAt[2], budget));
    }
}

TEST_CASE("An exercise keeps the shot clock it is given", "[training]") {
    for (const int id : {8, 18}) {
        MatchConfig c = matchFor(id, 0);
        CHECK((c.tableSize == TableSizeOption::WPBSA_12ft) == (c.ruleset == GameRulesetType::Snooker)); // Full size
        c.shotClockEnabled = true;
        c.shotClockSeconds = 20.0;
        MatchController mc;
        mc.startMatch(c);
        CHECK(mc.shotClock().enabled);
        CHECK(mc.shotClock().limitSeconds == 20.0);
    }
}
