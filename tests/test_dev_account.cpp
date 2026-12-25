// The test account: everything unlocked, with files of its own, and only in builds made for testing.
#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/career/progress.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/dev_account.hpp"
#include "app/items/ownership.hpp"
#include "app/launch_options.hpp"
#include "app/store/purse.hpp"
#include "app/story/progress.hpp"
#include "app/user_files.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace snooker;
using namespace snooker::app;
namespace fs = std::filesystem;

namespace {
std::string parse(const char* word, LaunchOptions& o) {
    std::string program = "3d-pool", option = word;
    char* argv[] = {program.data(), option.data()};
    return parseLaunchOptions(2, argv, o);
}
} // namespace

TEST_CASE("Test account: asked for by an option that the game for sale does not know", "[dev]") {
    LaunchOptions o;
    CHECK_FALSE(o.dev);
    const std::string said = parse("--dev", o);
    CHECK(o.dev == kDevAccount);
    CHECK(said.empty() == kDevAccount);
}

TEST_CASE("Test account: its files lie apart from the player's", "[dev]") {
    CHECK(accountDir("home", false) == fs::path("home"));
    CHECK(accountDir("home", true) == fs::path("home") / "test-account");
    CHECK(accountDir({}, false).empty());
}

TEST_CASE("Test account: everything is owned", "[dev]") {
    const career::Progress none{};
    items::Holdings mine{none};
    const auto owned = [&] {
        int n = 0;
        for (int i = 0; i < cues::kStyles; ++i)
            for (int t = 0; t < cues::kTypes; ++t) n += cues::owned(mine, i, static_cast<cues::Type>(t));
        for (int i = 0; i < career::kLooks; ++i) n += career::lookUnlocked(mine, i);
        for (int p = 0; p < card::kParts; ++p)
            for (int i = 0; i < static_cast<int>(card::itemsOf(static_cast<card::Part>(p)).size()); ++i) n += card::owned(mine, static_cast<card::Part>(p), i);
        return n;
    };
    int all = cues::kStyles * cues::kTypes + career::kLooks;
    for (int p = 0; p < card::kParts; ++p) all += static_cast<int>(card::itemsOf(static_cast<card::Part>(p)).size());
    CHECK(owned() < all);
    mine.everything = true;
    CHECK(owned() == all);
    CHECK(items::howToGet(mine, {items::How::Gold, 300}, {"cue", "dragon", "play"}).empty());
}

TEST_CASE("Test account: every rival and every chapter can be played", "[dev]") {
    const career::Progress c = devCareer();
    for (int i = 0; i < career::kRivals; ++i) CHECK(c.unlocked(i));
    CHECK(c.stars() == career::kRivals); // The harder stars are still to be won
    const story::Progress s = devStories();
    for (int i = 0; i < story::kStories; ++i)
        for (int ch = 0; ch < story::kChapters; ++ch) CHECK((s.open(i, ch) && !s.at(i, ch).won));
    // They are saved and read like any other
    const fs::path dir = fs::temp_directory_path() / "3d-pool-test-account";
    fs::remove_all(dir);
    REQUIRE(career::saveProgress(c, career::progressFile(dir)));
    REQUIRE(story::saveProgress(s, story::progressFile(dir)));
    CHECK((career::loadProgress(career::progressFile(dir)) == c));
    CHECK((story::loadProgress(story::progressFile(dir)) == s));
    store::Purse purse;
    purse.chalk = kDevChalk;
    REQUIRE(store::parsePurse(store::serializePurse(purse)));
    CHECK(store::parsePurse(store::serializePurse(purse))->chalk == kDevChalk);
    fs::remove_all(dir);
}
