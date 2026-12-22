#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/ai_player.hpp"
#include "core/heyball_rules.hpp"
#include "core/match_controller.hpp"
#include "core/physics_solver.hpp"

using namespace snooker;

namespace {

struct HeyballFixture {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    HeyballRules rules{geom};
    RulesState state{};
    TableState table{};
    int potPocket = 0; // Pocket index the next shoot() drops its potted balls into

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
            table.balls[id].pocketIndex = potPocket;
            t.pocketedBallIds.push_back(id);
            if (id == kCueBallId) t.cueBallPocketed = true;
        }
        rules.evaluateShot(state, table, t);
    }

    // Plays a legal break that pots one solid, leaving the table open.
    void legalBreak() {
        shoot(firstOf(BallGroup::Solid), {firstOf(BallGroup::Solid)}, true);
    }

    // Break, P1 takes solids, then every solid leaves the table: P1 is on the 8.
    void onTheEight() {
        legalBreak();
        shoot(firstOf(BallGroup::Solid), {firstOf(BallGroup::Solid)}, true);
        for (auto& b : table.balls)
            if (b.inTable && b.group == BallGroup::Solid) b.pocketed = true;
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

TEST_CASE("Heyball potting the 8 legally in the called pocket wins the rack",
          "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 4;
    f.potPocket = 4;
    f.shoot(eight, {eight}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 0);
    REQUIRE(f.state.calledPocket == -1);
}

TEST_CASE("Heyball potting the 8 needs no rail afterwards (the pot is the rail)",
          "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 3;
    f.potPocket = 3;
    f.shoot(eight, {eight}, false);
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.frameWinner == 0);
}

TEST_CASE("Heyball 8 in a pocket other than the called one loses the rack",
          "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 0;
    f.potPocket = 3;
    f.shoot(eight, {eight}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 1);
    REQUIRE_FALSE(f.state.lastFoul.occurred); // Not a foul: the rack is simply lost
    REQUIRE(f.state.notice.id == NoticeId::EightLoses);
    REQUIRE(f.state.notice.a == static_cast<int>(EightLoss::WrongPocket));
}

TEST_CASE("Heyball scratch with the 8 in the called pocket still loses",
          "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 1;
    f.potPocket = 1;
    f.shoot(eight, {eight, kCueBallId}, true);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("Heyball last group ball and the 8 on one shot is an early 8",
          "[rules][heyball][called]") {
    HeyballFixture f;
    f.legalBreak();
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true);
    int last = -1;
    for (auto& b : f.table.balls) {
        if (!b.inTable || b.pocketed || b.group != BallGroup::Solid) continue;
        if (last < 0) last = b.id;
        else b.pocketed = true;
    }
    REQUIRE_FALSE(f.rules.needsCalledPocket(f.state, f.table));
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 2;
    f.potPocket = 2;
    f.shoot(last, {last, eight}, true);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("Heyball a shot-clock foul drops the call", "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    f.state.calledPocket = 3;
    f.rules.applyTimeFoul(f.state, f.table);
    REQUIRE(f.state.calledPocket == -1);
    REQUIRE(f.state.activePlayer == 1);
}

TEST_CASE("Heyball 8 potted with no pocket called loses the rack", "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    REQUIRE(f.state.calledPocket == -1);
    f.shoot(eight, {eight}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("Heyball calling the pocket is needed only when shooting at the 8",
          "[rules][heyball][called]") {
    HeyballFixture f;
    REQUIRE_FALSE(f.rules.needsCalledPocket(f.state, f.table)); // Break
    f.legalBreak();
    REQUIRE_FALSE(f.rules.needsCalledPocket(f.state, f.table)); // Open table
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Solid)}, true);
    REQUIRE_FALSE(f.rules.needsCalledPocket(f.state, f.table)); // Solids still on the table
    for (auto& b : f.table.balls)
        if (b.inTable && b.group == BallGroup::Solid) b.pocketed = true;
    REQUIRE(f.rules.needsCalledPocket(f.state, f.table)); // P1 on the 8
    f.state.activePlayer = 1;
    REQUIRE_FALSE(f.rules.needsCalledPocket(f.state, f.table)); // P2 still has stripes
}

TEST_CASE("Heyball a called pocket covers one shot only", "[rules][heyball][called]") {
    HeyballFixture f;
    f.onTheEight();
    const int eight = f.firstOf(BallGroup::Eight);
    f.state.calledPocket = 2;
    f.shoot(eight, {}, true); // Miss: legal, turn passes
    REQUIRE(f.state.calledPocket == -1);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::Aiming);
}

TEST_CASE("Heyball group balls still count as flukes in any pocket", "[rules][heyball][called]") {
    HeyballFixture f;
    f.legalBreak();
    f.potPocket = 5;
    f.shoot(f.firstOf(BallGroup::Solid), {f.firstOf(BallGroup::Stripe)}, true);
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 0);
}

TEST_CASE("Match controller takes a called pocket only when the shot needs one",
          "[rules][heyball][called]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::Heyball;
    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE_FALSE(mc.needsCalledPocket());
    REQUIRE_FALSE(mc.setCalledPocket(2));
    REQUIRE(mc.calledPocket() == -1);
    REQUIRE(mc.setCalledPocket(-1)); // Clearing is always allowed
    REQUIRE_FALSE(mc.setCalledPocket(6));
}

TEST_CASE("AI calls the pocket it plays the 8 into", "[rules][heyball][called][ai]") {
    HeyballFixture f;
    f.onTheEight();
    // Only the 8 and some stripes remain; put the 8 near the right side pocket with the cue
    // ball straight behind it.
    const int eight = f.firstOf(BallGroup::Eight);
    const auto& pk = f.geom.pockets()[3];
    const Vec2 inward{-pk.outwardDir.x, -pk.outwardDir.z};
    const double R = f.geom.spec().ballRadius;
    pool::restoreToSlate(f.table.balls[eight], pk.mouthCenter + inward * 0.20, R);
    pool::restoreToSlate(f.table.cueBall(), pk.mouthCenter + inward * 0.55, R);
    for (auto& b : f.table.balls) {
        if (b.id == kCueBallId || b.id == eight || !pool::isOnTable(b)) continue;
        const Vec2 p{b.pos.x, b.pos.z};
        if ((p - (pk.mouthCenter + inward * 0.37)).length() < 0.25) b.pocketed = true;
    }
    REQUIRE(f.rules.needsCalledPocket(f.state, f.table));

    PhysicsSolver physics(f.geom);
    AIPlayer ai;
    ai.configure(AIDifficulty::Pro, 11);
    int called = -7;
    AIPlayer twin = ai;
    const ShotInput shot = ai.planShot(f.rules, physics, f.state, f.table, &called);
    REQUIRE(called == 3);
    int calledAgain = -7;
    const ShotInput again = twin.planShot(f.rules, physics, f.state, f.table, &calledAgain);
    REQUIRE(calledAgain == called); // Same seed, same plan
    REQUIRE(again.aimYaw == shot.aimYaw);

    // Outside the 8, nothing is called.
    HeyballFixture g;
    g.legalBreak();
    int none = -7;
    ai.planShot(g.rules, physics, g.state, g.table, &none);
    REQUIRE(none == -1);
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
