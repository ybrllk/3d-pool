#include "app/rank/rank.hpp"
#include "app/text/language.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <set>

using namespace snooker;
using namespace snooker::rank;

TEST_CASE("Rank: the points say the tier and the division", "[rank]") {
    CHECK(placeOf(0) == Place{Tier::Chalk, 3, 0});
    CHECK(placeOf(99) == Place{Tier::Chalk, 3, 99});
    CHECK(placeOf(100) == Place{Tier::Chalk, 2, 0});
    CHECK(placeOf(299) == Place{Tier::Chalk, 1, 99});
    CHECK(placeOf(300) == Place{Tier::Bronze, 3, 0});
    CHECK(placeOf(1050) == Place{Tier::Gold, 2, 50});
    CHECK(placeOf(kTop - 1) == Place{Tier::Master, 1, 99});
    CHECK(placeOf(kTop) == Place{Tier::BlackEight, 0, 0});
    CHECK(placeOf(kTop + 345) == Place{Tier::BlackEight, 0, 345});
    CHECK(placeOf(-5) == Place{});
}

TEST_CASE("Rank: names, and the words for a friend's game", "[rank]") {
    CHECK(placeName(placeOf(1050)) == "Gold II");
    CHECK(placeName(placeOf(kTop)) == "Black Eight");
    text::setLanguage(text::Language::Chinese);
    CHECK(placeName(placeOf(1050)) == "黄金 II");
    text::setLanguage(text::Language::English);
    std::set<std::string> words;
    for (int p = 0; p <= kTop; p += kDivision) {
        const Place place = placeOf(p);
        words.insert(word(place));
        CHECK(placeNamed(word(place)) == place);
    }
    CHECK(words.size() == 22);
    CHECK_FALSE(placeNamed(""));
    CHECK_FALSE(placeNamed("gold4"));
    CHECK_FALSE(placeNamed("blackeight1"));
}

TEST_CASE("Rank: wins in a row are worth more, up to four", "[rank]") {
    Standing s{};
    uint64_t match = 1;
    for (const int gained : {30, 35, 40, 45, 45}) {
        const auto c = book(s, match++, true);
        REQUIRE(c);
        CHECK(c->after - c->before == gained);
    }
    CHECK(s.points == 195);
    CHECK(s.inARow == 5);
    book(s, match++, false);
    CHECK(s.inARow == 0);
    CHECK(s.points == 195); // Chalk takes nothing
    CHECK(book(s, match, true)->after == 225);
    CHECK(s.played == 7);
    CHECK(s.won == 6);
}

TEST_CASE("Rank: a loss costs more higher up, and never the tier", "[rank]") {
    const auto lose = [](int points) {
        Standing s{};
        s.points = points;
        return book(s, 1, false)->after;
    };
    CHECK(lose(350) == 340);
    CHECK(lose(305) == 300);
    CHECK(lose(300) == 300);
    CHECK(lose(400) == 390); // A division can go
    CHECK(lose(1000) == 985);
    CHECK(lose(1700) == 1680);
    CHECK(lose(kTop + 50) == kTop + 30);
    CHECK(lose(kTop + 5) == kTop);
}

TEST_CASE("Rank: a match counts once", "[rank]") {
    Standing s{};
    REQUIRE(book(s, 77, true));
    const Standing was = s;
    CHECK_FALSE(book(s, 77, true));
    CHECK_FALSE(book(s, 77, false));
    CHECK(s == was);
    CHECK(book(s, 78, true));
}

TEST_CASE("Rank: what a match changed", "[rank]") {
    CHECK(Change{true, 290, 325, 1}.newTier());
    CHECK(Change{true, 290, 325, 1}.newDivision());
    CHECK_FALSE(Change{true, 390, 425, 1}.newTier());
    CHECK(Change{true, 390, 425, 1}.newDivision());
    CHECK_FALSE(Change{true, 310, 340, 1}.newDivision());
}

TEST_CASE("Rank: the rival grows with the rank and plays each match its own way", "[rank]") {
    CHECK(skillAt(0) == 0.0);
    CHECK(skillAt(kTop) == Catch::Approx(1.18));
    CHECK(skillAt(kTop + 9000) == Catch::Approx(1.18));
    for (int p = 0; p < kTop; p += kDivision) CHECK(skillAt(p) < skillAt(p + kDivision));
    std::set<AIStyle> styles;
    for (uint64_t m = 1; m < 200; ++m) styles.insert(rivalAt(1000, m).style);
    CHECK(styles.size() == 6);
    CHECK(rivalAt(1000, 5).style == rivalAt(1000, 5).style);
    CHECK(rivalAt(100, 5).style == AIStyle::Balanced);
}

TEST_CASE("Rank: the same terms for everyone", "[rank]") {
    for (const GameRulesetType g : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker, GameRulesetType::ChineseNineBall, GameRulesetType::AmericanEightBall}) {
        MatchConfig m = matchFor(g, 1000, 9);
        CHECK(m.ruleset == g);
        CHECK(m.playMode == PlayMode::VsAI);
        CHECK(m.pockets == PocketSize::Club);
        CHECK(m.bestOfFrames == (g == GameRulesetType::Snooker ? 1 : 3));
        CHECK((m.tableSize == TableSizeOption::WPBSA_12ft) == (g == GameRulesetType::Snooker));
        CHECK(fits(m));
        MatchConfig small = m; // One begun when snooker was also played on the 9-ft table can still be finished
        small.tableSize = TableSizeOption::JoyQ8_9ft;
        CHECK(fits(small));
        MatchConfig easy = m;
        easy.pockets = PocketSize::Standard;
        CHECK_FALSE(fits(easy));
        easy = m;
        easy.playMode = PlayMode::Local2Player;
        CHECK_FALSE(fits(easy));
        easy = m;
        (g == GameRulesetType::ChineseNineBall ? easy.targetPoints : easy.bestOfFrames) = 5;
        CHECK_FALSE(fits(easy));
    }
}

TEST_CASE("Rank: a match left before it is booked is dealt the same again", "[rank]") {
    Standing s{.points = 900, .inARow = 1, .played = 20, .won = 11, .last = 77};
    const uint64_t next = nextSeed(s);
    CHECK(next == nextSeed(s));
    std::set<uint64_t> dealt{s.last, next};
    for (int i = 0; i < 200; ++i) {
        REQUIRE(book(s, nextSeed(s), i % 2 == 0)); // Every one counts
        CHECK(dealt.insert(nextSeed(s)).second);
    }
    CHECK(nextSeed(Standing{}) != 0);
}

TEST_CASE("Rank: the file", "[rank]") {
    Standing s{1234, 2, 60, 40, 18446744073709551615ULL};
    CHECK(parse(serialize(s)) == s);
    CHECK(parse(serialize({})) == Standing{});
    const std::string good = serialize(s);
    for (std::size_t n = 0; n + 2 < good.size(); ++n) CHECK_FALSE(parse(good.substr(0, n)));
    CHECK_FALSE(parse(good + "points=3\n"));
    CHECK_FALSE(parse(good + "wings=3\n"));
    CHECK_FALSE(parse(serialize({1234, 2, 3, 40, 1})));  // More won than played
    CHECK_FALSE(parse(serialize({1234, 41, 60, 40, 1})));
    CHECK_FALSE(parse(serialize({2100, 0, 1, 1, 1})));    // Not from one win

    const auto dir = std::filesystem::temp_directory_path() / "pool_rank_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    CHECK(load(file(dir)) == Standing{});
    REQUIRE(save(s, file(dir)));
    CHECK(load(file(dir)) == s);
    { std::ofstream(file(dir)) << "[rank]\npoi"; }
    bool unreadable = false, fromBackup = false;
    Standing next = s;
    book(next, 5, true);
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    REQUIRE(save(s, file(dir)));
    REQUIRE(save(next, file(dir)));
    { std::ofstream(file(dir)) << "[rank]\npoi"; }
    CHECK(load(file(dir), &unreadable, &fromBackup) == s); // The backup: one match back
    CHECK(fromBackup);
    std::filesystem::remove_all(dir);
}
