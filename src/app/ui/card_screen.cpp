// "My card": the player's card on show, its five parts below, and the name on it.
#include "app/card/rank_art.hpp"
#include "app/ui/menus.hpp"

#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/card_view.hpp"
#include "app/ui/rank_view.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

namespace {

constexpr double kTurnTime = 0.35; // s to turn the card over

// The whole window under the panels, for a card at a match. Nothing on it can be pressed.
bool beginCardLayer(const char* id) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    return ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollWithMouse |
                                         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs);
}
void endCardLayer() {
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// Behind the card: blue, or the colour of the rank where the card shows it.
ImU32 stageLight(const CardFace& f) {
    if (!f.rank || (f.look[0] != card::itemIndex(card::Part::Frame, "rank") && f.look[1] != card::itemIndex(card::Part::Background, "rank"))) return rgb(34, 52, 140, 150);
    const card::Rgb c = card::coloursOf(f.rank->tier).mid;
    return rgb(c.r, c.g, c.b, 120);
}

} // namespace

void cardItemPicture(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, card::Part part, int item, const UiRect& p) {
    const float s = gui.scale();
    if (part == card::Part::Title) {
        dl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.right(), p.bottom()), kInk, 12.0f * s);
        const std::string words = card::itemName(part, item);
        const float room = p.w - 20.0f * s;
        float size = 25.0f * s;
        while (size > 14.0f * s && paragraphHeight(gui.bold(), size, room, words.c_str()) > p.h - 14.0f * s) size -= 0.5f * s;
        const float h = paragraphHeight(gui.bold(), size, room, words.c_str());
        theme::paragraph(dl, gui.bold(), size, ImVec2(p.x + 10.0f * s, p.y + 0.5f * (p.h - h)), room, card::isSkill(item) ? rgb(255, 209, 102) : kWhite, words.c_str());
    } else if (part == card::Part::Entrance) {
        entranceSign(dl, item, p);
    } else if (const unsigned int t = cards.small(part, item); t != 0) {
        const bool ball = part == card::Part::Ball, frame = part == card::Part::Frame; // Its corner, large
        const float pw = ball ? p.h : p.h * card::kWide / card::kHigh, px = p.x + 0.5f * (p.w - pw);
        dl->AddImageRounded(static_cast<ImTextureID>(t), ImVec2(px, p.y), ImVec2(px + pw, p.bottom()), ImVec2(0, 0), frame ? ImVec2(0.42f, 0.42f) : ImVec2(1, 1), kWhite, ball || frame ? 0.0f : 9.0f * s);
        if (const int n = ball ? card::ballNumber(item) : 0; n > 0)
            theme::text(dl, gui.display(24.0f * s), (n > 9 ? 20.0f : 25.0f) * s, ImVec2(px + 0.5f * pw, p.y + 0.49f * p.h), 0.5f, kInk, std::to_string(n).c_str());
    }
}

void Menus::openCard(bool turned) {
    typing_ = Typing::None;
    cardScroll_ = 0.0f, cardScrollTo_ = -1.0f;
    cardTurned_ = turned ? 1.0f : 0.0f, cardBack_ = turned;
    cardPlay_ = -1.0;
}

MenuActions Menus::drawCard(const CardScreen& m, CardChoice& shown, std::string& name, CardView& cards, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale(), w = io.DisplaySize.x;
    const bool pad = gui.pad().has_value();
    const auto itemCount = [&] { return static_cast<int>(card::itemsOf(shown.part).size()); };

    const auto put = [&](int item) {
        if (item == shown.item) return;
        card::Look look = m.mine;
        if (chooseCardItem(m.holdings, look, shown, item)) a.card = look;
        if (shown.part == card::Part::Entrance) cardPlay_ = 0.0; // Seen at once
    };
    const auto part = [&](int p) {
        if (p < 0 || p >= card::kParts || p == static_cast<int>(shown.part)) return;
        chooseCardPart(m.holdings, m.mine, shown, static_cast<card::Part>(p));
        cardScrollTo_ = -1.0f;
    };
    const auto rename = [&] {
        typing_ = Typing::Name;
        nameBefore_ = name;
        cardBack_ = false;
    };
    const auto nameDone = [&] {
        name = net::cleanName(name);
        a.settingsChanged = name != nameBefore_;
        typing_ = Typing::None;
    };

    bool turn = false, play = false, write = false, buy = false;
    const bool writing = typing_ == Typing::Name;
    if (!covered_) {
        const MenuKeys k = menuKeys();
        if (writing) {
            if (writeName(name, k, pad)) nameDone();
        } else {
            put(shown.item + k.right);
            part(static_cast<int>(shown.part) + k.down);
            write = k.ok;
            turn = ImGui::IsKeyPressed(ImGuiKey_T, false) || ImGui::IsKeyPressed(kPadX, false);
            play = ImGui::IsKeyPressed(ImGuiKey_E, false) || ImGui::IsKeyPressed(kPadY, false);
            buy = ImGui::IsKeyPressed(ImGuiKey_S, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false);
        }
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##card", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        CardLayout L = cardLayout(w, io.DisplaySize.y, s, itemCount(), cardScroll_);
        const auto hit = [](const char* id, const UiRect& r) {
            ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
            return ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
        };
        const auto fill = [dl](const UiRect& r, ImU32 col, float rounding) { dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding); };
        const auto pill = [&](const UiRect& r, ImU32 bg, ImU32 fg, ImFont* font, float size, const std::string& label) {
            fill(r, bg, r.h * 0.5f);
            theme::text(dl, font, fitSize(font, size, r.w - 28.0f * s, label.c_str()), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, fg, label.c_str());
        };
        const auto keyed = [&](const char* label, PadSymbol symbol) { return keyLabel(label, pad, gui.pad() ? padText(symbol, *gui.pad()) : std::string{}); };

        // The presses first, so that everything below shows what they did
        if (hit("home", L.home)) a.mainMenu = true;
        const bool homeHot = ImGui::IsItemHovered();
        if (hit("rename", L.rename)) write = true;
        const bool renameHot = ImGui::IsItemHovered();
        if (hit("turn", L.turnOver)) turn = true;
        const bool turnHot = ImGui::IsItemHovered();
        if (hit("entrance", L.entrance)) play = true;
        const bool playHot = ImGui::IsItemHovered();
        if (hit("thecard", L.card)) turn = true;
        if (hit("store", L.store)) buy = true;
        const bool buyHot = ImGui::IsItemHovered();
        for (int p = 0; p < card::kParts; ++p) {
            ImGui::PushID(p);
            if (hit("part", L.parts[static_cast<std::size_t>(p)])) part(p);
            ImGui::PopID();
        }
        L = cardLayout(w, io.DisplaySize.y, s, itemCount(), cardScroll_); // Another part has another number of items
        int hotItem = -1;
        for (int i = 0; i < itemCount(); ++i) {
            const UiRect& r = L.strip[static_cast<std::size_t>(i)];
            if (r.right() <= 0.0f || r.x >= w) continue;
            ImGui::PushID(i);
            if (hit("item", r)) put(i);
            if (ImGui::IsItemHovered()) hotItem = i;
            ImGui::PopID();
        }

        if (writing && typing_ == Typing::Name && (write || a.mainMenu || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) nameDone();
        else if (write) rename();
        if (turn) {
            cardBack_ = !cardBack_;
            cardPlay_ = -1.0;
        }
        if (play) {
            cardBack_ = false;
            cardPlay_ = 0.0;
        }
        if (typing_ == Typing::Name) cardPlay_ = -1.0;
        else if (buy && cardItem(m.holdings, m.mine, shown.part, shown.item).sold) a.store = true;

        // The strip follows the marker, or the wheel
        if (shown != cardWas_ || cardScrollTo_ < 0.0f) cardScrollTo_ = cardScrollTo(shown.item, itemCount(), std::max(0.0f, cardScrollTo_), w, s);
        cardWas_ = shown;
        if (!covered_ && io.MouseWheel != 0.0f) cardScrollTo_ -= io.MouseWheel * 190.0f * s;
        cardScrollTo_ = std::clamp(cardScrollTo_, 0.0f, cardMaxScroll(itemCount(), w, s));
        cardScroll_ += (cardScrollTo_ - cardScroll_) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(cardScrollTo_ - cardScroll_) < 0.5f) cardScroll_ = cardScrollTo_;
        L = cardLayout(w, io.DisplaySize.y, s, itemCount(), cardScroll_);
        const float step = io.DeltaTime / static_cast<float>(kTurnTime);
        cardTurned_ = std::clamp(cardTurned_ + (cardBack_ ? step : -step), 0.0f, 1.0f);

        // The stage and the card
        CardFace face{};
        face.look = cardShown(m.holdings, a.card.value_or(m.mine), shown);
        face.cue = m.cue;
        face.name = typing_ == Typing::Name ? name : m.name;
        face.caret = typing_ == Typing::Name && std::fmod(ImGui::GetTime(), 1.0) < 0.6;
        face.figures = m.figures;
        face.sides = m.sides;
        face.rank = m.rank;
        face.time = m.time;
        fill(L.stage, rgb(14, 16, 28), 0.0f);
        dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(w, L.stage.bottom()), true);
        softLight(dl, ImVec2(w * 0.5f, L.card.y + L.card.h * 0.5f), w * 0.46f, L.stage.h * 0.72f, stageLight(face));
        CardMove move{};
        card::Extras extras{};
        if (cardPlay_ >= 0.0) {
            cardPlay_ += static_cast<double>(io.DeltaTime);
            if (cardPlay_ >= card::kEntrance) cardPlay_ = -1.0;
            else {
                move.pose = card::entrancePose(face.look[4], cardPlay_);
                extras = card::entranceExtras(face.look[4], cardPlay_);
            }
        }
        move.extras = extras.list();
        move.turned = cardTurned_ * cardTurned_ * (3.0f - 2.0f * cardTurned_);
        cards.draw(dl, gui, face, L.card, move);
        dl->PopClipRect();

        const char* title = tr("Player card");
        theme::text(dl, gui.display(66.0f * s), 66.0f * s, ImVec2(44.0f * s, 58.0f * s), 0.0f, kWhite, title);
        pill(L.home, homeHot ? kInk : kWhite, homeHot ? kWhite : kInk, gui.body(), 23.0f * s, keyed(m.goesBack ? tr("Back") : tr("Home"), PadSymbol::B));
        const auto quiet = [&](const UiRect& r, bool hot, const std::string& label) { pill(r, withAlpha(kWhite, hot ? 0.34f : 0.18f), kWhite, gui.bold(), 25.0f * s, label); };
        if (typing_ == Typing::Name) pill(L.rename, kAmber, kInk, gui.bold(), 25.0f * s, keyed(tr("Name done  (Enter)"), PadSymbol::A));
        else quiet(L.rename, renameHot, keyed(tr("Change name  (Enter)"), PadSymbol::A));
        quiet(L.turnOver, turnHot, keyed(tr("Turn over  (T)"), PadSymbol::X));
        quiet(L.entrance, playHot, keyed(tr("Play entrance  (E)"), PadSymbol::Y));
        if (typing_ == Typing::Name && pad) {
            const std::string how = trf("{0}: change the letter    {1}: next, back    {2}: done", {padText(PadSymbol::DpadUpDown, *gui.pad()), padText(PadSymbol::DpadSides, *gui.pad()), padText(PadSymbol::A, *gui.pad())});
            chip(dl, gui.body(), 22.0f * s, ImVec2(w * 0.5f, L.stage.bottom() - 30.0f * s), 0.5f, kAmber, kInk, how.c_str());
        }

        // The bar
        fill(L.bar, kWhite, 0.0f);
        for (int p = 0; p < card::kParts; ++p) {
            const bool on = static_cast<int>(shown.part) == p;
            pill(L.parts[static_cast<std::size_t>(p)], on ? kBlue : kPaper, on ? kWhite : kInk, gui.body(), 24.0f * s, card::partName(static_cast<card::Part>(p)));
        }
        const card::Look mine = a.card.value_or(m.mine);
        const CardItemView v = cardItem(m.holdings, mine, shown.part, shown.item);
        if (v.sold) pill(L.store, buyHot ? kOrange : kInk, kWhite, gui.bold(), 23.0f * s, keyed(tr("In the store  (S)"), PadSymbol::R1));
        else if (const std::string& note = v.rule.empty() ? v.how : v.rule; !note.empty()) {
            float size = 22.0f * s;
            while (size > 13.0f * s && paragraphHeight(gui.body(), size, L.note.w, note.c_str()) > L.note.h) size -= 0.5f * s;
            theme::paragraph(dl, gui.body(), size, ImVec2(L.note.x, L.note.y + 0.5f * (L.note.h - paragraphHeight(gui.body(), size, L.note.w, note.c_str()))), L.note.w, kMuted, note.c_str());
        }
        for (int i = 0; i < itemCount(); ++i) {
            const UiRect& r = L.strip[static_cast<std::size_t>(i)];
            if (r.right() <= 0.0f || r.x >= w) continue;
            const CardItemView c = cardItem(m.holdings, mine, shown.part, i);
            const float round = 22.0f * s, x = r.x + 14.0f * s, room = r.w - 28.0f * s;
            fill(r, i == hotItem && i != shown.item ? kPaperHover : kPaper, round);
            if (i == shown.item) dl->AddRect(ImVec2(r.x - 1.0f * s, r.y - 1.0f * s), ImVec2(r.right() + 1.0f * s, r.bottom() + 1.0f * s), kBlue, round, 0, 5.0f * s);

            const float pictureH = shown.part == card::Part::Title ? 104.0f * s : 88.0f * s;
            const UiRect p{x, r.y + 13.0f * s, room, pictureH};
            cardItemPicture(dl, gui, cards, shown.part, i, p);
            if (shown.part != card::Part::Title)
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 21.0f * s, room, c.name.c_str()), ImVec2(x, r.y + 116.0f * s), 0.0f, kInk, c.name.c_str());
            const std::string note = c.inUse ? std::string(tr("In use")) : c.how.empty() ? std::string(tr("Yours")) : c.how;
            theme::text(dl, gui.body(), fitSize(gui.body(), 18.0f * s, room, note.c_str()), ImVec2(x, r.y + 140.0f * s), 0.0f, c.inUse ? kGreen : kMuted, note.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return a;
}

// ------------------------------------------------------------------------------------------- at a match
void Menus::drawEntrance(const EntranceScreen& m, CardView& cards, const ImGuiRaylibBackend& gui) {
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale(), w = io.DisplaySize.x, h = io.DisplaySize.y;
    const EntranceLayout L = entranceLayout(w, h, s, m.theirs != nullptr);
    const float u = L.mine.w / (m.theirs != nullptr ? 710.0f : 800.0f); // The page's own scale
    const auto fade = [&](double from, double length) { return static_cast<float>(std::clamp((m.t - from) / length, 0.0, 1.0)); };
    const float leave = 1.0f - fade(card::kEntrance - 0.3, 0.3);
    if (beginCardLayer("##entrance")) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, rgb(5, 6, 13, static_cast<int>(168.0f * std::min(fade(0.0, 0.25), leave))));
        const auto show = [&](const CardFace& face, const UiRect& place, float tilt, int key) {
            const card::Extras extras = card::entranceExtras(face.look[4], m.t);
            CardMove move{};
            move.pose = card::entrancePose(face.look[4], m.t);
            move.pose.alpha *= leave;
            move.extras = extras.list();
            move.tilt = tilt;
            cards.draw(dl, gui, face, place, move, key);
        };
        show(m.mine, L.mine, -2.0f, 0);
        const float in = std::min(fade(0.5, 0.4), leave);
        ImFont* big = gui.display(74.0f * u);
        if (m.theirs != nullptr) {
            show(*m.theirs, L.theirs, 2.0f, 1);
            theme::text(dl, big, 78.0f * u, ImVec2(L.vs.x + L.vs.w * 0.5f, L.vs.y + L.vs.h * 0.5f), 0.5f, withAlpha(kAmber, in), tr("vs"));
        } else {
            theme::text(dl, gui.display(64.0f * u), 64.0f * u, ImVec2(L.vs.x, L.vs.y + 38.0f * u), 0.0f, withAlpha(kAmber, in), tr("vs"));
            theme::text(dl, big, fitSize(big, 74.0f * u, L.vs.w, m.name.c_str()), ImVec2(L.vs.x, L.vs.y + 128.0f * u), 0.0f, withAlpha(kWhite, in), m.name.c_str());
            if (m.rank) rankEmblem(dl, gui, cards, *m.rank, ImVec2(L.vs.x + 0.72f * L.vs.w, L.vs.y - 40.0f * u), 300.0f * u, m.mine.time, {.alpha = in});
            theme::paragraph(dl, gui.body(), 28.0f * u, ImVec2(L.vs.x, L.vs.y + 184.0f * u), L.vs.w, withAlpha(rgb(232, 222, 200), in), m.line.c_str());
        }
        theme::text(dl, gui.body(), fitSize(gui.body(), 26.0f * u, L.words.w, m.words.c_str()), ImVec2(L.words.x, L.words.y + L.words.h * 0.5f), 0.0f, withAlpha(kWhite, in), m.words.c_str());

        const std::string label = keyLabel(tr("Skip  (Space)"), gui.pad().has_value(), gui.pad() ? padText(PadSymbol::A, *gui.pad()) : std::string{});
        dl->AddRectFilled(ImVec2(L.skip.x, L.skip.y), ImVec2(L.skip.right(), L.skip.bottom()), withAlpha(kWhite, leave), L.skip.h * 0.5f);
        theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, L.skip.w - 28.0f * s, label.c_str()), ImVec2(L.skip.x + L.skip.w * 0.5f, L.skip.y + L.skip.h * 0.5f), 0.5f, withAlpha(kInk, leave), label.c_str());
    }
    endCardLayer();
}

void Menus::drawWinCard(const CardFace& face, double t, float panelWidth, CardView& cards, const ImGuiRaylibBackend& gui) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const WinLayout L = winLayout(size.x, size.y, gui.scale(), panelWidth);
    if (beginCardLayer("##wincard")) {
        const card::Extras extras = card::winExtras(face.look[4], t);
        CardMove move{};
        move.pose = card::winPose(face.look[4], t);
        move.extras = extras.list();
        move.tilt = -2.0f;
        move.glow = 0.8f;
        cards.draw(ImGui::GetWindowDrawList(), gui, face, L.card, move);
    }
    endCardLayer();
}

} // namespace snooker::ui
