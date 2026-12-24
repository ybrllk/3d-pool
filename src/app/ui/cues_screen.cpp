// The Cues screen: the cue on show, drawn by the scene behind this window, and what can be done with it.
#include "app/ui/menus.hpp"

#include "app/text/strings.hpp"
#include "app/ui/cues_model.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

MenuActions Menus::drawCues(const items::Holdings& mine, const cues::CueSet& used, cues::Choice& shown, const CuesScreen& m, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    const float w = io.DisplaySize.x;

    const cues::Choice before = shown;
    const auto step = [&](int by) { shown.style = std::clamp(shown.style + by, 0, cues::kStyles - 1); };
    bool use = false, all = false, tryIt = false;
    if (!covered_) {
        const MenuKeys keys = menuKeys();
        step(keys.right);
        shown.type = static_cast<cues::Type>(std::clamp(static_cast<int>(shown.type) + keys.down, 0, cues::kTypes - 1));
        use = keys.ok;
        tryIt = ImGui::IsKeyPressed(ImGuiKey_T, false) || ImGui::IsKeyPressed(kPadX, false);
        all = ImGui::IsKeyPressed(ImGuiKey_A, false) || ImGui::IsKeyPressed(kPadY, false);
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##cues", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        CuesLayout L = cuesLayout(w, io.DisplaySize.y, s, cueScroll_);
        const auto hit = [](const char* id, const UiRect& r) {
            ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
            return ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
        };
        const auto fill = [dl](const UiRect& r, ImU32 col, float rounding) {
            dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding);
        };
        const auto pill = [&](const UiRect& r, ImU32 bg, ImU32 fg, ImFont* font, float size, const std::string& label) {
            fill(r, bg, r.h * 0.5f);
            theme::text(dl, font, fitSize(font, size, r.w - 28.0f * s, label.c_str()), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, fg, label.c_str());
        };
        const auto keyed = [&](const char* label, PadSymbol symbol) {
            return keyLabel(label, gui.pad().has_value(), gui.pad() ? padText(symbol, *gui.pad()) : std::string{});
        };

        // The presses first, so that everything below shows what they did
        if (hit("home", L.home)) a.mainMenu = true;
        const bool homeHot = ImGui::IsItemHovered();
        if (hit("prev", L.prev)) step(-1);
        const bool prevHot = ImGui::IsItemHovered();
        if (hit("next", L.next)) step(1);
        const bool nextHot = ImGui::IsItemHovered();
        for (int t = 0; t < cues::kTypes; ++t) {
            ImGui::PushID(t);
            if (hit("type", L.types[static_cast<std::size_t>(t)])) shown.type = static_cast<cues::Type>(t);
            ImGui::PopID();
        }
        int hotCard = -1;
        for (int i = 0; i < cues::kStyles; ++i) {
            const UiRect& r = L.strip[static_cast<std::size_t>(i)];
            if (r.right() <= 0.0f || r.x >= w) continue;
            ImGui::PushID(i);
            if (hit("style", r)) shown.style = i;
            if (ImGui::IsItemHovered()) hotCard = i;
            ImGui::PopID();
        }
        if (hit("use", L.use)) use = true;
        const bool useHot = ImGui::IsItemHovered();
        if (hit("try", L.tryIt)) tryIt = true;
        const bool tryHot = ImGui::IsItemHovered();
        if (hit("all", L.useAll)) all = true;
        const bool allHot = ImGui::IsItemHovered();

        const CuesView v = cuesView(mine, used, shown);
        const bool toStore = v.sold && !m.fromTable;
        if (use && v.owned && !v.inUse) a.useCue = true;
        if (use && toStore) a.store = true;
        if (all && v.canAll) a.useAllCues = true;
        if (tryIt && m.canTry) a.tryCue = true;

        // The strip follows the marker, or the wheel
        if (shown.style != before.style || cueScrollTo_ < 0.0f) cueScrollTo_ = scrollTo(shown.style, std::max(0.0f, cueScrollTo_), w, s);
        if (!covered_ && io.MouseWheel != 0.0f) cueScrollTo_ -= io.MouseWheel * 254.0f * s;
        cueScrollTo_ = std::clamp(cueScrollTo_, 0.0f, maxScroll(w, s));
        cueScroll_ += (cueScrollTo_ - cueScroll_) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(cueScrollTo_ - cueScroll_) < 0.5f) cueScroll_ = cueScrollTo_;
        L = cuesLayout(w, io.DisplaySize.y, s, cueScroll_);

        // The stage
        if (!m.match.empty()) {
            const float size = 24.0f * s, cw = chipWidth(gui.body(), size, m.match.c_str());
            chip(dl, gui.body(), size, ImVec2((w - cw) * 0.5f, L.home.y + L.home.h * 0.5f), 0.0f, m.hurry ? kAmber : kWhite, kInk, m.match.c_str());
        }
        theme::text(dl, gui.display(66.0f * s), 66.0f * s, ImVec2(44.0f * s, 58.0f * s), 0.0f, kWhite, tr("Cues"));
        pill(L.home, homeHot ? kInk : kWhite, homeHot ? kWhite : kInk, gui.body(), 23.0f * s,
             keyed(m.fromTable ? tr("Back") : tr("Home"), PadSymbol::B));
        const auto arrow = [&](const UiRect& r, bool hot, float way, bool more) {
            const float f = more ? 1.0f : 0.35f;
            fill(r, withAlpha(kWhite, (hot && more ? 0.34f : 0.16f) * f), r.h * 0.5f);
            const ImVec2 c(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
            const float d = r.h * 0.14f;
            const ImVec2 p[3] = {{c.x - way * d * 0.7f, c.y - d * 1.4f}, {c.x + way * d * 0.7f, c.y}, {c.x - way * d * 0.7f, c.y + d * 1.4f}};
            dl->AddPolyline(p, 3, withAlpha(kWhite, f), 0, 4.0f * s);
        };
        arrow(L.prev, prevHot, -1.0f, shown.style > 0);
        arrow(L.next, nextHot, 1.0f, shown.style < cues::kStyles - 1);
        ImFont* big = gui.display(76.0f * s);
        theme::text(dl, big, fitSize(big, 76.0f * s, L.name.w, v.name.c_str()), ImVec2(L.name.x, L.name.y + L.name.h * 0.5f), 0.0f, kWhite, v.name.c_str());
        float y = L.name.bottom() + 24.0f * s;
        theme::text(dl, gui.body(), 28.0f * s, ImVec2(L.name.x, y), 0.0f, withAlpha(kWhite, 0.85f), v.type.c_str());
        y += 52.0f * s;
        if (!v.family.empty()) {
            chip(dl, gui.body(), 23.0f * s, ImVec2(L.name.x, y), 0.0f, withAlpha(kWhite, 0.18f), kWhite, v.family.c_str());
            y += 50.0f * s;
        }
        if (m.nextMatch) theme::text(dl, gui.body(), 22.0f * s, ImVec2(L.name.x, y), 0.0f, kAmber, tr("New cues count from the next match"));

        pill(L.tryIt, withAlpha(kWhite, !m.canTry ? 0.08f : tryHot ? 0.34f : 0.18f), withAlpha(kWhite, m.canTry ? 1.0f : 0.4f), gui.bold(), 27.0f * s,
             keyed(tr("Try on table  (T)"), PadSymbol::X));
        if (toStore) pill(L.use, useHot ? kOrange : kWhite, useHot ? kWhite : kInk, gui.bold(), 27.0f * s, keyed(trf("Store: {0}", {v.how}).c_str(), PadSymbol::A));
        else if (!v.owned) pill(L.use, withAlpha(kInk, 0.82f), kAmber, gui.bold(), 27.0f * s, v.how);
        else if (v.inUse) pill(L.use, kGreen, kWhite, gui.bold(), 27.0f * s, tr("In use"));
        else pill(L.use, useHot ? kOrange : kWhite, useHot ? kWhite : kInk, gui.bold(), 27.0f * s, keyed(tr("Use this cue"), PadSymbol::A));

        // The bar
        fill(L.bar, kWhite, 0.0f);
        for (int t = 0; t < cues::kTypes; ++t) {
            const bool on = static_cast<int>(shown.type) == t;
            pill(L.types[static_cast<std::size_t>(t)], on ? kBlue : kPaper, on ? kWhite : kInk, gui.body(), 24.0f * s, cues::typeName(static_cast<cues::Type>(t)));
        }
        pill(L.useAll, !v.canAll ? kPaper : allHot ? kOrange : kInk, v.canAll ? kWhite : withAlpha(kMuted, 0.6f), gui.bold(), 24.0f * s, keyed(tr("Use all four  (A)"), PadSymbol::Y));
        for (int i = 0; i < cues::kStyles; ++i) {
            const auto n = static_cast<std::size_t>(i);
            const UiRect& r = L.strip[n];
            if (r.right() <= 0.0f || r.x >= w) continue;
            const CuesView c = cuesView(mine, used, {i, shown.type});
            const float round = 22.0f * s, x = r.x + 18.0f * s, room = r.w - 36.0f * s;
            fill(r, i == hotCard && i != shown.style ? kPaperHover : kPaper, round);
            if (i == shown.style) dl->AddRect(ImVec2(r.x - 1.0f * s, r.y - 1.0f * s), ImVec2(r.right() + 1.0f * s, r.bottom() + 1.0f * s), kBlue, round, 0, 5.0f * s);
            if (m.pictures[n] != 0)
                dl->AddImage(static_cast<ImTextureID>(m.pictures[n]), ImVec2(x, r.y + 18.0f * s), ImVec2(x + room, r.y + 18.0f * s + room / 8.0f));
            theme::text(dl, gui.bold(), fitSize(gui.bold(), 25.0f * s, room, c.name.c_str()), ImVec2(x, r.y + 78.0f * s), 0.0f, kInk, c.name.c_str());
            const std::string note = c.inUse ? std::string(tr("In use")) : !c.owned ? c.how : c.family;
            theme::text(dl, gui.body(), fitSize(gui.body(), 21.0f * s, room, note.c_str()), ImVec2(x, r.y + 110.0f * s), 0.0f, c.inUse ? kGreen : kMuted, note.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return a;
}

} // namespace snooker::ui
