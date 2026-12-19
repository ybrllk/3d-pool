#include <catch2/catch_test_macros.hpp>

#include "core/nineball_rules.hpp"

using namespace snooker;

namespace {

struct NineBallFixture {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    NineBallRules rules{geom};
    RulesState state{};
    TableState table{};

    NineBallFixture() {
        rules.startFrame(state, table, 0, 11, false);
        state.phase = TurnPhase::Aiming;
    }

    int idOfNumber(int n) const {
        for (const auto& b : table.balls)
            if (b.id != kCueBallId && pool::isOnTable(b) && b.number == n) return b.id;
        return -1;
    }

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

    // Legal break: hit the 1, pot the 2, shooter continues.
    void legalBreak() { shoot(idOfNumber(1), {idOfNumber(2)}, true); }
};

} // namespace

TEST_CASE("9-Ball rack holds balls 1-9 and the 1 is the first ball on", "[rules][nineball]") {
    NineBallFixture f;
    for (int n = 1; n <= 9; ++n) REQUIRE(f.idOfNumber(n) >= 0);
    REQUIRE(f.idOfNumber(10) < 0);
    REQUIRE(f.rules.legalTargets(f.state, f.table) == std::vector<int>{f.idOfNumber(1)});
}

TEST_CASE("9-Ball break that pots a ball keeps the turn and enables push-out",
          "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 0);
    REQUIRE(f.rules.canDeclarePushOut(f.state));
}

TEST_CASE("9-Ball dry break with fewer than 4 rails is a foul", "[rules][nineball]") {
    NineBallFixture f;
    f.shoot(f.idOfNumber(1), {}, true, 0b11u << 1);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
}

TEST_CASE("9-Ball hitting a higher ball before the lowest is a foul", "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    f.shoot(f.idOfNumber(5), {f.idOfNumber(5)}, true);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
    REQUIRE(f.state.consecutiveFouls[0] == 1);
}

TEST_CASE("9-Ball legal combination on the 9 wins the rack", "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    const int nine = f.idOfNumber(9);
    f.shoot(f.idOfNumber(1), {nine}, true);
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 0);
}

TEST_CASE("9-Ball 9 potted on a foul is respotted and the rack continues", "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    const int nine = f.idOfNumber(9);
    f.shoot(f.idOfNumber(1), {nine, kCueBallId}, true);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
    REQUIRE(pool::isOnTable(f.table.balls[nine]));
}

TEST_CASE("9-Ball three consecutive fouls by one player lose the rack", "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    for (int foulNo = 1; foulNo <= 3; ++foulNo) {
        REQUIRE(f.state.activePlayer == 0);
        f.state.phase = TurnPhase::Aiming; // ball in hand placed
        f.shoot(-1, {}, false);            // complete miss
        if (foulNo < 3) {
            REQUIRE(f.state.phase == TurnPhase::BallInHandAnywhere);
            REQUIRE(f.state.consecutiveFouls[0] == foulNo);
            // Opponent plays a legal safety that hands the table back.
            f.state.phase = TurnPhase::Aiming;
            f.shoot(f.idOfNumber(1), {}, true);
            REQUIRE(f.state.consecutiveFouls[0] == foulNo);
        }
    }
    REQUIRE(f.state.phase == TurnPhase::FrameOver);
    REQUIRE(f.state.frameWinner == 1);
}

TEST_CASE("9-Ball a legal shot resets the shooter's consecutive-foul count",
          "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    f.shoot(-1, {}, false);              // P1 foul #1
    f.state.phase = TurnPhase::Aiming;
    f.shoot(f.idOfNumber(1), {}, true); // P2 legal safety
    f.shoot(f.idOfNumber(1), {}, true); // P1 legal safety
    REQUIRE(f.state.consecutiveFouls[0] == 0);
}

TEST_CASE("9-Ball push-out: no contact needed, opponent may pass it back", "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    REQUIRE(f.rules.canDeclarePushOut(f.state));
    f.state.pushOutDeclared = true;
    f.shoot(-1, {}, false); // a push-out may contact nothing
    REQUIRE_FALSE(f.state.lastFoul.occurred);
    REQUIRE(f.state.phase == TurnPhase::PushOutDecision);
    REQUIRE(f.state.activePlayer == 1);

    f.rules.applyPushOutChoice(f.state, f.table, /*playFromHere=*/false);
    REQUIRE(f.state.phase == TurnPhase::Aiming);
    REQUIRE(f.state.activePlayer == 0);
    REQUIRE_FALSE(f.rules.canDeclarePushOut(f.state));
}

TEST_CASE("9-Ball push-out: opponent accepting plays from the new position",
          "[rules][nineball]") {
    NineBallFixture f;
    f.legalBreak();
    f.state.pushOutDeclared = true;
    f.shoot(-1, {}, false);
    f.rules.applyPushOutChoice(f.state, f.table, /*playFromHere=*/true);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.phase == TurnPhase::Aiming);
}

TEST_CASE("9-Ball shot-clock foul before the break keeps the rack unbroken",
          "[rules][nineball]") {
    NineBallFixture f;
    f.rules.applyTimeFoul(f.state, f.table);
    REQUIRE(f.state.lastFoul.occurred);
    REQUIRE(f.state.activePlayer == 1);
    REQUIRE(f.state.isBreakShot);
    REQUIRE(f.state.phase == TurnPhase::BallInHandBehindHeadString);
}

TEST_CASE("9-Ball Free Practice never loses the rack on repeated fouls", "[rules][nineball]") {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    NineBallRules rules{geom};
    RulesState state{};
    TableState table{};
    rules.startFrame(state, table, 0, 3, /*practice=*/true);
    for (int i = 0; i < 5; ++i) {
        state.phase = TurnPhase::Aiming;
        state.activePlayer = 0; // Practice: one player
        rules.prepareShot(state, table);
        ShotTelemetry t{};
        rules.evaluateShot(state, table, t); // Complete miss
        REQUIRE(state.lastFoul.occurred);
        REQUIRE(state.phase != TurnPhase::FrameOver);
    }
}
