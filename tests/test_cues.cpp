#include "app/app_settings.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/cues/cue_styles.hpp"
#include "app/settings_io.hpp"
#include "app/text/language.hpp"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::cues;

namespace {

int at(std::string_view id) {
    const int i = styleIndex(id);
    REQUIRE(styles()[static_cast<std::size_t>(i)].id == id);
    return i;
}

// Every rival up to and with `rival` beaten once.
career::Progress beatenUpTo(int rival) {
    career::Progress p;
    for (int i = 0; i <= rival; ++i) p.rivals[static_cast<std::size_t>(i)] = {1, 1, false, false};
    return p;
}

career::Progress withStars(int stars) {
    career::Progress p;
    for (auto& r : p.rivals) {
        r.played = r.won = stars > 0 ? 1 : 0;
        r.clean = stars > 1;
        r.run = stars > 2;
        stars -= r.stars();
    }
    return p;
}

struct InEnglish {
    text::Language was = text::language();
    InEnglish() { text::setLanguage(text::Language::English); }
    ~InEnglish() { text::setLanguage(was); }
};

} // namespace

TEST_CASE("Cues: fifteen styles, each complete", "[cues]") {
    std::set<std::string> ids, english, chinese;
    std::map<How, int> had;
    for (int i = 0; i < kStyles; ++i) {
        const Style& s = styles()[static_cast<std::size_t>(i)];
        CAPTURE(s.id);
        CHECK(styleIndex(s.id) == i);
        ids.emplace(s.id);
        english.insert(text::textOf(s.name.index(), text::Language::English));
        chinese.insert(text::textOf(s.name.index(), text::Language::Chinese));
        ++had[s.how];
        CHECK((s.how == How::Free) == (i == 0));
        CHECK((s.how == How::Boss) == (s.boss >= 0));
        if (s.boss >= 0) CHECK(career::isBoss(s.boss));
        CHECK((s.family == Family::None) == (i == 0));
        CHECK((std::string(familyName(s.family)).empty()) == (i == 0));
    }
    CHECK(ids.size() == kStyles);
    CHECK(english.size() == kStyles);
    CHECK(chinese.size() == kStyles);
    CHECK(styleIndex("nope") == 0);
    CHECK(styleIndex("") == 0);
    CHECK(had[How::Gold] == 5); // The rest, two thirds, need no money
    CHECK(had[How::Boss] == career::kStages);
    CHECK(had[How::AllStars] == 1);
    CHECK(had[How::Coins] == 4);
}

TEST_CASE("Cues: what is owned", "[cues]") {
    const InEnglish english;
    const auto ownedSet = [](const career::Progress& p) {
        std::set<std::string> out;
        for (int i = 0; i < kStyles; ++i) {
            const bool first = owned(p, i, Type::Play);
            for (int t = 1; t < kTypes; ++t) CHECK(owned(p, i, static_cast<Type>(t)) == first); // A prize is all four
            if (first) out.emplace(styles()[static_cast<std::size_t>(i)].id);
        }
        return out;
    };
    std::set<std::string> want{"house"};
    CHECK(ownedSet({}) == want);
    const std::array<const char*, career::kStages> prizes{"harbour", "rosewood", "carbon", "crown"};
    for (int stage = 0; stage < career::kStages; ++stage) {
        const int boss = (stage + 1) * career::kRivalsPerStage - 1;
        CAPTURE(stage);
        CHECK(bossPrize(stage) == at(prizes[static_cast<std::size_t>(stage)]));
        CHECK(ownedSet(beatenUpTo(boss - 1)) == want);
        want.insert(prizes[static_cast<std::size_t>(stage)]);
        CHECK(ownedSet(beatenUpTo(boss)) == want);
    }
    CHECK(withStars(59).stars() == 59);
    CHECK_FALSE(owned(withStars(59), at("orchid"), Type::Play));
    CHECK(owned(withStars(60), at("orchid"), Type::Play));
    CHECK_FALSE(owned({}, -1, Type::Play));
    CHECK_FALSE(owned({}, kStyles, Type::Play));

    CHECK(howToGet({}, at("house")).empty());
    CHECK(howToGet({}, at("harbour")) == "Beat The Landlord");
    CHECK(howToGet({}, at("crown")) == "Beat Grandmaster Yun");
    CHECK(howToGet({}, at("orchid")) == "Win every star");
    CHECK(howToGet({}, at("jade")) == "In the store soon");
    CHECK(howToGet({}, at("porcelain")) == "In the store soon");
    CHECK(howToGet(beatenUpTo(4), at("harbour")).empty());
}

TEST_CASE("Cues: the player's four", "[cues]") {
    const int crown = at("crown"), harbour = at("harbour");
    const CueSet wish{crown, harbour, 0, crown};
    CHECK(usable({}, wish) == CueSet{});
    CHECK(usable(beatenUpTo(4), wish) == CueSet{0, harbour, 0, 0});
    CHECK(usable(beatenUpTo(career::kRivals - 1), wish) == wish);
    CHECK(usable({}, CueSet{-3, 99, 0, 0}) == CueSet{});
    // The choice itself is kept, for when the career is back
    app::AppSettings s;
    s.cues = wish;
    CHECK(app::parseSettings(app::serializeSettings(s)).cues == wish);
}

TEST_CASE("Cues: settings", "[cues][settings]") {
    app::AppSettings s;
    CHECK(s.cues == CueSet{});
    s.cues = {at("porcelain"), at("jade"), 0, at("orchid")};
    const std::string file = app::serializeSettings(s);
    CHECK(file.find("cue_play=porcelain\ncue_break=jade\ncue_jump=house\ncue_snooker=orchid\n") != std::string::npos);
    CHECK(app::parseSettings(file).cues == s.cues);

    const std::array<const char*, 5> old{"house", "harbour", "rosewood", "carbon", "crown"};
    for (int i = 0; i < 5; ++i) { // One number for one cue, until 2026-12
        const int now = at(old[static_cast<std::size_t>(i)]);
        CHECK(app::parseSettings("[looks]\ncue=" + std::to_string(i) + "\n").cues == CueSet{now, now, now, now});
    }
    for (const char* bad : {"cue=9", "cue=-1", "cue=x", "cue_play=zzz", "cue_jump=", "cue_jump=3"}) {
        CAPTURE(bad);
        std::vector<std::string> warnings;
        CHECK(app::parseSettings(std::string("[looks]\n") + bad + "\n", &warnings).cues == CueSet{});
        CHECK(warnings.size() == 1);
    }
    s.cues = {99, -1, 2, 0};
    CHECK(app::sanitized(s).cues == CueSet{0, 0, 2, 0});
}
