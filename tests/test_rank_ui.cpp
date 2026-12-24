#include "app/card/rank_art.hpp"
#include "app/launch_options.hpp"
#include "app/ui/rank_model.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <set>

using namespace snooker;
using namespace snooker::ui;
using rank::Tier;

TEST_CASE("Rank UI: Ranked is an opponent, and fixes the terms", "[rank][ui]") {
    StartChoice c{};
    c.pockets = PocketSize::Standard;
    c.bestOf = 9;
    c.shotClock = true;
    std::vector<std::string> all;
    for (int i = 0; i < homeOption(c, 0).count; ++i, stepHomeOption(c, 0, 1)) all.push_back(homeOption(c, 0).value);
    CHECK(all == std::vector<std::string>{"2 players", "Easy AI", "Medium AI", "Pro AI", "Ranked", "Practice"});
    stepHomeOption(c, 0, -2);
    REQUIRE(homeOption(c, 0).value == "Ranked");
    CHECK(c.play == PlayMode::VsAI);
    CHECK(homeOption(c, 1).value == "Best of 3");
    CHECK(homeOption(c, 2).value == "Club");
    CHECK(homeOption(c, 3).value == "Off");
    for (const int tile : {1, 2, 3}) CHECK_FALSE(homeOption(c, tile).enabled);
    CHECK(rank::fits(matchConfig(c, 5)));
    c.mode = GameRulesetType::Snooker;
    CHECK(homeOption(c, 1).value == "1 frame");
    CHECK(homeOption(c, 3).enabled); // The table is still the player's
    CHECK(rank::fits(matchConfig(c, 5)));
    c.mode = GameRulesetType::NineBall, c.chineseNine = true;
    CHECK(homeOption(c, 1).value == "First to 20");
    stepHomeOption(c, 0, -1); // And back, with everything as it was
    CHECK(homeOption(c, 0).value == "Pro AI");
    CHECK_FALSE(c.ranked);
    CHECK(c.bestOf == 9);
    CHECK(c.pockets == PocketSize::Standard);
    c.mode = GameRulesetType::Heyball;
    CHECK(homeOption(c, 1).value == "Best of 9");
}

TEST_CASE("Rank UI: the card on the home screen", "[rank][ui]") {
    rank::Standing s{};
    s.points = 1045, s.inARow = 1;
    RankCard c = rankCard(s, nullptr);
    CHECK(c.name == "Gold II");
    CHECK(c.fill == Catch::Approx(0.45f));
    CHECK(c.points == "45 / 100");
    CHECK(c.stakes == "Win +35  \u00b7  Loss -15");
    CHECK_FALSE(c.unfinished());
    s.points = rank::kTop + 60;
    c = rankCard(s, nullptr);
    CHECK(c.fill == 1.0f);
    CHECK(c.points == "60 points");

    MatchController mc;
    mc.startMatch(rank::matchFor(GameRulesetType::Snooker, TableSizeOption::WPBSA_12ft, 1045, 8));
    moments::SavedMatch m{};
    m.config = mc.config();
    m.at = mc.standing();
    c = rankCard(s, &m);
    CHECK(c.unfinished());
    CHECK(c.game == "Snooker");
    StartChoice was{};
    was.bestOf = 5;
    const StartChoice now = rankedChoiceOf(m, was);
    CHECK(now.ranked);
    CHECK(now.play == PlayMode::VsAI);
    CHECK(now.mode == GameRulesetType::Snooker);
    CHECK(now.table == TableSizeOption::WPBSA_12ft);
    CHECK(now.bestOf == 5);                 // The player's own options stay
    CHECK(now.pockets == was.pockets);
    CHECK_FALSE(choiceOf(m, now).ranked);
}

TEST_CASE("Rank UI: the points count from before to after", "[rank][ui]") {
    const rank::Change up{true, 880, 925, 4}; // Silver I to Gold III
    CHECK(rankShow(up, 0.0).points == 880);
    CHECK(rankShow(up, 0.0).sinceNew < 0.0);
    CHECK(rankShow(up, 20.0).points == 925);
    int last = 880;
    double flashed = -1.0;
    for (double t = 0.0; t < 4.0; t += 1.0 / 60.0) {
        const RankShow r = rankShow(up, t);
        CHECK(r.points >= last);
        CHECK((r.sinceNew >= 0.0) == (r.place.tier == Tier::Gold));
        if (r.flash > 0.9f && flashed < 0.0) flashed = t;
        last = r.points;
    }
    CHECK(flashed > 0.5);
    CHECK(rankShow(up, 4.0).flash == 0.0f);
    CHECK(rankShow(up, 4.0).counted);
    const rank::Change down{false, 400, 390, 0}; // A division lost is not news to celebrate
    for (double t = 0.0; t < 4.0; t += 0.1) CHECK(rankShow(down, t).sinceNew < 0.0);
    CHECK(rankShow(down, 4.0).points == 390);
    CHECK(rankLine(up) == "+45  \u00b7  Gold III  25 / 100");
    CHECK(rankLine(down) == "-10  \u00b7  Bronze III  90 / 100");
    CHECK(rankLine({false, 0, 0, 0}) == "+0  \u00b7  Chalk III  0 / 100");
}

TEST_CASE("Rank UI: the aura grows from tier to tier and stays by its emblem", "[rank][ui]") {
    float light = -1.0f;
    for (int t = 0; t < rank::kTiers; ++t) {
        const auto tier = static_cast<Tier>(t);
        CHECK(auraOf(tier, 0.0).light > light);
        light = auraOf(tier, 0.0).light;
        for (double at = 0.0; at < 12.0; at += 0.37) {
            const Aura now = auraOf(tier, at);
            for (const Mote& m : now.list()) {
                CHECK(std::hypot(m.x, m.y) < 0.75f);
                CHECK((m.alpha > 0.0f && m.alpha <= 1.0f));
            }
        }
        const Aura a = auraOf(tier, 3.0), b = auraOf(tier, 3.0);
        CHECK(a.count == b.count);
        CHECK(a.turn == b.turn);
    }
    CHECK(auraOf(Tier::BlackEight, 2.0).count > auraOf(Tier::Bronze, 2.0).count);
}

TEST_CASE("Rank UI: eight emblems, each its own", "[rank][ui]") {
    std::set<std::string> all;
    for (int t = 0; t < rank::kTiers; ++t) {
        const cues::Picture p = card::paintEmblem(static_cast<Tier>(t), 96);
        REQUIRE(p.rgba.size() == 96u * 96u * 4u);
        for (const auto& [x, y] : {std::pair{0, 0}, std::pair{95, 0}, std::pair{0, 95}, std::pair{95, 95}}) CHECK(p.rgba[static_cast<std::size_t>(y * 96 + x) * 4 + 3] == 0); // Nothing is cut off
        CHECK(p.rgba[(48u * 96u + 48u) * 4 + 3] == 255);
        all.emplace(p.rgba.begin(), p.rgba.end());
        CHECK(card::ballOf(static_cast<Tier>(t)) == t + 1);
    }
    CHECK(all.size() == 8);
}

TEST_CASE("Rank: a file by name for checks", "[rank]") {
    const char* args[] = {"3d-pool", "--rank-file", "x.ini"};
    app::LaunchOptions o{};
    CHECK(app::parseLaunchOptions(3, const_cast<char**>(args), o).empty());
    CHECK(o.rankPath == "x.ini");
    CHECK_FALSE(app::parseLaunchOptions(2, const_cast<char**>(args), o).empty());
}
