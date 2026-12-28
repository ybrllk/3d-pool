// An unfinished match: what is kept, that it goes on exactly as it would have, and its file.
#include <catch2/catch_test_macros.hpp>

#include "app/career/rivals.hpp"
#include "app/moments/saved_match.hpp"
#include "app/text/strings.hpp"
#include "app/ui/home_model.hpp"
#include "core/ai_player.hpp"
#include "core/training.hpp"
#include "net/codec.hpp"

#include <filesystem>
#include <fstream>

using namespace snooker;
using namespace snooker::moments;

namespace {

MatchConfig match(GameRulesetType mode, PlayMode play = PlayMode::Local2Player, int bestOf = 3) {
    MatchConfig c{};
    c.ruleset = mode;
    c.playMode = play;
    c.pockets = PocketSize::Standard;
    c.bestOfFrames = bestOf;
    c.rngSeed = 77;
    return c;
}

net::Bytes statsOf(MatchStats s) {
    net::Writer w;
    s.fields(w);
    return w.out;
}

struct Game {
    MatchController mc;
    MatchStats stats;
    void look() { stats.observe(mc); }
};

// What the player at the table does next, worked out once and done at every table given.
void step(AIPlayer& hand, std::initializer_list<Game*> tables) {
    const MatchController& mc = (*tables.begin())->mc;
    const RulesState r = mc.rulesState();
    std::function<void(MatchController&)> act;
    if (r.phase == TurnPhase::FrameOver) act = [](MatchController& m) { m.startNextFrame(); };
    else if (isPlacementPhase(r.phase)) act = [at = hand.planCuePlacement(mc.ruleset(), r, mc.table())](MatchController& m) { REQUIRE(m.placeCueBall(at)); };
    else if (r.phase == TurnPhase::FoulDecision) act = [c = hand.chooseFoulChoice(mc.ruleset(), r, mc.table())](MatchController& m) { m.applyFoulChoice(c); };
    else if (r.phase == TurnPhase::BreakDecision) act = [c = hand.chooseBreakChoice(mc.ruleset(), r, mc.table())](MatchController& m) { m.applyBreakChoice(c); };
    else if (r.phase == TurnPhase::PushOutDecision) act = [c = hand.choosePlayAfterPushOut(mc.ruleset(), r, mc.table())](MatchController& m) { m.applyPushOutChoice(c); };
    else act = [plan = hand.plan(mc.ruleset(), mc.physics(), r, mc.table())](MatchController& m) {
        if (plan.pushOut) m.declarePushOut();
        m.setCalledPocket(plan.calledPocket);
        REQUIRE(m.executeShot(plan.shot));
    };
    for (Game* g : tables) {
        act(g->mc);
        g->look();
        while (g->mc.phase() == TurnPhase::Simulating) g->mc.update(1.0 / 60.0);
        g->look();
    }
}

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) { std::filesystem::remove_all(path); }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

} // namespace

TEST_CASE("A saved match goes on exactly as it would have", "[saved]") {
    struct Case { GameRulesetType mode; int bestOf; int every; };
    for (const Case k : {Case{GameRulesetType::Heyball, 3, 3}, Case{GameRulesetType::NineBall, 5, 2}, Case{GameRulesetType::ChineseNineBall, 3, 3},
                         Case{GameRulesetType::Snooker, 1, 9}}) {
        CAPTURE(static_cast<int>(k.mode));
        MatchConfig c = match(k.mode, PlayMode::Local2Player, k.bestOf);
        c.shotClockEnabled = k.mode != GameRulesetType::Snooker;
        Game straight;
        straight.mc.startMatch(c);
        straight.look();
        AIPlayer hand;
        hand.configure(0.6, AIStyle::Balanced, 5); // Misses, fouls and decisions included
        auto reopened = std::make_unique<Game>();
        reopened->mc.startMatch(c);
        reopened->look();
        int shots = 0, racksOver = 0;
        while (straight.mc.phase() != TurnPhase::MatchOver && shots < 400) {
            step(hand, {&straight, reopened.get()});
            REQUIRE(net::pack(straight.mc.snapshot()) == net::pack(reopened->mc.snapshot()));
            REQUIRE(statsOf(straight.stats) == statsOf(reopened->stats));
            REQUIRE(straight.mc.matchScore() == reopened->mc.matchScore());
            racksOver += straight.mc.phase() == TurnPhase::FrameOver;
            if (++shots % k.every != 0 && straight.mc.phase() != TurnPhase::FrameOver) continue;
            if (straight.mc.phase() == TurnPhase::MatchOver) break;
            const auto saved = unpackMatch(packMatch({reopened->mc.config(), -1, reopened->mc.standing(), reopened->stats, {}}));
            REQUIRE(saved);
            reopened = std::make_unique<Game>(); // The game was closed and opened again
            reopened->mc.resumeMatch(saved->config, saved->at);
            reopened->stats = saved->stats;
            REQUIRE(reopened->mc.frameNumber() == straight.mc.frameNumber());
            for (std::size_t i = 0; i < kMaxBalls; ++i) { // The same balls, not only in the same places
                REQUIRE(reopened->mc.table().balls[i].number == straight.mc.table().balls[i].number);
                REQUIRE(reopened->mc.table().balls[i].group == straight.mc.table().balls[i].group);
                REQUIRE(reopened->mc.table().balls[i].color == straight.mc.table().balls[i].color);
            }
            const News news = reopened->stats.observe(reopened->mc);
            CHECK_FALSE(news.rackOver); // Told once already
        }
        CHECK(shots >= 8);
        if (k.mode != GameRulesetType::Snooker) {
            CHECK(racksOver >= 1);
            CHECK(straight.mc.phase() == TurnPhase::MatchOver);
            CHECK(reopened->mc.matchWinner() == straight.mc.matchWinner());
        }
    }
}

TEST_CASE("Snooker: a foul and a miss can still be replayed after the match was closed", "[saved]") {
    Game g;
    g.mc.startMatch(match(GameRulesetType::Snooker, PlayMode::Local2Player, 1));
    AIPlayer hand;
    hand.configure(0.3, AIStyle::Balanced, 5);
    const auto asked = [&] { return g.mc.phase() == TurnPhase::FoulDecision && g.mc.rulesState().lastFoul.replayAvailable; };
    for (int i = 0; i < 400 && !asked(); ++i) step(hand, {&g});
    REQUIRE(asked());
    const auto saved = unpackMatch(packMatch({g.mc.config(), -1, g.mc.standing(), g.stats, {}}));
    REQUIRE(saved);
    MatchController again;
    again.resumeMatch(saved->config, saved->at);
    for (MatchController* m : {&g.mc, &again}) m->applyFoulChoice(FoulChoice::RestoreAndReplay);
    CHECK(net::pack(again.snapshot()) == net::pack(g.mc.snapshot()));
    for (std::size_t i = 0; i < kMaxBalls; ++i) {
        CAPTURE(i);
        CHECK(again.table().balls[i].id == g.mc.table().balls[i].id);
        CHECK(again.table().balls[i].number == g.mc.table().balls[i].number);
        CHECK(again.table().balls[i].group == g.mc.table().balls[i].group);
        CHECK(again.table().balls[i].color == g.mc.table().balls[i].color);
    }
}

TEST_CASE("A match given up before its first shot leaves the older one alone", "[saved]") {
    for (const int bestOf : {1, 3}) {
        MatchKeeper keeper;
        MatchController mc;
        mc.startMatch(match(GameRulesetType::Heyball, PlayMode::VsAI, bestOf));
        keeper.begin(mc, false);
        mc.concedeFrame();
        REQUIRE(isFrameEndPhase(mc.phase()));
        CHECK(keeper.observe(mc) == MatchKeeper::Do::Nothing);
        CHECK_FALSE(keeper.started());
    }
    // One that was going on is over when its last rack is given up
    MatchKeeper keeper;
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Heyball, PlayMode::VsAI, 1));
    keeper.begin(mc, true);
    mc.concedeFrame();
    CHECK(keeper.observe(mc) == MatchKeeper::Do::Forget);
}

TEST_CASE("A restarted rack in a reopened match keeps what was won before it", "[saved]") {
    Game g;
    g.mc.startMatch(match(GameRulesetType::Heyball, PlayMode::Local2Player, 5));
    AIPlayer hand;
    hand.configure(1.0, AIStyle::Balanced, 5);
    while (g.mc.frameNumber() < 2 || g.mc.rulesState().isBreakShot) step(hand, {&g});
    REQUIRE(g.mc.framesWon()[0] + g.mc.framesWon()[1] == 1);
    const auto saved = unpackMatch(packMatch({g.mc.config(), -1, g.mc.standing(), g.stats, {}}));
    REQUIRE(saved);
    MatchController again;
    again.resumeMatch(saved->config, saved->at);
    again.restartFrame();
    g.mc.restartFrame();
    CHECK(net::pack(again.snapshot()) == net::pack(g.mc.snapshot())); // The same rack, and the same player to break
    CHECK(again.framesWon() == g.mc.framesWon());
}

TEST_CASE("The computer goes on as strong as it was, and the same however often it is opened", "[saved]") {
    MatchConfig c = match(GameRulesetType::NineBall, PlayMode::VsAI);
    c.aiDifficulty = AIDifficulty::Pro;
    c.firstBreaker = MatchController::kAIPlayer;
    MatchController mc;
    for (c.rngSeed = 77; c.rngSeed < 107; ++c.rngSeed) { // A rack where it pots on the break and stays at the table
        mc.startMatch(c);
        while (mc.phase() != TurnPhase::Simulating) mc.update(1.0 / 60.0);
        while (mc.phase() == TurnPhase::Simulating) mc.update(1.0 / 60.0);
        if (mc.isAITurn()) break;
    }
    REQUIRE(mc.isAITurn());
    const std::string file = packMatch({mc.config(), -1, mc.standing(), {}, {}});
    std::optional<ShotInput> first;
    for (int i = 0; i < 2; ++i) {
        const auto saved = unpackMatch(file);
        REQUIRE(saved);
        CHECK(saved->config.playMode == PlayMode::VsAI);
        CHECK(saved->config.aiDifficulty == AIDifficulty::Pro);
        CHECK_FALSE(saved->config.clockIsCalled);
        MatchController on;
        on.resumeMatch(saved->config, saved->at);
        REQUIRE(on.isAITurn());
        for (int k = 0; k < 60 * 60 && on.phase() != TurnPhase::Simulating; ++k) on.update(1.0 / 60.0);
        REQUIRE(on.phase() == TurnPhase::Simulating);
        if (!first) first = on.lastShot();
        CHECK(on.lastShot().aimYaw == first->aimYaw);
        CHECK(on.lastShot().cueSpeed == first->cueSpeed);
    }
    CHECK(first);
}

TEST_CASE("A career match comes back with its rival", "[saved]") {
    MatchController mc;
    mc.startMatch(career::matchFor(7, 99));
    const auto saved = unpackMatch(packMatch({mc.config(), 7, mc.standing(), {}, {}}));
    REQUIRE(saved);
    CHECK(saved->rival == 7);
    REQUIRE(saved->config.aiPersona);
    CHECK(saved->config.aiPersona->skill == career::rivals()[7].skill);
    CHECK(saved->config.aiPersona->style == career::rivals()[7].style);
    // A rival of another game than the balls on the table
    int other = 0;
    while (career::rivals()[static_cast<std::size_t>(other)].game == career::rivals()[7].game) ++other;
    CHECK_FALSE(unpackMatch(packMatch({mc.config(), other, mc.standing(), {}, {}})));
}

TEST_CASE("The shot clock goes on where it stood", "[saved]") {
    MatchConfig c = match(GameRulesetType::Heyball);
    c.shotClockEnabled = true;
    MatchController mc;
    mc.startMatch(c);
    for (int i = 0; i < 600; ++i) mc.update(1.0 / 60.0);
    mc.requestShotClockExtension();
    const auto saved = unpackMatch(packMatch({mc.config(), -1, mc.standing(), {}, {}}));
    REQUIRE(saved);
    MatchController on;
    on.resumeMatch(saved->config, saved->at);
    CHECK(on.shotClockRemaining() == mc.shotClockRemaining());
    CHECK(on.shotClock().extensionUsed == mc.shotClock().extensionUsed);
}

TEST_CASE("Only whole files are opened", "[saved]") {
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Snooker));
    const std::string file = packMatch({mc.config(), -1, mc.standing(), {}, {}});
    REQUIRE(unpackMatch(file));
    CHECK_FALSE(unpackMatch(""));
    CHECK_FALSE(unpackMatch("[career]\nversion=1\n"));
    CHECK_FALSE(unpackMatch(file + "x"));
    for (std::size_t n = 0; n < file.size(); n += 101) CHECK_FALSE(unpackMatch(file.substr(0, n)));
    for (std::size_t n = 0; n < file.size(); n += 101) {
        std::string bad = file;
        bad[n] = static_cast<char>(bad[n] ^ 0x10);
        CHECK_FALSE(unpackMatch(bad));
    }
}

TEST_CASE("What is kept: matches at this table, from the first shot until they are over", "[saved]") {
    using Do = MatchKeeper::Do;
    MatchKeeper keeper;
    Game g;
    g.mc.startMatch(match(GameRulesetType::Heyball, PlayMode::Local2Player, 1));
    keeper.begin(g.mc, false);
    CHECK(canKeep(g.mc));
    // Only placing the cue ball: a match pressed by mistake replaces nothing
    REQUIRE(g.mc.placeCueBall(g.mc.geometry().findValidCueBallSpot(true, false, g.mc.table())));
    CHECK(keeper.observe(g.mc) == Do::Nothing);
    CHECK_FALSE(keeper.started());
    AIPlayer hand;
    hand.configure(1.0, AIStyle::Balanced, 5);
    int saves = 0, shots = 0, forgets = 0;
    while (forgets == 0 && shots < 200) {
        if (g.mc.phase() == TurnPhase::Aiming) {
            REQUIRE(g.mc.executeShot(hand.planShot(g.mc.ruleset(), g.mc.physics(), g.mc.rulesState(), g.mc.table())));
            ++shots;
            CHECK(keeper.observe(g.mc) == Do::Save); // The shot, as it is struck
            while (g.mc.phase() == TurnPhase::Simulating) {
                CHECK(keeper.observe(g.mc) == Do::Nothing);
                g.mc.update(1.0 / 60.0);
            }
        } else if (g.mc.phase() != TurnPhase::MatchOver) step(hand, {&g});
        const Do now = keeper.observe(g.mc);
        CHECK(now == (g.mc.phase() == TurnPhase::MatchOver ? Do::Forget : Do::Save));
        CHECK(keeper.observe(g.mc) == Do::Nothing); // Once
        saves += now == Do::Save;
        forgets += now == Do::Forget;
        keeper.touch();
        CHECK((forgets > 0 || keeper.observe(g.mc) == Do::Save));
    }
    CHECK(saves >= shots - 1);
    CHECK_FALSE(canKeep(g.mc));

    MatchController other;
    other.startMatch(match(GameRulesetType::Heyball, PlayMode::FreePractice));
    CHECK_FALSE(canKeep(other));
    MatchConfig online = match(GameRulesetType::Heyball);
    online.clockIsCalled = true;
    other.startMatch(online);
    CHECK_FALSE(canKeep(other));
    keeper.begin(other, true);
    keeper.touch();
    CHECK(keeper.observe(other) == Do::Nothing);
}

TEST_CASE("Killing the game while the balls run takes no shot back", "[saved]") {
    struct Case { GameRulesetType mode; PlayMode play; };
    for (const Case k : {Case{GameRulesetType::Heyball, PlayMode::Local2Player}, Case{GameRulesetType::NineBall, PlayMode::VsAI}, Case{GameRulesetType::Snooker, PlayMode::VsAI}}) {
        CAPTURE(static_cast<int>(k.mode));
        Game g;
        g.mc.startMatch(match(k.mode, k.play));
        g.mc.setLive(false);
        CHECK_FALSE(savedShot(g.mc)); // None is running
        AIPlayer hand;
        hand.configure(1.0, AIStyle::Balanced, 5);
        int shots = 0;
        for (int i = 0; i < 400000 && shots < 14 && g.mc.phase() != TurnPhase::MatchOver; ++i) {
            if (g.mc.phase() != TurnPhase::Simulating) {
                if (g.mc.phase() == TurnPhase::Aiming && g.mc.isHumanTurn()) {
                    const auto plan = hand.plan(g.mc.ruleset(), g.mc.physics(), g.mc.rulesState(), g.mc.table());
                    if (plan.pushOut) g.mc.declarePushOut();
                    g.mc.setCalledPocket(plan.calledPocket);
                    REQUIRE(g.mc.executeShot(plan.shot));
                } else if (g.mc.isHumanTurn() || g.mc.phase() == TurnPhase::FrameOver) {
                    step(hand, {&g});
                } else {
                    g.mc.update(1.0 / 60.0);
                }
                g.look();
                continue;
            }
            ++shots;
            for (int f = 0; f < 20 && g.mc.phase() == TurnPhase::Simulating; ++f) g.mc.update(1.0 / 60.0);
            if (g.mc.phase() == TurnPhase::Simulating) {
                const auto shot = savedShot(g.mc);
                REQUIRE(shot);
                const auto saved = unpackMatch(packMatch({g.mc.config(), -1, shot->from, g.stats, card::Watch{}, 5, {}, shot->action}));
                REQUIRE(saved);
                REQUIRE(saved->shot);
                CHECK(saved->chalk == 5);
                Game again;
                again.mc.resumeMatch(saved->config, saved->at);
                again.mc.setLive(false);
                again.stats = saved->stats;
                REQUIRE(apply(again.mc, *saved->shot));
                again.look();
                for (Game* x : {&g, &again}) {
                    while (x->mc.phase() == TurnPhase::Simulating) x->mc.update(1.0 / 60.0);
                    x->look();
                }
                CHECK(net::pack(again.mc.snapshot()) == net::pack(g.mc.snapshot()));
                CHECK(statsOf(again.stats) == statsOf(g.stats));
            }
            g.look();
        }
        CHECK(shots >= 5);
    }
}

TEST_CASE("A match kept by the version before still opens", "[saved]") {
    // The same bytes with the old number, as that version wrote them: no shot, and nothing said about what follows
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Heyball));
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table())));
    for (const bool watched : {false, true}) {
        SavedMatch m{mc.config(), -1, mc.standing(), {}, {}};
        if (watched) m.watch.emplace(), m.chalk = 45;
        const auto back = unpackMatch(packAsBefore(m));
        REQUIRE(back);
        CHECK(back->watch.has_value() == watched);
        CHECK(back->chalk == (watched ? 45 : 0));
        CHECK_FALSE(back->shot);
        CHECK(net::pack(back->at.now) == net::pack(mc.snapshot()));
    }
}

TEST_CASE("The file of an unfinished match", "[saved]") {
    TempDir dir("3dpool_test_saved_match");
    const auto path = savedMatchFile(dir.path);
    MatchController mc;
    mc.startMatch(match(GameRulesetType::NineBall));
    const std::string one = packMatch({mc.config(), -1, mc.standing(), {}, {}});
    REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table())));
    const std::string two = packMatch({mc.config(), -1, mc.standing(), {}, {}});

    MatchFile file(path);
    CHECK_FALSE(file.load());
    file.save(one);
    file.save(two); // Waits for the first
    CHECK(file.settled());
    REQUIRE(file.load());
    CHECK(file.load()->at.now.rules.phase == TurnPhase::Aiming);
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << two.substr(0, 40); } // Cut off half way
    REQUIRE(file.load()); // The one before it
    CHECK(file.load()->at.now.rules.phase == TurnPhase::BallInHandBehindHeadString);
    file.forget();
    CHECK_FALSE(file.load()); // Its backup is gone too
    CHECK(std::filesystem::is_empty(dir.path));

    MatchFile nowhere(dir.path / "match.sav" / "under_a_file");
    { std::ofstream(path) << "x"; }
    nowhere.save(one);
    CHECK_FALSE(nowhere.settled());
    CHECK(nowhere.settled()); // Said once
    nowhere.save(one);
    nowhere.save(two); // The first failure is not forgotten over the second
    CHECK_FALSE(nowhere.settled());
    MatchFile none;
    none.save(one);
    none.forget();
    CHECK(none.settled());
    CHECK_FALSE(none.load());
}

TEST_CASE("The home screen's card for an unfinished match", "[saved]") {
    using ui::HomeCard;
    text::setLanguage(text::Language::English);
    CHECK(ui::homeCard(true, nullptr, GameRulesetType::Heyball).kind == HomeCard::Kind::NewHere);
    CHECK(ui::homeCard(true, nullptr, GameRulesetType::Snooker).kind == HomeCard::Kind::None);
    CHECK(ui::homeCard(false, nullptr, GameRulesetType::Heyball).kind == HomeCard::Kind::None);

    SavedMatch m{};
    m.config = match(GameRulesetType::Snooker, PlayMode::VsAI, 5);
    m.config.aiDifficulty = AIDifficulty::Pro;
    m.config.tableSize = TableSizeOption::WPBSA_12ft;
    m.at.now.framesWon = {1, 0};
    m.at.now.rules.snooker.scores = {45, 32};
    const HomeCard card = ui::homeCard(true, &m, GameRulesetType::Heyball); // In whichever column, before "New here?"
    CHECK(card.kind == HomeCard::Kind::Unfinished);
    CHECK(card.buttons() == 1);
    CHECK(card.game == "Snooker · Pro AI");
    CHECK(card.score == "1 - 0 (45 - 32) · Best of 5");
    m.config.bestOfFrames = 1;
    CHECK(ui::homeCard(false, &m, GameRulesetType::Snooker).score == "45 - 32 · 1 frame");
    m.config = match(GameRulesetType::ChineseNineBall);
    m.at.pointsBefore = {10, 4};
    m.at.now.rules.rackPoints = {0, 1};
    CHECK(ui::homeCard(false, &m, GameRulesetType::Snooker).game == "Chinese 9-Ball · 2 players");
    CHECK(ui::homeCard(false, &m, GameRulesetType::Snooker).score == "10 - 5 · First to 30");
    m.config = career::matchFor(3, 1);
    m.rival = 3;
    CHECK(ui::homeCard(false, &m, GameRulesetType::Snooker).game.ends_with(text::tr(career::rivals()[3].name)));
}

TEST_CASE("Going on with a match sets the home screen to it, for another one like it", "[saved]") {
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker, GameRulesetType::AmericanEightBall})
        for (const PlayMode play : {PlayMode::Local2Player, PlayMode::VsAI}) {
            ui::StartChoice c{};
            c.chineseNine = mode == GameRulesetType::ChineseNineBall;
            c.americanEight = mode == GameRulesetType::AmericanEightBall;
            c.mode = c.chineseNine ? GameRulesetType::NineBall : c.americanEight ? GameRulesetType::Heyball : mode;
            c.play = play;
            c.ai = AIDifficulty::Easy;
            c.pockets = PocketSize::Club;
            c.shotClock = true;
            c.bestOf = 5;
            c.target = 50;
            SavedMatch m{};
            m.config = ui::matchConfig(c, 9);
            const MatchConfig again = ui::matchConfig(ui::choiceOf(m, {}), 9);
            CHECK(again.ruleset == m.config.ruleset);
            CHECK(again.playMode == m.config.playMode);
            CHECK(again.aiDifficulty == m.config.aiDifficulty);
            CHECK(again.tableSize == m.config.tableSize);
            CHECK(again.pockets == m.config.pockets);
            CHECK(again.shotClockEnabled == m.config.shotClockEnabled);
            if (mode == GameRulesetType::ChineseNineBall) CHECK(again.targetPoints == 50);
            else CHECK(again.bestOfFrames == 5);
            m.rival = 0;
            CHECK(ui::choiceOf(m, {}).pockets == ui::StartChoice{}.pockets); // The career leaves it alone
        }
}
