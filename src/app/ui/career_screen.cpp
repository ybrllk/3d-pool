// The career ladder: a ball-coloured column per stage, a numbered ball per rival.
#include "app/ui/menus.hpp"

#include "app/career/looks.hpp"
#include "app/cues/cue_art.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/story_screens.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

namespace {

struct StageLook {
    ImU32 bg, fg;
};
StageLook stageLook(int stage) {
    switch (stage) {
        case 0: return {kBlue, kWhite};
        case 1: return {kAmber, kInk};
        case 2: return {kGreen, kWhite};
        default: return {kRed, kWhite};
    }
}

} // namespace

MenuActions Menus::drawCareer(const career::Progress& progress, int& rival, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    const auto& list = career::rivals();
    rival = std::clamp(rival, 0, career::kRivals - 1);

    const MenuKeys keys = covered_ ? MenuKeys{} : menuKeys();
    if (keys.down != 0) rival = stepRival(rival, keys.down);
    if (keys.right != 0) rival = stepStage(rival, keys.right);
    if (keys.ok && progress.unlocked(rival)) a.startMatch = true;

    const int open = career::stageOf(rival);
    for (std::size_t i = 0; i < stageGrow_.size(); ++i) {
        const float target = static_cast<int>(i) == open ? kStageWide : 1.0f;
        if (stageGrow_[i] <= 0.0f) stageGrow_[i] = target;
        stageGrow_[i] += (target - stageGrow_[i]) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(target - stageGrow_[i]) < 0.002f) stageGrow_[i] = target;
    }
    const CareerLayout L = careerLayout(io.DisplaySize.x, io.DisplaySize.y, s, stageGrow_);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##career", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const auto hit = [](const char* id, const UiRect& r) {
            ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
            return ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
        };
        const auto fill = [dl](const UiRect& r, ImU32 col, float rounding) {
            dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding);
        };

        const CareerTabs tabs = careerTabs(io.DisplaySize.x, s);
        const float cs = 22.0f * s;
        const CareerTabPress tab = pressCareerTabs(false, covered_); // Above the columns, so clicks reach it first
        a.stories = tab.pressed == 1;
        if (tab.pressed == 2) a.mainMenu = true;

        for (int st = 0; st < career::kStages; ++st) {
            const auto si = static_cast<std::size_t>(st);
            const UiRect& col = L.columns[si];
            const StageLook look = stageLook(st);
            const float t = std::clamp((stageGrow_[si] - 1.0f) / (kStageWide - 1.0f), 0.0f, 1.0f);
            fill(col, look.bg, 0.0f);
            dl->PushClipRect(ImVec2(col.x, col.y), ImVec2(col.right(), col.bottom()), true);
            const float room = col.w - 88.0f * s;
            const float want = (40.0f + 34.0f * t) * s;
            const float size = fitSize(gui.display(74.0f * s), want, room, career::stageName(st));
            theme::text(dl, gui.display(74.0f * s), size, ImVec2(col.x + 44.0f * s, L.headingY), 0.0f, look.fg,
                        career::stageName(st));

            for (int k = 0; k < career::kRivalsPerStage; ++k) {
                const int id = st * career::kRivalsPerStage + k;
                const auto& who = list[static_cast<std::size_t>(id)];
                const auto& rec = progress.rivals[static_cast<std::size_t>(id)];
                const UiRect& r = L.rows[si][static_cast<std::size_t>(k)];
                const bool unlocked = progress.unlocked(id), chosen = id == rival;
                ImGui::PushID(id);
                if (hit("rival", r)) rival = id;
                const bool hot = ImGui::IsItemHovered();
                ImGui::PopID();
                if (chosen) fill(r, kWhite, r.h * 0.5f);
                else if (hot) fill(r, withAlpha(kWhite, 0.18f), r.h * 0.5f);
                const float R = r.h * 0.36f;
                const ImVec2 bc(r.x + r.h * 0.5f, r.y + r.h * 0.5f);
                // Beaten: a bright ball. Next: the same with a ring. Locked: a dark one.
                if (unlocked) {
                    dl->AddCircleFilled(bc, R + 4.0f * s, withAlpha(id == progress.nextRival() ? kInk : kWhite, chosen ? 1.0f : 0.9f));
                    theme::ball(dl, gui.bold(), bc, R, k + 1, kWhite);
                } else {
                    dl->AddCircleFilled(bc, R, withAlpha(kInk, 0.45f));
                    const char digit[2] = {static_cast<char>('1' + k), '\0'};
                    theme::text(dl, gui.bold(), R * 1.1f, bc, 0.5f, withAlpha(kWhite, 0.75f), digit);
                }
                if (t <= 0.05f) continue;
                const ImU32 fg = withAlpha(chosen ? kInk : look.fg, t * (unlocked || chosen ? 1.0f : 0.72f));
                const float starR = 13.0f * s, starsW = 3.0f * 32.0f * s;
                const float x = bc.x + r.h * 0.5f + 12.0f * s, w = r.right() - r.h * 0.4f - starsW - 12.0f * s - x;
                if (w < 60.0f * s) continue; // Still opening
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 34.0f * s, w, tr(who.name)), ImVec2(x, r.y + r.h * 0.36f), 0.0f, fg, tr(who.name));
                const std::string note = std::string(unlocked ? career::styleName(who.style) : tr("Locked")) +
                                         (career::isBoss(id) ? std::string("  ·  ") + tr("Boss") : "");
                const char* sub = note.c_str();
                theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, w, sub), ImVec2(x, r.y + r.h * 0.70f), 0.0f, fg, sub);
                if (unlocked)
                    for (int i = 0; i < 3; ++i) {
                        const bool won = i == 0 ? rec.won > 0 : (i == 1 ? rec.clean : rec.run);
                        const ImVec2 c(r.right() - r.h * 0.4f - starsW + (static_cast<float>(i) + 0.5f) * 32.0f * s, bc.y);
                        const ImU32 on = chosen || st != 1 ? kAmber : kInk;
                        theme::star(dl, c, starR, won ? withAlpha(on, t) : withAlpha(chosen ? kInk : look.fg, 0.22f * t));
                    }
            }
            dl->PopClipRect();
            // Anywhere else in a closed column opens its stage
            ImGui::PushID(100 + st);
            if (hit("stage", col) && st != open) rival = stepStage(rival, st - open);
            ImGui::PopID();
        }

        const CareerFigures f = careerFigures(progress);
        drawCareerTabs(dl, gui, false, tab.hot);
        // As many as there is room for, the stars first
        std::vector<std::string> chips{trf("Stars {0}", {f.stars}), trf("Won {0}", {f.won}), trf("Best run {0}", {f.bestRun}), trf("Pots {0}", {f.pots})};
        const auto wide = [&] {
            float sum = 0.0f;
            for (const std::string& t : chips) sum += chipWidth(gui.body(), cs, t.c_str()) + 8.0f * s;
            return sum;
        };
        while (tabs.home.x - 10.0f * s - wide() < tabs.stories.right() + 12.0f * s) chips.pop_back();
        float x = tabs.home.x - 10.0f * s;
        for (auto t = chips.rbegin(); t != chips.rend(); ++t)
            x -= chip(dl, gui.body(), cs, ImVec2(x, tabs.home.y + tabs.home.h * 0.5f), 1.0f, withAlpha(kInk, 0.88f), kWhite, t->c_str()) + 8.0f * s;

        // The chosen rival
        const auto& who = list[static_cast<std::size_t>(rival)];
        const auto& rec = progress.rivals[static_cast<std::size_t>(rival)];
        const bool canPlay = progress.unlocked(rival);
        fill(L.bar, kWhite, 0.0f);
        const float nameSize = fitSize(gui.display(58.0f * s), 58.0f * s, L.about.w, tr(who.name));
        theme::text(dl, gui.display(58.0f * s), nameSize, ImVec2(L.about.x, L.about.y + L.about.h * 0.25f), 0.0f, kInk, tr(who.name));
        theme::text(dl, gui.body(), fitSize(gui.body(), 26.0f * s, L.about.w, tr(who.intro)),
                    ImVec2(L.about.x, L.about.y + L.about.h * 0.54f), 0.0f, kMuted, tr(who.intro));
        const std::array<std::string, 3> goals{tr("goal|Win"), tr("No fouls"), trf("{0} in a row", {std::to_string(career::kStarRun)})};
        const std::array<bool, 3> got{rec.won > 0, rec.clean, rec.run};
        float gx = L.about.x;
        for (std::size_t i = 0; i < goals.size(); ++i) {
            const ImVec2 c(gx + 12.0f * s, L.about.y + L.about.h * 0.80f);
            theme::star(dl, c, 12.0f * s, got[i] ? kAmber : rgb(205, 209, 222));
            theme::text(dl, gui.body(), 23.0f * s, ImVec2(c.x + 20.0f * s, c.y), 0.0f, kInk, goals[i].c_str());
            gx = c.x + 20.0f * s + textWidth(gui.body(), 23.0f * s, goals[i].c_str()) + 26.0f * s;
        }
        if (career::isBoss(rival) && rec.won == 0) { // What beating the boss opens
            const auto look = static_cast<std::size_t>(career::stageOf(rival) + 1);
            const career::Rgb cl = career::cloths()[look].swatch;
            const cues::Rgb cu = cues::mainColour(cues::bossPrize(career::stageOf(rival)));
            const float y = L.about.y + L.about.h * 0.80f;
            dl->AddCircleFilled(ImVec2(gx + 10.0f * s, y), 11.0f * s, rgb(cl.r, cl.g, cl.b));
            dl->AddCircleFilled(ImVec2(gx + 28.0f * s, y), 11.0f * s, rgb(cu.r, cu.g, cu.b));
            const char* prize = tr("New cloth and cue");
            theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, L.about.right() - gx - 46.0f * s, prize), ImVec2(gx + 46.0f * s, y), 0.0f, kInk, prize);
        }
        const std::array<std::array<std::string, 2>, 3> facts{{{tr("Game"), text::modeName(who.game)},
                                                               {tr("Match"), matchLengthText(who.bestOf)},
                                                               {tr("Pockets"), text::pocketsName(who.pockets)}}};
        for (std::size_t i = 0; i < facts.size(); ++i) {
            const UiRect& r = L.facts[i];
            fill(r, kPaper, 22.0f * s);
            const float fx = r.x + 18.0f * s, fw = r.w - 36.0f * s;
            theme::text(dl, gui.body(), 23.0f * s, ImVec2(fx, r.y + r.h * 0.32f), 0.0f, kMuted, facts[i][0].c_str());
            theme::text(dl, gui.bold(), fitSize(gui.bold(), 32.0f * s, fw, facts[i][1].c_str()), ImVec2(fx, r.y + r.h * 0.65f), 0.0f,
                        kInk, facts[i][1].c_str());
        }
        if (hit("play", L.play) && canPlay) a.startMatch = true;
        fill(L.play, !canPlay ? kPaper : (ImGui::IsItemHovered() ? kOrange : kInk), L.play.h * 0.5f);
        const char* go = canPlay ? tr("Play") : tr("Locked");
        theme::text(dl, gui.display(80.0f * s), fitSize(gui.display(80.0f * s), canPlay ? 80.0f * s : 50.0f * s, L.play.w - 70.0f * s, go),
                    ImVec2(L.play.x + L.play.w * 0.5f, L.play.y + L.play.h * 0.5f), 0.5f, canPlay ? kWhite : kMuted, go);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return a;
}

} // namespace snooker::ui
