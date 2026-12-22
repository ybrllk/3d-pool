#include <cstdint>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/match_controller.hpp"
#include "core/snooker_rules.hpp"

using namespace snooker;
using Catch::Approx;

namespace {
TableState clearTable(const TableGeometry& geom) {
    TableState t = geom.createStandardRack();
    for (auto& b : t.balls) {
        b.inTable = false;
        b.pocketed = true;
    }
    return t;
}

void setBall(TableState& t, const TableGeometry& geom, int id, Vec2 pos) {
    t.balls[id].inTable = true;
    t.balls[id].pocketed = false;
    t.balls[id].pos = {pos.x, geom.spec().ballRadius, pos.z};
    t.balls[id].vel = {0, 0, 0};
    t.balls[id].angVel = {0, 0, 0};
}
} // namespace

TEST_CASE("Standard red -> color -> red scoring and color respotting", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table;
    FrameState frame;
    rules.startNewFrame(frame, table, 0);
    frame.phase = TurnPhase::Aiming;

    // 1. Pot a red
    rules.recordPreShotSnapshot(frame, table);
    table.balls[kFirstRedId].pocketed = true;
    ShotTelemetry t1{};
    t1.firstHitBallId = kFirstRedId;
    t1.pocketedBallIds = {kFirstRedId};
    rules.evaluateShot(frame, table, t1);

    REQUIRE(frame.scores[0] == 1);
    REQUIRE(frame.currentBreak == 1);
    REQUIRE(frame.activePlayer == 0);
    REQUIRE(frame.ballOn == BallOnType::AnyColor);

    // 2. Nominate and pot Black (7 pts) -> Black MUST be respotted
    rules.nominateColor(frame, BallColor::Black);
    rules.recordPreShotSnapshot(frame, table);
    table.balls[kBlackId].pocketed = true;
    ShotTelemetry t2{};
    t2.firstHitBallId = kBlackId;
    t2.pocketedBallIds = {kBlackId};
    rules.evaluateShot(frame, table, t2);

    REQUIRE(frame.scores[0] == 8);
    REQUIRE(frame.currentBreak == 8);
    REQUIRE(frame.ballOn == BallOnType::Red);
    REQUIRE_FALSE(table.balls[kBlackId].pocketed);
}

TEST_CASE("WPBSA foul penalty takes maximum of 4, ball on, or wrong ball involved", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table;
    FrameState frame;
    rules.startNewFrame(frame, table, 0);
    frame.phase = TurnPhase::Aiming;

    // Player 0 is on Red, hits Black first -> 7 point foul to Player 1
    rules.recordPreShotSnapshot(frame, table);
    ShotTelemetry tel{};
    tel.firstHitBallId = kBlackId;
    rules.evaluateShot(frame, table, tel);

    REQUIRE(frame.phase == TurnPhase::FoulDecision);
    REQUIRE(frame.lastFoul.occurred);
    REQUIRE(frame.lastFoul.penaltyPoints == 7);
    REQUIRE(frame.scores[1] == 7);
    REQUIRE(frame.lastFoul.isMissEligible);
}

TEST_CASE("Foul & a Miss restores exact pre-shot positions and 3rd miss forfeits frame", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table;
    FrameState frame;
    rules.startNewFrame(frame, table, 0);
    frame.phase = TurnPhase::Aiming;

    const Vec3 originalCuePos = table.cueBall().pos;

    for (int miss = 1; miss <= 3; ++miss) {
        rules.recordPreShotSnapshot(frame, table);
        REQUIRE_FALSE(frame.wasSnookeredBeforeShot);

        // Simulate cue ball moving elsewhere and missing all balls
        table.cueBall().pos = {0.5, geom.spec().ballRadius, 0.2};
        ShotTelemetry tel{};
        tel.firstHitBallId = -1;
        rules.evaluateShot(frame, table, tel);

        if (miss < 3) {
            REQUIRE(frame.phase == TurnPhase::FoulDecision);
            REQUIRE(frame.lastFoul.isMissEligible);
            if (miss == 2) REQUIRE(frame.lastFoul.twoMissWarning);

            // Opponent demands Foul & a Miss restore
            rules.applyFoulChoice(frame, table, FoulChoice::RestoreAndReplay);
            REQUIRE(frame.activePlayer == 0);
            REQUIRE(table.cueBall().pos.x == originalCuePos.x);
            REQUIRE(table.cueBall().pos.z == originalCuePos.z);
        } else {
            // 3rd consecutive un-snookered miss forfeits frame!
            REQUIRE(frame.phase == TurnPhase::FrameOver);
            REQUIRE(frame.lastFoul.frameForfeitedByThreeMisses);
            REQUIRE(frame.frameWinner == 1);
        }
    }
}

TEST_CASE("Free Ball detection triggers when snookered behind non-on ball after foul", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table = clearTable(geom);

    // Only one Red remains at (0, -0.8), Pink directly blocks it at (0, -0.4), Cue at (0, 0.0)
    setBall(table, geom, kCueBallId, {0.0, 0.0});
    setBall(table, geom, kPinkId, {0.0, -0.4});
    setBall(table, geom, kFirstRedId, {0.0, -0.8});

    FrameState frame{};
    frame.activePlayer = 0;
    frame.ballOn = BallOnType::Red;
    frame.phase = TurnPhase::Aiming;
    rules.recordPreShotSnapshot(frame, table);

    // Player 0 hits Pink first (foul) leaving Player 1 snookered behind Pink on the Red
    ShotTelemetry tel{};
    tel.firstHitBallId = kPinkId;
    rules.evaluateShot(frame, table, tel);

    REQUIRE(frame.phase == TurnPhase::FoulDecision);
    REQUIRE(frame.lastFoul.freeBallAvailable);

    // Player 1 chooses to play from here -> Free Ball becomes active
    rules.applyFoulChoice(frame, table, FoulChoice::PlayFromHere);
    REQUIRE(frame.activePlayer == 1);
    REQUIRE(frame.freeBallActive);
    REQUIRE(rules.nominateFreeBall(frame, table, kPinkId));
}

TEST_CASE("Touching ball rule allows playing away cleanly and penalizes moving it", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table = clearTable(geom);
    const double twoR = 2.0 * geom.spec().ballRadius;

    setBall(table, geom, kCueBallId, {0.0, 0.0});
    setBall(table, geom, kFirstRedId, {0.0, -(twoR + 0.0002)});
    setBall(table, geom, kBlackId, {0.5, -0.5});

    FrameState frame{};
    frame.activePlayer = 0;
    frame.ballOn = BallOnType::Red;
    frame.phase = TurnPhase::Aiming;
    rules.recordPreShotSnapshot(frame, table);

    REQUIRE(frame.touching.isTouching);
    REQUIRE(frame.touching.ballId == kFirstRedId);
    REQUIRE(frame.touching.isBallOn);

    // Playing away without hitting anything else is legal
    ShotTelemetry legalAway{};
    legalAway.firstHitBallId = -1;
    legalAway.touchingBallMoved = false;
    rules.evaluateShot(frame, table, legalAway);
    REQUIRE_FALSE(frame.lastFoul.occurred);
    REQUIRE(frame.phase == TurnPhase::Aiming);
    REQUIRE(frame.activePlayer == 1);

    // Pushing / moving the touching ball is a foul
    frame.activePlayer = 0;
    rules.recordPreShotSnapshot(frame, table);
    ShotTelemetry pushFoul{};
    pushFoul.firstHitBallId = kFirstRedId;
    pushFoul.touchingBallMoved = true;
    rules.evaluateShot(frame, table, pushFoul);
    REQUIRE(frame.lastFoul.occurred);
    REQUIRE(frame.phase == TurnPhase::FoulDecision);
}

TEST_CASE("Re-spotted Black triggers when frame is tied after final black", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table = clearTable(geom);

    setBall(table, geom, kCueBallId, {0.0, 0.0});
    setBall(table, geom, kBlackId, {0.0, -1.4605});

    FrameState frame{};
    frame.activePlayer = 0;
    frame.scores = {40, 47};
    frame.ballOn = BallOnType::SpecificColor;
    frame.specificColorOn = BallColor::Black;
    frame.phase = TurnPhase::Aiming;
    rules.recordPreShotSnapshot(frame, table);

    // Player 0 pots final Black -> 47-47 tie -> Re-spotted Black!
    table.balls[kBlackId].pocketed = true;
    ShotTelemetry potBlack{};
    potBlack.firstHitBallId = kBlackId;
    potBlack.pocketedBallIds = {kBlackId};
    rules.evaluateShot(frame, table, potBlack);

    REQUIRE(frame.isRespottedBlack);
    REQUIRE(frame.phase == TurnPhase::PlaceCueInD);
    REQUIRE_FALSE(table.balls[kBlackId].pocketed);
    REQUIRE(frame.scores[0] == 47);
    REQUIRE(frame.scores[1] == 47);
}

TEST_CASE("A foul on the final black that ties the frame is still a foul", "[rules]") {
    TableGeometry geom;
    SnookerRules rules(geom);
    TableState table = clearTable(geom);
    setBall(table, geom, kCueBallId, {0.0, 0.0});
    setBall(table, geom, kBlackId, {0.0, -1.4605});
    FrameState frame{};
    frame.activePlayer = 0;
    frame.scores = {47, 40};
    frame.ballOn = BallOnType::SpecificColor;
    frame.specificColorOn = BallColor::Black;
    frame.phase = TurnPhase::Aiming;
    rules.recordPreShotSnapshot(frame, table);

    // In-off while potting the black: 7 away, 47-47
    table.balls[kBlackId].pocketed = true;
    table.cueBall().pocketed = true;
    ShotTelemetry tel{};
    tel.firstHitBallId = kBlackId;
    tel.pocketedBallIds = {kBlackId, kCueBallId};
    tel.cueBallPocketed = true;
    rules.evaluateShot(frame, table, tel);

    REQUIRE(frame.isRespottedBlack);
    CHECK(frame.scores == std::array<int, 2>{47, 47});
    CHECK(frame.lastFoul.occurred);
    CHECK(frame.lastFoul.offenderPlayer == 0);
}

TEST_CASE("Free Practice undo restores the exact pre-shot table", "[match]") {
    MatchController mc;
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Snooker;
    cfg.playMode = PlayMode::FreePractice;
    mc.startMatch(cfg);
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(false, true, mc.table())));

    const Vec3 beforePos = mc.table().cueBall().pos;
    ShotInput shot{};
    shot.aimYaw = 0.0;
    shot.cueSpeed = 1.5;
    REQUIRE(mc.executeShot(shot));
    for (int i = 0; i < 2400 && mc.phase() == TurnPhase::Simulating; ++i) {
        mc.update(1.0 / 60.0);
    }

    REQUIRE(mc.canUndo());
    REQUIRE(mc.undoPracticeShot());
    REQUIRE(mc.table().cueBall().pos.x == beforePos.x);
    REQUIRE(mc.table().cueBall().pos.z == beforePos.z);
}

TEST_CASE("Free Practice undo twice then retry replays the earlier shot on the same timeline",
          "[match]") {
    MatchController mc;
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;
    mc.startMatch(cfg);
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table())));
    auto settle = [&] {
        for (int i = 0; i < 4000 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    };

    ShotInput first{};
    first.aimYaw = 0.0;
    first.cueSpeed = 4.0;
    REQUIRE(mc.executeShot(first));
    settle();
    const TableState afterFirst = mc.table();

    ShotInput second{};
    second.aimYaw = 1.2;
    second.cueSpeed = 1.0;
    if (mc.phase() != TurnPhase::Aiming) {
        REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(false, false, mc.table())));
    }
    REQUIRE(mc.executeShot(second));
    settle();

    REQUIRE(mc.undoPracticeShot());
    REQUIRE(mc.undoPracticeShot());
    REQUIRE(mc.retryPracticeShot()); // Must replay `first`, not jump forward to `second`
    settle();
    for (std::size_t i = 0; i < afterFirst.balls.size(); ++i) {
        REQUIRE(mc.table().balls[i].pos.x == afterFirst.balls[i].pos.x);
        REQUIRE(mc.table().balls[i].pos.z == afterFirst.balls[i].pos.z);
    }
}

TEST_CASE("Snooker shot-clock foul resets ball on to red and offers the foul decision",
          "[rules][snooker]") {
    TableGeometry geom(TableSpec::joyQ8Snooker());
    auto ruleset = makeRuleset(GameRulesetType::Snooker, geom);
    RulesState rules{};
    TableState table{};
    ruleset->startFrame(rules, table, 0, 1, false);
    rules.phase = TurnPhase::Aiming;
    ruleset->onControllerEdit(rules, table);

    // Player 1 pots a red: a colour is now on.
    ruleset->prepareShot(rules, table);
    table.balls[kFirstRedId].pocketed = true;
    ShotTelemetry t{};
    t.firstHitBallId = kFirstRedId;
    t.pocketedBallIds = {kFirstRedId};
    ruleset->evaluateShot(rules, table, t);
    REQUIRE(rules.snooker.ballOn == BallOnType::AnyColor);
    REQUIRE(rules.activePlayer == 0);

    ruleset->applyTimeFoul(rules, table);
    REQUIRE(rules.lastFoul.occurred);
    REQUIRE(rules.lastFoul.penaltyPoints == 7); // Colour on: max(4, black) is charged
    REQUIRE(rules.scores[1] == 7);
    REQUIRE(rules.activePlayer == 1);
    REQUIRE(rules.phase == TurnPhase::FoulDecision);
    REQUIRE(rules.snooker.ballOn == BallOnType::Red);
    REQUIRE_FALSE(rules.lastFoul.replayAvailable);
}

TEST_CASE("Fixed-step counter matches the simulated shot time", "[match]") {
    MatchController mc;
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;
    mc.startMatch(cfg);
    REQUIRE(mc.fixedStepsTotal() == 0);
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table())));
    // Each shot adds exactly its simulated time in fixed steps; the total is cumulative
    auto playShot = [&](double speed, double frameDt) {
        if (mc.phase() != TurnPhase::Aiming) mc.placeCueBall(mc.geometry().findValidCueBallSpot(false, false, mc.table()));
        REQUIRE(mc.phase() == TurnPhase::Aiming);
        const std::uint64_t before = mc.fixedStepsTotal();
        ShotInput shot{};
        shot.cueSpeed = speed;
        REQUIRE(mc.executeShot(shot));
        for (int i = 0; i < 6000 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(frameDt);
        REQUIRE(mc.phase() != TurnPhase::Simulating);
        const double steps = mc.shotElapsedSeconds() / PhysicsSolver::kFixedDt;
        CHECK(static_cast<double>(mc.fixedStepsTotal() - before) == Approx(steps).margin(0.5));
        CHECK(mc.fixedStepsTotal() - before >= 60);
    };
    playShot(2.0, 1.0 / 144.0);
    const std::uint64_t afterFirst = mc.fixedStepsTotal();
    playShot(1.2, 1.0 / 60.0); // A different frame rate must not change the count per shot
    CHECK(mc.fixedStepsTotal() > afterFirst);
    // Counted since construction: a new match keeps the running total
    const std::uint64_t beforeRestart = mc.fixedStepsTotal();
    mc.startMatch(cfg);
    CHECK(mc.fixedStepsTotal() == beforeRestart);
}
