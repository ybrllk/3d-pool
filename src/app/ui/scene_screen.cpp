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
} // namespace

void StoryScreens::scene(Canvas& c, const StoryPage& m, StoryActions& a) {
    const float s = c.s;
    const auto& gui = c.gui;
    const SceneLayout L = sceneLayout(c.w, c.h, s);
    const auto& lines = *m.telling.lines();
    const int at = m.telling.place().line;
    const story::Line& said = lines[static_cast<std::size_t>(at)];
    const StoryStage stage = storyStage(m.telling.what(), lines, at);
    const bool told = said.who == story::Who::Nobody;
    c.fill(L.stage, withAlpha(kShade, 0.42f));
    c.dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(c.w, L.stage.bottom()), true);
    c.person(stage.left, L.left, false, told || stage.leftSpeaks ? 1.0f : 0.5f);
    c.person(stage.right, L.right, true, told || stage.rightSpeaks ? 1.0f : 0.5f);
    c.dl->PopClipRect();
    c.fill(L.box, kWhite);
    if (!told) {
        const char* name = tr(story::someone(said.who).name);
        const float w = std::min(L.name.w, textWidth(gui.bold(), 27.0f * s, name) + 56.0f * s), x = stage.rightSpeaks ? c.w - L.name.x - w : L.name.x;
        c.pill({x, L.name.y, w, L.name.h}, stage.rightSpeaks && stage.right == m.telling.what().hero ? storyColour(m.telling.story()) : kInk, kWhite, gui.bold(), 27.0f * s, name);
    }
    c.words(gui.body(), kSceneWords * s, L.words, told ? kMuted : kInk, tr(said.says));

    const std::string next = gui.pad() ? padText(PadSymbol::A, *gui.pad()) + "  " + tr("Press: next") : std::string(tr("Space: next"));
    c.line(gui.body(), 22.0f * s, L.hint, 0.0f, kMuted, next + "   ·   " + tr("Hold: skip the scene"));
    c.pill(L.count, kPaper, kInk, gui.body(), 21.0f * s, std::to_string(at + 1) + " / " + std::to_string(lines.size()));
    if (const float held = static_cast<float>(std::clamp((turning_.held() - 0.25) / 0.75, 0.0, 1.0)); held > 0.0f) c.fill({0.0f, L.box.y, c.w * held, 8.0f * s}, kOrange); // About to skip
    if (c.hit("back", L.back)) a.back = true;
    c.pill(L.back, c.hot ? kInk : kWhite, c.hot ? kWhite : kInk, gui.body(), 22.0f * s, c.keyed(tr("Back"), PadSymbol::B));
}

void StoryScreens::choice(Canvas& c, const StoryPage& m, StoryActions& a) {
    const float s = c.s;
    const auto& gui = c.gui;
    const SceneLayout L = sceneLayout(c.w, c.h, s);
    const story::Telling& t = m.telling;
    const bool end = t.page() == Page::EndChoice;
    const int story = t.story();
    if (c.keys.right != 0) mark_ = c.keys.right > 0 ? 1 : 0;
    c.fill(L.stage, withAlpha(kShade, 0.42f));
    c.person(t.what().hero, L.right, true);
    c.words(gui.display(76.0f * s), 76.0f * s, {L.title.x, L.title.y, L.title.w, 190.0f * s}, kWhite, end ? tr("How does it end?") : tr(t.chapter().title));
    c.fill(L.box, kWhite);
    const std::array<ImU32, 2> colours{storyColour(story), story == 1 ? kGreen : kBlue};
    for (int i = 0; i < 2; ++i) {
        const UiRect& r = L.options[i];
        ImGui::PushID(i);
        if (c.hit("way", r) && c.ready) a.choose = i;
        ImGui::PopID();
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        if (c.hot && (moved.x != 0.0f || moved.y != 0.0f)) mark_ = i;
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
    c.person(t.what().hero, L.person, false);
    c.line(gui.body(), 30.0f * s, L.above, 0.0f, withAlpha(kWhite, 0.85f), trf("{0}: finished", {tr(t.what().title)}));
    c.line(gui.display(70.0f * s), 70.0f * s, L.title, 0.0f, kWhite, tr(t.what().endings[static_cast<std::size_t>(t.place().ending)].title));
    if (m.prize) {
        CardMove move{};
        move.tilt = -2.0f;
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
