// The end of a rack or match: both players' figures, the moments called out, match point, the winning
// shot shown again and the player's records.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/moments/match_stats.hpp"
#include "app/moments/records.hpp"
#include "app/moments/winning_shot.hpp"
#include "app/settings_io.hpp"
#include "app/text/strings.hpp"
#include "app/ui/moments_model.hpp"
#include "core/ai_player.hpp"
#include "core/training.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>

using namespace snooker;
using namespace snooker::moments;
using Catch::Approx;

namespace {

MatchConfig twoPlayers(GameRulesetType mode, int bestOf = 3) {
    MatchConfig c{};
    c.ruleset = mode;
    c.playMode = PlayMode::Local2Player;
    c.pockets = PocketSize::Standard;
    c.bestOfFrames = bestOf;
    return c;
}

// Two computer players at one table, with the figures counted by hand beside the tracker's.
struct Table {
    MatchController mc;
    AIPlayer hand;
    MatchStats stats;
    std::array<int, 2> shots{}, breaks{}, fouls{};
    std::vector<News> racks;
    int striker = -1;

    explicit Table(const MatchConfig& c, double skill = 1.0) {
        hand.configure(skill, AIStyle::Balanced, 7);
        mc.startMatch(c);
    }
    // One frame of the game; false once the match is over
    bool step() {
        const RulesState& r = mc.rulesState();
        const TurnPhase p = mc.phase();
        if (p == TurnPhase::MatchOver) return false;
        if (p == TurnPhase::FrameOver) mc.startNextFrame();
        else if (isPlacementPhase(p)) REQUIRE(mc.placeCueBall(hand.planCuePlacement(mc.ruleset(), r, mc.table())));
        else if (p == TurnPhase::FoulDecision) mc.applyFoulChoice(hand.chooseFoulChoice(mc.ruleset(), r, mc.table()));
        else if (p == TurnPhase::BreakDecision) mc.applyBreakChoice(hand.chooseBreakChoice(mc.ruleset(), r, mc.table()));
        else if (p == TurnPhase::Aiming) {
            int pocket = -1;
            const ShotInput shot = hand.planShot(mc.ruleset(), mc.physics(), r, mc.table(), &pocket);
            if (mc.needsCalledPocket()) mc.setCalledPocket(pocket);
            striker = mc.activePlayer();
            ++(r.isBreakShot ? breaks : shots)[static_cast<std::size_t>(striker)];
            REQUIRE(mc.executeShot(shot));
        }
        const bool rolling = mc.phase() == TurnPhase::Simulating;
        mc.update(1.0 / 60.0);
        if (rolling && mc.phase() != TurnPhase::Simulating && career::playerSpoiled(mc.config().ruleset, r, striker))
            ++fouls[static_cast<std::size_t>(striker)];
        const News n = stats.observe(mc);
        if (n.rackOver) racks.push_back(n);
        return true;
    }
    void playOut() {
        for (int i = 0; i < 2000000 && step(); ++i) {}
        REQUIRE(mc.phase() == TurnPhase::MatchOver);
    }
};

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) { std::filesystem::remove_all(path); }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

} // namespace

TEST_CASE("Match figures: both players are counted, shot by shot", "[moments]") {
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall}) {
        Table t(twoPlayers(mode), 0.8);
        t.playOut();
        for (const int seat : {0, 1}) {
            const auto i = static_cast<std::size_t>(seat);
            const PlayerStats p = t.stats.player(seat);
            CHECK(p.shots == t.shots[i]);
            CHECK(p.breaks == t.breaks[i]);
            CHECK(p.fouls == t.fouls[i]);
            CHECK(p.pots <= p.shots);
            CHECK(p.breakPots <= p.breaks);
            CHECK(p.balls >= p.pots + p.breakPots);
            CHECK(p.bestRun <= p.balls);
        }
        CHECK(static_cast<int>(t.racks.size()) == t.mc.framesWon()[0] + t.mc.framesWon()[1]);
        CHECK(t.racks.back().matchOver);
        CHECK(t.racks.back().winner == t.mc.matchWinner());
    }
}

TEST_CASE("Moments: a rack won in one visit is named by how the visit began", "[moments]") {
    int cleared = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        MatchConfig c = twoPlayers(GameRulesetType::Heyball, 5);
        c.rngSeed = seed;
        Table t(c);
        std::array<int, 2> named{};
        std::size_t seen = 0;
        int visitBalls = 0, visitor = -1;
        bool fromBreak = false;
        TurnPhase before = t.mc.phase();
        while (t.step()) {
            const RulesState& r = t.mc.rulesState();
            // The visit, followed by hand
            if (before != TurnPhase::Simulating && t.mc.phase() == TurnPhase::Simulating && visitor != r.activePlayer) {
                visitor = r.activePlayer;
                visitBalls = 0;
                fromBreak = r.isBreakShot;
            }
            if (before == TurnPhase::Simulating && t.mc.phase() != before) {
                visitBalls += career::ownBallsPotted(GameRulesetType::Heyball, r, t.mc.table(), t.mc.lastTelemetry().pocketedBallIds, visitor);
                if (t.racks.size() > seen) {
                    const News& n = t.racks[seen++];
                    const bool won = n.winner == visitor && !r.lastFoul.occurred;
                    CHECK((n.decidingBall >= 0) == won);
                    if (won) CHECK(t.mc.table().balls[static_cast<std::size_t>(n.decidingBall)].group == BallGroup::Eight);
                    const RackMoment want = !won ? RackMoment::None : fromBreak ? RackMoment::BreakAndRun
                                            : visitBalls >= kClearance ? RackMoment::Cleared : RackMoment::None;
                    CHECK(n.moment == want);
                    if (want != RackMoment::None) ++named[static_cast<std::size_t>(n.winner)];
                    cleared += want == RackMoment::Cleared;
                    visitor = -1;
                } else if (r.activePlayer != visitor || r.lastFoul.occurred) {
                    visitor = -1;
                }
            }
            before = t.mc.phase();
        }
        for (const int seat : {0, 1}) CHECK(t.stats.player(seat).racksCleared == named[static_cast<std::size_t>(seat)]);
    }
    CHECK(cleared > 0); // Or this test proves nothing
}

TEST_CASE("Moments: what a rack won in one visit is called", "[moments]") {
    using R = GameRulesetType;
    CHECK(momentOf(R::Heyball, {8, 7, true}, false) == RackMoment::BreakAndRun);
    CHECK(momentOf(R::AmericanEightBall, {8, 7, true}, false) == RackMoment::BreakAndRun);
    CHECK(momentOf(R::Heyball, {8, 8, false}, false) == RackMoment::Cleared);
    CHECK(momentOf(R::Heyball, {kClearance, 7, false}, false) == RackMoment::Cleared);
    CHECK(momentOf(R::Heyball, {kClearance - 1, 6, false}, false) == RackMoment::None);
    CHECK(momentOf(R::NineBall, {1, 1, true}, true) == RackMoment::NineOnBreak);
    CHECK(momentOf(R::NineBall, {3, 3, true}, false) == RackMoment::BreakAndRun); // An early 9 counts
    CHECK(momentOf(R::ChineseNineBall, {9, 9, true}, false) == RackMoment::None);
    CHECK(momentOf(R::Snooker, {30, 30, false}, false) == RackMoment::None);
}

TEST_CASE("Moments: a visit that began with the break is remembered as one", "[moments]") {
    career::MatchTracker t(1);
    t.onPlayerShot(1, false, false, true);
    t.onPlayerShot(1, false, false, false);
    t.onPlayerShot(1, false, true, false);
    CHECK(t.lastVisit().fromBreak);
    CHECK(t.lastVisit().balls == 3);
    CHECK(t.balls() == 3);
    CHECK(t.breaks() == 1);
    CHECK(t.breakPots() == 1);
    t.onPlayerShot(1, false, false, false);
    CHECK(t.lastVisit().balls == 3); // The new one is still going
    t.onVisitEnd(false);
    CHECK_FALSE(t.lastVisit().fromBreak);
    CHECK(t.lastVisit().balls == 1);
}

TEST_CASE("Moments: a concession, or a rack given away, is nobody's winning shot", "[moments]") {
    Table t(twoPlayers(GameRulesetType::Heyball, 3));
    CHECK_FALSE(t.stats.observe(t.mc).rackOver);
    t.mc.concedeFrame();
    const News n = t.stats.observe(t.mc);
    CHECK(n.rackOver);
    CHECK_FALSE(n.matchOver);
    CHECK(n.winner == 1);
    CHECK(n.decidingBall == -1);
    CHECK(n.moment == RackMoment::None);
    CHECK_FALSE(t.stats.observe(t.mc).rackOver); // Reported once
}

TEST_CASE("Match figures: restarting a rack takes back what it brought, and no more", "[moments]") {
    Table t(twoPlayers(GameRulesetType::Heyball, 3), 0.8);
    while (t.racks.empty()) t.step();
    const PlayerStats a = t.stats.player(0), b = t.stats.player(1);
    while (t.shots[0] + t.shots[1] < a.shots + b.shots + 4) t.step();
    while (t.mc.phase() == TurnPhase::Simulating) t.step();
    REQUIRE(t.stats.player(0).shots + t.stats.player(1).shots > a.shots + b.shots);
    t.mc.restartFrame();
    t.stats.restartRack();
    t.stats.observe(t.mc);
    for (const auto& [seat, was] : {std::pair{0, a}, std::pair{1, b}}) {
        const PlayerStats now = t.stats.player(seat);
        CHECK(now.shots == was.shots);
        CHECK(now.balls == was.balls);
        CHECK(now.fouls == was.fouls);
        CHECK(now.breaks == was.breaks);
        CHECK(now.bestRun == was.bestRun);
    }
}

TEST_CASE("Match figures: running out of time is a foul for the player who did", "[moments]") {
    MatchConfig c = twoPlayers(GameRulesetType::Heyball);
    c.shotClockEnabled = true;
    c.shotClockSeconds = 2.0;
    MatchController mc;
    mc.startMatch(c);
    MatchStats stats;
    stats.observe(mc);
    for (int i = 0; i < 60 * 7; ++i) { // 7 s: three times out, turn about
        mc.update(1.0 / 60.0);
        stats.observe(mc);
    }
    CHECK(stats.player(0).fouls == 2);
    CHECK(stats.player(1).fouls == 1);
    CHECK(stats.player(0).shots == 0);
}

TEST_CASE("Moments: the marks of a snooker break", "[moments][snooker]") {
    CHECK(breakMark(0, 49) == 0);
    CHECK(breakMark(49, 50) == 50);
    CHECK(breakMark(48, 55) == 50);
    CHECK(breakMark(50, 57) == 0); // Once
    CHECK(breakMark(96, 103) == 100);
    CHECK(breakMark(140, 147) == 147);
    CHECK(breakMark(57, 0) == 0); // Over
}

TEST_CASE("Moments: a snooker break of 50 is called as it happens, for the player who made it", "[moments][snooker]") {
    // A top player on the line-up, with every miss taken back, so that a break of 50 does come along
    MatchController mc;
    MatchConfig c = training::matchFor(17, 0);
    c.playMode = PlayMode::FreePractice; // For the undo
    mc.startMatch(c);
    REQUIRE(mc.config().ruleset == GameRulesetType::Snooker);
    REQUIRE(mc.isPractice());
    AIPlayer hand;
    hand.configure(1.0, AIStyle::Balanced, 3);
    MatchStats stats;
    const auto& f = mc.rulesState().snooker;
    int marks = 0;
    for (int shot = 0; shot < 400 && f.currentBreak < 50; ++shot) {
        const int before = f.currentBreak;
        REQUIRE(mc.phase() == TurnPhase::Aiming);
        REQUIRE(mc.executeShot(hand.planShot(mc.ruleset(), mc.physics(), mc.rulesState(), mc.table())));
        while (mc.phase() == TurnPhase::Simulating) {
            CHECK(stats.observe(mc).breakMark == 0); // Not while the balls run
            mc.update(1.0 / 60.0);
        }
        const News n = stats.observe(mc);
        CHECK(n.breakMark == breakMark(before, f.currentBreak));
        if (n.breakMark > 0) {
            ++marks;
            CHECK(n.breakMark == 50);
            CHECK(n.breakBy == 0);
        }
        if (f.currentBreak <= before) REQUIRE(mc.undoPracticeShot());
    }
    CHECK(marks == 1);
    CHECK(stats.player(0).highBreak == f.currentBreak);
    CHECK(stats.player(1).highBreak == 0);
}

TEST_CASE("Match point: one more plain rack wins it", "[moments][match]") {
    MatchController mc;
    mc.startMatch(twoPlayers(GameRulesetType::Heyball, 3));
    CHECK_FALSE(mc.atMatchPoint(0));
    mc.concedeFrame(); // Player 1 gives the first away
    mc.startNextFrame();
    CHECK_FALSE(mc.atMatchPoint(0));
    CHECK(mc.atMatchPoint(1));
    CHECK_FALSE(ui::matchPoint(mc).both());
    REQUIRE(mc.activePlayer() == 1);
    mc.concedeFrame();
    mc.startNextFrame();
    CHECK(ui::matchPoint(mc).both());
    mc.concedeFrame();
    REQUIRE(mc.phase() == TurnPhase::MatchOver);
    CHECK_FALSE(mc.atMatchPoint(0));
    CHECK_FALSE(mc.atMatchPoint(1));

    mc.startMatch(twoPlayers(GameRulesetType::Heyball, 1)); // Every rack would be one
    CHECK_FALSE(mc.atMatchPoint(0));

    MatchConfig c = twoPlayers(GameRulesetType::ChineseNineBall);
    c.targetPoints = 20;
    mc.startMatch(c);
    int guard = 0;
    while (mc.phase() != TurnPhase::MatchOver && ++guard < 20) {
        for (const int p : {0, 1}) CHECK(mc.atMatchPoint(p) == (mc.playerPoints(p) + 4 >= 20));
        mc.concedeFrame();
        if (mc.phase() != TurnPhase::MatchOver) mc.startNextFrame();
    }
    CHECK(mc.phase() == TurnPhase::MatchOver);
    c.playMode = PlayMode::FreePractice;
    mc.startMatch(c);
    CHECK_FALSE(mc.atMatchPoint(0));
}

TEST_CASE("Winning shot: the replay holds the pot, and the view holds both balls and the pocket", "[moments][camera]") {
    int seen = 0;
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker}) {
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            MatchConfig c = twoPlayers(mode, mode == GameRulesetType::Snooker ? 1 : 5);
            c.rngSeed = seed;
            if (mode == GameRulesetType::Snooker) c.tableSize = TableSizeOption::WPBSA_12ft;
            Table t(c);
            std::size_t racks = 0;
            while (t.step()) {
                if (t.racks.size() == racks) continue;
                racks = t.racks.size();
                const int ball = t.racks.back().decidingBall;
                for (const double aspect : {16.0 / 9.0, 4.0 / 3.0}) {
                    const auto w = winningShot(t.mc.geometry(), t.mc.replay(), ball, aspect);
                    CHECK(w.has_value() == (ball >= 0));
                    if (!w) continue;
                    ++seen;
                    const auto b = static_cast<std::size_t>(ball);
                    CHECK(w->from >= 0.0);
                    CHECK(w->to > w->from);
                    CHECK(w->to <= t.mc.replay().duration());
                    CHECK(w->to - w->from <= kLead + kAfter + 1e-9);
                    CHECK_FALSE(t.mc.replay().sample(w->from).balls[b].pocketed);
                    CHECK(t.mc.replay().sample(w->to).balls[b].pocketed);
                    CHECK(w->view.position.y > 0.3);
                    const input::RoomBounds room{};
                    CHECK(std::abs(w->view.position.x) < room.halfX);
                    CHECK(std::abs(w->view.position.z) < room.halfZ);
                    CHECK(w->view.position.y < room.ceilingY);
                    int out = 0;
                    for (double at = w->from; at < w->to; at += 0.1) {
                        const TableState s = t.mc.replay().sample(at);
                        if (s.balls[b].pocketed) break;
                        for (const std::size_t i : {std::size_t{0}, b}) {
                            const auto p = onScreen(w->view, s.balls[i].pos, aspect);
                            if (!p || std::abs(p->x) > 0.95 || std::abs(p->z) > 0.95) ++out;
                        }
                    }
                    CHECK(out == 0);
                }
            }
        }
    }
    CHECK(seen >= 10);
}

TEST_CASE("Winning shot: nothing to show without a pot of that ball", "[moments]") {
    MatchController mc;
    mc.startMatch(twoPlayers(GameRulesetType::Heyball));
    CHECK_FALSE(winningShot(mc.geometry(), mc.replay(), 8, 1.7));
    CHECK_FALSE(winningShot(mc.geometry(), mc.replay(), -1, 1.7));
}

TEST_CASE("Replay: the sounds of a later shot are timed from its start", "[moments][replay]") {
    // They ran on the rack's clock, so every replay after the first shot was silent
    MatchController mc;
    mc.startMatch(twoPlayers(GameRulesetType::Heyball));
    for (int shot = 0; shot < 2; ++shot) {
        if (mc.phase() != TurnPhase::Aiming) REQUIRE(mc.placeCueBall(mc.geometry().findValidCueBallSpot(shot == 0, false, mc.table())));
        ShotInput s{};
        s.cueSpeed = 5.0;
        s.elevationDeg = mc.geometry().computeMinCueElevationDeg(mc.table(), 0.0);
        REQUIRE(mc.executeShot(s));
        while (mc.phase() == TurnPhase::Simulating) mc.update(1.0 / 60.0);
        const auto& ev = mc.replay().events();
        REQUIRE(ev.size() == mc.lastTelemetry().events.size());
        REQUIRE(ev.size() > 1);
        CHECK(ev.front().time == Approx(0.0).margin(1e-9));
        CHECK(ev.back().time <= mc.replay().duration() + 0.01);
        CHECK(ev.back().time > 0.0);
    }
}

TEST_CASE("Replay: playback can start part of the way in", "[moments][replay]") {
    MatchController mc;
    mc.startMatch(twoPlayers(GameRulesetType::Heyball));
    if (mc.phase() != TurnPhase::Aiming) REQUIRE(mc.confirmCueBallPlacement());
    ShotInput s{};
    s.cueSpeed = 5.0;
    REQUIRE(mc.executeShot(s));
    while (mc.phase() == TurnPhase::Simulating) mc.update(1.0 / 60.0);
    auto& r = mc.replay();
    r.startPlayback(0.5, 1.0);
    CHECK(r.playbackTime() == Approx(1.0));
    r.update(0.5);
    CHECK(r.playbackTime() == Approx(1.25));
    r.startPlayback(1.0, 1e6); // Past the end
    CHECK(r.playbackTime() == Approx(r.duration()));
}

TEST_CASE("Result figures: labels, rates and the better side", "[moments][ui]") {
    PlayerStats a{}, b{};
    a.balls = 9, a.shots = 8, a.pots = 6, a.bestRun = 5, a.fouls = 1, a.breaks = 2, a.breakPots = 1;
    b.balls = 4, b.shots = 3, b.pots = 1, b.bestRun = 5, b.fouls = 3;
    const auto pool = ui::statRows(GameRulesetType::Heyball, a, b);
    REQUIRE(pool.size() == 5);
    CHECK(pool[0].better == 0);
    CHECK(pool[1].left == "75%");
    CHECK(pool[1].right == "33%");
    CHECK(pool[2].better == -1);
    CHECK(pool[3].better == 0); // Fewer fouls
    CHECK(pool[4].left == "1 of 2");
    CHECK(pool[4].right == "-"); // Never broke
    a.highBreak = 34;
    const auto snooker = ui::statRows(GameRulesetType::Snooker, a, PlayerStats{});
    REQUIRE(snooker.size() == 4);
    CHECK(snooker[1].right == "-"); // Never got to the table
    CHECK(snooker[1].better == -1);
    CHECK(snooker[2].left == "34");
}

TEST_CASE("Records: only the best is kept, and only a beaten one is news", "[moments][records]") {
    Records r;
    PlayerStats p{};
    p.bestRun = 5;
    CHECK_FALSE(record(r, p, true).any()); // The first is not a record beaten
    CHECK(r == Records{5, 0, 1, 1, 0});
    CHECK(ui::recordNewsLine({}, r).empty());
    p.bestRun = 4;
    CHECK_FALSE(record(r, p, false).any());
    CHECK(r == Records{5, 0, 2, 1, 0});
    p.bestRun = 8;
    p.racksCleared = 2;
    const RecordNews n = record(r, p, true);
    CHECK(n.bestRun);
    CHECK(r == Records{8, 0, 3, 2, 2});
    CHECK(ui::recordNewsLine(n, r) == "New record: 8 balls in a row");
    CHECK(ui::recordRows(r).front().left == "2 of 3");
}

TEST_CASE("Records: a career from before them counts", "[moments][records]") {
    career::Progress c;
    c.bestRun = 6;
    c.rivals[0] = {4, 3, false, true};
    Records r;
    CHECK(adoptCareer(r, c));
    CHECK(r == Records{6, 0, 4, 3, 0});
    r = {9, 40, 20, 11, 1};
    CHECK_FALSE(adoptCareer(r, c));
    CHECK(r == Records{9, 40, 20, 11, 1});
}

TEST_CASE("Records file: what is saved comes back, and a damaged one is set aside", "[moments][records]") {
    const TempDir dir("3dpool_records");
    const auto file = recordsFile(dir.path);
    bool unreadable = true;
    CHECK(loadRecords(file, &unreadable) == Records{});
    CHECK_FALSE(unreadable);
    const Records r{9, 57, 12, 7, 2};
    REQUIRE(saveRecords(r, file));
    CHECK(loadRecords(file) == r);
    const std::string text = serializeRecords(r);
    for (std::size_t n = 0; n + 1 < text.size(); ++n) CHECK_FALSE(parseRecords(text.substr(0, n)) == std::optional(Records{})); // Cut off: never a blank record
    CHECK_FALSE(parseRecords(text.substr(0, text.size() / 2)));
    CHECK_FALSE(parseRecords("[records]\nversion=1\nbest_run=-1\nhigh_break=0\nplayed=0\nwon=0\nracks_cleared=0\n[end]\n"));
    CHECK_FALSE(parseRecords("[records]\nversion=1\nbest_run=1\nhigh_break=0\nplayed=1\nwon=2\nracks_cleared=0\n[end]\n"));
    std::filesystem::remove_all(dir.path);
    std::filesystem::create_directories(dir.path);
    std::ofstream(file, std::ios::binary) << "nonsense";
    CHECK(loadRecords(file, &unreadable) == Records{});
    CHECK(unreadable);
}

TEST_CASE("Settings: the winning replay can be turned off", "[moments][settings]") {
    app::AppSettings s{};
    CHECK(s.winReplay);
    s.winReplay = false;
    CHECK_FALSE(app::parseSettings(app::serializeSettings(s)).winReplay);
    CHECK(app::parseSettings("").winReplay);
}
