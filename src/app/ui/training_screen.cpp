// The Training screen (lessons on the left, drills as numbered balls) and the result of an exercise.
#include "app/ui/menus.hpp"

#include "app/text/strings.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

namespace {

void tick(ImDrawList* dl, ImVec2 c, float r, ImU32 disc, ImU32 mark) {
    dl->AddCircleFilled(c, r, disc);
    const ImVec2 p[3] = {ImVec2(c.x - r * 0.42f, c.y + r * 0.02f), ImVec2(c.x - r * 0.10f, c.y + r * 0.36f), ImVec2(c.x + r * 0.46f, c.y - r * 0.32f)};
    dl->AddPolyline(p, 3, mark, 0, r * 0.26f);
}

// Three stars centred on c, `n` of them lit
void stars(ImDrawList* dl, ImVec2 c, float r, float step, int n, ImU32 on, ImU32 off) {
    for (int i = 0; i < 3; ++i) theme::star(dl, ImVec2(c.x + (static_cast<float>(i) - 1.0f) * step, c.y), r, i < n ? on : off);
}

constexpr ImU32 kGreenHover = rgb(20, 146, 87);

} // namespace

MenuActions Menus::drawTraining(const training::Progress& progress, int& chosen, const ImGuiRaylibBackend& gui) {
    using namespace training;
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    chosen = std::clamp(chosen, 0, kExercises - 1);
    const MenuKeys k = covered_ ? MenuKeys{} : menuKeys();
    if (k.right != 0 || k.down != 0) chosen = stepTraining(chosen, k.right, k.down);
    if (k.ok) a.startMatch = true;
    const TrainingLayout L = trainingLayout(io.DisplaySize.x, io.DisplaySize.y, s);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##training", nullptr,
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
        fill({L.side.w, 0.0f, io.DisplaySize.x - L.side.w, L.bar.y}, kGreen, 0.0f);
        fill(L.side, kBlue, 0.0f);
        fill(L.bar, kWhite, 0.0f);

        // Lessons
        const float lx = L.lessons[0].x + 16.0f * s, lr = L.lessons[0].right();
        const float titleSize = fitSize(gui.display(66.0f * s), 66.0f * s, lr - lx, tr("Training"));
        theme::text(dl, gui.display(66.0f * s), titleSize, ImVec2(lx, 62.0f * s), 0.0f, kWhite, tr("Training"));
        const std::string done = trf("{0} of {1} done", {std::to_string(progress.lessonsDone()), std::to_string(kLessons)});
        theme::text(dl, gui.display(36.0f * s), 36.0f * s, ImVec2(lx, 146.0f * s), 0.0f, kWhite, tr("Lessons"));
        theme::text(dl, gui.body(), 22.0f * s, ImVec2(lr - 14.0f * s, 146.0f * s), 1.0f, withAlpha(kWhite, 0.85f), done.c_str());
        for (int id = 0; id < kLessons; ++id) {
            const UiRect& r = L.lessons[static_cast<std::size_t>(id)];
            ImGui::PushID(id);
            if (hit("lesson", r)) chosen = id;
            const bool hot = ImGui::IsItemHovered(), on = chosen == id;
            ImGui::PopID();
            fill(r, on ? kWhite : withAlpha(kWhite, hot ? 0.22f : 0.12f), 18.0f * s);
            const float cy = r.y + r.h * 0.5f, tr_ = 15.0f * s;
            const char digit[2] = {static_cast<char>('1' + id), '\0'};
            theme::text(dl, gui.bold(), 27.0f * s, ImVec2(r.x + 24.0f * s, cy), 0.0f, on ? kBlue : withAlpha(kWhite, 0.6f), digit);
            const float x = r.x + 68.0f * s, room = r.right() - 62.0f * s - x;
            ImFont* f = on ? gui.bold() : gui.body();
            theme::text(dl, f, fitSize(f, 28.0f * s, room, exerciseName(id)), ImVec2(x, cy), 0.0f, on ? kInk : kWhite, exerciseName(id));
            if (progress.done[static_cast<std::size_t>(id)]) tick(dl, ImVec2(r.right() - 34.0f * s, cy), tr_, on ? kGreen : kWhite, on ? kWhite : kBlue);
        }

        // Drills
        const float dx = L.about.x;
        theme::text(dl, gui.display(42.0f * s), 42.0f * s, ImVec2(dx, 62.0f * s), 0.0f, kWhite, tr("Drills"));
        const std::string total = trf("{0} of {1} stars", {std::to_string(progress.stars()), std::to_string(3 * kDrills)});
        theme::text(dl, gui.body(), 22.0f * s, ImVec2(dx, 102.0f * s), 0.0f, withAlpha(kWhite, 0.85f), total.c_str());
        for (int g = 0; g < kDrillGroups; ++g) {
            const UiRect& r = L.groups[static_cast<std::size_t>(g)];
            theme::text(dl, gui.bold(), fitSize(gui.bold(), 27.0f * s, r.w, drillGroupName(g)), ImVec2(r.x, r.y + r.h * 0.5f), 0.0f, kWhite, drillGroupName(g));
        }
        for (int id = kLessons; id < kExercises; ++id) {
            const UiRect& r = L.drills[static_cast<std::size_t>(id - kLessons)];
            ImGui::PushID(id);
            if (hit("drill", r)) chosen = id;
            const bool hot = ImGui::IsItemHovered();
            ImGui::PopID();
            const ImVec2 c(r.x + r.w * 0.5f, r.y + L.ball + 8.0f * s);
            if (chosen == id) dl->AddCircleFilled(c, L.ball + 7.0f * s, kWhite);
            else if (hot) dl->AddCircleFilled(c, L.ball + 7.0f * s, withAlpha(kWhite, 0.35f));
            theme::ball(dl, gui.bold(), c, L.ball, exerciseNumber(id), kWhite);
            if (exerciseNumber(id) == 6) dl->AddCircle(c, L.ball, withAlpha(kWhite, 0.55f), 0, 3.0f * s); // Green on green
            const float ny = c.y + L.ball + 26.0f * s;
            ImFont* f = chosen == id ? gui.bold() : gui.body();
            theme::text(dl, f, fitSize(f, 23.0f * s, r.w - 6.0f * s, exerciseName(id)), ImVec2(c.x, ny), 0.5f, kWhite, exerciseName(id));
            stars(dl, ImVec2(c.x, ny + 29.0f * s), 11.0f * s, 27.0f * s, starsFor(id, progress.bestOf(id)), kAmber, withAlpha(kWhite, 0.28f));
        }

        // The way out
        const float cs = 22.0f * s, ch = cs * 1.9f;
        const std::string backLabel = gui.pad() ? keyLabel(tr("Back"), true, padText(PadSymbol::B, *gui.pad())) : std::string(tr("Back"));
        const float backW = chipWidth(gui.body(), cs, backLabel.c_str());
        const UiRect back{io.DisplaySize.x - 44.0f * s - backW, 36.0f * s, backW, ch};
        if (hit("back", back)) a.mainMenu = true;
        const bool backHot = ImGui::IsItemHovered();
        chip(dl, gui.body(), cs, ImVec2(back.x, back.y + ch * 0.5f), 0.0f, backHot ? kInk : kWhite, backHot ? kWhite : kInk, backLabel.c_str());

        // The chosen one
        const char* name = exerciseName(chosen);
        const float nameSize = fitSize(gui.display(46.0f * s), 46.0f * s, L.about.w, name);
        theme::text(dl, gui.display(46.0f * s), nameSize, ImVec2(dx, L.about.y + L.about.h * 0.30f), 0.0f, kInk, name);
        std::string line = exerciseText(chosen, gui.pad());
        if (const std::string best = bestText(chosen, progress.bestOf(chosen)); !best.empty()) line += (text::chinese() ? "" : "  ") + best;
        theme::paragraph(dl, gui.body(), 23.0f * s, ImVec2(dx, L.about.y + L.about.h * 0.46f), L.about.w, kMuted, line.c_str());
        if (hit("start", L.start)) a.startMatch = true;
        fill(L.start, ImGui::IsItemHovered() ? kOrange : kInk, L.start.h * 0.5f);
        const float gs = fitSize(gui.display(60.0f * s), 60.0f * s, L.start.w - 56.0f * s, tr("Start"));
        theme::text(dl, gui.display(60.0f * s), gs, ImVec2(L.start.x + L.start.w * 0.5f, L.start.y + L.start.h * 0.5f), 0.5f, kWhite, tr("Start"));
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return a;
}

MenuActions Menus::drawTrainingResult(const TrainingResult& r, const ImGuiRaylibBackend& gui) {
    using namespace training;
    MenuActions a{};
    const float s = gui.scale();
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const bool lesson = isLesson(r.id);
    const int number = exerciseNumber(r.id);
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), d, withAlpha(kInk, 0.55f));

    const float W = std::min(680.0f * s, d.x * 0.9f);
    ImGui::SetNextWindowPos(ImVec2(d.x * 0.5f, d.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(W, 0.0f), ImGuiCond_Always);
    if (ImGui::Begin("##training_result", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 w = ImGui::GetWindowPos();
        const float pad = 44.0f * s, inner = W - pad * 2.0f, x = w.x + pad;
        const bool light = !lesson && number % 8 == 1; // On the yellow ball's colour
        const ImU32 bg = lesson ? kBlue : poolBallColor(number), fg = light ? kInk : kWhite;

        const float top = 248.0f * s;
        dl->AddRectFilled(w, ImVec2(w.x + W, w.y + top), bg, ImGui::GetStyle().WindowRounding, ImDrawFlags_RoundCornersTop);
        const char* name = exerciseName(r.id);
        theme::text(dl, gui.display(56.0f * s), fitSize(gui.display(56.0f * s), 56.0f * s, inner, name), ImVec2(x, w.y + 70.0f * s), 0.0f, fg, name);
        if (lesson) tick(dl, ImVec2(x + 44.0f * s, w.y + 168.0f * s), 40.0f * s, kWhite, kBlue);
        else stars(dl, ImVec2(x + 148.0f * s, w.y + 170.0f * s), 44.0f * s, 104.0f * s, starsFor(r.id, r.score), fg, withAlpha(fg, 0.28f));

        float y = w.y + top + 50.0f * s;
        if (!lesson) {
            const std::string score = resultScore(r);
            theme::text(dl, gui.display(60.0f * s), 60.0f * s, ImVec2(x, y), 0.0f, kInk, score.c_str());
            y += 56.0f * s;
        }
        const std::string line = resultLine(r);
        theme::text(dl, gui.body(), fitSize(gui.body(), 27.0f * s, inner, line.c_str()), ImVec2(x, y), 0.0f, kMuted, line.c_str());
        y += 44.0f * s;

        // The first button has the marker, and Enter
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        const float gap = 18.0f * s, half = (inner - gap) * 0.5f;
        const ImVec2 size(half, 84.0f * s);
        const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false), more = nextExercise(r.id) >= 0;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, size.y * 0.5f);
        ImGui::PushFont(gui.bold());
        const auto again = [&] { return theme::button(tr("Again"), size, kInk, kInkHover, kWhite); };
        const auto next = [&] { return theme::button(more ? (lesson ? tr("Next lesson") : tr("Next drill")) : tr("Training"), size, kGreen, kGreenHover, kWhite); };
        bool goOn = false;
        if (lesson) goOn = next();
        else a.exerciseAgain = again();
        ImGui::SameLine(0.0f, gap);
        if (lesson) a.exerciseAgain = again();
        else goOn = next();
        ImGui::PopFont();
        ImGui::PopStyleVar();
        float bottom = y + size.y + 14.0f * s;
        if (more) { // Back to the list
            ImGui::SetCursorScreenPos(ImVec2(x, bottom));
            if (ImGui::Button(tr("Training"), ImVec2(inner, 48.0f * s))) a.training = true;
            bottom += 48.0f * s;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, bottom));
        ImGui::Dummy(ImVec2(inner, 14.0f * s));
        if (enter && !goOn && !a.exerciseAgain && !a.training) (lesson ? goOn : a.exerciseAgain) = true; // Nothing marked
        if (goOn) (more ? a.exerciseNext : a.training) = true;
    }
    ImGui::End();
    gui.padLegend(true);
    return a;
}

} // namespace snooker::ui
