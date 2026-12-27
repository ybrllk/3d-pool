// The pages of a story with the table behind them: a scene, a choice, the card before a match. And its ending.
#include "app/card/card_items.hpp"
#include "app/store/pay.hpp"
#include "app/ui/story_draw.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using story::Page;
using text::tr;
using text::trf;

namespace {
constexpr ImU32 kShade = rgb(8, 10, 18);

// The room behind a scene: darker at the top for what is written there, and into the band below.
void backdrop(ImDrawList* dl, const SceneLayout& L, ImU32 dark) {
    const UiRect& r = L.stage;
    const float high = r.y + r.h * 0.34f, low = r.bottom() - r.h * 0.36f;
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), withAlpha(kShade, 0.16f));
    dl->AddRectFilledMultiColor(ImVec2(r.x, r.y), ImVec2(r.right(), high), withAlpha(kShade, 0.62f), withAlpha(kShade, 0.62f), withAlpha(kShade, 0.0f), withAlpha(kShade, 0.0f));
    dl->AddRectFilledMultiColor(ImVec2(r.x, low), ImVec2(r.right(), r.bottom()), withAlpha(dark, 0.0f), withAlpha(dark, 0.0f), withAlpha(dark, 0.95f), withAlpha(dark, 0.95f));
}
} // namespace

// Everybody on the stage, with a ball of the story's colours behind them. A new one comes in from the side as the last one leaves.
void StoryScreens::onStage(Canvas& c, const StoryPage& m, const StoryStage& stage, const SceneLayout& L) {
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
    const story::Line* said = m.telling.line();
    const bool told = said && said->who == story::Who::Nobody;
    const story::Manner manner = said ? story::mannerOf(text::kStrings[said->says.index()].english) : story::Manner::Asks;
    c.dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(c.w, L.stage.bottom()), true);
    for (const bool right : {false, true}) {
        Side& side = sides_[right ? 1 : 0];
        const story::Who who = right ? stage.right : stage.left;
        const bool speaks = right ? stage.rightSpeaks : stage.leftSpeaks;
        const UiRect& r = right ? L.right : L.left;
        if (side.who != who) side = {who, side.who, 0.0, 0.0f};
        side.since += static_cast<double>(dt);
        side.front = moving_ ? side.front + ((speaks ? 1.0f : 0.0f) - side.front) * (1.0f - std::exp(-dt * 9.0f)) : speaks ? 1.0f : 0.0f;
        const float out = (right ? 1.0f : -1.0f) * (r.w + (right ? c.w - r.right() : r.x)); // Beyond the window
        const float in = moving_ ? story::arrival(side.since) : 1.0f;
        if (moving_ && side.gone != story::Who::Nobody && side.since < 0.25) {
            UiRect away = r;
            away.x += out * static_cast<float>(side.since / 0.25);
            c.person(side.gone, away, right, story::Pose{.light = 0.58f});
        }
        if (who == story::Who::Nobody) continue;
        const ImVec2 middle(r.x + r.w * 0.5f + (right ? -0.05f : 0.05f) * side.front * r.h, r.y + r.h * 0.42f);
        const float R = r.h * (0.37f + 0.03f * side.front) * std::max(0.0f, in);
        const ImU32 ground = who == m.telling.what().hero ? storyColour(m.telling.story()) : storyDark(m.telling.story());
        c.dl->AddCircleFilled(middle, R + 7.0f * c.s, withAlpha(kWhite, 0.25f + 0.65f * side.front), 96);
        c.dl->AddCircleFilled(middle, R, ground, 96);
        UiRect at = r;
        at.x += out * (1.0f - in);
        c.person(who, at, right, story::poseOf({manner, speaks || !said, told, speaks && !words_.done(), side.front, said ? line_ : page_, c.clock, static_cast<int>(who)}));
    }
    c.dl->PopClipRect();
}

void StoryScreens::scene(Canvas& c, const StoryPage& m) {
    const float s = c.s;
    const auto& gui = c.gui;
    const SceneLayout L = sceneLayout(c.w, c.h, s);
    const auto& lines = *m.telling.lines();
    const int at = m.telling.place().line, story = m.telling.story();
    const story::Line& said = lines[static_cast<std::size_t>(at)];
    const StoryStage stage = storyStage(m.telling.what(), lines, at);
    const bool told = said.who == story::Who::Nobody, end = m.telling.page() == Page::EndScene;
    backdrop(c.dl, L, storyDark(story));

    // Which chapter this is, coming in from the left
    const float along = (1.0f - c.up(1)) * -L.chapter.right();
    const auto shifted = [&](UiRect r) { return r.x += along, r; };
    c.line(gui.body(), 24.0f * s, shifted(L.above), 0.0f, withAlpha(kWhite, 0.85f), end ? std::string(tr(m.telling.what().title)) : trf("Chapter {0}", {std::to_string(m.telling.chosen() + 1)}));
    c.line(gui.display(50.0f * s), 50.0f * s, shifted(L.chapter), 0.0f, kWhite, end ? tr(m.telling.what().endings[static_cast<std::size_t>(m.telling.place().ending)].title) : tr(m.telling.chapter().title));

    onStage(c, m, stage, L);
    c.fill(L.box, storyDark(story));

    const float rise = c.clock > 0.0 ? 16.0f * s * static_cast<float>(std::pow(1.0 - std::min(1.0, line_ / 0.18), 2.0)) : 0.0f;
    const UiRect b{L.bubble.x, L.bubble.y + rise, L.bubble.w, L.bubble.h};
    const ImU32 paper = told ? kInk : kWhite;
    c.fill(b, paper, 30.0f * s);
    if (!told) {
        const char* name = tr(story::someone(said.who).name);
        const bool right = stage.rightSpeaks;
        const float w = std::min(L.name.w, textWidth(gui.bold(), 27.0f * s, name) + 56.0f * s), x = right ? c.w - L.name.x - w : L.name.x;
        const UiRect& who = right ? L.right : L.left; // The tail points at whoever says it, clear of the name
        const float middle = right ? std::min(who.x + who.w * 0.42f, x - 70.0f * s) : std::max(who.x + who.w * 0.58f, x + w + 70.0f * s), way = right ? 1.0f : -1.0f;
        c.dl->AddTriangleFilled(ImVec2(middle - 26.0f * s, b.y + 1.0f), ImVec2(middle + 26.0f * s, b.y + 1.0f), ImVec2(middle + way * 26.0f * s, b.y - 38.0f * s), paper);
        c.pill({x, L.name.y + rise, w, L.name.h}, right && stage.right == m.telling.what().hero ? storyColour(story) : kInk, kWhite, gui.bold(), 27.0f * s, name);
    }
    const char* text = tr(said.says);
    const float size = Canvas::fitting(gui.body(), kSceneWords * 1.25f * s, L.words.w, L.words.h, text);
    theme::paragraphSoFar(c.dl, gui.body(), size, ImVec2(L.words.x, L.words.y + rise), L.words.w, told ? rgb(222, 225, 236) : kInk, text, words_.shown(text));
    if (words_.done()) { // A small ball that waits for the press
        const float hop = c.clock > 0.0 ? static_cast<float>(std::abs(std::sin(4.2 * c.clock))) : 0.0f;
        c.dl->AddCircleFilled(ImVec2(b.right() - 44.0f * s, b.bottom() - (30.0f + 14.0f * hop) * s), 11.0f * s, kAmber);
    }

    const std::string next = gui.pad() ? padText(PadSymbol::A, *gui.pad()) + "  " + tr("Press: next") : std::string(tr("Space: next"));
    c.line(gui.body(), 22.0f * s, L.hint, 0.0f, withAlpha(kWhite, 0.75f), next + "   ·   " + tr("Hold: skip the scene"));
    const float gap = std::min(26.0f * s, L.count.w / static_cast<float>(lines.size()));
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) // A dot for every line
        c.dl->AddCircleFilled(ImVec2(L.count.right() - gap * (static_cast<float>(lines.size() - 1 - static_cast<std::size_t>(i)) + 0.5f), L.count.y + L.count.h * 0.5f), (i == at ? 8.0f : 5.5f) * s, i == at ? kAmber : withAlpha(kWhite, i < at ? 0.85f : 0.3f));
    if (const float held = static_cast<float>(std::clamp((turning_.held() - 0.25) / 0.75, 0.0, 1.0)); held > 0.0f) c.fill({0.0f, L.box.bottom() - 8.0f * s, c.w * held, 8.0f * s}, kOrange); // About to skip
}

void StoryScreens::choice(Canvas& c, const StoryPage& m, StoryActions& a) {
    const float s = c.s;
    const auto& gui = c.gui;
    const SceneLayout L = sceneLayout(c.w, c.h, s);
    const story::Telling& t = m.telling;
    const bool end = t.page() == Page::EndChoice;
    const int story = t.story();
    if (c.keys.right != 0) mark_ = c.keys.right > 0 ? 1 : 0;
    backdrop(c.dl, L, storyDark(story));
    onStage(c, m, {.right = t.what().hero, .rightSpeaks = true}, L);
    c.words(gui.display(76.0f * s), 76.0f * s, {L.title.x, L.title.y, L.title.w, 190.0f * s}, kWhite, end ? tr("How does it end?") : tr(t.chapter().title));
    c.fill(L.box, storyDark(story));
    const std::array<ImU32, 2> colours{storyColour(story), story == 1 ? kGreen : kBlue};
    for (int i = 0; i < 2; ++i) {
        UiRect r = L.options[i];
        ImGui::PushID(i);
        if (c.hit("way", r) && c.ready) a.choose = i;
        ImGui::PopID();
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        if (c.hot && (moved.x != 0.0f || moved.y != 0.0f)) mark_ = i;
        r.y += (1.0f - c.up(i + 1)) * L.box.h;
        const float ring = 7.0f * s;
        if (mark_ == i) c.fill({r.x - ring, r.y - ring, r.w + 2.0f * ring, r.h + 2.0f * ring}, kAmber, 32.0f * s);
        c.fill(r, colours[static_cast<std::size_t>(i)], 26.0f * s);
        const float x = r.x + 32.0f * s, room = r.w - 64.0f * s;
        const auto k = static_cast<std::size_t>(i);
        if (end) {
            c.words(gui.display(44.0f * s), 44.0f * s, {x, r.y + 28.0f * s, room, r.h - 56.0f * s}, kWhite, tr(t.what().endings[k].choice));
            if ((m.progress.endings[static_cast<std::size_t>(story)] >> i & 1) != 0) star(c.dl, ImVec2(r.right() - 34.0f * s, r.bottom() - 34.0f * s), 15.0f * s, kAmber); // Seen
            continue;
        }
        const story::Option& o = t.chapter().options[k];
        const story::Bout& b = o.bouts.front();
        c.line(gui.display(42.0f * s), 42.0f * s, {x, r.y + 20.0f * s, room, 54.0f * s}, 0.0f, kWhite, tr(*o.label));
        c.line(gui.body(), 26.0f * s, {x, r.y + 82.0f * s, room, 36.0f * s}, 0.0f, kWhite, std::string(tr(story::someone(b.rival).name)) + "  ·  " + storyGame(t.chapter(), &b) + "  ·  " + storyLength(t.chapter(), &b));
        c.words(gui.body(), 24.0f * s, {x, r.y + 124.0f * s, room, 62.0f * s}, rgb(255, 209, 102), storySpecialLine(t.chapter(), o, 0));
    }
    if (c.keys.ok) a.choose = mark_;
    if (c.hit("back", L.back)) a.back = true;
    c.pill(L.back, c.hot ? kInk : kWhite, c.hot ? kWhite : kInk, gui.body(), 22.0f * s, c.keyed(tr("Back"), PadSymbol::B));
}

void StoryScreens::card(Canvas& c, const StoryPage& m, StoryActions& a) {
    const float s = c.s;
    const auto& gui = c.gui;
    const StoryCard card = storyCard(m.telling, m.progress, m.kept);
    const StoryCardLayout L = storyCardLayout(c.w, c.h, s, static_cast<int>(card.lines.size()));
    const float in = 34.0f * s;
    c.fill({0.0f, 0.0f, c.w, c.h}, withAlpha(kShade, 0.5f));
    c.fill(L.panel, kWhite, 28.0f * s);
    c.fill(L.head, storyColour(m.telling.story()), 28.0f * s, ImDrawFlags_RoundCornersTop);
    c.line(gui.body(), 25.0f * s, {L.head.x + in, L.head.y + 24.0f * s, L.head.w - 2.0f * in, 32.0f * s}, 0.0f, withAlpha(kWhite, 0.85f), card.above + "  ·  " + card.length);
    c.line(gui.display(58.0f * s), 58.0f * s, {L.head.x + in, L.head.y + 62.0f * s, L.head.w - 2.0f * in, 66.0f * s}, 0.0f, kWhite, card.title);
    const float row = L.words.h / static_cast<float>(card.lines.size());
    for (std::size_t i = 0; i < card.lines.size(); ++i) {
        const float y = L.words.y + row * static_cast<float>(i);
        c.dl->AddCircleFilled(ImVec2(L.words.x + 9.0f * s, y + row * 0.5f), 7.0f * s, storyColour(m.telling.story()));
        c.line(gui.bold(), 30.0f * s, {L.words.x + 32.0f * s, y, L.words.w - 32.0f * s, row}, 0.0f, kInk, card.lines[i]);
    }
    const auto box = [&](const UiRect& r, const char* label, const std::string& value, bool chalk) {
        c.fill(r, kPaper, 20.0f * s);
        c.line(gui.body(), 21.0f * s, {r.x + 20.0f * s, r.y + 10.0f * s, r.w - 40.0f * s, 30.0f * s}, 0.0f, kMuted, label);
        if (chalk) chalkCube(c.dl, ImVec2(r.x + 34.0f * s, r.y + 62.0f * s), 27.0f * s);
        const float shift = chalk ? 38.0f * s : 0.0f;
        c.line(gui.bold(), 28.0f * s, {r.x + 20.0f * s + shift, r.y + 44.0f * s, r.w - 40.0f * s - shift, 36.0f * s}, 0.0f, kInk, value);
    };
    const bool alone = card.from.empty();
    box(L.from, alone ? tr("Against") : card.goesOn ? tr("The score") : tr("Starts at"), alone ? std::string(tr("Alone")) : card.from, false);
    box(L.pays, tr("Prize"), card.pays ? std::to_string(store::kChapterChalk) : std::string(tr("Already paid")), card.pays);
    if ((c.hit("play", L.play) && c.ready) || c.keys.ok) a.start = true;
    c.pill(L.play, c.hot ? kOrange : kInk, kWhite, gui.bold(), 34.0f * s, c.keyed(card.goesOn ? tr("Go on with the match") : alone ? tr("Start") : tr("Start the match"), PadSymbol::A));
    if (c.hit("back", L.back)) a.back = true;
    c.pill(L.back, c.hot ? kInk : kWhite, c.hot ? kWhite : kInk, gui.body(), 22.0f * s, c.keyed(tr("Back"), PadSymbol::B));
}

void StoryScreens::ending(Canvas& c, const StoryPage& m, StoryActions& a) {
    const float s = c.s;
    const auto& gui = c.gui;
    const story::Telling& t = m.telling;
    const StoryEndLayout L = storyEndLayout(c.w, c.h, s);
    const ImU32 top = storyColour(t.story()), low = storyDark(t.story());
    c.dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(c.w, L.bar.y), top, top, low, low);
    const ImVec2 middle(L.person.x + L.person.w * 0.5f, L.person.y + L.person.h * 0.42f);
    const float in = std::max(0.0f, c.up(0));
    if (c.clock > 0.0) { // Balls of the set come down behind it all
        for (int i = 0; i < 16; ++i) {
            const double far = 0.5 + 0.5 * std::fmod(0.618 * i, 1.0), along = std::fmod(0.381966 * i + 0.03, 1.0), way = std::fmod(0.13 * i + c.page * 0.11 * far, 1.0);
            const float R = 26.0f * s * static_cast<float>(far);
            const ImVec2 at(c.w * static_cast<float>(along), -2.0f * R + (L.bar.y + 4.0f * R) * static_cast<float>(way));
            theme::ball(c.dl, gui.bold(), at, R, i % 15 + 1, top);
        }
        c.dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(c.w, L.bar.y), withAlpha(top, 0.45f), withAlpha(top, 0.45f), withAlpha(low, 0.7f), withAlpha(low, 0.7f));
    }
    c.dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(c.w, L.bar.y), true);
    c.dl->AddCircleFilled(middle, (L.person.h * 0.40f + 8.0f * s) * in, kWhite, 96);
    c.dl->AddCircleFilled(middle, L.person.h * 0.40f * in, top, 96);
    c.dl->PopClipRect();
    c.person(t.what().hero, L.person, false);
    c.line(gui.body(), 30.0f * s, L.above, 0.0f, withAlpha(kWhite, 0.85f), trf("{0}: finished", {tr(t.what().title)}));
    c.line(gui.display(70.0f * s), 70.0f * s, L.title, 0.0f, kWhite, tr(t.what().endings[static_cast<std::size_t>(t.place().ending)].title));
    if (m.prize) {
        CardMove move{};
        move.tilt = -2.0f + (c.clock > 0.0 ? 0.8f * static_cast<float>(std::sin(0.9 * c.clock)) : 0.0f);
        c.cards.draw(c.dl, gui, *m.prize, L.card, move);
        float y = L.prize.y;
        if (m.first) c.line(gui.body(), 25.0f * s, {L.prize.x, y, L.prize.w, 32.0f * s}, 0.0f, withAlpha(kWhite, 0.85f), tr("You won"));
        y += 44.0f * s;
        for (const std::string_view word : {t.what().prize, t.what().prizeTitle}) {
            const auto item = snooker::card::itemNamed(word);
            if (!item) continue;
            y += c.words(gui.bold(), 32.0f * s, {L.prize.x, y, L.prize.w, 84.0f * s}, kWhite, snooker::card::itemName(item->first, item->second));
            c.line(gui.body(), 23.0f * s, {L.prize.x, y, L.prize.w, 32.0f * s}, 0.0f, withAlpha(kWhite, 0.85f), snooker::card::partName(item->first));
            y += 50.0f * s;
        }
    }
    c.fill(L.bar, kWhite);
    if ((c.hit("all", L.all) && c.ready) || c.keys.ok) a.next = true;
    c.pill(L.all, c.hot ? kOrange : kInk, kWhite, gui.bold(), 28.0f * s, c.keyed(tr("All stories"), PadSymbol::A));
    const bool key = ImGui::IsKeyPressed(ImGuiKey_O, false) || ImGui::IsKeyPressed(kPadX, false);
    if ((c.hit("other", L.other) || key) && c.ready) a.other = true;
    c.pill(L.other, c.hot ? kPaperHover : kPaper, kInk, gui.bold(), 28.0f * s, c.keyed(tr("The other ending"), PadSymbol::X));
}

} // namespace snooker::ui
