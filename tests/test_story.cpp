// The stories of the career: what every one of them must be, and what the design promises of each.
#include "app/story/progress.hpp"

#include "app/card/card_items.hpp"
#include "app/career/progress.hpp"
#include "app/career/rivals.hpp"
#include "app/text/strings.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

using namespace snooker;
using namespace snooker::story;

namespace {

std::size_t letters(const char* utf8) { // Characters, not bytes
    std::size_t n = 0;
    for (; *utf8; ++utf8) n += (static_cast<unsigned char>(*utf8) & 0xC0) != 0x80;
    return n;
}

void readable(const std::vector<Line>& lines, std::size_t least, std::size_t most) {
    CHECK(lines.size() >= least);
    CHECK(lines.size() <= most);
    for (const Line& l : lines) {
        const char* en = text::textOf(l.says.index(), text::Language::English);
        const char* zh = text::textOf(l.says.index(), text::Language::Chinese);
        CAPTURE(en);
        CHECK(letters(en) <= 150);
        CHECK(letters(zh) <= 60);
    }
}

double hardest(const Option& o) {
    double skill = 0.0;
    for (const Bout& b : o.bouts) skill = std::max(skill, b.skill);
    return skill;
}

const Story& byId(std::string_view id) {
    for (const Story& s : stories())
        if (s.id == id) return s;
    FAIL("no such story");
    return stories().front();
}

} // namespace

TEST_CASE("Stories: the people", "[story]") {
    std::set<std::string> names;
    for (int i = 1; i < kCast; ++i) {
        const Someone& p = someone(static_cast<Who>(i));
        CAPTURE(i);
        CHECK(names.insert(text::tr(p.name)).second);
        CHECK((p.ladder < 0 || p.plays));
        if (p.ladder < 0) continue;
        const career::Rival& r = career::rivals()[static_cast<std::size_t>(p.ladder)];
        CHECK(r.name.index() == p.name.index());
        CHECK(r.style == p.style);
    }
}

TEST_CASE("Stories: every one is whole", "[story]") {
    std::set<std::string_view> ids;
    std::set<Who> heroes;
    for (const Story& s : stories()) {
        CAPTURE(s.id);
        CHECK(ids.insert(s.id).second);
        CHECK(heroes.insert(s.hero).second);
        CHECK((s.hero >= Who::Wen && s.hero <= Who::Juno));
        REQUIRE(s.chapters.size() == kChapters);
        int choices = 0;
        double before = 0.0;
        for (std::size_t c = 0; c < s.chapters.size(); ++c) {
            const Chapter& ch = s.chapters[c];
            CAPTURE(c + 1);
            readable(ch.scene, 5, 6);
            REQUIRE((ch.options.size() == 1 || ch.options.size() == 2));
            choices += ch.options.size() == 2 && c + 1 < s.chapters.size();
            double least = 9.0;
            for (const Option& o : ch.options) {
                CHECK(o.label.has_value() == (ch.options.size() == 2));
                readable(o.before, 0, 2);
                readable(o.after, 1, 3);
                CHECK(o.bouts.empty() == (ch.alone > 0));
                CHECK(hardest(o) >= before - 0.03); // It does not get easier; two ways may differ a little
                least = std::min(least, hardest(o));
                for (const Bout& b : o.bouts) {
                    CHECK(someone(b.rival).plays);
                    const bool points = b.game == GameRulesetType::ChineseNineBall;
                    CHECK((points ? b.length >= 10 && b.length <= 30 : b.length % 2 == 1 && b.length <= 7));
                    if (!points) CHECK((b.racks[0] <= b.length / 2 && b.racks[1] <= b.length / 2)); // Not over yet
                    CHECK((b.clock == 0 || (b.clock >= 15 && b.clock <= 60)));
                    CHECK((b.power >= 0.3 && b.power <= 1.0 && b.breakPower >= 0.3 && b.breakPower <= 1.0));
                    CHECK((b.start != Start::FourEach || b.game == GameRulesetType::Heyball));
                    CHECK((b.start != Start::FiveReds || b.game == GameRulesetType::Snooker));
                    CHECK((b.points == std::array<int, 2>{} || b.game == GameRulesetType::Snooker));
                }
            }
            before = ch.alone > 0 ? before : least;
        }
        CHECK(choices >= 1);
        CHECK((before >= 0.6 && before <= 0.9)); // About the National Tour
        for (const Ending& e : s.endings) readable(e.scene, 3, 6);
        CHECK(s.endings[0].title.index() != s.endings[1].title.index());
    }
}

TEST_CASE("Stories: Four Tables as designed", "[story]") {
    const Story& s = byId("four");
    CHECK(s.hero == Who::Wen);
    const auto bout = [&](int chapter, std::size_t option = 0) -> const Bout& { return s.chapters[static_cast<std::size_t>(chapter - 1)].options[option].bouts.at(0); };
    CHECK((bout(1).rival == Who::Benny && bout(1).length == 1 && bout(1).start == Start::FourEach));
    CHECK((bout(2).rival == Who::Marlow && bout(2).length == 3 && s.chapters[1].third.value == 5));
    CHECK((bout(3).rival == Who::Landlord && bout(3).length == 3));
    CHECK((bout(4, 0).rival == Who::Fen && bout(4, 0).length == 3 && bout(4, 0).pockets == PocketSize::Club));
    CHECK((bout(4, 1).rival == Who::Dominic && bout(4, 1).length == 5 && bout(4, 1).racks == std::array<int, 2>{0, 1}));
    CHECK((bout(5).rival == Who::Ruby && bout(5).length == 7 && bout(5).racks == std::array<int, 2>{0, 2}));
    CHECK((bout(6).rival == Who::Sable && bout(6).length == 5 && bout(6).clock == 20));
    CHECK((bout(7).rival == Who::Mei && bout(7).length == 7));
}

namespace {

struct Told { // What the design's tables promise of one match
    int chapter, option;
    Who rival;
    GameRulesetType game;
    int length;
    std::array<int, 2> racks{0, 0};
    int clock = 0;
    PocketSize pockets = PocketSize::Standard;
    double power = 1.0;
    std::array<int, 2> points{0, 0};
};

void asDesigned(std::string_view id, Who hero, const std::vector<Told>& table) {
    const Story& s = byId(id);
    CAPTURE(id);
    CHECK(s.hero == hero);
    std::map<std::pair<int, int>, std::size_t> met;
    for (const Told& t : table) {
        CAPTURE(t.chapter, t.option);
        const auto& bouts = s.chapters.at(static_cast<std::size_t>(t.chapter - 1)).options.at(static_cast<std::size_t>(t.option)).bouts;
        const Bout& b = bouts.at(met[{t.chapter, t.option}]++);
        CHECK(b.rival == t.rival);
        CHECK(b.game == t.game);
        CHECK(b.length == t.length);
        CHECK(b.racks == t.racks);
        CHECK(b.clock == t.clock);
        CHECK(b.pockets == t.pockets);
        CHECK(b.power == t.power);
        CHECK(b.points == t.points);
    }
    std::size_t all = 0;
    for (const Chapter& c : s.chapters)
        for (const Option& o : c.options) all += o.bouts.size();
    CHECK(all == table.size()); // Nothing more than the design has
}

} // namespace

TEST_CASE("Stories: all six are there", "[story]") {
    REQUIRE(stories().size() == static_cast<std::size_t>(kStories));
    const std::array<std::string_view, 6> ids{"four", "night", "noname", "hand", "rules", "quiet"};
    for (std::size_t i = 0; i < ids.size(); ++i) CHECK(stories()[i].id == ids[i]); // As the prizes count them
    for (const Story& s : stories())
        for (const std::string_view prize : {s.prize, s.prizeTitle}) {
            const auto item = card::itemNamed(prize);
            CAPTURE(prize);
            REQUIRE(item);
            const items::Need need = card::itemsOf(item->first)[static_cast<std::size_t>(item->second)].need;
            CHECK((need.how == items::How::Story && &stories()[static_cast<std::size_t>(need.value)] == &s));
        }
}

TEST_CASE("Stories: the other five as designed", "[story]") {
    using enum Who;
    constexpr auto Eight = GameRulesetType::Heyball, Nine = GameRulesetType::NineBall, Points = GameRulesetType::ChineseNineBall, Snooker = GameRulesetType::Snooker;
    constexpr PocketSize Wide = PocketSize::Standard, Tight = PocketSize::Club;
    asDesigned("night", Odile, {{2, 0, Hal, Snooker, 1},
                                {3, 0, Dora, Snooker, 1, {0, 0}, 0, Wide, 1.0, {0, 30}},
                                {4, 0, Bram, Snooker, 3, {0, 0}, 25},
                                {4, 1, Bram, Snooker, 3, {0, 0}, 0, Tight},
                                {5, 0, Quill, Snooker, 3},
                                {6, 0, Ines, Snooker, 3},
                                {7, 0, Okoro, Snooker, 5}});
    const Story& night = byId("night");
    CHECK((night.chapters[0].alone == 20 && night.chapters[0].third.value == 30));
    CHECK(night.chapters[2].options[0].bouts[0].start == Start::FiveReds);
    CHECK(night.chapters[5].third.kind == Star::Kind::CleanFrame);

    asDesigned("noname", Dell, {{1, 0, Carlo, Nine, 3, {0, 1}},
                                {2, 0, Rosa, Nine, 3},
                                {3, 0, Jet, Nine, 3},
                                {4, 0, Ostrow, Nine, 5, {0, 1}},
                                {4, 1, Ostrow, Nine, 3},
                                {5, 0, Carlo, Nine, 1},
                                {5, 0, Rosa, Nine, 1},
                                {5, 0, Jet, Nine, 1},
                                {6, 0, Brandt, Nine, 5},
                                {7, 0, Locksmith, Nine, 7}});
    const Story& noName = byId("noname");
    CHECK(noName.chapters[1].options[0].bouts[0].breakPower == 0.5);
    for (std::size_t c = 0; c < 7; ++c)
        for (const Option& o : noName.chapters[c].options)
            for (const Bout& b : o.bouts) CHECK(b.board.has_value() == (c < 6)); // The real name only in the last

    asDesigned("hand", Tomas, {{1, 0, Benny, Eight, 1, {0, 0}, 0, Wide, 0.35},
                               {2, 0, Fen, Eight, 3, {0, 0}, 0, Wide, 0.45},
                               {3, 0, Marlow, Eight, 3, {0, 0}, 0, Wide, 0.45},
                               {4, 0, Sable, Eight, 3, {0, 0}, 0, Wide, 0.60},
                               {4, 1, Sable, Eight, 5, {0, 1}},
                               {5, 0, Mei, Eight, 5, {0, 0}, 0, Wide, 0.75},
                               {6, 0, Ruby, Eight, 5},
                               {7, 0, Lin, Eight, 7}});
    CHECK(byId("hand").chapters[0].options[0].bouts[0].rivalBreaks);

    asDesigned("rules", Kofi, {{1, 0, Jet, Nine, 3},
                               {2, 0, Dominic, Eight, 3, {0, 1}, 0, Tight},
                               {3, 0, Fen, Eight, 3},
                               {4, 0, Carlo, Points, 15},
                               {4, 1, Marlow, Eight, 5},
                               {5, 0, Ostrow, Points, 20},
                               {6, 0, Rosa, Nine, 1},
                               {6, 0, Mei, Eight, 1},
                               {7, 0, Brandt, Points, 30}});

    asDesigned("quiet", Juno, {{2, 0, Hal, Snooker, 1, {0, 0}, 0, Wide, 1.0, {0, 20}},
                               {2, 1, Hal, Snooker, 1, {0, 0}, 25, Tight},
                               {3, 0, Ruby, Eight, 3, {0, 0}, 30},
                               {4, 0, Quill, Snooker, 3, {0, 1}},
                               {4, 1, Quill, Snooker, 3, {0, 0}, 30},
                               {5, 0, Ines, Snooker, 3},
                               {6, 0, Lin, Eight, 5, {0, 0}, 45, Tight},
                               {6, 1, Lin, Eight, 5, {1, 0}, 20},
                               {7, 0, Okoro, Snooker, 5}});
    const Story& quiet = byId("quiet");
    CHECK((quiet.chapters[0].alone == 25 && quiet.chapters[0].third.value == 40));
    CHECK(quiet.chapters[4].third.kind == Star::Kind::CleanFrame);
}

// ------------------------------------------------------------------------------------------- how far the player is
namespace {

constexpr Result kLost{}, kWon{true, false, false}, kPerfect{true, true, true};

Progress upTo(int chapter) { // Every chapter before it won
    Progress p;
    for (int c = 0; c < chapter; ++c) record(p, 0, c, 0, kWon);
    return p;
}

} // namespace

TEST_CASE("Story progress: chapters open one after the other and a star stays", "[story]") {
    Progress p;
    CHECK((p.next(0) == 0 && p.open(0, 0) && !p.open(0, 1) && !p.begun(0)));
    CHECK(record(p, 0, 0, 0, kLost).next == News::Next::Again);
    CHECK((p.next(0) == 0 && p.begun(0) && !p.begun(1)));

    News n = record(p, 0, 0, 0, kWon);
    CHECK((n.next == News::Next::Won && n.firstWin && n.starsBefore == 0 && n.starsNow == 1));
    CHECK((p.next(0) == 1 && p.open(0, 1) && !p.open(0, 2)));
    n = record(p, 0, 0, 0, {true, true, false});
    CHECK((!n.firstWin && n.starsBefore == 1 && n.starsNow == 2));
    n = record(p, 0, 0, 0, {true, false, true}); // The third in another match; the second is kept
    CHECK((n.starsBefore == 2 && n.starsNow == 3));
    record(p, 0, 0, 0, kLost);
    CHECK((p.at(0, 0).stars() == 3 && p.stars(0) == 3 && p.chaptersWon() == 1));
}

TEST_CASE("Story progress: help after three losses", "[story]") {
    Progress p = upTo(2);
    const Bout& landlord = stories()[0].chapters[2].options[0].bouts[0];
    for (int i = 0; i < 2; ++i) record(p, 0, 2, 0, kLost);
    CHECK_FALSE((mayEase(p, 0, 2) || mayGoOn(p, 0, 2)));
    ease(p, 0, 2);
    goOn(p, 0, 2);
    CHECK((p.at(0, 2).eased == 0 && !p.at(0, 2).passed)); // Not before it is offered
    record(p, 0, 2, 0, kLost);
    CHECK((mayEase(p, 0, 2) && mayGoOn(p, 0, 2)));
    ease(p, 0, 2);
    CHECK(skillOf(landlord, p.at(0, 2)) == landlord.skill - kEase);
    ease(p, 0, 2);
    CHECK(skillOf(landlord, p.at(0, 2)) == 0.0);
    CHECK_FALSE(mayEase(p, 0, 2)); // Nothing left to take off

    goOn(p, 0, 2);
    CHECK((p.next(0) == 3 && p.at(0, 2).stars() == 0 && p.chaptersWon() == 2)); // No star, and no Chalk
    CHECK_FALSE(mayGoOn(p, 0, 2));
    CHECK(record(p, 0, 2, 0, kWon).firstWin); // Won later after all
    CHECK((p.at(0, 2).eased == 0 && p.at(0, 2).losses == 0 && !p.at(0, 2).passed));

    p = upTo(6);
    for (int i = 0; i < 9; ++i) record(p, 0, 6, 0, kLost);
    CHECK((mayEase(p, 0, 6) && !mayGoOn(p, 0, 6))); // The last one has to be won
}

TEST_CASE("Story progress: the prize is for the first ending", "[story]") {
    Progress p = upTo(6);
    CHECK_FALSE(end(p, 0, 0)); // Before the last match
    CHECK((!p.finished(0) && p.finishedStories() == 0));
    record(p, 0, 6, 0, kWon);
    CHECK((!p.finished(0) && p.next(0) == kChapters));
    CHECK_FALSE(end(p, 0, 2)); // No such ending
    CHECK(end(p, 0, 1));
    CHECK((p.finished(0) && p.finishedStories() == 1u));
    CHECK_FALSE(end(p, 0, 0));
    CHECK_FALSE(end(p, 0, 1));
    CHECK(p.endings[0] == 3);
    for (const Story& s : stories()) {
        CAPTURE(s.id);
        const uint32_t bit = 1u << (&s - stories().data());
        const career::Progress none;
        int found = 0;
        for (const card::Part part : {card::Part::Frame, card::Part::Background, card::Part::Ball, card::Part::Title})
            for (int i = 0; i < static_cast<int>(card::itemsOf(part).size()); ++i) {
                const std::string word = items::word(card::thing(part, i));
                if (word != s.prize && word != s.prizeTitle) continue;
                ++found;
                CHECK(card::owned({.career = none, .stories = bit}, part, i));
                CHECK_FALSE(card::owned({.career = none, .stories = ~bit}, part, i));
            }
        CHECK(found == 2);
        CHECK(s.prizeTitle.starts_with("title:"));
    }
}

TEST_CASE("Story progress: another way through a chapter", "[story]") {
    Progress p = upTo(3);
    record(p, 0, 3, 0, kWon);
    CHECK(p.at(0, 3).choice == 0);
    CHECK_FALSE(record(p, 0, 3, 1, kPerfect).firstWin);
    CHECK((p.at(0, 3).choice == 1 && p.at(0, 3).stars() == 3));
}

TEST_CASE("Story progress: the file", "[story]") {
    Progress p = upTo(3);
    record(p, 0, 0, 0, kPerfect);
    for (int i = 0; i < 4; ++i) record(p, 0, 3, 1, kLost);
    ease(p, 0, 3);
    goOn(p, 0, 3);
    record(p, 0, 4, 0, kLost);
    for (int c = 0; c < 4; ++c) p.at(2, c).passed = true;
    p.at(2, 4) = {.bout = 2, .fouled = true, .starred = true}; // Two of "Three names"
    const std::string good = serializeProgress(p);
    REQUIRE(parseProgress(good) == std::optional(p));
    CHECK(parseProgress(serializeProgress({})) == std::optional(Progress{}));
    p = upTo(7);
    end(p, 0, 1);
    CHECK(parseProgress(serializeProgress(p)) == std::optional(p));

    for (std::size_t n = 0; n + 2 < good.size(); ++n) CHECK_FALSE(parseProgress(good.substr(0, n))); // Cut off
    const auto file = [](const std::string& lines) { return "[stories]\nversion=1\n" + lines + "\n[end]\n"; };
    CHECK(parseProgress(file("four.1=1 0 0 0 0 0 0 0 0 0\nfour.2=0 0 0 0 0 1 0 0 0 0")));
    for (const char* bad : {
             "four.2=1 0 0 0 0 0 0 0 0 0",                               // Without the first chapter
             "four.1=0 0 0 0 0 1 0 0 0 0\nfour.2=1 0 0 0 0 0 0 0 0 0",   // ... which was only lost
             "four.7=1 1 1 0 0 0 0 0 0 0\nfour.endings=1",
             "four.endings=1",                                           // An ending without its story
             "four.1=0 1 1 0 0 0 0 0 0 0",                               // Stars without a win
             "four.1=2 0 0 0 0 0 0 0 0 0", "four.1=1 0 0", "four.1=1 0 0 0 0 0 0 0 0 0 0", "four.1=-1 0 0 0 0 0 0 0 0 0",
             "four.8=1 0 0 0 0 0 0 0 0 0", "four.0=1 0 0 0 0 0 0 0 0 0", "five.1=1 0 0 0 0 0 0 0 0 0", "four.1", "nonsense", "four.endings=4"}) {
        CAPTURE(bad);
        CHECK_FALSE(parseProgress(file(bad)));
    }
    // A way or a match the chapter does not have: only what was in the middle is forgotten
    for (const char* bad : {"four.1=1 1 0 0 1 0 0 0 0 0", "four.1=1 1 0 0 0 0 0 1 1 1", "four.1=1 1 0 0 1 2 0 9 0 0"}) {
        CAPTURE(bad);
        const auto read = parseProgress(file(bad));
        REQUIRE(read);
        const ChapterRecord& r = read->at(0, 0);
        CHECK((r.won && r.clean && r.choice == 0 && r.bout == 0 && !r.fouled && !r.starred));
    }
    CHECK_FALSE(parseProgress("[stories]\nversion=2\n[end]\n")); // From a newer game
    CHECK_FALSE(parseProgress("[stories]\n[end]\n"));
    CHECK_FALSE(parseProgress(""));

    const auto dir = std::filesystem::temp_directory_path() / "story-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto path = progressFile(dir);
    CHECK(path.filename() == "stories.ini");
    bool unreadable = true;
    CHECK((loadProgress(path, &unreadable) == Progress{} && !unreadable)); // The first start
    REQUIRE(saveProgress(p, path));
    CHECK((loadProgress(path, &unreadable) == p && !unreadable));
    std::ofstream(path) << file("four.7=1 1 1 0 0 0 0 0 0 0\nfour.endings=3");
    std::filesystem::remove(path.string() + ".bak");
    CHECK((loadProgress(path, &unreadable) == Progress{} && unreadable)); // Nothing given away, and it is said
    CHECK(std::distance(std::filesystem::directory_iterator(dir), std::filesystem::directory_iterator{}) >= 1); // Kept aside

    // Of a newer game, with a backup this one can read: that serves, and the newer file is kept and spoken of
    std::filesystem::remove(path.string() + ".damaged");
    REQUIRE((saveProgress(p, path) && saveProgress(p, path)));
    bool fromBackup = true;
    CHECK((loadProgress(path, &unreadable, &fromBackup) == p && !unreadable && !fromBackup));
    std::ofstream(path) << "[stories]\nversion=2\n[end]\n";
    CHECK((loadProgress(path, &unreadable, &fromBackup) == p && !unreadable && fromBackup));
    CHECK(std::filesystem::exists(path.string() + ".damaged"));
    REQUIRE((saveProgress(p, path) && saveProgress(p, path)));
    { // Closed again before the folder goes: Windows deletes no open file
        std::ifstream kept(path.string() + ".damaged");
        std::string line;
        CHECK((std::getline(kept, line) && std::getline(kept, line) && line == "version=2")); // However often the game saves
    }
    std::filesystem::remove_all(dir);
}
