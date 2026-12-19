#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/heyball_rules.hpp"
#include "core/match_controller.hpp"

using namespace snooker;

namespace {

struct HeyballFixture {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    HeyballRules rules{geom};
    RulesState state{};
    TableState table{};

    HeyballFixture() {
        rules.startFrame(state, table, 0, 7, false);
        state.phase = TurnPhase::Aiming;
    }

    int firstOf(BallGroup g) const {
        for (const auto& b : table.balls)
            if (b.id != kCueBallId && pool::isOnTable(b) && b.group == g) return b.id;
        return -1;
    }

    // Marks the balls potted (as the solver leaves them) and evaluates the shot.
    void shoot(int firstHit, std::initializer_list<int> potted, bool railAfterContact,
               uint32_t railMask = 0) {
        rules.prepareShot(state, table);
        ShotTelemetry t{};
        t.firstHitBallId = firstHit;
        t.cushionHitAfterFirstContact = railAfterContact;
        t.objectBallsHitRailMask = railMask;
        for (int id : potted) {
            table.balls[id].pocketed = true;
            t.pocketedBallIds.push_back(id);
            if (id == kCueBallId) t.cueBallPocketed = true;
        }
        rules.evaluateShot(state, table, t);
    }

    // Plays a legal break that pots one solid, leaving the table open.
    void legalBreak() {
        shoot(firstOf(BallGroup::Solid), {firstOf(BallGroup::Solid)}, true);
    }
};

} // namespace

TEST_CASE("Heyball rack: 15 object balls, 57.15 mm, one 8-ball, 7 solids, 7 stripes",
          "[rules][heyball]") {
    HeyballFixture f;
    int solids = 0, stripes = 0, eights = 0;
    for (const auto& b : f.table.balls) {
        if (b.id == kCueBallId || !b.inTable) continue;
        if (b.group == BallGroup::Solid) ++solids;
        if (b.group == BallGroup::Stripe) ++stripes;
        if (b.group == BallGroup::Eight) ++eights;
    }
    REQUIRE(solids == 7);
    REQUIRE(stripes == 7);
    REQUIRE(eights == 1);
    REQUIRE(f.geom.spec().ballRadius * 2.0 == Catch::Approx(0.05715).margin(1e-5));
}

TEST_CASE("Heyball break that pots a ball is legal, keeps the table open and the turn",
          "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 0);
    REQUIRE(f.state.tableOpen);
    REQUIRE_FALSE(f.state.isBreakShot);
    REQUIRE(f.state.phase == TurnPhase::Aiming);
}

TEST_CASE("Heyball break with no pot and fewer than 4 rails is a foul with kitchen ball in hand",
          "[rules][heyball]") {
    HeyballFixture f;
    f.shoot(f.firstOf(BallGroup::Solid), {}, true, 0b111u << 1); // 3 balls to a rail
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::BallInHandBehindHeadString);
}

TEST_CASE("Heyball break with no pot but 4 balls to a rail is legal and passes the turn",
          "[rules][heyball]") {
    HeyballFixture f;
    f.shoot(f.firstOf(BallGroup::Solid), {}, true, 0b1111u << 1);
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::Aiming);
}

TEST_CASE("Heyball 8-ball potted on the break is respotted, not a loss", "[rules][heyball]") {
    HeyballFixture f;
    const int eight = f.firstOf(BallGroup::Eight);
    f.shoot(f.firstOf(BallGroup::Solid), {eight}, true);
    REQUIRE(f.state.phase != TurnPhase::FrameOver);
    REQUIRE(pool::isOnTable(f.table.balls[eight]));
}

TEST_CASE("Heyball first legal pot after the break assigns groups (flukes count)",
          "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    const int stripe = f.firstOf(BallGroup::Stripe);
    // Hit a solid first but a stripe drops: open table, any group ball may be hit.
    f.shoot(f.firstOf(BallGroup::Solid), {stripe}, true);
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE_FALSE(f.state.tableOpen);
    REQUIRE(f.state.playerGroup[0] == BallGroup::Stripe);
    REQUIRE(f.state.playerGroup[1] == BallGroup::Solid);
    REQUIRE(f.state.activePlayer == 0);
}

TEST_CASE("Heyball hitting the 8-ball first on an open table is a foul", "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Eight), {}, true);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
}

TEST_CASE("Heyball contact with no pot and no rail afterwards is a foul", "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {}, false);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
}

TEST_CASE("Heyball potting the 8 before clearing the group loses the rack", "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true); // P1 = solids
    REQUIRE(f.state.playerGroup[0] == BallGroup::Solid);
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Eight)}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("Heyball potting the 8 legally after clearing the group wins the rack",
          "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true);
    // Clear the remaining solids off the table.
    for (auto& b : f.table.balls)
        if (b.inTable && b.group == BallGroup::Solid) b.pocketed = true;
    const int eight = f.firstOf(BallGroup::Eight);
    f.shoot(eight, {eight}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 0);
}

TEST_CASE("Heyball scratch while potting the 8 loses the rack", "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true);
    for (auto& b : f.table.balls)
        if (b.inTable && b.group == BallGroup::Solid) b.pocketed = true;
    const int eight = f.firstOf(BallGroup::Eight);
    f.shoot(eight, {eight, kCueBallId}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("Heyball Free Practice: rearranging object balls ends break status",
          "[rules][heyball][practice]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    cfg.playMode = PlayMode::FreePractice;
    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE(mc.rulesState().isBreakShot);
    // Moving only the cue ball keeps the break.
    const Vec2 cueSpot = mc.geometry().findValidCueBallSpot(true, false, mc.table());
    REQUIRE(mc.moveBallInPractice(kCueBallId, cueSpot));
    REQUIRE(mc.rulesState().isBreakShot);
    // Moving an object ball out of the rack does not.
    int solid = -1;
    for (const auto& b : mc.table().balls)
        if (b.group == BallGroup::Solid) { solid = b.id; break; }
    REQUIRE(mc.moveBallInPractice(solid, Vec2{0.3, 0.2}));
    REQUIRE_FALSE(mc.rulesState().isBreakShot);
}

TEST_CASE("Heyball no rail after contact is a foul even when an opponent ball drops",
          "[rules][heyball]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true); // P1 = solids
    REQUIRE(f.state.playerGroup[0] == BallGroup::Solid);
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Stripe)}, false);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
}

TEST_CASE("Heyball any foul on the break gives ball in hand behind the head string",
          "[rules][heyball]") {
    HeyballFixture f;
    f.rules.prepareShot(f.state, f.table);
    ShotTelemetry t{};
    t.firstHitBallId = f.firstOf(BallGroup::Solid);
    t.cushionHitAfterFirstContact = true;
    t.objectBallsHitRailMask = 0b11111u << 1; // Legal 5-rail break ...
    t.ballOffTable = true;                    // ... but a ball left the table
    f.rules.evaluateShot(f.state, f.table, t);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.phase == TurnPhase::BallInHandBehindHeadString);
}

TEST_CASE("Heyball shot-clock foul before the break keeps the rack unbroken",
          "[rules][heyball]") {
    HeyballFixture f;
    REQUIRE(f.state.isBreakShot);
    f.rules.applyTimeFoul(f.state, f.table);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.isBreakShot);
    REQUIRE(f.state.phase == TurnPhase::BallInHandBehindHeadString);
}
