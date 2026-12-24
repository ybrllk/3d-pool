// The Store: one item on show, the strip it comes from, and the small window before Chalk is spent.
// The scene behind this window draws a cue or the table.
#include "app/ui/menus.hpp"

#include "app/cues/cue_shape.hpp"
#include "app/text/strings.hpp"
#include "app/ui/card_view.hpp"
#include "app/ui/cues_model.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using items::How;
using text::tr;
using text::trf;

namespace {

constexpr ImU32 kGoldPaper = rgb(255, 240, 208), kGoldPaperHover = rgb(255, 230, 180);

// A coin and its number, `x` at the left. Returns the width.
float price(ImDrawList* dl, const ImGuiRaylibBackend& gui, ImFont* font, How coin, const std::string& amount, ImVec2 left, float size, ImU32 col, bool draw = true) {
    const float d = size * 1.05f, gap = size * 0.34f;
    if (draw) {
        const ImVec2 c(left.x + d * 0.5f, left.y);
        if (coin == How::Gold) goldenEight(dl, gui.ballDigits(), c, d * 0.5f);
        else chalkCube(dl, c, d * 0.92f);
        theme::text(dl, font, size, ImVec2(left.x + d + gap, left.y), 0.0f, col, amount.c_str());
    }
    return d + gap + textWidth(font, size, amount.c_str());
}

void swatch(ImDrawList* dl, const career::ClothLook& cloth, const UiRect& r, float s) {
    const ImU32 col = rgb(cloth.swatch.r, cloth.swatch.g, cloth.swatch.b);
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), kInk, 12.0f * s); // A small table from above
    const float rail = 7.0f * s, pocket = 6.5f * s;
    dl->AddRectFilled(ImVec2(r.x + rail, r.y + rail), ImVec2(r.right() - rail, r.bottom() - rail), col, 3.0f * s);
    const ImVec2 mid(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    for (const float x : {r.x + rail, mid.x, r.right() - rail})
        for (const float y : {r.y + rail, r.bottom() - rail}) dl->AddCircleFilled(ImVec2(x, y), pocket, kInk);
    if (cloth.eight)
        for (const float side : {-1.0f, 1.0f}) dl->AddCircle(ImVec2(mid.x + side * 8.0f * s, mid.y), 8.0f * s, withAlpha(kWhite, 0.45f), 0, 2.5f * s);
}

} // namespace

void Menus::openStore() {
    storeScroll_ = 0.0f, storeScrollTo_ = -1.0f;
    storePlay_ = -1.0;
    storeAsk_.reset();
}

MenuActions Menus::drawStore(const StoreScreen& m, StoreChoice& shown, CardView& cards, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale(), w = io.DisplaySize.x, h = io.DisplaySize.y;
    const bool pad = gui.pad().has_value();
    const bool asking = storeAsk_.has_value(); // The press that opens the small window can not answer it
    const StoreChoice before = shown;
    bool buy = false, look = false, all = false;
    MenuKeys keys{};
    if (!covered_) keys = menuKeys();
    if (!covered_ && !asking) {
        const bool back = ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Tab, false));
        if (back) stepStoreTab(shown, -1);
        else if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_Tab, false)) stepStoreTab(shown, 1);
        stepStoreItem(shown, keys.right);
        stepStorePart(shown, keys.down);
        buy = keys.ok;
        look = ImGui::IsKeyPressed(ImGuiKey_T, false) || ImGui::IsKeyPressed(kPadX, false);
        all = ImGui::IsKeyPressed(ImGuiKey_A, false) || ImGui::IsKeyPressed(kPadY, false);
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##store", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const auto count = [&] { return static_cast<int>(storeStrip(shown.tab, shown.part).size()); };
        const auto layout = [&] { return storeLayout(w, h, s, shown.tab, count(), storeScroll_); };
        StoreLayout L = layout();
        bool hot = false;
        const auto hit = [&](const char* id, const UiRect& r) {
            hot = false;
            if (asking) return false;
            ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
            const bool pressed = ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
            hot = ImGui::IsItemHovered();
            return pressed;
        };
        const auto fill = [dl](const UiRect& r, ImU32 col, float rounding) { dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding); };
        const auto pill = [&](const UiRect& r, ImU32 bg, ImU32 fg, ImFont* font, float size, const std::string& label) {
            fill(r, bg, r.h * 0.5f);
            theme::text(dl, font, fitSize(font, size, r.w - 28.0f * s, label.c_str()), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, fg, label.c_str());
        };
        const auto keyed = [&](const char* label, PadSymbol symbol) { return keyLabel(label, pad, gui.pad() ? padText(symbol, *gui.pad()) : std::string{}); };

        // The presses first, so that everything below shows what they did
        if (hit("home", L.home)) a.mainMenu = true;
        const bool homeHot = hot;
        for (int t = 0; t < kStoreTabs; ++t) {
            ImGui::PushID(t);
            if (hit("tab", L.tabs[static_cast<std::size_t>(t)]) && static_cast<int>(shown.tab) != t) shown = {static_cast<StoreTab>(t), 0, 0};
            ImGui::PopID();
        }
        for (int p = 0; p < static_cast<int>(L.parts.size()) && shown.tab == before.tab; ++p) {
            ImGui::PushID(p);
            if (hit("part", L.parts[static_cast<std::size_t>(p)])) stepStorePart(shown, p - shown.part);
            ImGui::PopID();
        }
        if (hit("prev", L.prev)) stepStoreItem(shown, -1);
        const bool prevHot = hot;
        if (hit("next", L.next)) stepStoreItem(shown, 1);
        const bool nextHot = hot;
        L = layout(); // Another tab has other pieces
        int hotCard = -1;
        for (int i = 0; i < count(); ++i) {
            const UiRect& r = L.strip[static_cast<std::size_t>(i)];
            if (r.right() <= 0.0f || r.x >= w) continue;
            ImGui::PushID(i);
            if (hit("item", r)) shown.item = i;
            if (hot) hotCard = i;
            ImGui::PopID();
        }
        if (hit("buy", L.buy)) buy = true;
        const bool buyHot = hot;
        if (hit("look", L.look)) look = true;
        const bool lookHot = hot;
        if (hit("all", L.all)) all = true;
        const bool allHot = hot;

        const StoreView v = storeView(m.holdings, m.used, shown);
        const bool forChalk = v.price > 0 && v.coin == How::Chalk, allForChalk = !v.all.parts.empty() && v.all.coin == How::Chalk;
        if (buy && v.owned && !v.inUse) a.useGood = true;
        else if (buy && forChalk) storeAsk_ = storeAsk(shown, false);
        else if (all && allForChalk) storeAsk_ = storeAsk(shown, true);
        else if (all && v.all.parts.empty() && v.canAll) a.useAllCues = true;
        else if (look && (shown.tab == StoreTab::Card || m.canTry)) a.tryGood = true;

        // The strip follows the marker, or the wheel
        const bool moved = shown != before;
        if (shown.tab != before.tab || (shown.part != before.part && shown.tab != StoreTab::Cues)) storeScrollTo_ = -1.0f;
        if (moved || storeScrollTo_ < 0.0f) storeScrollTo_ = storeScrollTo(shown.item, count(), std::max(0.0f, storeScrollTo_), w, s);
        if (!covered_ && !asking && io.MouseWheel != 0.0f) storeScrollTo_ -= io.MouseWheel * 254.0f * s;
        storeScrollTo_ = std::clamp(storeScrollTo_, 0.0f, storeMaxScroll(count(), w, s));
        storeScroll_ += (storeScrollTo_ - storeScroll_) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(storeScrollTo_ - storeScroll_) < 0.5f) storeScroll_ = storeScrollTo_;
        L = layout();
        const bool entrance = shown.tab == StoreTab::Card && static_cast<card::Part>(shown.part) == card::Part::Entrance;
        if (moved) storePlay_ = entrance ? 0.0 : -1.0; // Seen at once

        // ------------------------------------------------------------------------- the stage
        if (shown.tab == StoreTab::Card || shown.tab == StoreTab::Sets) {
            fill(L.stage, rgb(14, 16, 28), 0.0f);
            dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(w, L.stage.bottom()), true);
            softLight(dl, ImVec2(w * 0.56f, L.stage.h * 0.5f), w * 0.5f, L.stage.h * 0.85f, v.premium ? rgb(108, 28, 62, 150) : rgb(34, 52, 140, 150));
            CardFace face = *m.face;
            CardMove move{};
            card::Extras extras{};
            if (shown.tab == StoreTab::Card) face.look[static_cast<std::size_t>(shown.part)] = storeNumber(shown);
            else {
                const store::Set& set = store::sets()[static_cast<std::size_t>(storeNumber(shown))];
                face.cue.style = set.style;
                for (int p = 0; p < card::kParts; ++p)
                    for (const items::Thing& t : set.offer.parts)
                        if (card::thing(static_cast<card::Part>(p), 0).kind == t.kind) face.look[static_cast<std::size_t>(p)] = card::itemIndex(static_cast<card::Part>(p), t.id);
                for (int t = 0; t < cues::kTypes; ++t) {
                    const auto type = static_cast<cues::Type>(t);
                    const UiRect& r = L.cues[static_cast<std::size_t>(t)];
                    const unsigned int picture = cards.cue({set.style, type});
                    if (picture == 0) continue;
                    const float len = r.w * static_cast<float>(cues::length(type) / cues::length(cues::Type::Play)), thick = std::max(len / 32.0f, 1.0f);
                    const float tilt = -5.0f * 3.14159265f / 180.0f, c = std::cos(tilt), n = std::sin(tilt);
                    const ImVec2 butt(r.right(), r.y + r.h * 0.5f + r.w * 0.5f * n); // The handles stand in a line
                    const auto put = [&](float along, float across, float down) { return ImVec2(butt.x + along * c - across * n, butt.y + along * n + across * c + down); };
                    for (const bool shadow : {true, false}) {
                        const float down = shadow ? 7.0f * s : 0.0f;
                        dl->AddImageQuad(static_cast<ImTextureID>(picture), put(-len, -thick * 0.5f, down), put(0.0f, -thick * 0.5f, down), put(0.0f, thick * 0.5f, down), put(-len, thick * 0.5f, down),
                                         ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), shadow ? withAlpha(rgb(0, 0, 0), 0.35f) : kWhite);
                    }
                }
            }
            if (storePlay_ >= 0.0) {
                storePlay_ += static_cast<double>(io.DeltaTime);
                if (storePlay_ >= card::kEntrance) storePlay_ = -1.0;
                else {
                    move.pose = card::entrancePose(face.look[4], storePlay_);
                    extras = card::entranceExtras(face.look[4], storePlay_);
                }
            }
            move.extras = extras.list();
            move.tilt = 2.0f;
            cards.draw(dl, gui, face, L.card, move);
            dl->PopClipRect();
        } else if (shown.tab == StoreTab::Tables) { // So that the words can be read
            dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(w, L.name.bottom() + 90.0f * s), rgb(8, 9, 16, 225), rgb(8, 9, 16, 225), rgb(8, 9, 16, 0), rgb(8, 9, 16, 0));
        }

        ImFont* title = gui.display(52.0f * s);
        theme::text(dl, title, fitSize(title, 52.0f * s, L.title.w, tr("Store")), ImVec2(L.title.x, L.title.y + L.title.h * 0.5f), 0.0f, kWhite, tr("Store"));
        for (int t = 0; t < kStoreTabs; ++t) {
            const bool on = static_cast<int>(shown.tab) == t;
            pill(L.tabs[static_cast<std::size_t>(t)], on ? kWhite : withAlpha(kWhite, 0.18f), on ? kInk : kWhite, gui.body(), 23.0f * s, storeTabName(static_cast<StoreTab>(t)));
        }
        if (pad) {
            const float y = L.title.y + L.title.h * 0.5f;
            theme::text(dl, gui.body(), 24.0f * s, ImVec2(L.tabs.front().x - 6.0f * s, y), 1.0f, kWhite, padText(PadSymbol::L1, *gui.pad()).c_str());
            theme::text(dl, gui.body(), 24.0f * s, ImVec2(L.tabs.back().right() + 6.0f * s, y), 0.0f, kWhite, padText(PadSymbol::R1, *gui.pad()).c_str());
        }
        fill(L.chalk, withAlpha(kInk, 0.75f), L.chalk.h * 0.5f);
        {
            const std::string sum = thousands(m.chalk);
            float size = 25.0f * s;
            while (size > 12.0f * s && price(dl, gui, gui.bold(), How::Chalk, sum, {}, size, kWhite, false) > L.chalk.w - 30.0f * s) size -= 0.5f * s;
            const float across = price(dl, gui, gui.bold(), How::Chalk, sum, {}, size, kWhite, false);
            price(dl, gui, gui.bold(), How::Chalk, sum, ImVec2(L.chalk.x + 0.5f * (L.chalk.w - across), L.chalk.y + 0.5f * L.chalk.h), size, kWhite);
        }
        pill(L.home, homeHot ? kInk : kWhite, homeHot ? kWhite : kInk, gui.body(), 23.0f * s, keyed(m.goesBack ? tr("Back") : tr("Home"), PadSymbol::B));
        const auto arrow = [&](const UiRect& r, bool over, float way, bool more) {
            const float f = more ? 1.0f : 0.35f;
            fill(r, withAlpha(kWhite, (over && more ? 0.34f : 0.16f) * f), r.h * 0.5f);
            const ImVec2 c(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
            const float d = r.h * 0.14f;
            const ImVec2 p[3] = {{c.x - way * d * 0.7f, c.y - d * 1.4f}, {c.x + way * d * 0.7f, c.y}, {c.x - way * d * 0.7f, c.y + d * 1.4f}};
            dl->AddPolyline(p, 3, withAlpha(kWhite, f), 0, 4.0f * s);
        };
        arrow(L.prev, prevHot, -1.0f, shown.item > 0);
        arrow(L.next, nextHot, 1.0f, shown.item < count() - 1);

        ImFont* big = gui.display(76.0f * s);
        theme::text(dl, big, fitSize(big, 76.0f * s, L.name.w, v.name.c_str()), ImVec2(L.name.x, L.name.y + L.name.h * 0.5f), 0.0f, kWhite, v.name.c_str());
        float y = L.name.bottom() + 10.0f * s;
        y += theme::paragraph(dl, gui.body(), 27.0f * s, ImVec2(L.name.x, y), shown.tab == StoreTab::Tables ? std::min(L.name.w, w * 0.2f) : L.name.w, withAlpha(kWhite, 0.88f), v.line.c_str()) + 14.0f * s;
        if (!v.note.empty()) theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, L.name.w, v.note.c_str()), ImVec2(L.name.x, y + 6.0f * s), 0.0f, withAlpha(kWhite, 0.75f), v.note.c_str());
        else if (v.premium) chip(dl, gui.body(), 23.0f * s, ImVec2(L.name.x, y + 18.0f * s), 0.0f, kAmber, kInk, tr("Premium"));
        else if (!v.family.empty()) chip(dl, gui.body(), 23.0f * s, ImVec2(L.name.x, y + 18.0f * s), 0.0f, withAlpha(kWhite, 0.18f), kWhite, v.family.c_str());

        const bool canLook = shown.tab == StoreTab::Card || m.canTry;
        const char* lookAt = shown.tab == StoreTab::Card ? tr("See on my card  (T)") : shown.tab == StoreTab::Tables ? tr("cloth|Try on table  (T)") : tr("Try on table  (T)");
        pill(L.look, withAlpha(shown.tab == StoreTab::Tables ? kInk : kWhite, !canLook ? 0.08f : shown.tab == StoreTab::Tables ? (lookHot ? 0.95f : 0.75f) : lookHot ? 0.34f : 0.18f),
             withAlpha(kWhite, canLook ? 1.0f : 0.4f), gui.bold(), 25.0f * s, keyed(lookAt, PadSymbol::X));
        if (v.owned && v.inUse) pill(L.buy, kGreen, kWhite, gui.bold(), 27.0f * s, tr("In use"));
        else if (v.owned) pill(L.buy, buyHot ? kOrange : kWhite, buyHot ? kWhite : kInk, gui.bold(), 27.0f * s, keyed(v.use.c_str(), PadSymbol::A));
        else if (forChalk) {
            fill(L.buy, buyHot ? kOrange : kWhite, L.buy.h * 0.5f);
            std::string amount = thousands(v.price);
            if (pad) amount += "  " + padText(PadSymbol::A, *gui.pad());
            const float across = price(dl, gui, gui.bold(), v.coin, amount, {}, 34.0f * s, kInk, false);
            price(dl, gui, gui.bold(), v.coin, amount, ImVec2(L.buy.x + 0.5f * (L.buy.w - across), L.buy.y + 0.5f * L.buy.h), 34.0f * s, buyHot ? kWhite : kInk);
        } else pill(L.buy, withAlpha(kInk, 0.82f), kAmber, gui.bold(), 27.0f * s, v.premium ? std::string(tr("With the Steam version")) : v.how);
        if (v.premium && v.price > 0) {
            const std::string amount = std::to_string(v.price) + "  ·  " + v.money;
            const float across = price(dl, gui, gui.body(), v.coin, amount, {}, 23.0f * s, kWhite, false);
            price(dl, gui, gui.body(), v.coin, amount, ImVec2(L.under.x + 0.5f * (L.under.w - across), L.under.y + 0.5f * L.under.h), 23.0f * s, kWhite);
        }

        // ------------------------------------------------------------------------- the bar
        fill(L.bar, kWhite, 0.0f);
        for (int p = 0; p < static_cast<int>(L.parts.size()); ++p) {
            const bool on = shown.part == p;
            pill(L.parts[static_cast<std::size_t>(p)], on ? kBlue : kPaper, on ? kWhite : kInk, gui.body(), 24.0f * s,
                 shown.tab == StoreTab::Cues ? cues::typeName(static_cast<cues::Type>(p)) : card::partName(static_cast<card::Part>(p)));
        }
        if (L.parts.empty())
            theme::text(dl, gui.body(), 24.0f * s, ImVec2(44.0f * s, L.all.y + L.all.h * 0.5f), 0.0f, kMuted,
                        shown.tab == StoreTab::Sets ? tr("Sets cost less than their parts") : tr("Earn Chalk by playing: every rack pays, a win pays double"));
        if (!v.all.parts.empty()) {
            const std::string label = allForChalk ? keyed(tr("All four  (A)"), PadSymbol::Y) : std::string(tr("All four cues"));
            const std::string amount = allForChalk ? thousands(v.all.price) : std::to_string(v.all.price) + "  ·  " + dollars(v.all.price);
            const ImU32 bg = !allForChalk ? kGoldPaper : allHot ? kOrange : kInk, fg = allForChalk ? kWhite : kInk;
            fill(L.all, bg, L.all.h * 0.5f);
            float size = 24.0f * s;
            const auto across = [&] { return textWidth(gui.bold(), size, label.c_str()) + size + price(dl, gui, gui.bold(), v.all.coin, amount, {}, size, fg, false); };
            while (size > 12.0f * s && across() > L.all.w - 30.0f * s) size -= 0.5f * s;
            const float x = L.all.x + 0.5f * (L.all.w - across()), mid = L.all.y + 0.5f * L.all.h;
            theme::text(dl, gui.bold(), size, ImVec2(x, mid), 0.0f, fg, label.c_str());
            price(dl, gui, gui.bold(), v.all.coin, amount, ImVec2(x + textWidth(gui.bold(), size, label.c_str()) + size, mid), size, fg);
        } else if (v.canAll) pill(L.all, allHot ? kOrange : kInk, kWhite, gui.bold(), 24.0f * s, keyed(tr("Use all four  (A)"), PadSymbol::Y));

        for (int i = 0; i < count(); ++i) {
            const UiRect& r = L.strip[static_cast<std::size_t>(i)];
            if (r.right() <= 0.0f || r.x >= w) continue;
            const StoreChoice at{shown.tab, shown.part, i};
            const StoreView c = storeView(m.holdings, m.used, at);
            const int n = storeNumber(at);
            const float round = 22.0f * s, x = r.x + 16.0f * s, room = r.w - 32.0f * s;
            const bool over = i == hotCard && i != shown.item;
            fill(r, c.premium ? (over ? kGoldPaperHover : kGoldPaper) : over ? kPaperHover : kPaper, round);
            if (i == shown.item) dl->AddRect(ImVec2(r.x - 1.0f * s, r.y - 1.0f * s), ImVec2(r.right() + 1.0f * s, r.bottom() + 1.0f * s), kBlue, round, 0, 5.0f * s);
            const UiRect picture{x, r.y + 13.0f * s, room, 80.0f * s};
            const auto cueAt = [&](cues::Type t, int style, float top) {
                if (const unsigned int id = m.cues[static_cast<std::size_t>(t)][static_cast<std::size_t>(style)]; id != 0)
                    dl->AddImage(static_cast<ImTextureID>(id), ImVec2(x, top), ImVec2(x + room, top + room / 8.0f));
            };
            switch (shown.tab) {
                case StoreTab::Cues: cueAt(static_cast<cues::Type>(shown.part), n, picture.y + 0.5f * (picture.h - room / 8.0f)); break;
                case StoreTab::Card: cardItemPicture(dl, gui, cards, static_cast<card::Part>(shown.part), n, picture); break;
                case StoreTab::Tables: {
                    const float across = 156.0f * s;
                    swatch(dl, career::cloths()[static_cast<std::size_t>(n)], {x + 0.5f * (room - across), picture.y, across, picture.h}, s);
                    break;
                }
                case StoreTab::Sets:
                    for (int k = 0; k < 3; ++k) cueAt(k == 2 ? cues::Type::Snooker : static_cast<cues::Type>(k), store::sets()[static_cast<std::size_t>(n)].style, picture.y + (static_cast<float>(k) * 26.0f + 1.0f) * s);
                    break;
            }
            const bool plate = shown.tab == StoreTab::Card && static_cast<card::Part>(shown.part) == card::Part::Title; // It says its name already
            if (!plate) theme::text(dl, gui.bold(), fitSize(gui.bold(), 23.0f * s, room, c.name.c_str()), ImVec2(x, r.y + 111.0f * s), 0.0f, kInk, c.name.c_str());
            const float noteY = r.y + 138.0f * s;
            if (c.price > 0) price(dl, gui, gui.body(), c.coin, thousands(c.price), ImVec2(x, noteY), 20.0f * s, kMuted);
            else {
                const std::string note = c.inUse ? std::string(tr("In use")) : c.owned ? std::string(tr("Yours")) : c.how;
                theme::text(dl, gui.body(), fitSize(gui.body(), 20.0f * s, room, note.c_str()), ImVec2(x, noteY), 0.0f, c.inUse ? kGreen : kMuted, note.c_str());
            }
        }
        if (storeAsk_) dl->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, withAlpha(kInk, 0.62f));
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    if (storeAsk_) askInStore(m, keys, asking, a, gui);
    return a;
}

UiRect Menus::storeWindow(float width, float height, float s) {
    const float W = 640.0f * s, H = 470.0f * s;
    return {(width - W) * 0.5f, (height - H) * 0.5f, W, H};
}

void Menus::askInStore(const StoreScreen& m, const MenuKeys& keys, bool answers, MenuActions& a, const ImGuiRaylibBackend& gui) {
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale(), pad = 34.0f * s;
    const UiRect W = storeWindow(io.DisplaySize.x, io.DisplaySize.y, s);
    const AskView v = askView(m.holdings, m.chalk, *storeAsk_);
    bool yes = answers && keys.ok, no = false;
    ImGui::SetNextWindowPos(ImVec2(W.x, W.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(W.w, W.h), ImGuiCond_Always);
    if (ImGui::Begin("##storeask", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float x = W.x + pad, inner = W.w - 2.0f * pad, top = 124.0f * s;
        dl->AddRectFilled(ImVec2(W.x, W.y), ImVec2(W.right(), W.y + top), kBlue, ImGui::GetStyle().WindowRounding, ImDrawFlags_RoundCornersTop);
        ImFont* big = gui.display(46.0f * s);
        theme::text(dl, big, fitSize(big, 46.0f * s, inner, v.title.c_str()), ImVec2(x, W.y + 46.0f * s), 0.0f, kWhite, v.title.c_str());
        theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, inner, v.what.c_str()), ImVec2(x, W.y + 92.0f * s), 0.0f, withAlpha(kWhite, 0.9f), v.what.c_str());
        float y = W.y + top + 38.0f * s;
        const auto row = [&](const char* label, int amount, bool strong) {
            theme::text(dl, strong ? gui.bold() : gui.body(), 25.0f * s, ImVec2(x, y), 0.0f, kInk, label);
            const std::string sum = thousands(amount);
            const float size = 27.0f * s, across = price(dl, gui, gui.bold(), How::Chalk, sum, {}, size, kInk, false);
            price(dl, gui, gui.bold(), How::Chalk, sum, ImVec2(x + inner - across, y), size, strong && !v.enough ? kRed : kInk);
            y += 48.0f * s;
        };
        row(tr("You have"), v.have, false);
        row(tr("Price"), v.price, false);
        dl->AddLine(ImVec2(x, y - 20.0f * s), ImVec2(x + inner, y - 20.0f * s), kPaperHover, 2.0f * s);
        y += 8.0f * s;
        row(v.enough ? tr("Left afterwards") : tr("Still missing"), v.rest, true);
        if (!v.advice.empty()) theme::paragraph(dl, gui.body(), 21.0f * s, ImVec2(x, y - 18.0f * s), inner, kMuted, v.advice.c_str());

        const auto keyed = [&](const char* label, PadSymbol symbol) { return keyLabel(label, gui.pad().has_value(), gui.pad() ? padText(symbol, *gui.pad()) : std::string{}); };
        const float bh = 66.0f * s, gap = 14.0f * s, by = W.bottom() - 28.0f * s - bh, bw = v.enough ? (inner - gap) * 0.5f : inner;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, bh * 0.5f);
        ImGui::SetCursorScreenPos(ImVec2(x, by));
        if (v.enough) {
            if (theme::button(keyed(tr("Buy  (Enter)"), PadSymbol::A).c_str(), ImVec2(bw, bh), kInk, kInkHover, kWhite)) yes = answers;
            ImGui::SetCursorScreenPos(ImVec2(x + bw + gap, by));
        }
        if (theme::button(keyed(tr("Back  (Esc)"), PadSymbol::B).c_str(), ImVec2(bw, bh), v.enough ? kPaper : kInk, v.enough ? kPaperHover : kInkHover, v.enough ? kInk : kWhite)) no = true;
        ImGui::PopStyleVar();
        const ImVec2 at = io.MousePos;
        if (answers && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && (at.x < W.x || at.x > W.right() || at.y < W.y || at.y > W.bottom())) no = true;
    }
    ImGui::End();
    if (yes && v.enough) a.buy = storeAsk_;
    if (yes || no) storeAsk_.reset();
}

} // namespace snooker::ui
