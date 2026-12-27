#include "app/ui/story_model.hpp"

#include "app/story/people.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace story;
using text::tr;
using text::trf;

// ------------------------------------------------------------------------------------------- what they say
namespace {

const Bout* boutOf(const Option& o, int bout) { return o.bouts.empty() ? nullptr : &o.bouts[static_cast<std::size_t>(std::clamp(bout, 0, static_cast<int>(o.bouts.size()) - 1))]; }
std::string percent(double share) { return std::to_string(static_cast<int>(std::lround(share * 100.0))); }
std::string rivalOf(const Bout& b) { return tr(someone(b.rival).name); }
const char* between() { return "  ·  "; }

std::string joined(const std::vector<std::string>& parts) {
    std::string all;
    for (const std::string& p : parts) all += (all.empty() ? "" : between()) + p;
    return all;
}

} // namespace

std::vector<std::string> storySpecials(const Chapter& chapter, const Option& option, int bout) {
    std::vector<std::string> all;
    if (chapter.alone > 0) all.push_back(trf("{0} points in one visit, in five tries", {std::to_string(chapter.alone)}));
    const Bout* b = boutOf(option, bout);
    if (!b) return all;
    if (option.bouts.size() > 1) all.push_back(trf("Match {0} of {1}: lose one and start again", {std::to_string(bout + 1), std::to_string(option.bouts.size())}));
    if (b->start == Start::FourEach) all.push_back(tr("Four balls each are left, and the 8"));
    if (b->start == Start::FiveReds) all.push_back(tr("Five reds are left, and the colours"));
    const bool frames = b->game == GameRulesetType::Snooker;
    if (b->racks[0] + b->racks[1] > 0) all.push_back(trf(frames ? text::Key("You start at {0} - {1} in frames") : text::Key("You start at {0} - {1} in racks"), {std::to_string(b->racks[0]), std::to_string(b->racks[1])}));
    if (const int behind = b->points[1] - b->points[0]; behind != 0)
        all.push_back(trf(behind > 0 ? text::Key("You start {0} points behind") : text::Key("You start {0} points ahead"), {std::to_string(std::abs(behind))}));
    if (b->clock > 0) all.push_back(trf("{0} seconds a shot", {std::to_string(b->clock)}));
    if (b->pockets == PocketSize::Club) all.push_back(tr("Smaller pockets"));
    if (b->pockets == PocketSize::Pro) all.push_back(tr("The smallest pockets"));
    if (b->power < 1.0) all.push_back(trf("At most {0}% power", {percent(b->power)}));
    if (b->breakPower < 1.0 && b->breakPower != b->power) all.push_back(trf("At most {0}% power on the break", {percent(b->breakPower)}));
    if (b->rivalBreaks) all.push_back(trf("{0} breaks first", {rivalOf(*b)}));
    if (b->board) all.push_back(trf("On the scoreboard you are {0}", {tr(*b->board)}));
    return all;
}

std::string storySpecialLine(const Chapter& chapter, const Option& option, int bout) {
    const auto all = storySpecials(chapter, option, bout);
    return all.empty() ? std::string(tr("Nothing special: only win")) : joined(all);
}

std::string storyLength(const Chapter& chapter, const Bout* b) {
    if (chapter.alone > 0 || !b) return tr("Five tries");
    if (b->game == GameRulesetType::ChineseNineBall) return trf("First to {0}", {std::to_string(b->length)});
    if (b->length <= 1 && b->game != GameRulesetType::Snooker) return tr("1 rack");
    return matchLengthText(b->length);
}

std::string storyGame(const Chapter&, const Bout* b) { return text::modeName(b ? b->game : GameRulesetType::Snooker); }

std::array<std::string, 3> storyGoals(const Chapter& c) {
    std::array<std::string, 3> all{tr("goal|Win"), tr("No fouls"), {}};
    switch (c.third.kind) {
        case Star::Kind::Run: all[2] = trf("{0} in a row", {std::to_string(c.third.value)}); break;
        case Star::Kind::Break: all[2] = trf("A break of {0}", {std::to_string(c.third.value)}); break;
        case Star::Kind::CleanFrame: all[2] = tr("One frame without a foul"); break;
    }
    return all;
}

std::string storyHero(const Story& s, const Bout* b) { return b && b->board ? tr(*b->board) : tr(someone(s.hero).name); }

StoryFacts storyFacts(int storyIndex, int chapter) {
    const Chapter& c = stories()[static_cast<std::size_t>(storyIndex)].chapters[static_cast<std::size_t>(chapter)];
    StoryFacts f{std::to_string(chapter + 1) + ". " + tr(c.title), {}, {}};
    const bool choice = c.options.size() > 1;
    const Option& o = c.options.front();
    const Bout* b = boutOf(o, 0);
    if (choice) {
        f.line = std::string(tr(*c.options[0].label)) + (text::chinese() ? "，还是" : ", or: ") + tr(*c.options[1].label) + (text::chinese() ? "？" : "?");
    } else if (o.bouts.size() > 1) {
        std::vector<std::string> names;
        for (const Bout& each : o.bouts) names.push_back(rivalOf(each));
        f.line = joined(names);
    } else {
        f.line = storySpecialLine(c, o, 0);
    }
    const Bout* second = choice ? boutOf(c.options[1], 0) : nullptr;
    f.facts[0] = {tr("Game"), storyGame(c, b)};
    f.facts[1] = {tr("Match"), choice && second && storyLength(c, second) != storyLength(c, b) ? std::string(tr("Your choice")) : o.bouts.size() > 1 ? trf("{0} matches", {std::to_string(o.bouts.size())}) : storyLength(c, b)};
    f.facts[2] = {tr("Against"), !b ? std::string(tr("Alone")) : choice && second && second->rival != b->rival ? std::string(tr("Your choice")) : o.bouts.size() > 1 ? std::string(tr("All of them")) : rivalOf(*b)};
    return f;
}

StoryStage storyStage(const Story& s, const std::vector<Line>& lines, int line) {
    const auto speaks = [&](Who who) { return std::any_of(lines.begin(), lines.end(), [&](const Line& l) { return l.who == who; }); };
    std::vector<Who> others; // In the order they first speak
    for (const Line& l : lines)
        if (l.who != Who::Nobody && l.who != s.hero && std::find(others.begin(), others.end(), l.who) == others.end()) others.push_back(l.who);
    StoryStage at{};
    const bool hero = speaks(s.hero) || others.size() < 2; // When two others talk alone, the hero is not there
    at.right = hero ? s.hero : others[1];
    if (!others.empty()) at.left = others.front();
    for (int i = 0; i <= line && i < static_cast<int>(lines.size()); ++i) { // Whoever of the others spoke last stays
        const Who who = lines[static_cast<std::size_t>(i)].who;
        if (who != Who::Nobody && who != at.right) at.left = who;
    }
    const Who now = line >= 0 && line < static_cast<int>(lines.size()) ? lines[static_cast<std::size_t>(line)].who : Who::Nobody;
    at.leftSpeaks = now != Who::Nobody && now == at.left;
    at.rightSpeaks = now != Who::Nobody && now == at.right;
    return at;
}

StoryCard storyCard(const Telling& t, const Progress& progress, const moments::SavedMatch* kept) {
    const At at = nextMatch(progress, t.story(), t.chosen(), t.place().option);
    const Chapter& c = t.chapter();
    const Option& o = optionAt(at);
    const Bout* b = boutAt(at);
    StoryCard card{trf("Chapter {0}", {std::to_string(t.chosen() + 1)}), tr(c.title), storySpecials(c, o, at.bout), {}, storyLength(c, b), !progress.at(t.story(), t.chosen()).won, false};
    if (card.lines.empty()) card.lines.push_back(tr("Nothing special: only win"));
    if (!b) return card;
    std::array<int, 2> score = b->racks;
    if (kept && kept->story && kept->story->at == at) {
        card.goesOn = true;
        score = b->game == GameRulesetType::ChineseNineBall ? kept->at.pointsBefore : kept->at.now.framesWon;
    }
    card.from = storyHero(t.what(), b) + "  " + std::to_string(score[0]) + " - " + std::to_string(score[1]) + "  " + rivalOf(*b);
    return card;
}

StoryResult storyResult(const At& at, const Progress& progress, const News& news, bool won) {
    const ChapterRecord& r = progress.at(at.story, at.chapter);
    const Chapter& c = chapterAt(at);
    const Option& o = optionAt(at);
    StoryResult out{};
    out.story = at.story;
    out.won = won;
    out.chapter = news.next == News::Next::Won;
    out.headline = out.chapter ? tr("Chapter won") : won ? tr("One down") : tr("Not this time");
    const Bout* b = boutAt(at);
    out.against = b ? storyHero(stories()[static_cast<std::size_t>(at.story)], b) + " - " + rivalOf(*b) : std::string(tr("Best visit"));
    out.goals = storyGoals(c);
    out.got = {r.won, r.clean, r.third};
    out.mayEase = !won && b && mayEase(progress, at.story, at.chapter);
    out.mayGoOn = !won && mayGoOn(progress, at.story, at.chapter);
    if (out.chapter) out.news = news.starsNow > news.starsBefore && !news.firstWin ? tr("A new star") : news.starsNow == 3 ? tr("All three stars") : tr("Play it again for the other stars");
    else if (won) out.news = trf("Next: {0}", {rivalOf(o.bouts[static_cast<std::size_t>(std::min<std::size_t>(o.bouts.size() - 1, static_cast<std::size_t>(at.bout) + 1))])});
    else if (out.mayEase || out.mayGoOn) out.news = tr("There is another way");
    else if (o.bouts.size() > 1) out.news = tr("Back to the first of them");
    else out.news = tr("Nothing is lost. The chapter waits for you.");
    return out;
}

TrainingCard soloCard(const Solo& solo) {
    TrainingCard c{};
    c.number = std::min(solo.tries() + 1, Solo::kTries);
    c.title = trf("{0} in one visit", {std::to_string(solo.points())});
    c.run = trf("{0} of {1}", {std::to_string(solo.visit()), std::to_string(solo.points())});
    c.snooker = true;
    c.text = trf("Try {0} of {1}", {std::to_string(c.number), std::to_string(Solo::kTries)}) + between() + trf("Best so far {0}", {std::to_string(solo.best())});
    return c;
}

// ------------------------------------------------------------------------------------------- where it goes
namespace {
UiRect standing(float middle, float floor, float height) { return {middle - height * kPersonWide * 0.5f, floor - height, height * kPersonWide, height}; }
} // namespace

CareerTabs careerTabs(float width, float s) {
    const float y = 36.0f * s, h = 42.0f * s, home = 150.0f * s;
    CareerTabs t{};
    t.title = {44.0f * s, 20.0f * s, 250.0f * s, 76.0f * s};
    t.ladder = {t.title.right() + 16.0f * s, y, 146.0f * s, h};
    t.stories = {t.ladder.right() + 8.0f * s, y, 122.0f * s, h};
    t.home = {width - 44.0f * s - home, y, home, h};
    return t;
}

StoriesLayout storiesLayout(float width, float height, float s, const std::vector<float>& grow) {
    StoriesLayout l{};
    float total = 0.0f, x = 0.0f;
    std::size_t open = 0;
    for (std::size_t i = 0; i < grow.size(); ++i) {
        total += grow[i];
        if (grow[i] > grow[open]) open = i;
    }
    for (const float g : grow) {
        const float w = width * g / total, t = std::clamp((g - 1.0f) / (kHeroWide - 1.0f), 0.0f, 1.0f);
        l.columns.push_back({x, 0.0f, w, height});
        // Closed: in the middle of its column. Open: on the right, where the words leave room.
        const float floor = height - 190.0f * s * (1.0f - t * 0.35f), tall = std::min((430.0f + 190.0f * t) * s, floor - 84.0f * s);
        l.people.push_back(standing(x + w * (0.5f + 0.22f * t), floor, tall));
        x += w;
    }
    const UiRect& c = l.columns[open];
    const float left = c.x + 44.0f * s, room = c.w - 88.0f * s;
    l.name = {left, 136.0f * s, room * 0.62f, 170.0f * s};
    l.who = {left, l.name.bottom() + 8.0f * s, room * 0.62f, 34.0f * s};
    const float bottom = height - 64.0f * s;
    l.go = {left, bottom - 76.0f * s, std::min(260.0f * s, room * 0.55f), 76.0f * s};
    l.pitch = {left, l.go.y - 140.0f * s, room, 116.0f * s};
    l.about = {l.go.right() + 22.0f * s, l.go.y, c.right() - 30.0f * s - l.go.right() - 22.0f * s, l.go.h};
    return l;
}

StoryPathLayout storyPathLayout(float width, float height, float s, bool again) {
    StoryPathLayout l{};
    const float barH = 260.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    l.title = {44.0f * s, 28.0f * s, width - 44.0f * s - 44.0f * s - 170.0f * s, 76.0f * s};
    l.who = {46.0f * s, 104.0f * s, l.title.w, 34.0f * s};
    l.back = {width - 194.0f * s, 36.0f * s, 150.0f * s, 42.0f * s};
    const float person = std::min((l.bar.y - 90.0f * s), 700.0f * s);
    l.person = standing(width - 44.0f * s - person * kPersonWide * 0.5f, l.bar.y, person);
    // Three to the right, one at the turn, three back
    const float room = l.person.x - 60.0f * s, step = std::min(room / 4.15f, 230.0f * s);
    const float first = 60.0f * s + step * 0.5f, top = 178.0f * s, low = l.bar.y - 34.0f * s;
    const float r = std::min(46.0f * s, (low - top) * 0.13f), rowA = top + r + 6.0f * s, rowB = low - r - 74.0f * s;
    constexpr float kAcross[kChapters] = {0, 1, 2, 3, 2, 1, 0};
    for (std::size_t i = 0; i < l.balls.size(); ++i) {
        const float cx = first + step * kAcross[i], cy = i < 3 ? rowA : i == 3 ? (rowA + rowB) * 0.5f : rowB;
        l.balls[i] = {cx - r, cy - r, r * 2.0f, r * 2.0f};
        l.names[i] = {cx - step * 0.48f, cy + r + 8.0f * s, step * 0.96f, 28.0f * s};
        l.stars[i] = {cx - 42.0f * s, l.names[i].bottom() + 2.0f * s, 84.0f * s, 26.0f * s};
    }
    const float playW = 230.0f * s, playH = 104.0f * s;
    const float mid = l.bar.y + barH * 0.5f;
    l.play = {width - 44.0f * s - playW, mid - playH * 0.5f - (again ? 32.0f * s : 0.0f), playW, playH};
    if (again) l.again = {l.play.x, l.play.bottom() + 12.0f * s, playW, 50.0f * s};
    const std::array<float, 3> factW{214.0f * s, 176.0f * s, 206.0f * s};
    float right = l.play.x - 22.0f * s;
    for (std::size_t i = l.facts.size(); i-- > 0;) {
        l.facts[i] = {right - factW[i], mid - 52.0f * s, factW[i], 104.0f * s};
        right -= factW[i] + 12.0f * s;
    }
    l.about = {44.0f * s, l.bar.y + 26.0f * s, l.facts[0].x - 24.0f * s - 44.0f * s, 158.0f * s};
    l.goals = {44.0f * s, l.bar.y + barH - 62.0f * s, l.about.w, 34.0f * s};
    return l;
}

SceneLayout sceneLayout(float width, float height, float s) {
    SceneLayout l{};
    const float boxH = 290.0f * s, edge = 60.0f * s;
    l.box = {0.0f, height - boxH, width, boxH};
    l.stage = {0.0f, 0.0f, width, l.box.y};
    const float tall = std::min(l.stage.h - 160.0f * s, 860.0f * s), out = std::max(edge + tall * kPersonWide * 0.5f, width * 0.19f);
    l.left = standing(out, l.stage.bottom(), tall);
    l.right = standing(width - out, l.stage.bottom(), tall);
    l.bubble = {edge, l.box.y + 6.0f * s, width - 2.0f * edge, 206.0f * s};
    l.name = {edge + 34.0f * s, l.bubble.y - 26.0f * s, 400.0f * s, 52.0f * s};
    l.words = {edge + 40.0f * s, l.bubble.y + 42.0f * s, std::min(l.bubble.w - 80.0f * s, 1420.0f * s), 150.0f * s};
    l.hint = {edge + 2.0f * s, height - 66.0f * s, width - 2.0f * edge - 320.0f * s, 46.0f * s};
    l.count = {width - edge - 300.0f * s, height - 66.0f * s, 300.0f * s, 46.0f * s};
    l.above = {edge, 34.0f * s, l.right.x - edge, 30.0f * s};
    l.chapter = {edge, 64.0f * s, l.above.w, 58.0f * s};
    l.back = {width - 194.0f * s, 36.0f * s, 150.0f * s, 42.0f * s};
    l.title = {edge, 120.0f * s, l.right.x - edge - 20.0f * s, 90.0f * s};
    const float gap = 40.0f * s, w = (width - 2.0f * edge - gap) * 0.5f;
    for (int i = 0; i < 2; ++i) l.options[i] = {edge + static_cast<float>(i) * (w + gap), l.box.y + 34.0f * s, w, 200.0f * s};
    return l;
}

StoryCardLayout storyCardLayout(float width, float height, float s, int lines) {
    StoryCardLayout l{};
    const float w = 700.0f * s, words = 52.0f * s * static_cast<float>(std::max(lines, 1)), h = (150.0f + 26.0f + 24.0f + 92.0f + 24.0f + 76.0f + 34.0f) * s + words;
    l.panel = {(width - w) * 0.5f, (height - h) * 0.5f, w, h};
    const float x = l.panel.x + 34.0f * s, room = w - 68.0f * s;
    l.head = {l.panel.x, l.panel.y, w, 150.0f * s};
    l.words = {x, l.head.bottom() + 26.0f * s, room, words};
    const float y = l.words.bottom() + 24.0f * s;
    l.from = {x, y, room * 0.68f - 6.0f * s, 92.0f * s};
    l.pays = {x + room * 0.68f + 6.0f * s, y, room * 0.32f - 6.0f * s, 92.0f * s};
    l.play = {x, l.from.bottom() + 24.0f * s, room, 76.0f * s};
    l.back = {width - 194.0f * s, 36.0f * s, 150.0f * s, 42.0f * s};
    return l;
}

StoryEndLayout storyEndLayout(float width, float height, float s) {
    StoryEndLayout l{};
    const float barH = 170.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    const float tall = std::min(l.bar.y * 0.86f, 860.0f * s), middle = std::max(40.0f * s + tall * kPersonWide * 0.5f, width * 0.2f);
    l.person = standing(middle, l.bar.y, tall);
    const float x = l.person.right() + 40.0f * s, room = width - 60.0f * s - x;
    l.above = {x, 80.0f * s, room, 40.0f * s};
    l.title = {x, 122.0f * s, room, 90.0f * s};
    const float cardW = std::min({560.0f * s, room * 0.66f, (l.bar.y - 268.0f * s) * 1.586f});
    l.card = {x + 8.0f * s, 250.0f * s, cardW, cardW / 1.586f};
    l.prize = {l.card.right() + 34.0f * s, l.card.y + 10.0f * s, x + room - l.card.right() - 34.0f * s, l.card.h - 20.0f * s};
    const float bw = std::min(320.0f * s, (room - 20.0f * s) * 0.5f), by = l.bar.y + (barH - 76.0f * s) * 0.5f;
    l.all = {x, by, bw, 76.0f * s};
    l.other = {x + bw + 20.0f * s, by, bw, 76.0f * s};
    return l;
}

} // namespace snooker::ui
