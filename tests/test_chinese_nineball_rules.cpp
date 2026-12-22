// Chinese tournament 9-ball: break judging, fouls and the 10 / 7 / 4 points.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/chinese_nineball_rules.hpp"
#include "core/match_controller.hpp"

#include <array>
#include <initializer_list>

using namespace snooker;

namespace {

constexpr uint32_t bits(std::initializer_list<int> ids) {
    uint32_t m = 0;
    for (int id : ids) m |= uint32_t{1} << id;
    return m;
}
constexpr uint32_t choice(BreakChoice c) { return uint32_t{1} << static_cast<int>(c); }
constexpr uint32_t kAgain = choice(BreakChoice::Rebreak) | choice(BreakChoice::MakeBreakerRebreak);

struct Rack {
    TableGeometry geom{tableSpecFor(GameRulesetType::ChineseNineBall, TableSizeOption::JoyQ8_9ft)};
    ChineseNineBallRules rules{geom};
    RulesState s{};
    TableState t{};

    explicit Rack(bool practice = false) {
        rules.startFrame(s, t, 0, 11, practice);
        s.phase = TurnPhase::Aiming;
    }

    void play(ShotTelemetry tel) {
        rules.prepareShot(s, t);
        for (int id : tel.pocketedBallIds) {
            t.balls[static_cast<std::size_t>(id)].pocketed = true;
            if (id == kCueBallId) tel.cueBallPocketed = true;
        }
        rules.evaluateShot(s, t, tel);
    }
    // The break: which balls reached a cushion, got past the head string and dropped
    void breakShot(std::initializer_list<int> rails, std::initializer_list<int> past, std::initializer_list<int> potted = {},
                   int firstHit = 1) {
        ShotTelemetry tel{};
        tel.firstHitBallId = firstHit;
        tel.objectBallsHitRailMask = bits(rails);
        tel.pastHeadStringMask = bits(past);
        tel.pocketedBallIds = potted;
        tel.cushionHitAfterFirstContact = true;
        play(tel);
    }
    void legalBreak(std::initializer_list<int> potted = {}) { breakShot({3, 4, 5, 6, 7}, {3, 4, 5}, potted); }
    void shot(int firstHit, std::initializer_list<int> potted = {}, bool rail = true) {
        ShotTelemetry tel{};
        tel.firstHitBallId = firstHit;
        tel.pocketedBallIds = potted;
        tel.cushionHitAfterFirstContact = rail;
        play(tel);
    }
    void foul() { shot(-1); }
    void aim() { s.phase = TurnPhase::Aiming; } // Ball in hand taken
    bool up(int id) const { return pool::isOnTable(t.balls[static_cast<std::size_t>(id)]); }
    // Pots the balls in order, each as the lowest one
    void run(int from, int to) {
        for (int id = from; id <= to; ++id) shot(id, {id});
    }
    void won(int who, RackResult how, int points) const {
        CHECK(s.phase == TurnPhase::FrameOver);
        CHECK(s.frameWinner == who);
        CHECK(s.rackResult == how);
        CHECK(s.rackPoints[static_cast<std::size_t>(who)] == points);
    }
};

} // namespace

// ------------------------------------------------------------------ the break
TEST_CASE("Chinese 9-ball: the rack and the break box", "[rules][chinese9]") {
    Rack r;
    CHECK(r.t.balls[9].pos.z == Catch::Approx(r.geom.spec().footSpotZ));
    CHECK(r.geom.isBehindHeadString({0.21, 0.8}));
    CHECK_FALSE(r.geom.isBehindHeadString({0.22, 0.8}));
    CHECK(r.rules.legalTargets(r.s, r.t) == std::vector<int>{1});
    CHECK(r.rules.ballOn(r.s, r.t) == BallOn{BallOnKind::Break});
    CHECK_FALSE(r.rules.canDeclarePushOut(r.s));
}

TEST_CASE("Chinese 9-ball: a break that misses every ball only gives the choice of who breaks again", "[rules][chinese9]") {
    Rack r;
    r.shot(-1);
    CHECK(r.s.phase == TurnPhase::BreakDecision);
    CHECK(r.s.breakChoices == kAgain);
    CHECK(r.s.activePlayer == 1);
    CHECK(r.s.rackPoints[1] == 1);
    CHECK(r.s.rackFouls[0] == 1);
    // Missing them all and scratching is the same thing
    Rack q;
    q.shot(-1, {0});
    CHECK(q.s.phase == TurnPhase::BreakDecision);
    CHECK(q.s.breakChoices == kAgain);
    CHECK(q.up(0));
}

TEST_CASE("Chinese 9-ball: wrong ball, scratch or a ball off the table on the break is ball in hand anywhere", "[rules][chinese9]") {
    SECTION("wrong ball first") {
        Rack r;
        r.breakShot({3, 4, 5, 6}, {3, 4, 5}, {}, 2);
        CHECK(r.s.phase == TurnPhase::BallInHandAnywhere);
        CHECK(r.s.activePlayer == 1);
        CHECK(r.s.rackPoints[1] == 1);
        CHECK_FALSE(r.s.isBreakShot);
    }
    SECTION("scratch, with the 9 down: the 9 comes back") {
        Rack r;
        r.breakShot({3, 4, 5, 6}, {3, 4, 5}, {0, 9});
        CHECK(r.s.phase == TurnPhase::BallInHandAnywhere);
        CHECK(r.up(9));
        CHECK(r.up(0));
        CHECK(r.s.frameWinner == -1);
    }
    SECTION("off the table") {
        Rack r;
        ShotTelemetry tel{};
        tel.firstHitBallId = 1;
        tel.objectBallsHitRailMask = bits({3, 4, 5, 6});
        tel.pastHeadStringMask = bits({3, 4, 5});
        tel.ballOffTable = true;
        tel.offTableMask = bits({4});
        r.play(tel);
        CHECK(r.s.phase == TurnPhase::BallInHandAnywhere);
        CHECK_FALSE(r.up(4));
    }
}

TEST_CASE("Chinese 9-ball: fewer than 4 balls to a cushion is a foul with a choice", "[rules][chinese9]") {
    Rack r;
    r.breakShot({3, 4, 5}, {3, 4, 5});
    CHECK(r.s.phase == TurnPhase::BreakDecision);
    CHECK(r.s.breakChoices == (kAgain | choice(BreakChoice::Play)));
    CHECK(r.s.rackPoints[1] == 1);
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerPlay); // Not on offer
    REQUIRE(r.s.phase == TurnPhase::BreakDecision);
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
    CHECK(r.s.phase == TurnPhase::BallInHandAnywhere);
    CHECK(r.s.activePlayer == 1);
    // A potted ball counts as one that reached a cushion
    Rack q;
    q.breakShot({3, 4, 5}, {3, 4}, {6});
    CHECK(q.s.phase == TurnPhase::Aiming);
    CHECK(q.s.activePlayer == 0);
    // ... but only once if it touched one on the way
    Rack d;
    d.breakShot({3, 4, 6}, {3, 4}, {6});
    CHECK(d.s.lastFoul.occurred);
}

TEST_CASE("Chinese 9-ball: under 3 crossings is a weak break, with no foul and four choices", "[rules][chinese9]") {
    const auto weak = [] {
        Rack r;
        r.breakShot({3, 4, 5, 6}, {3, 4});
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        CHECK(r.s.breakCrossings == 2);
        CHECK_FALSE(r.s.lastFoul.occurred);
        CHECK(r.s.rackPoints[1] == 0);
        CHECK(r.s.rackFouls[0] == 0);
        CHECK(r.s.activePlayer == 1);
        CHECK(r.s.breakChoices == (kAgain | choice(BreakChoice::Play) | choice(BreakChoice::MakeBreakerPlay)));
        return r.s;
    };
    const RulesState start = weak();
    struct Case { BreakChoice c; int plays; bool rerack; };
    for (const Case& k : {Case{BreakChoice::Play, 1, false}, Case{BreakChoice::MakeBreakerPlay, 0, false},
                          Case{BreakChoice::Rebreak, 1, true}, Case{BreakChoice::MakeBreakerRebreak, 0, true}}) {
        Rack r;
        r.breakShot({3, 4, 5, 6}, {3, 4});
        r.rules.applyBreakChoice(r.s, r.t, k.c);
        CHECK(r.s.activePlayer == k.plays);
        CHECK(r.s.isBreakShot == k.rerack);
        CHECK(r.s.phase == (k.rerack ? TurnPhase::BallInHandBehindHeadString : TurnPhase::Aiming));
        CHECK(r.s.breakChoices == 0u);
        if (k.rerack) CHECK(r.s.breaker == k.plays);
    }
    // A potted ball past the line counts twice: once for the line, once for the pot
    Rack r;
    r.breakShot({3, 4, 5, 6}, {3, 6}, {6});
    CHECK(r.s.breakCrossings == 3);
    CHECK(r.s.phase == TurnPhase::Aiming);
    CHECK(r.s.activePlayer == 0);
    (void)start;
}

TEST_CASE("Chinese 9-ball: the 9 on a weak break goes back on its spot and wins nothing", "[rules][chinese9]") {
    Rack r;
    r.breakShot({3, 4, 5, 6}, {3}, {9});
    CHECK(r.s.phase == TurnPhase::BreakDecision);
    CHECK(r.s.frameWinner == -1);
    CHECK(r.s.rackPoints[0] == 0);
    REQUIRE(r.up(9));
    CHECK(r.t.balls[9].pos.z == Catch::Approx(r.geom.spec().footSpotZ).margin(0.4));
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
    CHECK(r.rules.legalTargets(r.s, r.t) == std::vector<int>{1});
}

TEST_CASE("Chinese 9-ball: breaking again re-racks and keeps the rack's fouls and points", "[rules][chinese9]") {
    Rack r;
    const TableState first = r.t;
    r.shot(-1);
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerRebreak);
    CHECK(r.s.rackPoints[1] == 1);
    CHECK(r.s.rackFouls[0] == 1);
    CHECK(r.s.isBreakShot);
    for (int id = 0; id <= 9; ++id) CHECK(r.up(id));
    bool moved = false;
    for (int id = 3; id <= 8; ++id)
        moved = moved || (first.balls[static_cast<std::size_t>(id)].pos - r.t.balls[static_cast<std::size_t>(id)].pos).length() > 0.01;
    CHECK(moved);
    r.aim();
    r.shot(-1);
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerRebreak);
    r.aim();
    r.shot(-1); // Three fouls on three breaks
    r.won(1, RackResult::ThreeFouls, 4);
}

// ------------------------------------------------------------------ points
TEST_CASE("Chinese 9-ball: Big Gold is a pot on the break and the table cleared in the same visit", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({3});
    CHECK(r.s.activePlayer == 0);
    CHECK(r.rules.clearancePoints(r.s) == 10);
    r.run(1, 2);
    r.run(4, 9);
    r.won(0, RackResult::BigGold, 10);
}

TEST_CASE("Chinese 9-ball: Small Gold for the 9 on the break", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({9});
    r.won(0, RackResult::SmallGold, 7);
}

TEST_CASE("Chinese 9-ball: Small Gold for an early 9 in the break visit, a plain win for one later", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({3});
    r.shot(1, {9});
    r.won(0, RackResult::SmallGold, 7);

    Rack q;
    q.legalBreak(); // Dry
    CHECK(q.s.activePlayer == 1);
    q.shot(1, {9});
    q.won(1, RackResult::Win, 4);
}

TEST_CASE("Chinese 9-ball: Small Gold for clearing the whole table in a later visit", "[rules][chinese9]") {
    Rack r;
    r.legalBreak();
    CHECK(r.rules.clearancePoints(r.s) == 7);
    r.run(1, 9);
    r.won(1, RackResult::SmallGold, 7);

    // The breaker's own second visit counts too, if the 1 is still up
    Rack q;
    q.legalBreak({3});
    q.shot(1); // Miss
    q.shot(1); // Miss
    CHECK(q.rules.clearancePoints(q.s) == 7);
    q.run(1, 2);
    q.run(4, 9);
    q.won(0, RackResult::SmallGold, 7);

    // Ball in hand after a foul is a visit like any other
    Rack f;
    f.legalBreak();
    f.foul();
    f.aim();
    f.run(1, 9);
    f.won(0, RackResult::SmallGold, 7 + 1); // With the point for the foul
}

TEST_CASE("Chinese 9-ball: any other win is worth 4", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({1});
    r.shot(2); // Miss: the 1 has gone, so no visit can clear the table any more
    CHECK(r.rules.clearancePoints(r.s) == 4);
    r.run(2, 9);
    r.won(1, RackResult::Win, 4);
}

TEST_CASE("Chinese 9-ball: after a weak break is played on, clearing the table is 7, not 10", "[rules][chinese9]") {
    for (const BreakChoice c : {BreakChoice::Play, BreakChoice::MakeBreakerPlay}) {
        Rack r;
        r.breakShot({3, 4, 5, 6}, {3}, {5});
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        r.rules.applyBreakChoice(r.s, r.t, c);
        const int who = r.s.activePlayer;
        r.run(1, 4);
        r.run(6, 9);
        r.won(who, RackResult::SmallGold, 7);
    }
}

// ------------------------------------------------------------------ shots and fouls
TEST_CASE("Chinese 9-ball: every kind of foul gives ball in hand anywhere and one point", "[rules][chinese9]") {
    const auto check = [](auto&& shoot) {
        Rack r;
        r.legalBreak({3});
        shoot(r);
        CHECK(r.s.lastFoul.occurred);
        CHECK(r.s.phase == TurnPhase::BallInHandAnywhere);
        CHECK(r.s.activePlayer == 1);
        CHECK(r.s.rackPoints[1] == 1);
        CHECK(r.s.rackPoints[0] == 0);
        CHECK_FALSE(r.s.goldRun);
        CHECK(r.up(9));
        CHECK(r.up(0));
    };
    check([](Rack& r) { r.shot(-1); });
    check([](Rack& r) { r.shot(2); });
    check([](Rack& r) { r.shot(1, {0}); });
    check([](Rack& r) { r.shot(1, {}, false); });
    check([](Rack& r) { r.shot(2, {9}); }); // The 9 off the wrong ball
    check([](Rack& r) { r.shot(1, {0, 9}); });
    check([](Rack& r) { r.rules.applyTimeFoul(r.s, r.t); });
}

TEST_CASE("Chinese 9-ball: balls off the table stay off, only the 9 comes back", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({3});
    ShotTelemetry tel{};
    tel.firstHitBallId = 1;
    tel.cushionHitAfterFirstContact = true;
    tel.ballOffTable = true;
    tel.offTableMask = bits({1, 9});
    r.play(tel);
    CHECK(r.s.lastFoul.occurred);
    CHECK_FALSE(r.up(1));
    CHECK(r.up(9));
    CHECK(r.rules.legalTargets(r.s, r.t) == std::vector<int>{2}); // The lost 1 is not on
    CHECK_FALSE(r.s.fullTableVisit);
}

TEST_CASE("Chinese 9-ball: a third foul in the rack gives 2 and loses it, in a row or not", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({3});
    r.foul(); // Player 1, first
    r.aim();
    r.shot(1); // Player 2 misses
    r.foul();  // Second
    r.aim();
    r.shot(1);
    r.shot(1);  // A fair miss does not wipe them
    r.shot(1);
    CHECK(r.s.rackFouls[0] == 2);
    CHECK(r.s.rackPoints[1] == 2);
    REQUIRE(r.s.activePlayer == 0);
    r.foul();
    CHECK(r.s.lastFoul.penaltyPoints == 2);
    r.won(1, RackResult::ThreeFouls, 4);
}

TEST_CASE("Chinese 9-ball: letting the clock run out before the break passes the break over", "[rules][chinese9]") {
    Rack r;
    r.rules.applyTimeFoul(r.s, r.t);
    CHECK(r.s.rackPoints[1] == 1);
    CHECK(r.s.activePlayer == 1);
    CHECK(r.s.breaker == 1);
    CHECK(r.s.isBreakShot);
    CHECK(r.s.phase == TurnPhase::BallInHandBehindHeadString);
    r.aim();
    r.legalBreak({3}); // ... and the new breaker can win Big Gold
    CHECK(r.rules.clearancePoints(r.s) == 10);
    CHECK(r.s.activePlayer == 1);
}

TEST_CASE("Chinese 9-ball: conceding costs 7 while the 1 is up and 4 after", "[rules][chinese9]") {
    Rack r;
    r.legalBreak({3});
    r.rules.applyConcede(r.s, r.t, 0);
    r.won(1, RackResult::Conceded, 7);
    Rack q;
    q.legalBreak({1});
    q.rules.applyConcede(q.s, q.t, 0);
    q.won(1, RackResult::Conceded, 4);
}

TEST_CASE("Chinese 9-ball: practice names the gold but keeps no points or fouls", "[rules][chinese9]") {
    Rack r(true);
    r.legalBreak({9});
    CHECK(r.s.rackResult == RackResult::SmallGold);
    CHECK(r.s.rackPoints[0] == 0);
    Rack q(true);
    q.legalBreak({3});
    for (int i = 0; i < 4; ++i) q.foul();
    CHECK(q.s.frameWinner == -1);
    CHECK(q.s.rackPoints[1] == 0);
}

// ------------------------------------------------------------------ the match
namespace {

MatchConfig pointsMatch(int target, PlayMode play = PlayMode::Local2Player) {
    MatchConfig c{};
    c.ruleset = GameRulesetType::ChineseNineBall;
    c.playMode = play;
    c.targetPoints = target;
    c.shotClockEnabled = true;
    c.shotClockSeconds = 5.0;
    return c;
}

// The active player lets the clock run out
void timeFoul(MatchController& mc) {
    const int fouls = mc.rulesState().rackFouls[0] + mc.rulesState().rackFouls[1];
    for (int i = 0; i < 1000 && !isFrameEndPhase(mc.phase()); ++i) {
        mc.update(0.25);
        if (mc.rulesState().rackFouls[0] + mc.rulesState().rackFouls[1] > fouls) return;
    }
}

} // namespace

TEST_CASE("Points match: racks add up, the winner breaks next and the target ends it", "[match][chinese9]") {
    MatchController mc;
    mc.startMatch(pointsMatch(20));
    CHECK(mc.rulesState().targetPoints == 20);
    CHECK(mc.activePlayer() == 0);
    mc.concedeFrame(); // Player 1 concedes at once: 7 to player 2
    CHECK(mc.phase() == TurnPhase::FrameOver);
    CHECK(mc.playerPoints(1) == 7);
    CHECK(mc.matchWinner() == -1);
    mc.startNextFrame();
    CHECK(mc.activePlayer() == 1); // Rack winner breaks
    CHECK(mc.playerPoints(1) == 7);
    mc.concedeFrame(); // Now player 2 does
    CHECK(mc.matchScore() == std::array<int, 2>{7, 7});
    mc.startNextFrame();
    CHECK(mc.activePlayer() == 0);
    mc.concedeFrame();
    mc.startNextFrame();
    CHECK(mc.activePlayer() == 1);
    CHECK(mc.rulesState().carriedPoints == std::array<int, 2>{7, 14});
    timeFoul(mc); // Player 2 lets the clock run out: a point to player 1
    CHECK(mc.playerPoints(0) == 8);
    mc.concedeFrame(); // Player 1 is at the table now
    CHECK(mc.phase() == TurnPhase::MatchOver);
    CHECK(mc.matchWinner() == 1);
    CHECK(mc.matchScore() == std::array<int, 2>{8, 21});
}

TEST_CASE("Points match: a foul point that reaches the target ends the match at once", "[match][chinese9]") {
    MatchController mc;
    mc.startMatch(pointsMatch(1));
    timeFoul(mc);
    REQUIRE(mc.phase() == TurnPhase::MatchOver);
    CHECK(mc.matchWinner() == 1);
    CHECK(mc.playerPoints(1) == 1);
    CHECK(mc.framesWon() == std::array<int, 2>{0, 0}); // The rack itself was never won
    CHECK_FALSE(mc.executeShot(ShotInput{}));
    CHECK_FALSE(mc.placeCueBall({0.0, 0.8}));
    mc.startNextFrame();
    CHECK(mc.phase() == TurnPhase::MatchOver);
}

TEST_CASE("Points match: restarting a rack takes back its points, a rematch starts at 0-0", "[match][chinese9]") {
    MatchController mc;
    mc.startMatch(pointsMatch(20));
    mc.concedeFrame();
    mc.startNextFrame();
    timeFoul(mc);
    CHECK(mc.matchScore() == std::array<int, 2>{1, 7});
    mc.restartFrame();
    CHECK(mc.matchScore() == std::array<int, 2>{0, 7});
    CHECK(mc.activePlayer() == 1); // Same breaker
    CHECK(mc.rulesState().rackFouls == std::array<int, 2>{0, 0});
    mc.concedeFrame();
    CHECK(mc.matchScore() == std::array<int, 2>{7, 7});
    mc.restartFrame(); // Even after it was over
    CHECK(mc.matchScore() == std::array<int, 2>{0, 7});
    CHECK(mc.framesWon() == std::array<int, 2>{0, 1});
    mc.startMatch(mc.config());
    CHECK(mc.matchScore() == std::array<int, 2>{0, 0});
    CHECK(mc.activePlayer() == 0);
}

TEST_CASE("Points match: the other modes still alternate the break and count racks", "[match][chinese9]") {
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker}) {
        MatchConfig c{};
        c.ruleset = mode;
        c.bestOfFrames = 5;
        MatchController mc;
        mc.startMatch(c);
        for (int rack = 0; rack < 4; ++rack) {
            CHECK(mc.activePlayer() == rack % 2);
            CHECK(mc.rulesState().targetPoints == 0);
            CHECK(mc.matchWinner() == -1);
            mc.concedeFrame();
            mc.startNextFrame();
        }
        CHECK(mc.matchScore() == std::array<int, 2>{2, 2});
    }
}

TEST_CASE("Points match: practice plays on after a weak break and never scores", "[match][chinese9]") {
    MatchController mc;
    mc.startMatch(pointsMatch(20, PlayMode::FreePractice));
    CHECK(mc.rulesState().targetPoints == 0);
    REQUIRE(mc.placeCueBall({0.0, 0.8}));
    ShotInput soft{};
    soft.cueSpeed = 1.2; // Reaches the rack, moves almost nothing
    REQUIRE(mc.executeShot(soft));
    for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    CHECK(mc.activePlayer() == 0);
    CHECK((mc.phase() == TurnPhase::Aiming || mc.phase() == TurnPhase::BallInHandAnywhere));
    CHECK_FALSE(mc.rulesState().isBreakShot);
    CHECK(mc.matchScore() == std::array<int, 2>{0, 0});
    CHECK(mc.undoPracticeShot());
    CHECK(mc.rulesState().isBreakShot);
}

TEST_CASE("Practice: moving balls about never makes a gold", "[match][chinese9]") {
    MatchController mc;
    mc.startMatch(pointsMatch(20, PlayMode::FreePractice));
    REQUIRE(mc.placeCueBall({0.0, 0.8}));
    REQUIRE(mc.moveBallInPractice(9, {0.4, 0.2}));
    CHECK(mc.ruleset().clearancePoints(mc.rulesState()) == ChineseNineBallRules::kWin);
}

TEST_CASE("Restarting a finished rack takes back its win in every mode", "[match]") {
    MatchConfig c{};
    c.bestOfFrames = 3;
    MatchController mc;
    mc.startMatch(c);
    mc.concedeFrame();
    CHECK(mc.framesWon() == std::array<int, 2>{0, 1});
    mc.restartFrame();
    CHECK(mc.framesWon() == std::array<int, 2>{0, 0}); // Or the rack would count twice
    mc.concedeFrame();
    mc.startNextFrame();
    mc.concedeFrame(); // Player 2 breaks and concedes this one
    CHECK(mc.framesWon() == std::array<int, 2>{1, 1});
}
