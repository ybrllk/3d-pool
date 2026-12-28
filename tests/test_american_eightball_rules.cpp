#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "app/career/progress.hpp"
#include "core/ai_player.hpp"
#include "core/american_eightball_rules.hpp"
#include "core/match_action.hpp"
#include "core/match_controller.hpp"
#include "core/physics_solver.hpp"

#include <initializer_list>
#include <string>

using namespace snooker;
using Catch::Approx;

namespace {

constexpr uint32_t bit(BreakChoice c) { return uint32_t{1} << static_cast<int>(c); }
constexpr uint32_t kAgain = bit(BreakChoice::Rebreak) | bit(BreakChoice::MakeBreakerRebreak);
constexpr int kEight = 8;

struct Rack {
    TableGeometry geom{tableSpecFor(GameRulesetType::AmericanEightBall, TableSizeOption::JoyQ8_9ft)};
    AmericanEightBallRules rules{geom};
    RulesState s{};
    TableState t{};

    explicit Rack(int breaker = 0) {
        rules.startFrame(s, t, breaker, 7, false);
        s.phase = TurnPhase::Aiming;
    }
    int firstOf(BallGroup g) const {
        for (const auto& b : t.balls)
            if (b.id != kCueBallId && pool::isOnTable(b) && b.group == g) return b.id;
        return -1;
    }
    void shoot(int firstHit, std::initializer_list<int> potted, uint32_t rails = 0, bool offTable = false) {
        rules.prepareShot(s, t);
        ShotTelemetry tel{};
        tel.firstHitBallId = firstHit;
        tel.cushionHitAfterFirstContact = true;
        tel.objectBallsHitRailMask = rails;
        tel.ballOffTable = offTable;
        for (const int id : potted) {
            auto& b = t.balls[static_cast<std::size_t>(id)];
            b.pocketed = true;
            b.pocketIndex = 0;
            tel.pocketedBallIds.push_back(id);
            if (id == kCueBallId) tel.cueBallPocketed = true;
        }
        rules.evaluateShot(s, t, tel);
    }
    bool rackedAnew(int breaker) const {
        int up = 0;
        for (const auto& b : t.balls) up += pool::isOnTable(b);
        return up == 16 && s.isBreakShot && s.tableOpen && s.breakChoices == 0 && s.breaker == breaker && s.activePlayer == breaker &&
               s.phase == TurnPhase::BallInHandBehindHeadString && s.notice.id == NoticeId::ToBreak;
    }
};

} // namespace

TEST_CASE("American 8-ball: fifteen balls on the American table, broken from anywhere behind the line", "[rules][american8]") {
    Rack r;
    CHECK(r.s.ruleset == GameRulesetType::AmericanEightBall);
    r.s.phase = TurnPhase::BallInHandBehindHeadString;
    CHECK(r.rackedAnew(0));
    CHECK(r.t.balls[kEight].group == BallGroup::Eight);
    CHECK(r.geom.spec().kind == TableKind::American);
    CHECK(r.geom.spec().breakBoxSideGap == Approx(0.0));
    for (const PocketSize p : {PocketSize::Pro, PocketSize::Club, PocketSize::Standard}) {
        const TableSpec eight = tableSpecFor(GameRulesetType::AmericanEightBall, TableSizeOption::JoyQ8_9ft, p);
        CHECK(eight.cornerMouthWidth == Approx(tableSpecFor(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft, p).cornerMouthWidth));
    }
    CHECK(makeRuleset(GameRulesetType::AmericanEightBall, r.geom)->type() == GameRulesetType::AmericanEightBall);
    CHECK(isEightBall(GameRulesetType::AmericanEightBall));
    CHECK(isEightBall(GameRulesetType::Heyball));
    CHECK_FALSE(isEightBall(GameRulesetType::NineBall));
}

TEST_CASE("American 8-ball: a break that stands", "[rules][american8]") {
    SECTION("with a pot the breaker goes on, the table open") {
        Rack r;
        r.shoot(1, {r.firstOf(BallGroup::Stripe)});
        CHECK(r.s.phase == TurnPhase::Aiming);
        CHECK(r.s.activePlayer == 0);
        CHECK(r.s.tableOpen);
        CHECK(r.s.scores[0] == 1);
    }
    SECTION("dry, with four balls to a cushion, the turn passes") {
        Rack r;
        r.shoot(1, {}, 0b11110);
        CHECK(r.s.phase == TurnPhase::Aiming);
        CHECK(r.s.activePlayer == 1);
        CHECK_FALSE(r.s.lastFoul.occurred);
    }
    SECTION("a scratch gives the cue ball in hand behind the head string") {
        Rack r;
        r.shoot(1, {2, kCueBallId});
        CHECK(r.s.lastFoul.cause.code == FoulCode::CueBallPotted);
        CHECK(r.s.phase == TurnPhase::BallInHandBehindHeadString);
        CHECK(r.s.activePlayer == 1);
        CHECK_FALSE(r.s.isBreakShot);
    }
}

TEST_CASE("American 8-ball: after a weak break the other player chooses, and it is no foul", "[rules][american8]") {
    Rack r;
    r.shoot(1, {}, 0b1110);
    REQUIRE(r.s.phase == TurnPhase::BreakDecision);
    CHECK(r.s.activePlayer == 1);
    CHECK_FALSE(r.s.lastFoul.occurred);
    CHECK(r.s.breakChoices == (kAgain | bit(BreakChoice::Play)));
    CHECK(r.s.notice.id == NoticeId::ShortBreak);
    CHECK(r.s.notice.player == 1);
    CHECK(r.s.notice.a == 3);
    SECTION("they play on from there") {
        const Vec3 cue = r.t.cueBall().pos;
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
        CHECK(r.s.phase == TurnPhase::Aiming);
        CHECK(r.s.activePlayer == 1);
        CHECK_FALSE(r.s.isBreakShot);
        CHECK(r.t.cueBall().pos.x == cue.x);
        CHECK(r.s.breakChoices == 0);
        r.shoot(1, {1}); // And the game is an ordinary one from here
        CHECK_FALSE(r.s.tableOpen);
        CHECK(r.s.playerGroup[1] == r.t.balls[1].group);
    }
    SECTION("they break") {
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Rebreak);
        CHECK(r.rackedAnew(1));
    }
    SECTION("the breaker breaks again, from another rack") {
        std::string was, now;
        for (int id = 1; id < 16; ++id) was += std::to_string(r.t.balls[static_cast<std::size_t>(id)].pos.x) + " ";
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerRebreak);
        CHECK(r.rackedAnew(0));
        for (int id = 1; id < 16; ++id) now += std::to_string(r.t.balls[static_cast<std::size_t>(id)].pos.x) + " ";
        CHECK(was != now);
    }
    SECTION("what is not on offer changes nothing") {
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerPlay);
        CHECK(r.s.phase == TurnPhase::BreakDecision);
    }
}

TEST_CASE("American 8-ball: a weak break with a foul on top", "[rules][american8]") {
    SECTION("the cue ball down: play on with it in hand behind the head string") {
        Rack r;
        r.shoot(1, {kCueBallId}, 0b10);
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        CHECK(r.s.notice.id == NoticeId::BreakFoulChoice);
        CHECK(r.s.breakChoices == (kAgain | bit(BreakChoice::Play)));
        CHECK(r.s.weakBreaks == 1); // Counted, so that the computer does not ask for a new rack for ever
        CHECK(pool::isOnTable(r.t.cueBall()));
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
        CHECK(r.s.phase == TurnPhase::BallInHandBehindHeadString);
        CHECK(r.s.activePlayer == 1);
    }
    SECTION("the rack missed: nothing to play on with") {
        Rack r;
        r.shoot(-1, {});
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        CHECK(r.s.breakChoices == kAgain);
        CHECK(r.s.lastFoul.cause.code == FoulCode::BreakMissedRack);
        CHECK(r.s.lastFoul.offender == 0);
    }
}

TEST_CASE("American 8-ball: the 8 on the break", "[rules][american8]") {
    const int breaker = GENERATE(0, 1);
    Rack r(breaker);
    SECTION("goes back, and the breaker plays on") {
        r.shoot(1, {kEight, 2});
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        CHECK(r.s.activePlayer == breaker);
        CHECK(r.s.breakChoices == (bit(BreakChoice::Play) | bit(BreakChoice::Rebreak)));
        CHECK(r.s.notice.id == NoticeId::EightOnBreak);
        CHECK(r.s.notice.player == breaker);
        CHECK(pool::isOnTable(r.t.balls[kEight]));
        CHECK(r.s.scores[static_cast<std::size_t>(breaker)] == 1);
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
        CHECK(r.s.phase == TurnPhase::Aiming);
        CHECK(r.s.activePlayer == breaker);
        CHECK(r.s.tableOpen);
        CHECK_FALSE(pool::isOnTable(r.t.balls[2]));
    }
    SECTION("or breaks again") {
        r.shoot(1, {kEight, 2});
        r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Rebreak);
        CHECK(r.rackedAnew(breaker));
        CHECK(r.s.scores == std::array<int, 2>{0, 0});
        CHECK(r.s.weakBreaks == 1);
    }
    SECTION("with a foul the choice is the opponent's") {
        const bool scratch = GENERATE(true, false); // Or a ball off the table
        if (scratch) r.shoot(1, {kEight, kCueBallId});
        else r.shoot(1, {kEight}, 0b11110, true);
        CHECK(r.s.lastFoul.cause.code == (scratch ? FoulCode::CueBallPotted : FoulCode::BallOffTable));
        REQUIRE(r.s.phase == TurnPhase::BreakDecision);
        CHECK(r.s.activePlayer == 1 - breaker);
        CHECK(r.s.breakChoices == (bit(BreakChoice::Play) | bit(BreakChoice::Rebreak)));
        CHECK(r.s.lastFoul.occurred);
        CHECK(pool::isOnTable(r.t.balls[kEight]));
        SECTION("in hand behind the head string") {
            r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Play);
            CHECK(r.s.phase == TurnPhase::BallInHandBehindHeadString);
            CHECK(r.s.activePlayer == 1 - breaker);
            CHECK_FALSE(r.s.isBreakShot);
        }
        SECTION("or a break of their own") {
            r.rules.applyBreakChoice(r.s, r.t, BreakChoice::Rebreak);
            CHECK(r.rackedAnew(1 - breaker));
        }
    }
}

TEST_CASE("American 8-ball: only the 8 is called, and lucky pots count", "[rules][american8]") {
    Rack r;
    r.shoot(1, {1});
    r.shoot(2, {2}); // Player 1 is on solids
    REQUIRE(r.s.playerGroup[0] == BallGroup::Solid);
    CHECK_FALSE(r.rules.needsCalledPocket(r.s, r.t));
    r.shoot(3, {4}); // Not the ball that was aimed at
    CHECK(r.s.activePlayer == 0);
    CHECK_FALSE(r.s.lastFoul.occurred);
    for (auto& b : r.t.balls)
        if (b.group == BallGroup::Solid) b.pocketed = true;
    CHECK(r.rules.needsCalledPocket(r.s, r.t));
    CHECK(r.rules.legalTargets(r.s, r.t) == std::vector<int>{kEight});
    const bool called = GENERATE(true, false);
    r.s.calledPocket = called ? 0 : 3;
    r.shoot(kEight, {kEight});
    CHECK(r.s.phase == TurnPhase::FrameOver);
    CHECK(r.s.frameWinner == (called ? 0 : 1));
}

TEST_CASE("American 8-ball: the clock runs out before the break", "[rules][american8]") {
    Rack r;
    r.rules.applyTimeFoul(r.s, r.t);
    CHECK(r.s.isBreakShot);
    CHECK(r.s.activePlayer == 1);
    r.shoot(1, {}, 0b10); // The break is the other player's now, and so is the choice after it
    REQUIRE(r.s.phase == TurnPhase::BreakDecision);
    CHECK(r.s.activePlayer == 0);
    r.rules.applyBreakChoice(r.s, r.t, BreakChoice::MakeBreakerRebreak);
    CHECK(r.rackedAnew(1));
}

TEST_CASE("American 8-ball: practice goes on after a break that does not stand", "[rules][american8]") {
    MatchController mc;
    MatchConfig c{};
    c.ruleset = GameRulesetType::AmericanEightBall;
    c.playMode = PlayMode::FreePractice;
    mc.startMatch(c);
    mc.confirmCueBallPlacement();
    ShotInput soft{};
    soft.cueSpeed = 1.0;
    REQUIRE(mc.executeShot(soft));
    for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    CHECK(mc.phase() == TurnPhase::Aiming);
    CHECK(mc.activePlayer() == 0);
    CHECK_FALSE(mc.rulesState().isBreakShot);
}

TEST_CASE("American 8-ball: the computer finishes racks, and answers for a breaker too", "[rules][american8][ai]") {
    AIPlayer ai;
    Rack r;
    r.shoot(1, {kEight});
    CHECK((r.s.breakChoices & bit(ai.chooseBreakChoice(r.rules, r.s, r.t))) != 0);
    r.s.weakBreaks = 2;
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Play); // So a rack always ends

    int asked = 0;
    for (const uint64_t seed : {3u, 4u, 5u}) {
        MatchController mc;
        MatchConfig c{};
        c.ruleset = GameRulesetType::AmericanEightBall;
        c.playMode = PlayMode::Local2Player;
        c.bestOfFrames = 1;
        c.rngSeed = seed;
        mc.startMatch(c);
        ai.configure(AIDifficulty::Pro, seed);
        int turns = 0;
        for (; turns < 400 && !isFrameEndPhase(mc.phase()); ++turns) {
            const RulesState& s = mc.rulesState();
            if (mc.phase() == TurnPhase::BreakDecision) ++asked, mc.applyBreakChoice(ai.chooseBreakChoice(mc.ruleset(), s, mc.table()));
            else if (isPlacementPhase(mc.phase())) {
                mc.placeCueBall(ai.planCuePlacement(mc.ruleset(), s, mc.table()));
            } else {
                AIPlayer::ShotPlan plan = ai.plan(mc.ruleset(), mc.physics(), s, mc.table());
                if (s.isBreakShot && asked < 2) plan.shot.cueSpeed = 1.0; // The first two come out weak
                mc.setCalledPocket(plan.calledPocket);
                REQUIRE(mc.executeShot(plan.shot));
                for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
            }
        }
        CAPTURE(seed, turns);
        CHECK(isFrameEndPhase(mc.phase()));
    }
    CHECK(asked >= 2);
}

TEST_CASE("A break question takes no extra time off the shot clock, and a new rack gives it back", "[rules][clock][american8]") {
    const GameRulesetType game = GENERATE(GameRulesetType::AmericanEightBall, GameRulesetType::ChineseNineBall);
    MatchController mc;
    MatchConfig c{};
    c.ruleset = game;
    c.shotClockEnabled = true;
    mc.startMatch(c);
    mc.confirmCueBallPlacement();
    REQUIRE(apply(mc, MatchAction::of(MatchAction::Kind::MoreTime)));
    CHECK(mc.shotClock().extensionUsed == std::array<bool, 2>{true, false});
    ShotInput soft{};
    soft.cueSpeed = 1.0;
    REQUIRE(mc.executeShot(soft));
    for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
    REQUIRE(mc.phase() == TurnPhase::BreakDecision);
    CHECK_FALSE(mc.canExtendShotClock());
    CHECK_FALSE(apply(mc, MatchAction::of(MatchAction::Kind::MoreTime))); // No clock runs now
    mc.requestShotClockExtension();
    CHECK(mc.shotClock().extensionUsed == std::array<bool, 2>{true, false});
    mc.applyBreakChoice(BreakChoice::MakeBreakerRebreak);
    CHECK(mc.shotClock().extensionUsed == std::array<bool, 2>{false, false});
    CHECK(mc.canExtendShotClock());
}

TEST_CASE("American 8-ball: a break taken again starts a new visit, and an 8 put back is no pot", "[rules][american8][career]") {
    Rack r;
    r.shoot(1, {kEight, 2});
    CHECK(career::ownBallsPotted(GameRulesetType::AmericanEightBall, r.s, r.t, {kEight, 2}, 0) == 1);
    r.s.tableOpen = false;
    r.s.playerGroup = {BallGroup::Stripe, BallGroup::Solid};
    CHECK(career::ownBallsPotted(GameRulesetType::AmericanEightBall, r.s, r.t, {2}, 0) == 0); // The opponent's

    career::MatchTracker t(0);
    t.onPlayerShot(1, false, false, true);
    t.onRacked();
    CHECK(t.lastVisit().balls == 1);
    t.onRacked(); // Nothing played since
    CHECK(t.lastVisit().balls == 1);
    t.onPlayerShot(2, false, false, true);
    t.onVisitEnd(false);
    CHECK(t.lastVisit().balls == 2);
    CHECK(t.bestRun() == 2);

    // And in a match
    MatchController mc;
    MatchConfig c{};
    c.ruleset = GameRulesetType::AmericanEightBall;
    mc.startMatch(c);
    career::MatchTracker watch(0);
    const auto frame = [&](double dt) { mc.update(dt), watch.observe(mc); };
    mc.confirmCueBallPlacement();
    frame(0.0);
    ShotInput soft{};
    soft.cueSpeed = 1.0;
    REQUIRE(mc.executeShot(soft));
    for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) frame(1.0 / 60.0);
    REQUIRE(mc.phase() == TurnPhase::BreakDecision);
    CHECK(watch.breaks() == 1);
}
