// The screens of the stories: what they say, and where everything goes.
#include "app/text/language.hpp"
#include "app/ui/story_model.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::ui;
using namespace snooker::story;

namespace {

struct In {
    text::Language was = text::language();
    explicit In(text::Language l) { text::setLanguage(l); }
    ~In() { text::setLanguage(was); }
};
bool inside(const UiRect& a, float w, float h) { return a.x >= -0.01f && a.y >= -0.01f && a.right() <= w + 0.01f && a.bottom() <= h + 0.01f && a.w > 0.0f && a.h > 0.0f; }
bool apart(const UiRect& a, const UiRect& b) { return a.right() <= b.x + 0.01f || b.right() <= a.x + 0.01f || a.bottom() <= b.y + 0.01f || b.bottom() <= a.y + 0.01f; }
void allApart(const std::vector<UiRect>& all, float w, float h) {
    for (std::size_t i = 0; i < all.size(); ++i) {
        CAPTURE(i, all[i].x, all[i].y, all[i].w, all[i].h);
        CHECK(inside(all[i], w, h));
        for (std::size_t k = i + 1; k < all.size(); ++k) {
            CAPTURE(k, all[k].x, all[k].y, all[k].w, all[k].h);
            CHECK(apart(all[i], all[k]));
        }
    }
}
constexpr std::array<std::array<float, 2>, 5> kWindows{{{1024, 576}, {1280, 720}, {1280, 1024}, {1920, 1080}, {2560, 1080}}};

Bout plain() { return {.rival = Who::Benny, .skill = 0.1, .length = 3}; }

} // namespace

TEST_CASE("Story screens: nothing overlaps in any window", "[story][ui]") {
    for (const auto& [w, h] : kWindows) {
        const float s = uiScale(w, h);
        CAPTURE(w, h);
        const CareerTabs t = careerTabs(w, s);
        allApart({t.title, t.ladder, t.stories, t.home}, w, h);
        for (int open = 0; open < kStories; ++open) {
            std::vector<float> grow(kStories, 1.0f);
            grow[static_cast<std::size_t>(open)] = kHeroWide;
            const StoriesLayout l = storiesLayout(w, h, s, grow);
            allApart(l.columns, w, h);
            allApart({t.title, l.name, l.who, l.pitch, l.go, l.about}, w, h);
            const UiRect& c = l.columns[static_cast<std::size_t>(open)];
            CHECK((l.name.x >= c.x && l.pitch.right() <= c.right() && l.about.right() <= c.right() && l.about.w > 100.0f * s));
            for (std::size_t i = 0; i < l.people.size(); ++i) CHECK((l.people[i].y > t.home.bottom() - 1.0f && l.people[i].bottom() <= h));
        }
        for (const bool again : {false, true}) {
            const StoryPathLayout l = storyPathLayout(w, h, s, again);
            std::vector<UiRect> all{l.title, l.who, l.back, l.person, l.about, l.goals, l.play};
            for (int i = 0; i < kChapters; ++i) {
                const auto k = static_cast<std::size_t>(i);
                all.push_back(l.balls[k]), all.push_back(l.names[k]), all.push_back(l.stars[k]);
            }
            for (const UiRect& f : l.facts) all.push_back(f);
            if (again) all.push_back(l.again);
            all.erase(all.begin() + 3); // The person's empty corners may lie under the button
            allApart(all, w, h);
            CHECK((l.person.bottom() == l.bar.y && l.person.right() <= w && l.person.x > l.balls[3].right()));
            CHECK((l.play.y >= l.bar.y && l.about.w > 200.0f * s && l.goals.bottom() <= h));
        }
        const SceneLayout l = sceneLayout(w, h, s);
        allApart({l.left, l.right, l.words, l.hint, l.count}, w, h);
        allApart({l.options[0], l.options[1], l.title, l.back}, w, h);
        CHECK((l.title.w > 300.0f * s && l.name.bottom() <= l.words.y));
        for (int lines = 1; lines <= 4; ++lines) {
            const StoryCardLayout c = storyCardLayout(w, h, s, lines);
            allApart({c.head, c.words, c.from, c.pays, c.play}, w, h);
            CHECK((apart(c.panel, c.back) && c.play.bottom() < c.panel.bottom()));
        }
        const StoryEndLayout e = storyEndLayout(w, h, s);
        allApart({e.person, e.above, e.title, e.card, e.prize, e.all, e.other}, w, h);
        CHECK((e.card.bottom() <= e.bar.y && e.prize.w > 90.0f * s));
    }
}

TEST_CASE("Story screens: what the card promises is what the match is", "[story][ui]") {
    const In english(text::Language::English);
    const auto said = [](const Bout& b, int alone = 0) {
        Chapter c{.title = "Four Tables", .scene = {}, .options = {{.bouts = {b}}}, .alone = alone};
        return storySpecialLine(c, c.options[0], 0);
    };
    CHECK(said(plain()) == "Nothing special: only win");
    Bout b = plain();
    b.racks = {0, 2}, b.clock = 20, b.pockets = PocketSize::Pro;
    CHECK(said(b) == "You start at 0 - 2 in racks  ·  20 seconds a shot  ·  The smallest pockets");
    b = plain();
    b.breakPower = 0.5, b.rivalBreaks = true;
    CHECK(said(b) == "At most 50% power on the break  ·  Teacup Benny breaks first");
    b = plain();
    b.power = b.breakPower = 0.4;
    CHECK(said(b) == "At most 40% power"); // The break is no different
    b.breakPower = 0.6;
    CHECK(said(b) == "At most 40% power  ·  At most 60% power on the break");
    b.breakPower = 1.0;
    CHECK(said(b) == "At most 40% power"); // Nobody is told of a limit that is none
    b = plain();
    b.game = GameRulesetType::Snooker, b.start = Start::FiveReds, b.points = {0, 30}, b.length = 1;
    CHECK(said(b) == "Five reds are left, and the colours  ·  You start 30 points behind");
    Chapter c{.title = "Four Tables", .scene = {}, .options = {{.bouts = {plain(), plain(), plain()}}}};
    CHECK(storySpecialLine(c, c.options[0], 1) == "Match 2 of 3: lose one and start again");
}

TEST_CASE("Story screens: every chapter says what it is, in both languages", "[story][ui]") {
    for (const auto language : {text::Language::English, text::Language::Chinese}) {
        const In in(language);
        for (int s = 0; s < static_cast<int>(stories().size()); ++s) {
            for (int c = 0; c < kChapters; ++c) {
                CAPTURE(s, c);
                const StoryFacts f = storyFacts(s, c);
                CHECK((!f.title.empty() && !f.line.empty()));
                for (const auto& fact : f.facts) CHECK((!fact[0].empty() && !fact[1].empty()));
                const Chapter& ch = stories()[static_cast<std::size_t>(s)].chapters[static_cast<std::size_t>(c)];
                for (const auto& goal : storyGoals(ch)) CHECK_FALSE(goal.empty());
                for (const Option& o : ch.options)
                    for (int b = 0; b < std::max<int>(1, static_cast<int>(o.bouts.size())); ++b) CHECK(storySpecials(ch, o, b).size() <= 4);
            }
        }
    }
}

TEST_CASE("Story screens: whoever speaks is on the stage", "[story][ui]") {
    const auto check = [](const Story& s, const std::vector<Line>& lines) {
        for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
            const Who who = lines[static_cast<std::size_t>(i)].who;
            const StoryStage at = storyStage(s, lines, i);
            CHECK(at.leftSpeaks + at.rightSpeaks == (who == Who::Nobody ? 0 : 1));
            if (who != Who::Nobody) CHECK((at.leftSpeaks ? at.left : at.right) == who);
            CHECK(at.left != at.right);
        }
    };
    for (const Story& s : stories()) {
        for (const Chapter& c : s.chapters) {
            check(s, c.scene);
            for (const Option& o : c.options) check(s, o.before), check(s, o.after);
        }
        for (const Ending& e : s.endings) check(s, e.scene);
    }
}

TEST_CASE("Story screens: the card before a match, and going on with one", "[story][ui]") {
    const In english(text::Language::English);
    Progress p;
    for (int c = 0; c < 4; ++c) record(p, 0, c, 0, {true, true, true});
    Telling t(0, p); // City Cup
    StoryCard card = storyCard(t, p, nullptr);
    CHECK((card.above == "Chapter 5" && card.title == "City Cup" && card.from == "Wen Qiao  0 - 2  Ruby Vance" && card.length == "Best of 7" && card.pays && !card.goesOn));
    moments::SavedMatch kept{};
    kept.story = Watch{.at = {0, 4, 0, 0}};
    kept.at.now.framesWon = {1, 3};
    card = storyCard(t, p, &kept);
    CHECK((card.goesOn && card.from == "Wen Qiao  1 - 3  Ruby Vance"));
    kept.story->at.chapter = 3;
    CHECK_FALSE(storyCard(t, p, &kept).goesOn);
    record(p, 0, 4, 0, {true, false, false});
    CHECK_FALSE(storyCard(t, p, nullptr).pays);
}

TEST_CASE("Story screens: the result says what comes next", "[story][ui]") {
    const In english(text::Language::English);
    Progress p;
    News n{};
    for (int i = 0; i < 3; ++i) {
        const StoryResult r = storyResult({0, 0, 0, 0}, p, n, false);
        CHECK((!r.won && !r.chapter && !r.mayEase && !r.mayGoOn && r.headline == "Not this time"));
        n = record(p, 0, 0, 0, {});
    }
    p.at(0, 0).losses = 3;
    CHECK(storyResult({0, 0, 0, 0}, p, n, false).mayGoOn);
    p.at(0, 0).done();
    n = record(p, 0, 0, 0, {true, true, false});
    const StoryResult r = storyResult({0, 0, 0, 0}, p, n, true);
    CHECK((r.won && r.chapter && r.headline == "Chapter won" && r.got == std::array<bool, 3>{true, true, false} && r.against == "Wen Qiao - Teacup Benny"));
    CHECK((!r.mayEase && !r.mayGoOn));
}
