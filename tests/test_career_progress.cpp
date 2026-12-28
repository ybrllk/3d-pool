// The career ladder's record: unlocking, stars, lifetime figures and the save file.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/career/looks.hpp"
#include "app/career/progress.hpp"
#include "app/settings_io.hpp"
#include "app/ui/career_model.hpp"
#include "core/ai_player.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

using namespace snooker;
using namespace snooker::career;

namespace {

MatchTracker played(int run, int fouls) {
    MatchTracker t;
    for (int i = 0; i < run; ++i) t.onPlayerShot(1, false, false, false);
    t.onPlayerShot(0, false, true, false);
    for (int i = 0; i < fouls; ++i) t.onPlayerShot(0, true, true, false);
    return t;
}

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void write(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

} // namespace

TEST_CASE("Career: beating a rival opens the next, losing changes nothing on the ladder", "[career][progress]") {
    Progress p;
    CHECK(p.unlocked(0));
    CHECK_FALSE(p.unlocked(1));
    const auto lost = recordMatch(p, 0, false, played(1, 0));
    CHECK_FALSE(lost.won);
    CHECK(lost.unlockedRival == -1);
    CHECK_FALSE(p.unlocked(1));
    const auto won = recordMatch(p, 0, true, played(1, 1));
    CHECK(won.firstWin);
    CHECK(won.unlockedRival == 1);
    CHECK_FALSE(won.stageCleared);
    CHECK(p.unlocked(0)); // Can be played again
    CHECK(p.unlocked(1));
    CHECK_FALSE(p.unlocked(2));
    const auto again = recordMatch(p, 0, true, played(1, 1));
    CHECK_FALSE(again.firstWin);
    CHECK(again.unlockedRival == -1);
    CHECK(p.matchesPlayed() == 3);
    CHECK(p.matchesWon() == 2);
    CHECK_FALSE(p.unlocked(-1));
    CHECK_FALSE(p.unlocked(kRivals));
}

TEST_CASE("Career: a boss clears the stage and the last one makes the champion", "[career][progress]") {
    Progress p;
    for (int i = 0; i < kRivals; ++i) {
        CAPTURE(i);
        CHECK_FALSE(p.champion());
        CHECK_FALSE(p.stageCleared(stageOf(i)));
        const auto o = recordMatch(p, i, true, played(0, 1));
        CHECK(o.stageCleared == isBoss(i));
        CHECK(o.unlockedRival == (i + 1 < kRivals ? i + 1 : -1));
        CHECK(p.stageCleared(stageOf(i)) == isBoss(i));
    }
    CHECK(p.champion());
    CHECK(p.unlocked(0));
    CHECK_FALSE(recordMatch(p, kRivals - 1, true, played(0, 1)).stageCleared); // Only the first time
}

TEST_CASE("Career: stars are for winning, winning clean and a run, and are kept", "[career][progress]") {
    Progress p;
    recordMatch(p, 0, false, played(kStarRun, 0)); // Good play in a lost match earns none
    CHECK(p.rivals[0].stars() == 0);
    recordMatch(p, 0, true, played(kStarRun - 1, 1));
    CHECK(p.rivals[0].stars() == 1);
    auto o = recordMatch(p, 0, true, played(0, 0));
    CHECK(o.starsBefore == 1);
    CHECK(o.starsNow == 2);
    o = recordMatch(p, 0, true, played(kStarRun, 2)); // The third star in a different match
    CHECK(o.starsNow == 3);
    recordMatch(p, 0, false, played(0, 5));
    CHECK(p.rivals[0].stars() == 3);
    CHECK(p.stars() == 3);
}

TEST_CASE("Career: runs count balls in one visit", "[career][progress]") {
    MatchTracker t;
    t.onPlayerShot(2, false, false, true); // Two on the break: part of the run, not of the pot rate
    CHECK(t.shots() == 0);
    t.onPlayerShot(1, false, false, false);
    CHECK(t.bestRun() == 3);
    t.onPlayerShot(1, true, true, false); // Potted, but a foul: ends the run and is no pot
    CHECK(t.bestRun() == 3);
    CHECK(t.pots() == 1);
    CHECK(t.shots() == 2);
    CHECK(t.fouls() == 1);
    t.onPlayerShot(1, false, false, false);
    t.onVisitEnd(true); // Out of time
    CHECK(t.fouls() == 2);
    t.onPlayerShot(2, false, true, false);
    CHECK(t.bestRun() == 3);
    t.reset();
    CHECK(t.bestRun() == 0);
    CHECK(t.fouls() == 0);
}

TEST_CASE("Career file: what is saved comes back", "[career][progress]") {
    const TempDir dir("3dpool_career_roundtrip");
    const auto file = progressFile(dir.path);
    bool unreadable = true;
    CHECK(loadProgress(file, &unreadable) == Progress{}); // Nothing there yet is not an error
    CHECK_FALSE(unreadable);
    Progress p;
    for (int i = 0; i < 7; ++i) recordMatch(p, i, true, played(i, i % 2));
    recordMatch(p, 7, false, played(2, 0));
    REQUIRE(saveProgress(p, file));
    CHECK(loadProgress(file, &unreadable) == p);
    CHECK_FALSE(unreadable);
    CHECK(progressFile({}) == std::filesystem::path("3d-pool-career.ini"));
}

TEST_CASE("Career file: a damaged one falls back to the backup", "[career][progress]") {
    const TempDir dir("3dpool_career_backup");
    const auto file = progressFile(dir.path);
    Progress first, second;
    recordMatch(first, 0, true, played(1, 0));
    second = first;
    recordMatch(second, 1, true, played(1, 0));
    REQUIRE(saveProgress(first, file));
    REQUIRE(saveProgress(second, file));
    const std::string good = serializeProgress(second);
    for (std::size_t cut : {std::size_t{0}, good.size() / 3, good.size() - 6}) {
        CAPTURE(cut);
        write(file, good.substr(0, cut));
        bool unreadable = true;
        CHECK(loadProgress(file, &unreadable) == first);
        CHECK_FALSE(unreadable);
    }
    // Neither is usable: a new career, and the caller is told
    write(file, "junk");
    write(file.string() + ".bak", "junk");
    bool unreadable = false;
    CHECK(loadProgress(file, &unreadable) == Progress{});
    CHECK(unreadable);
    CHECK(std::filesystem::exists(file.string() + ".damaged"));
    REQUIRE(saveProgress(first, file));
    CHECK(loadProgress(file) == first);
}

TEST_CASE("Career file: nonsense is refused rather than half read", "[career][progress]") {
    const std::string good = serializeProgress(Progress{});
    REQUIRE(parseProgress(good).has_value());
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string t = good;
        const auto at = t.find(from);
        REQUIRE(at != std::string::npos);
        return t.replace(at, from.size(), to);
    };
    CHECK_FALSE(parseProgress(with("\n3=0 0 0 0\n", "\n3=1 2 0 0\n")).has_value());  // Won more than played
    CHECK_FALSE(parseProgress(with("\n3=0 0 0 0\n", "\n3=-1 0 0 0\n")).has_value());
    CHECK_FALSE(parseProgress(with("\n3=0 0 0 0\n", "\n3=0 0 0\n")).has_value());
    CHECK_FALSE(parseProgress(with("\n3=0 0 0 0\n", "\n21=0 0 0 0\n")).has_value());
    CHECK_FALSE(parseProgress(with("\n3=0 0 0 0\n", "\n")).has_value());             // A rival missing
    CHECK_FALSE(parseProgress(with("version=1", "version=2")).has_value());          // From a later game
    CHECK_FALSE(parseProgress(with("shots=0", "shots=99999999999999")).has_value());
    // Windows line ends are fine
    std::string crlf;
    for (const char c : good) crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    CHECK(parseProgress(crlf).has_value());
}

TEST_CASE("Career: a ball that gives the rack away counts as a foul, losing a snooker frame does not", "[career][progress]") {
    RulesState r{};
    r.phase = TurnPhase::Aiming;
    CHECK_FALSE(playerSpoiled(GameRulesetType::Heyball, r));
    r.lastFoul = {true, 0, 1, {FoulCode::CueBallPotted}}; // The rival's
    CHECK_FALSE(playerSpoiled(GameRulesetType::Heyball, r));
    r.lastFoul.offender = 0;
    CHECK(playerSpoiled(GameRulesetType::Heyball, r));
    r.lastFoul = {};
    r.phase = TurnPhase::MatchOver;
    r.frameWinner = 1; // The 8 went down early
    CHECK(playerSpoiled(GameRulesetType::Heyball, r));
    CHECK_FALSE(playerSpoiled(GameRulesetType::Snooker, r)); // The last black, still behind on points
    r.frameWinner = 0;
    CHECK_FALSE(playerSpoiled(GameRulesetType::Heyball, r));
}

TEST_CASE("Career: in 8-ball only the player's own balls make a run", "[career][progress]") {
    const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    TableState t = geom.createHeyballRack(1);
    std::vector<int> solids, stripes, down{kCueBallId};
    int eight = -1;
    for (const auto& b : t.balls) {
        if (b.group == BallGroup::Solid) solids.push_back(b.id);
        if (b.group == BallGroup::Stripe) stripes.push_back(b.id);
        if (b.group == BallGroup::Eight) eight = b.id;
    }
    REQUIRE(solids.size() == 7);
    REQUIRE(stripes.size() == 7);
    REQUIRE(eight >= 0);
    down.insert(down.end(), {solids[0], stripes[0], stripes[1]});
    CHECK(ownBallsPotted(GameRulesetType::Heyball, RulesState{}, t, {eight}) == 0); // On the break: back on its spot
    t.balls[static_cast<std::size_t>(eight)].pocketed = true;
    RulesState r{};
    r.tableOpen = true;
    CHECK(ownBallsPotted(GameRulesetType::Heyball, r, t, down) == 3);
    r.tableOpen = false;
    r.playerGroup = {BallGroup::Solid, BallGroup::Stripe};
    CHECK(ownBallsPotted(GameRulesetType::Heyball, r, t, down) == 1);
    r.playerGroup = {BallGroup::Stripe, BallGroup::Solid};
    CHECK(ownBallsPotted(GameRulesetType::Heyball, r, t, down) == 2);
    CHECK(ownBallsPotted(GameRulesetType::Heyball, r, t, {solids[0]}) == 0);
    CHECK(ownBallsPotted(GameRulesetType::Heyball, r, t, {eight}) == 1);
    CHECK(ownBallsPotted(GameRulesetType::NineBall, r, t, down) == 3);
}

TEST_CASE("Career: a push-out is neither a pot nor a miss", "[career][progress]") {
    MatchController mc;
    bool tried = false;
    for (uint64_t seed = 1; seed < 40 && !tried; ++seed) { // Until a break keeps the turn
        mc.startMatch(matchFor(6, seed));
        REQUIRE(mc.config().ruleset == GameRulesetType::NineBall);
        MatchTracker t;
        const auto shoot = [&](double speed) {
            ShotInput s{};
            s.cueSpeed = speed;
            REQUIRE(mc.executeShot(s));
            for (int i = 0; i < 5000 && (i == 0 || mc.phase() == TurnPhase::Simulating); ++i) {
                mc.update(1.0 / 60.0);
                t.observe(mc);
            }
        };
        if (mc.phase() != TurnPhase::Aiming) REQUIRE(mc.confirmCueBallPlacement());
        shoot(8.0 + 0.1 * static_cast<double>(seed));
        if (mc.phase() != TurnPhase::Aiming || mc.activePlayer() != 0 || !mc.canDeclarePushOut()) continue;
        tried = true;
        REQUIRE(mc.declarePushOut());
        shoot(0.6);
        REQUIRE(mc.phase() == TurnPhase::PushOutDecision);
        CHECK(t.shots() == 0);
        CHECK(t.pots() == 0);
        CHECK(t.fouls() == 0);
    }
    CHECK(tried);
}

TEST_CASE("Career: a whole match is followed shot by shot", "[career][progress]") {
    // A top player in the player's seat against the ladder's second rival
    MatchController mc;
    mc.startMatch(matchFor(1, 11));
    AIPlayer me;
    me.configure(1.0, AIStyle::Balanced, 3);
    MatchTracker t;
    int shots = 0, fouls = 0, decided = 0;
    TurnPhase before = mc.phase();
    bool mine = false;
    for (int i = 0; i < 400000 && mc.phase() != TurnPhase::MatchOver; ++i) {
        if (mc.activePlayer() == 0) {
            const auto& r = mc.rulesState();
            if (mc.phase() == TurnPhase::BallInHandAnywhere || mc.phase() == TurnPhase::BallInHandBehindHeadString) {
                REQUIRE(mc.placeCueBall(me.planCuePlacement(mc.ruleset(), r, mc.table())));
            } else if (mc.phase() == TurnPhase::Aiming) {
                const bool isBreak = r.isBreakShot;
                int pocket = -1;
                const ShotInput shot = me.planShot(mc.ruleset(), mc.physics(), r, mc.table(), &pocket);
                if (mc.needsCalledPocket()) mc.setCalledPocket(pocket);
                REQUIRE(mc.executeShot(shot));
                if (!isBreak) ++shots;
            }
        }
        if (mc.phase() == TurnPhase::Simulating) mine = mc.activePlayer() == 0;
        before = mc.phase();
        mc.update(1.0 / 60.0);
        if (t.observe(mc)) ++decided; // As the game does: once a frame, after the update
        if (before == TurnPhase::Simulating && mc.phase() != before && mine && playerSpoiled(mc.config().ruleset, mc.rulesState())) ++fouls;
    }
    REQUIRE(mc.phase() == TurnPhase::MatchOver);
    CHECK_FALSE(t.observe(mc)); // Reported once
    CHECK(decided == 1);
    CHECK(shots > 0);
    CHECK(t.shots() == shots);
    CHECK(t.fouls() == fouls);
    CHECK(t.pots() <= shots);
    CHECK(t.bestRun() <= 15);
}

TEST_CASE("Career: conceding ends the match without a shot", "[career][progress]") {
    MatchController mc;
    mc.startMatch(matchFor(0, 1));
    MatchTracker t;
    CHECK_FALSE(t.observe(mc));
    mc.concedeFrame();
    CHECK(t.observe(mc));
    CHECK(t.shots() == 0);
    CHECK(t.fouls() == 0);
}

TEST_CASE("Conceding against the AI always costs the player, even in the AI's turn", "[career][match]") {
    MatchController mc;
    MatchConfig cfg = matchFor(4, 1); // Best of 3
    mc.startMatch(cfg);
    mc.concedeFrame();
    CHECK(mc.framesWon() == std::array<int, 2>{0, 1});
    mc.startNextFrame();
    REQUIRE(mc.isAITurn()); // The rival breaks
    mc.concedeFrame();
    CHECK(mc.framesWon() == std::array<int, 2>{0, 2});
    CHECK(mc.matchWinner() == 1);
    // Two people at one PC: whoever is at the table gives up
    cfg.playMode = PlayMode::Local2Player;
    cfg.aiPersona.reset();
    mc.startMatch(cfg);
    mc.concedeFrame();
    mc.startNextFrame();
    REQUIRE(mc.activePlayer() == 1);
    mc.concedeFrame();
    CHECK(mc.framesWon() == std::array<int, 2>{1, 1});
}

TEST_CASE("Career looks: each boss opens one cloth and one cue", "[career][looks]") {
    Progress p;
    for (int stage = 0; stage <= kStages; ++stage) {
        for (int look = 0; look < kLooks; ++look) { // The last four are the store's
            CAPTURE(stage, look);
            CHECK(lookUnlocked({p}, look) == (look <= stage));
            CHECK(usableLook({p}, look) == (look <= stage ? look : 0));
        }
        if (stage == kStages) break;
        CHECK(cloths()[static_cast<std::size_t>(stage + 1)].need.value == (stage + 1) * kRivalsPerStage - 1);
        for (int k = 0; k < kRivalsPerStage; ++k) recordMatch(p, stage * kRivalsPerStage + k, true, played(0, 1));
    }
    CHECK_FALSE(lookUnlocked({p}, -1));
    CHECK_FALSE(lookUnlocked({p}, kLooks));
    app::AppSettings s;
    s.cloth = 3;
    CHECK(app::parseSettings(app::serializeSettings(s)).cloth == 3);
    s.cloth = 99;
    CHECK(app::sanitized(s).cloth == kLooks - 1);
}

TEST_CASE("Career screen: everything fits at every window size", "[career][ui]") {
    for (const auto& [w, h] : {std::pair{1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}, {2560.0f, 1080.0f}, {1024.0f, 768.0f}}) {
        const float s = ui::uiScale(w, h);
        for (std::size_t open = 0; open < kStages; ++open) {
            CAPTURE(w, h, open);
            std::array<float, kStages> grow{1.0f, 1.0f, 1.0f, 1.0f};
            grow[open] = ui::kStageWide;
            const ui::CareerLayout l = ui::careerLayout(w, h, s, grow);
            CHECK(l.columns.back().right() == Catch::Approx(w).margin(0.1));
            CHECK(l.bar.bottom() == Catch::Approx(h));
            for (std::size_t i = 0; i < kStages; ++i) {
                CHECK(l.columns[i].w >= 150.0f * s);
                for (std::size_t k = 0; k < kRivalsPerStage; ++k) {
                    const ui::UiRect& r = l.rows[i][k];
                    CHECK(r.h >= 44.0f * s);
                    CHECK(r.x > l.columns[i].x);
                    CHECK(r.right() < l.columns[i].right());
                    CHECK(r.bottom() < (k + 1 < kRivalsPerStage ? l.rows[i][k + 1].y : l.bar.y));
                }
            }
            CHECK(l.about.w >= 300.0f * s);
            CHECK(l.about.right() < l.facts[0].x);
            CHECK(l.facts[0].right() < l.facts[1].x);
            CHECK(l.facts[1].right() < l.facts[2].x);
            CHECK(l.facts[2].right() < l.play.x);
            CHECK(l.play.right() < w);
        }
    }
}

TEST_CASE("Career screen: moving around the ladder and the result's words", "[career][ui]") {
    Progress p;
    CHECK(ui::careerStart(p) == 0);
    for (int i = 0; i < 4; ++i) recordMatch(p, i, true, played(1, 1));
    CHECK(ui::careerStart(p) == 4);
    CHECK(ui::stepRival(4, 1) == 5); // On into the next stage
    CHECK(ui::stepRival(0, -1) == 0);
    CHECK(ui::stepRival(kRivals - 1, 1) == kRivals - 1);
    CHECK(ui::stepStage(2, 1) == 7);
    CHECK(ui::stepStage(2, -1) == 2);
    CHECK(ui::stepStage(1, 3) == 16);
    CHECK(ui::careerFigures(p).stars == "4 of 60");
    CHECK(ui::careerFigures(p).pots == "33%"); // 4 of 12 shots
    CHECK(ui::careerFigures(Progress{}).pots == "0%");

    const auto play = [&](int rival, bool won) {
        const auto o = recordMatch(p, rival, won, played(1, 1));
        return ui::CareerResult{o, p.rivals[static_cast<std::size_t>(rival)], rival};
    };
    auto r = play(4, false);
    CHECK(ui::resultHeadline(r) == "Not this time");
    r = play(4, true);
    CHECK(ui::resultHeadline(r) == "Stage cleared");
    CHECK(ui::resultNews(r) == "City League is open.");
    r = play(5, true);
    CHECK(ui::resultHeadline(r) == "You win");
    CHECK(ui::resultNews(r) == std::string("Next: ") + text::tr(rivals()[6].name) + ".");
    CHECK(ui::resultNews(play(5, true)) == "Beaten again.");
    for (int i = 6; i < kRivals; ++i) r = play(i, true);
    CHECK(ui::resultNews(r) == "You are the champion.");
    CHECK(ui::careerStart(p) == kRivals - 1);
}

TEST_CASE("The tournament cloth is green, and blue on the American table", "[career][looks]") {
    using career::clothFor;
    // On television: a pure green for snooker, a brighter and yellower one for Chinese pool; neither leans to blue
    const auto &snooker = clothFor(0, TableKind::Snooker).linear, &chinese = clothFor(0, TableKind::Chinese).linear;
    for (const auto& green : {snooker, chinese}) {
        CHECK(green[1] > 7.0f * green[0]);
        CHECK(green[1] > 7.0f * green[2]);
    }
    CHECK(chinese[0] > 2.0f * snooker[0]);
    CHECK(clothFor(0, TableKind::Chinese).id == career::cloths()[0].id);
    const auto& blue = clothFor(0, TableKind::American).linear;
    CHECK(blue[2] > 2.0f * blue[1]);
    CHECK(clothFor(0, TableKind::American).id == career::cloths()[0].id); // Still the one they own from the start
    for (int i = 1; i < career::kLooks; ++i) // A cloth they picked is theirs on every table
        for (const TableKind k : {TableKind::American, TableKind::Chinese, TableKind::Snooker})
            CHECK(clothFor(i, k).linear == career::cloths()[static_cast<std::size_t>(i)].linear);
}
