// The snooker jump shot: what counts as one, what it costs, and that pool keeps its jumps.
#include <catch2/catch_test_macros.hpp>

#include "app/text/match_text.hpp"
#include "app/text/language.hpp"
#include "core/match_controller.hpp"
#include "core/physics_solver.hpp"
#include "core/snooker_rules.hpp"

#include <cmath>
#include <vector>

using namespace snooker;

namespace {

struct Placed {
    int id;
    Vec2 at;
};

struct Table {
    TableGeometry geom{TableSpec::joyQ8Snooker()};
    PhysicsSolver solver{geom};
    TableState state = geom.createStandardRack();

    explicit Table(Vec2 cue, const std::vector<Placed>& balls) {
        for (auto& b : state.balls)
            if (b.id != kCueBallId) b.pocketed = true, b.inTable = false;
        put(kCueBallId, cue);
        for (const auto& p : balls) put(p.id, p.at);
    }
    void put(int id, Vec2 p) {
        auto& b = state.balls[static_cast<std::size_t>(id)];
        b.pocketed = false;
        b.inTable = true;
        pool::restoreToSlate(b, p, geom.spec().ballRadius);
    }
    ShotTelemetry play(double elevation, double speed, double yaw = 0.0) {
        ShotInput s{};
        s.elevationDeg = elevation;
        s.cueSpeed = speed;
        s.aimYaw = yaw;
        return solver.simulateShotToRest(state, s);
    }
};

constexpr int kRed = kFirstRedId;

} // namespace

TEST_CASE("Jump foul: passing clean over a ball counts, going round or into it does not", "[jumpfoul]") {
    const double R = TableSpec::joyQ8Snooker().ballRadius;
    const ShotTelemetry over = Table({0.0, 0.8}, {{kBlueId, {0.0, 0.65}}, {kRed, {0.0, 0.1}}}).play(55.0, 4.0);
    CHECK(over.firstHitBallId == kRed);
    CHECK(over.jump.ballId == kBlueId);
    // Over nothing but the edge of it is still over it
    const ShotTelemetry edge = Table({0.0, 0.8}, {{kBlueId, {1.6 * R, 0.65}}, {kRed, {0.0, 0.1}}}).play(55.0, 4.0);
    CHECK(edge.firstHitBallId == kRed);
    CHECK(edge.jump.ballId == kBlueId);
    // Beside it, in the air
    const ShotTelemetry beside = Table({0.0, 0.8}, {{kBlueId, {2.1 * R, 0.65}}, {kRed, {0.0, 0.1}}}).play(55.0, 4.0);
    CHECK(beside.firstHitBallId == kRed);
    CHECK(beside.jump.ballId == -1);
    // On the slate, into it
    const ShotTelemetry level = Table({0.0, 0.8}, {{kBlueId, {0.0, 0.65}}, {kRed, {0.0, 0.1}}}).play(0.0, 4.0);
    CHECK(level.firstHitBallId == kBlueId);
    CHECK(level.jump.ballId == -1);
    // Over it, and it hits nothing at all
    const ShotTelemetry alone = Table({0.0, 0.8}, {{kBlueId, {0.0, 0.65}}}).play(55.0, 3.0);
    CHECK(alone.jump.ballId == kBlueId);
}

TEST_CASE("Jump foul: hopping into the ball itself is allowed, unless it lands beyond it", "[jumpfoul]") {
    const double R = TableSpec::joyQ8Snooker().ballRadius;
    int into = 0, beyond = 0;
    for (double d = 0.10; d < 0.60; d += 0.01) {
        for (const double x : {0.0, 0.6 * R, 1.2 * R, 1.6 * R, 1.8 * R}) {
            Table t({0.0, 0.8}, {{kRed, {x, 0.8 - d}}});
            ShotInput s{};
            s.elevationDeg = 50.0;
            s.cueSpeed = 3.5;
            ShotTelemetry tel{};
            t.solver.applyCueStrike(t.state, s, &tel.events);
            int guard = 0;
            while (tel.firstHitBallId < 0 && ++guard < 2000) t.solver.stepFixed(t.state, &tel);
            if (tel.firstHitBallId < 0 || t.state.cueBall().pos.y < R + 0.012) continue;
            CAPTURE(d, x);
            // Where it comes down, watched from outside
            double lastVy = t.state.cueBall().vel.y;
            while (t.state.cueBall().pos.y > R + 1e-7 && !(lastVy < 0.0 && t.state.cueBall().vel.y > 0.0)) {
                lastVy = t.state.cueBall().vel.y;
                t.solver.stepFixed(t.state, &tel);
            }
            const double past = t.state.balls[kRed].pos.z - t.state.cueBall().pos.z;
            if (std::abs(past) < 0.01) continue; // Too close to call
            CHECK((tel.jump.ballId == kRed) == (past > 0.0));
            ++(past > 0.0 ? beyond : into);
        }
    }
    CHECK(into >= 5);
    CHECK(beyond >= 3);
}

TEST_CASE("Jump foul: hopping into two balls at once is not jumping one of them", "[jumpfoul]") {
    const double R = TableSpec::joyQ8Snooker().ballRadius;
    int split = 0;
    for (double gap = 1.01; gap < 1.5; gap += 0.04) {
        for (double z = 0.72; z > 0.55; z -= 0.01) {
            Table t({0.0, 0.8}, {{kRed, {-gap * R, z}}, {kRed + 1, {gap * R, z}}});
            ShotInput s{};
            s.elevationDeg = 25.0;
            s.cueSpeed = 2.0;
            ShotTelemetry tel{};
            t.solver.applyCueStrike(t.state, s, &tel.events);
            double height = 0.0;
            for (int i = 0; i < 2000 && !tel.jump.done; ++i) {
                height = t.state.cueBall().pos.y - R;
                t.solver.stepFixed(t.state, &tel);
            }
            if (tel.firstHitBallId < 0 || height < 0.005 || t.state.cueBall().pos.z < z + 0.005) continue;
            CAPTURE(gap, z);
            ++split;
            CHECK(tel.jump.ballId == -1);
        }
    }
    CHECK(split >= 5);
}

TEST_CASE("Jump foul: over two balls, the dearer one counts", "[jumpfoul]") {
    for (const auto& [near, far] : {std::pair{kRed, kBlackId}, std::pair{kBlackId, kRed}}) {
        CAPTURE(near);
        Table t({0.0, 1.2}, {{near, {0.0, 0.84}}, {far, {0.0, 0.787}}});
        const ShotTelemetry tel = t.play(30.0, 4.5);
        REQUIRE(tel.events.size() >= 2);
        CHECK(tel.events[1].type == ImpactType::BallCushion); // Past both, to the far end
        CHECK(tel.jump.ballId == kBlackId);
    }
}

TEST_CASE("Jump foul: a ball jumped after the first contact is no foul", "[jumpfoul]") {
    // Clips the red as it rises, then flies on over the blue
    const double R = TableSpec::joyQ8Snooker().ballRadius;
    ShotInput s{};
    s.elevationDeg = 55.0;
    s.cueSpeed = 5.0;
    int seen = 0;
    for (double x = 0.6 * R; x < 1.2 * R; x += 0.1 * R) {
        const Placed red{kRed, {x, 0.8 - 0.08}};
        Table alone({0.0, 0.8}, {red}); // Where does it fly on its own?
        ShotTelemetry tel{};
        alone.solver.applyCueStrike(alone.state, s, &tel.events);
        Vec3 top{};
        for (int i = 0; i < 240 && !(i > 0 && alone.state.cueBall().vel.y < 0.0); ++i) {
            alone.solver.stepFixed(alone.state, &tel);
            top = alone.state.cueBall().pos;
        }
        if (tel.firstHitBallId != kRed || top.y < 3.2 * R) continue;
        Table t({0.0, 0.8}, {red, {kBlueId, {top.x, top.z}}});
        const Vec3 blue = t.state.balls[kBlueId].pos;
        if (std::hypot(blue.x - x, blue.z - 0.72) < 2.2 * R || std::hypot(blue.x, blue.z - 0.8) < 2.2 * R) continue;
        const ShotTelemetry over = t.solver.simulateShotToRest(t.state, s);
        REQUIRE(over.firstHitBallId == kRed);
        ++seen;
        CAPTURE(x / R, top.y / R);
        CHECK(over.jump.ballId != kBlueId);
    }
    CHECK(seen >= 3);
}

TEST_CASE("Jump foul: it costs the ball on or the ball jumped, 4 at least, and is not a miss", "[jumpfoul][rules]") {
    const TableGeometry geom(TableSpec::joyQ8Snooker());
    const SnookerRules rules(geom);
    const auto play = [&](int jumped, bool potsRed = false) {
        TableState table;
        FrameState f;
        rules.startNewFrame(f, table, 0);
        f.phase = TurnPhase::Aiming;
        rules.recordPreShotSnapshot(f, table);
        ShotTelemetry tel{};
        tel.firstHitBallId = kRed; // The ball on, hit first: a good shot otherwise
        tel.jump.ballId = jumped;
        if (potsRed) {
            tel.pocketedBallIds.push_back(kRed);
            table.balls[kRed].pocketed = true;
        }
        rules.evaluateShot(f, table, tel);
        return f;
    };
    CHECK_FALSE(play(-1).lastFoul.occurred);
    CHECK(play(kRed + 1).lastFoul.penaltyPoints == 4);
    CHECK(play(kGreenId).lastFoul.penaltyPoints == 4);
    const FrameState blue = play(kBlueId, true);
    REQUIRE(blue.lastFoul.occurred);
    CHECK(blue.lastFoul.penaltyPoints == 5);
    CHECK_FALSE(blue.lastFoul.isMissEligible);
    CHECK(blue.scores[0] == 0); // The pot counts for nothing
    CHECK(blue.scores[1] == 5);
    CHECK(blue.phase == TurnPhase::FoulDecision);
    CHECK(blue.lastFoul.cause == FoulCause{FoulCode::JumpedBall, static_cast<int>(BallColor::Blue)});
    CHECK(play(kBlackId).lastFoul.penaltyPoints == 7);
}

TEST_CASE("Jump foul: called in a snooker match, never in 8-ball or 9-ball", "[jumpfoul][match]") {
    for (const auto mode : {GameRulesetType::Snooker, GameRulesetType::Heyball, GameRulesetType::NineBall}) {
        CAPTURE(static_cast<int>(mode));
        MatchConfig cfg{};
        cfg.ruleset = mode;
        cfg.playMode = PlayMode::FreePractice;
        MatchController mc;
        mc.startMatch(cfg);
        // The ball on is behind another one, straight ahead
        const int blocker = mode == GameRulesetType::Snooker ? kBlueId : 9;
        const int on = 1;
        REQUIRE(mc.moveBallInPractice(kCueBallId, {0.35, 0.9}));
        REQUIRE(mc.moveBallInPractice(blocker, {0.35, 0.75}));
        REQUIRE(mc.moveBallInPractice(on, {0.35, 0.2}));
        if (isPlacementPhase(mc.phase())) REQUIRE(mc.confirmCueBallPlacement());
        ShotInput s{};
        s.elevationDeg = 55.0;
        s.cueSpeed = 4.0;
        REQUIRE(mc.executeShot(s));
        for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
        const bool jumpFoul = mc.rulesState().lastFoul.cause.code == FoulCode::JumpedBall;
        CHECK(jumpFoul == (mode == GameRulesetType::Snooker));
        CHECK(mc.lastTelemetry().firstHitBallId == on);
        CHECK(mc.lastTelemetry().jump.ballId == blocker);
    }
}

TEST_CASE("Jump foul: its words in both languages", "[jumpfoul][text]") {
    const FoulCause c{FoulCode::JumpedBall, static_cast<int>(BallColor::Blue)};
    const auto before = text::language();
    text::setLanguage(text::Language::English);
    CHECK(text::foulText(c) == "Jumped over Blue");
    text::setLanguage(text::Language::Chinese);
    CHECK(text::foulText(c) == "母球跳过了蓝球");
    text::setLanguage(before);
}
