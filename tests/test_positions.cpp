// Positions kept to practise: from a match or from practice, on file and back on the table.
#include <catch2/catch_test_macros.hpp>

#include "app/moments/positions.hpp"
#include "app/ui/positions_model.hpp"
#include "core/ai_player.hpp"

#include <algorithm>
#include <filesystem>

using namespace snooker;
using namespace snooker::moments;

namespace {

// A match between two people, some shots in.
void playSome(MatchController& mc, GameRulesetType game, int shots, uint64_t seed) {
    MatchConfig cfg{};
    cfg.ruleset = game;
    cfg.playMode = PlayMode::Local2Player;
    cfg.rngSeed = seed;
    cfg.pockets = PocketSize::Club;
    mc.startMatch(cfg);
    AIPlayer ai;
    ai.configure(AIDifficulty::Pro, seed);
    for (int i = 0, guard = 0; guard < 400 && (i < shots || !canKeepPosition(mc)); ++guard) {
        const TurnPhase ph = mc.phase();
        if (isPlacementPhase(ph)) mc.placeCueBall(ai.planCuePlacement(mc.ruleset(), mc.rulesState(), mc.table()));
        else if (ph == TurnPhase::PushOutDecision) mc.applyPushOutChoice(true);
        else if (ph == TurnPhase::FoulDecision) mc.applyFoulChoice(FoulChoice::PlayFromHere);
        else if (ph == TurnPhase::BreakDecision) mc.applyBreakChoice(ai.chooseBreakChoice(mc.ruleset(), mc.rulesState(), mc.table()));
        else if (ph == TurnPhase::FrameOver) mc.startNextFrame();
        else {
            const auto plan = ai.plan(mc.ruleset(), mc.physics(), mc.rulesState(), mc.table());
            mc.setCalledPocket(plan.calledPocket);
            mc.executeShot(plan.shot);
            while (mc.phase() == TurnPhase::Simulating) mc.update(0.1);
            ++i;
        }
    }
    REQUIRE(canKeepPosition(mc));
}

void checkSameBalls(const TableState& a, const TableState& b) {
    REQUIRE(a.balls.size() == b.balls.size());
    for (std::size_t i = 0; i < a.balls.size(); ++i) {
        CHECK(a.balls[i].pos.x == b.balls[i].pos.x);
        CHECK(a.balls[i].pos.z == b.balls[i].pos.z);
        CHECK(a.balls[i].pocketed == b.balls[i].pocketed);
        CHECK(a.balls[i].inTable == b.balls[i].inTable);
        CHECK(a.balls[i].group == b.balls[i].group);
    }
}

} // namespace

TEST_CASE("A position from a match goes to file and on to the practice table", "[positions]") {
    for (const auto game : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker, GameRulesetType::AmericanEightBall}) {
        for (int shots = 2; shots < 9; shots += 3) {
            CAPTURE(static_cast<int>(game), shots);
            MatchController match;
            playSome(match, game, shots, 40 + static_cast<uint64_t>(shots));
            const auto back = unpackPosition(packPosition(positionOf(match)));
            REQUIRE(back);
            CHECK(back->table.playMode == PlayMode::FreePractice);
            CHECK(back->table.pockets == PocketSize::Club);

            MatchController mc;
            mc.startMatch(back->table);
            REQUIRE(mc.setUpPractice(back->at));
            checkSameBalls(mc.table(), match.table());
            CHECK(mc.phase() == match.phase());
            CHECK_FALSE(mc.canUndo());
            // The same balls are on, for whoever was at the table
            CHECK(mc.ruleset().legalTargets(mc.rulesState(), mc.table()) == match.ruleset().legalTargets(match.rulesState(), match.table()));

            if (isPlacementPhase(mc.phase())) {
                AIPlayer ai;
                REQUIRE(mc.placeCueBall(ai.planCuePlacement(mc.ruleset(), mc.rulesState(), mc.table())));
            }
            const TableState before = mc.table();
            ShotInput s{};
            s.cueSpeed = 3.0;
            REQUIRE(mc.executeShot(s));
            while (mc.phase() == TurnPhase::Simulating) mc.update(0.1);
            REQUIRE(mc.undoPracticeShot()); // As often as one likes
            checkSameBalls(mc.table(), before);
        }
    }
}

TEST_CASE("The player at the table keeps their group", "[positions]") {
    for (int who = 0; who < 2; ++who) {
        MatchController match;
        playSome(match, GameRulesetType::Heyball, 3, 77);
        MatchSnapshot s = match.snapshot();
        s.rules.tableOpen = false;
        s.rules.activePlayer = who;
        s.rules.playerGroup = {BallGroup::Solid, BallGroup::Stripe};
        MatchController mc;
        mc.startMatch(positionOf(match).table);
        REQUIRE(mc.setUpPractice(s));
        const auto me = static_cast<std::size_t>(mc.activePlayer());
        CHECK(mc.rulesState().playerGroup[me] == (who == 0 ? BallGroup::Solid : BallGroup::Stripe));
    }
}

TEST_CASE("Some moments are no position", "[positions]") {
    MatchController mc;
    MatchConfig cfg{};
    cfg.playMode = PlayMode::Local2Player;
    mc.startMatch(cfg);
    CHECK_FALSE(canKeepPosition(mc)); // Before the break
    const MatchSnapshot fresh = mc.snapshot();
    CHECK_FALSE(mc.setUpPractice(fresh)); // Not practice
    playSome(mc, GameRulesetType::Heyball, 2, 5);
    const Position p = positionOf(mc);
    ShotInput s{};
    s.cueSpeed = 3.0;
    if (mc.phase() != TurnPhase::Aiming) mc.placeCueBall(mc.geometry().findValidCueBallSpot(false, false, mc.table()));
    REQUIRE(mc.executeShot(s));
    CHECK_FALSE(canKeepPosition(mc)); // The balls roll

    MatchController other; // Another game
    MatchConfig snooker = p.table;
    snooker.ruleset = GameRulesetType::Snooker;
    other.startMatch(snooker);
    CHECK_FALSE(other.setUpPractice(p.at));
}

TEST_CASE("A damaged position file is left out", "[positions]") {
    MatchController mc;
    playSome(mc, GameRulesetType::NineBall, 3, 9);
    const std::string good = packPosition(positionOf(mc));
    REQUIRE(unpackPosition(good));
    CHECK_FALSE(unpackPosition(""));
    CHECK_FALSE(unpackPosition(good.substr(0, good.size() - 1)));
    for (std::size_t i = 0; i < good.size(); i += 7) {
        std::string bad = good;
        bad[i] = static_cast<char>(bad[i] ^ 0x10);
        CHECK_FALSE(unpackPosition(bad));
    }
}

TEST_CASE("The book of positions keeps, replaces and forgets", "[positions][files]") {
    const auto dir = std::filesystem::temp_directory_path() / "3d-pool-positions-test";
    std::filesystem::remove_all(dir);
    MatchController mc;
    playSome(mc, GameRulesetType::Snooker, 3, 12);
    const Position p = positionOf(mc);
    PositionBook a;
    a.open(dir / "positions");
    CHECK_FALSE(a.at(2));
    REQUIRE(a.keep(2, p));
    PositionBook b;
    b.open(dir / "positions");
    REQUIRE(b.at(2));
    CHECK_FALSE(b.at(0));
    checkSameBalls(b.at(2)->at.table, p.at.table);
    REQUIRE(b.keep(2, p)); // Leaves a backup behind
    b.forget(2);
    PositionBook c;
    c.open(dir / "positions");
    CHECK_FALSE(c.at(2)); // Which does not bring it back
    std::filesystem::remove_all(dir);

    PositionBook none; // Automated runs: nothing on disk
    none.open({});
    CHECK(none.keep(0, p));
    CHECK(none.at(0));
}

TEST_CASE("The sheet says what a press does", "[positions][ui]") {
    MatchController mc;
    playSome(mc, GameRulesetType::Heyball, 2, 5);
    Position p = positionOf(mc);
    CHECK(ui::positionGame(p) == "Chinese 8-Ball");
    for (BallState& b : p.at.table.balls)
        if (b.id != kCueBallId) b.pocketed = b.id > 3;
    CHECK(ui::positionBalls(p) == "3 balls left");
    for (BallState& b : p.at.table.balls)
        if (b.id != kCueBallId) b.pocketed = b.id > 1;
    CHECK(ui::positionBalls(p) == "1 ball left");
    CHECK(ui::positionsHelp(true, true, false).starts_with("An empty place"));
    CHECK(ui::positionsHelp(false, false, false).find("break first") != std::string::npos);
    CHECK(ui::positionsHelp(false, true, false).find("move some balls") != std::string::npos);
    CHECK(ui::positionsHelp(true, false, true).ends_with("Your match waits on the home screen."));
}

TEST_CASE("A position made by hand can be kept", "[positions]") {
    MatchConfig cfg{};
    cfg.playMode = PlayMode::FreePractice;
    MatchController mc;
    mc.startMatch(cfg);
    CHECK_FALSE(canKeepPosition(mc)); // A full rack
    REQUIRE(mc.moveBallInPractice(8, {0.2, 0.1}));
    REQUIRE(canKeepPosition(mc));
    const auto back = unpackPosition(packPosition(positionOf(mc)));
    REQUIRE(back);
    checkSameBalls(back->at.table, mc.table());
}

TEST_CASE("What is on stays on, in every special case", "[positions]") {
    MatchController match;
    playSome(match, GameRulesetType::Snooker, 1, 21);
    const auto practise = [&](const MatchSnapshot& s) {
        Position p = positionOf(match);
        p.at = s;
        const auto back = unpackPosition(packPosition(p));
        REQUIRE(back);
        MatchController mc;
        mc.startMatch(back->table);
        REQUIRE(mc.setUpPractice(back->at));
        CHECK(mc.ruleset().legalTargets(mc.rulesState(), mc.table()) == match.ruleset().legalTargets(s.rules, s.table));
        return mc.rulesState();
    };
    MatchSnapshot s = match.snapshot();
    s.rules.phase = TurnPhase::Aiming;
    FrameState& f = s.rules.snooker;

    f.ballOn = BallOnType::AnyColor;
    f.nominatedColor = BallColor::Pink;
    RulesState r = practise(s);
    CHECK(r.snooker.ballOn == BallOnType::AnyColor);
    CHECK(r.snooker.nominatedColor == BallColor::Pink);

    f.ballOn = BallOnType::SpecificColor;
    f.specificColorOn = BallColor::Pink;
    r = practise(s);
    CHECK(r.snooker.ballOn == BallOnType::SpecificColor);
    CHECK(r.snooker.specificColorOn == BallColor::Pink);

    f.freeBallActive = true;
    r = practise(s);
    CHECK(r.snooker.freeBallActive);

    f.freeBallActive = false;
    f.specificColorOn = BallColor::Black;
    f.isRespottedBlack = true;
    r = practise(s);
    CHECK(r.snooker.isRespottedBlack);
}

TEST_CASE("A cue ball in hand behind the line stays so", "[positions]") {
    MatchController match;
    playSome(match, GameRulesetType::Heyball, 2, 5);
    MatchSnapshot s = match.snapshot();
    s.rules.phase = TurnPhase::BallInHandBehindHeadString;
    MatchController mc;
    mc.startMatch(positionOf(match).table);
    REQUIRE(mc.setUpPractice(s));
    CHECK(mc.phase() == TurnPhase::BallInHandBehindHeadString);
    CHECK_FALSE(mc.isCuePlacementValid({0.0, mc.geometry().spec().footSpotZ + 0.2})); // The far end
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table())));
    CHECK(mc.geometry().isBehindHeadString({mc.table().cueBall().pos.x, mc.table().cueBall().pos.z}));
    CHECK(mc.phase() == TurnPhase::Aiming);
}

TEST_CASE("The shot from before goes with the balls it was played at", "[positions]") {
    MatchController match;
    playSome(match, GameRulesetType::Heyball, 2, 5);
    MatchController mc;
    mc.startMatch(positionOf(match).table);
    ShotInput s{};
    s.cueSpeed = 3.0;
    if (mc.phase() != TurnPhase::Aiming) mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table()));
    REQUIRE(mc.executeShot(s));
    while (mc.phase() == TurnPhase::Simulating) mc.update(0.1);
    REQUIRE(mc.replay().hasRecording());
    REQUIRE(mc.setUpPractice(match.snapshot()));
    CHECK_FALSE(mc.replay().hasRecording());
    CHECK_FALSE(mc.canUndo());
}

TEST_CASE("A ball kept at the edge of a smaller pocket does not hang over a bigger one", "[positions]") {
    MatchConfig cfg{};
    cfg.ruleset = GameRulesetType::NineBall;
    cfg.playMode = PlayMode::FreePractice;
    cfg.pockets = PocketSize::Pro;
    MatchController mc;
    mc.startMatch(cfg);
    REQUIRE(mc.moveBallInPractice(3, {0.2, 0.1}));
    MatchSnapshot old = mc.snapshot();
    old.table.balls[9].pos.x = -0.623, old.table.balls[9].pos.z = -1.263; // On the old table this was the slate
    const auto check = [&](const MatchController& m) {
        const Vec3 at = m.table().balls[9].pos;
        CHECK(m.geometry().isValidTablePosition({at.x, at.z}));
        const auto& hole = *std::min_element(m.geometry().pockets().begin(), m.geometry().pockets().end(), [](const auto& a, const auto& b) { return std::hypot(a.dropCenter.x + 0.623, a.dropCenter.z + 1.263) < std::hypot(b.dropCenter.x + 0.623, b.dropCenter.z + 1.263); });
        CHECK(std::hypot(at.x + 0.623, at.z + 1.263) < 2.0 * hole.dropRadius); // Beside the hole, no farther
        CHECK(m.table().balls[3].pos.x == old.table.balls[3].pos.x); // The rest lie as they were
    };
    old.rules.phase = TurnPhase::Aiming;
    REQUIRE(mc.setUpPractice(old));
    check(mc);
    MatchStanding from = mc.standing();
    from.now.table = old.table;
    MatchController again;
    again.resumeMatch(cfg, from);
    check(again);
}
