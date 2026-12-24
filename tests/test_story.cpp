// The stories of the career: what every one of them must be, and what the design promises of each.
#include "app/story/story.hpp"

#include "app/career/rivals.hpp"
#include "app/text/strings.hpp"

#include <catch2/catch_test_macros.hpp>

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
