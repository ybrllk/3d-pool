// The heroes of the stories, and the path of one.
#include "app/story/people.hpp"
#include "app/ui/story_draw.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace snooker::ui {

using namespace theme;
using story::Page;
using text::tr;
using text::trf;

namespace {
constexpr ImGuiWindowFlags kScreen = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
constexpr std::array<std::array<ImU32, 2>, story::kStories> kColours{{{rgb(15, 122, 72), rgb(7, 69, 42)}, {rgb(31, 79, 208), rgb(16, 36, 110)}, {rgb(200, 30, 42), rgb(109, 13, 21)},
                                                                      {rgb(91, 42, 155), rgb(47, 18, 87)}, {rgb(238, 125, 24), rgb(143, 66, 6)}, {rgb(23, 23, 27), rgb(0, 0, 0)}}};
bool begin(const char* id, bool clear) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    return ImGui::Begin(id, nullptr, kScreen | (clear ? ImGuiWindowFlags_NoBackground : 0));
}
void end() {
    ImGui::End();
    ImGui::PopStyleVar(2);
}
bool within(const UiRect& r, ImVec2 p) { return p.x >= r.x && p.x < r.right() && p.y >= r.y && p.y < r.bottom(); }
} // namespace

ImU32 storyColour(int s) { return kColours[static_cast<std::size_t>(s)][0]; }
ImU32 storyDark(int s) { return kColours[static_cast<std::size_t>(s)][1]; }

// ------------------------------------------------------------------------------------------- shared
float StoryScreens::Canvas::fitting(ImFont* font, float size, float width, float height, const char* str) {
    float fit = size;
    const auto fits = [&] {
        if (paragraphHeight(font, fit, width, str) > height + 0.5f) return false;
        for (const char* p = str; *p != '\0';) { // No word may be broken
            const std::size_t n = std::strcspn(p, " ");
            if (font->CalcTextSizeA(fit, 1e9f, 0.0f, p, p + n).x > width && static_cast<unsigned char>(*p) < 0x80) return false;
            p += n;
            while (*p == ' ') ++p;
        }
        return true;
    };
    while (fit > size * 0.4f && !fits()) fit *= 0.97f;
    return fit;
}

void StoryScreens::Canvas::person(story::Who who, const UiRect& r, bool turned, const story::Pose& pose) const {
    if (who == story::Who::Nobody) return;
    const unsigned int id = cards.person(who, r.h);
    if (id == 0) return;
    const float to = turned ? -1.0f : 1.0f, w = r.w * pose.size, h = r.h * pose.size;
    const ImVec2 foot(r.x + r.w * 0.5f + to * pose.aside * r.h, r.bottom() - pose.lift * r.h);
    const float co = std::cos(pose.tilt), si = std::sin(pose.tilt);
    const auto place = [&](float u, float v, bool head) { // From a share of the picture to the screen
        float x = (u - 0.5f) * w, y = (v - 1.0f) * h;
        if (head) {
            const float nx = (story::kNeckX - 0.5f) * w, ny = (story::kNeckY - 1.0f) * h, dx = x - nx, dy = y - ny;
            x = nx + dx * co - dy * si, y = ny + dx * si + dy * co + pose.bow * h;
        }
        return ImVec2(foot.x + to * x, foot.y + y * (1.0f + pose.breath));
    };
    const auto paint = [&](ImVec2 off, ImU32 col) {
        for (int part = 0; part < story::kPersonParts; ++part) {
            const float u0 = static_cast<float>(part) / story::kPersonParts, u1 = static_cast<float>(part + 1) / story::kPersonParts;
            ImVec2 at[4] = {place(0, 0, part != 1), place(1, 0, part != 1), place(1, 1, part != 1), place(0, 1, part != 1)};
            for (ImVec2& p : at) p.x += off.x, p.y += off.y;
            dl->AddImageQuad(static_cast<ImTextureID>(id), at[0], at[1], at[2], at[3], ImVec2(u0, 0), ImVec2(u1, 0), ImVec2(u1, 1), ImVec2(u0, 1), col);
        }
    };
    dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(this->w, r.bottom()), true); // What moves down goes behind the edge they stand on
    paint(ImVec2(-to * 0.016f * r.h, 0.010f * r.h), IM_COL32(0, 0, 0, 60));
    const int v = static_cast<int>(255.0f * std::clamp(pose.light, 0.0f, 1.0f));
    paint(ImVec2(0.0f, 0.0f), rgb(v, v, v));
    dl->PopClipRect();
}

void StoryScreens::Canvas::starRow(ImVec2 left, const std::array<std::string, 3>& goals, const std::array<bool, 3>& got, ImU32 col, float room) const {
    float size = 23.0f * s;
    const auto across = [&] {
        float sum = 0.0f;
        for (const auto& g : goals) sum += textWidth(gui.body(), size, g.c_str()) + size * 2.2f;
        return sum;
    };
    while (size > 12.0f * s && across() > room) size *= 0.96f;
    float x = left.x;
    for (std::size_t i = 0; i < goals.size(); ++i) {
        star(dl, ImVec2(x + size * 0.5f, left.y), size * 0.54f, got[i] ? kAmber : rgb(205, 209, 222));
        theme::text(dl, gui.body(), size, ImVec2(x + size * 1.35f, left.y), 0.0f, col, goals[i].c_str());
        x += textWidth(gui.body(), size, goals[i].c_str()) + size * 2.2f;
    }
}

float StoryScreens::wordsFit(const ImGuiRaylibBackend& gui, const char* words) {
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const SceneLayout L = sceneLayout(d.x, d.y, gui.scale());
    const float size = kSceneWords * gui.scale();
    return Canvas::fitting(gui.body(), size, L.words.w, L.words.h, words) / size;
}

CareerTabPress pressCareerTabs(bool stories, bool covered) {
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const CareerTabs t = careerTabs(d.x, uiScale(d.x, d.y));
    CareerTabPress p{};
    const std::array<const UiRect*, 3> places{&t.ladder, &t.stories, &t.home};
    for (int i = 0; i < 3; ++i) {
        const UiRect& r = *places[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
        if (ImGui::InvisibleButton("tab", ImVec2(r.w, r.h)) && !covered && i != (stories ? 1 : 0)) p.pressed = i;
        if (ImGui::IsItemHovered()) p.hot = i;
        ImGui::PopID();
    }
    if (!covered && p.pressed < 0)
        for (const ImGuiKey k : {ImGuiKey_Tab, ImGuiKey_GamepadL1, ImGuiKey_GamepadR1})
            if (ImGui::IsKeyPressed(k, false)) p.pressed = stories ? 0 : 1;
    return p;
}

void drawCareerTabs(ImDrawList* dl, const ImGuiRaylibBackend& gui, bool stories, int hot) {
    const float s = gui.scale();
    const CareerTabs t = careerTabs(ImGui::GetIO().DisplaySize.x, s);
    const auto tab = [&](const UiRect& r, ImU32 bg, ImU32 fg, const std::string& label) {
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), bg, r.h * 0.5f);
        theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, r.w - 24.0f * s, label.c_str()), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, fg, label.c_str());
    };
    ImFont* f = gui.display(66.0f * s);
    theme::text(dl, f, fitSize(f, 66.0f * s, t.title.w, tr("Career")), ImVec2(t.title.x, t.title.y + t.title.h * 0.5f), 0.0f, kWhite, tr("Career"));
    for (int i = 0; i < 2; ++i) {
        const bool on = i == (stories ? 1 : 0);
        tab(i == 0 ? t.ladder : t.stories, on ? kWhite : withAlpha(kInk, hot == i ? 0.75f : 0.5f), on ? kInk : kWhite, i == 0 ? tr("The Ladder") : tr("Stories"));
    }
    tab(t.home, hot == 2 ? kInk : kWhite, hot == 2 ? kWhite : kInk, gui.pad() ? keyLabel(tr("Home"), true, padText(PadSymbol::B, *gui.pad())) : std::string(tr("Home")));
}

// ------------------------------------------------------------------------------------------- the heroes
StoryActions StoryScreens::drawStories(const story::Progress& progress, int& shown, CardView& cards, const ImGuiRaylibBackend& gui) {
    StoryActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const auto& all = story::stories();
    const int count = static_cast<int>(all.size());
    const float s = gui.scale();
    turning_.update(ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) || ImGui::IsMouseDown(ImGuiMouseButton_Left), static_cast<double>(io.DeltaTime));
    const MenuKeys keys = covered_ ? MenuKeys{} : menuKeys();
    shown = std::clamp(shown + keys.right, 0, count - 1);
    if (keys.ok && turning_.ready()) a.open = true;
    grow_.resize(all.size(), 0.0f);
    for (int i = 0; i < count; ++i) {
        float& g = grow_[static_cast<std::size_t>(i)];
        const float target = i == shown ? kHeroWide : 1.0f;
        if (g <= 0.0f) g = target;
        g += (target - g) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(target - g) < 0.002f) g = target;
    }
    if (moving_) clock_ += static_cast<double>(io.DeltaTime);
    if (begin("##stories", false)) {
        Canvas c{ImGui::GetWindowDrawList(), gui, cards, io.DisplaySize.x, io.DisplaySize.y, s, turning_.ready(), keys, moving_ ? clock_ : 0.0};
        const StoriesLayout L = storiesLayout(c.w, c.h, s, grow_);
        for (int i = 0; i < count; ++i) {
            const auto k = static_cast<std::size_t>(i);
            const story::Story& st = all[k];
            const UiRect& r = L.columns[k];
            c.fill(r, storyColour(i));
            c.dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), true);
            c.person(st.hero, L.people[k], false);
            const float from = c.h - 340.0f * s;
            c.dl->AddRectFilledMultiColor(ImVec2(r.x, from), ImVec2(r.right(), from + 130.0f * s), withAlpha(storyDark(i), 0.0f), withAlpha(storyDark(i), 0.0f), storyDark(i), storyDark(i));
            c.fill({r.x, from + 130.0f * s, r.w, 210.0f * s}, storyDark(i));
            const float t = std::clamp((grow_[k] - 1.0f) / (kHeroWide - 1.0f), 0.0f, 1.0f);
            if (t < 0.5f) {
                const float show = 1.0f - 2.0f * t, x = r.x + 10.0f * s, room = r.w - 20.0f * s;
                ImFont* f = gui.display(30.0f * s);
                const auto rowsOf = [&](ImFont* font, float size, const std::string& str) { // Two when one is too wide, broken near the middle
                    std::size_t gap = std::string::npos;
                    const auto off = [&](std::size_t at) { return std::abs(static_cast<double>(at) - 0.5 * static_cast<double>(str.size())); };
                    for (std::size_t at = str.find(' '); at != std::string::npos; at = str.find(' ', at + 1))
                        if (gap == std::string::npos || off(at) <= off(gap)) gap = at;
                    if (gap == std::string::npos || textWidth(font, size, str.c_str()) <= room) return std::vector<std::string>{str};
                    return std::vector<std::string>{str.substr(0, gap), str.substr(gap + 1)};
                };
                const auto names = rowsOf(f, 30.0f * s, tr(st.title)), games = rowsOf(gui.body(), 20.0f * s, tr(st.games));
                float y = c.h - 186.0f * s + (names.size() == 1 ? 17.0f * s : 0.0f);
                for (const std::string& row : names) c.line(f, 30.0f * s, {x, y, room, 34.0f * s}, 0.5f, withAlpha(kWhite, show), row), y += 34.0f * s;
                y = c.h - 108.0f * s;
                for (const std::string& row : games) c.line(gui.body(), 20.0f * s, {x, y, room, 26.0f * s}, 0.5f, withAlpha(kWhite, 0.85f * show), row), y += 24.0f * s;
                const int stars = progress.stars(i);
                if (stars > 0) {
                    star(c.dl, ImVec2(r.x + r.w * 0.5f - 22.0f * s, c.h - 42.0f * s), 13.0f * s, withAlpha(kAmber, show));
                    theme::text(c.dl, gui.body(), 22.0f * s, ImVec2(r.x + r.w * 0.5f, c.h - 42.0f * s), 0.0f, withAlpha(kWhite, show), std::to_string(stars).c_str());
                }
            }
            c.dl->PopClipRect();
        }
        const CareerTabPress tab = pressCareerTabs(true, covered_);
        drawCareerTabs(c.dl, gui, true, tab.hot);
        a.ladder = tab.pressed == 0;
        a.home = tab.pressed == 2;
        if (std::abs(grow_[static_cast<std::size_t>(shown)] - kHeroWide) < 0.6f) { // Once there is room for it
            const story::Story& st = all[static_cast<std::size_t>(shown)];
            const UiRect& r = L.columns[static_cast<std::size_t>(shown)];
            c.dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), true);
            c.words(gui.display(76.0f * s), 76.0f * s, L.name, kWhite, tr(st.title), true);
            c.line(gui.body(), 25.0f * s, L.who, 0.0f, kWhite, tr(story::someone(st.hero).name));
            c.line(gui.body(), 23.0f * s, {L.who.x, L.who.y + 34.0f * s, L.who.w, L.who.h}, 0.0f, withAlpha(kWhite, 0.85f), tr(st.games));
            c.words(gui.body(), 27.0f * s, L.pitch, kWhite, tr(st.pitch), true);
            if (c.hit("open", L.go) && c.ready && !covered_) a.open = true;
            const bool begun = progress.begun(shown) || progress.places[static_cast<std::size_t>(shown)].page != Page::Path;
            c.pill(L.go, c.hot ? kOrange : kWhite, c.hot ? kWhite : kInk, gui.bold(), 33.0f * s, c.keyed(begun && !progress.finished(shown) ? tr("Continue") : tr("Start"), PadSymbol::A));
            const std::string about = begun ? trf("{0} of {1} stars", {std::to_string(progress.stars(shown)), std::to_string(3 * story::kChapters)}) : trf("{0} chapters", {std::to_string(story::kChapters)});
            c.line(gui.body(), 24.0f * s, L.about, 0.0f, kWhite, about);
            c.dl->PopClipRect();
        }
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            if (c.hit("hero", L.columns[static_cast<std::size_t>(i)]) && c.ready && !covered_) shown = i;
            ImGui::PopID();
        }
    }
    end();
    return a;
}

// ------------------------------------------------------------------------------------------- the pages
StoryActions StoryScreens::drawPage(const StoryPage& m, CardView& cards, const ImGuiRaylibBackend& gui) {
    StoryActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    story::Place now = m.telling.place();
    now.line = 0;
    if (m.telling.page() == Page::Path) now.chapter = 0; // Moving the marker is no other page
    if (story_ != m.telling.story() || !(seen_ == now)) {
        story_ = m.telling.story();
        seen_ = now;
        turned();
    }
    const story::Line* const spoken = m.telling.line();
    const double dt = static_cast<double>(std::min(io.DeltaTime, 0.1f));
    clock_ += dt, page_ += dt, line_ += dt;
    if (spoken && told_ != m.telling.place()) {
        told_ = m.telling.place();
        line_ = 0.0;
        words_.begin(tr(spoken->says));
    } else if (!spoken) {
        told_.reset();
        sides_ = {};
    }
    if (page_ > 0.25) words_.update(dt); // Once somebody is there to say it
    if (!moving_) words_.finish();
    const SceneLayout L = sceneLayout(io.DisplaySize.x, io.DisplaySize.y, s);
    const bool pointer = ImGui::IsMouseDown(ImGuiMouseButton_Left) && !(spoken && within(L.back, io.MousePos));
    const bool down = !covered_ && (ImGui::IsKeyDown(ImGuiKey_Space) || ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) || pointer);
    const bool was = turning_.ready();
    const story::Turning::Does does = turning_.update(down, static_cast<double>(io.DeltaTime));
    const bool table = m.telling.page() != Page::Path && m.telling.page() != Page::End;
    if (begin("##story", table)) {
        Canvas c{ImGui::GetWindowDrawList(), gui, cards, io.DisplaySize.x, io.DisplaySize.y, s, was, covered_ ? MenuKeys{} : menuKeys(), moving_ ? clock_ : 0.0, page_};
        if (!was) c.keys.ok = false;
        if (spoken) {
            a.next = does == story::Turning::Does::Next && words_.done();
            a.skip = does == story::Turning::Does::Skip;
            if (does == story::Turning::Does::Next) words_.finish();
            scene(c, m);
            if (c.hit("back", L.back)) a.back = true;
            c.pill(L.back, c.hot ? kInk : kWhite, c.hot ? kWhite : kInk, gui.body(), 22.0f * s, c.keyed(tr("Back"), PadSymbol::B));
        } else {
            switch (m.telling.page()) {
                case Page::Path: path(c, m, a); break;
                case Page::Choice:
                case Page::EndChoice: choice(c, m, a); break;
                case Page::Card: card(c, m, a); break;
                default: ending(c, m, a); break;
            }
        }
    }
    end();
    if (covered_) a = {};
    return a;
}

void StoryScreens::path(Canvas& c, const StoryPage& m, StoryActions& a) {
    const story::Telling& t = m.telling;
    const int story = t.story();
    const float s = c.s;
    const auto& gui = c.gui;
    const bool goesOn = t.goesOn(m.progress);
    const StoryPathLayout L = storyPathLayout(c.w, c.h, s, goesOn);
    c.fill({0.0f, 0.0f, c.w, c.h}, storyColour(story));
    c.person(t.what().hero, L.person, false);
    c.line(gui.display(66.0f * s), 66.0f * s, L.title, 0.0f, kWhite, tr(t.what().title));
    c.line(gui.body(), 25.0f * s, L.who, 0.0f, withAlpha(kWhite, 0.85f), std::string(tr(story::someone(t.what().hero).name)) + "  ·  " + tr(t.what().games));

    // The way from ball to ball, in dots
    const auto middle = [&](int i) { const UiRect& r = L.balls[static_cast<std::size_t>(i)]; return ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f); };
    const auto dots = [&](ImVec2 p, ImVec2 q, ImVec2 bend, bool open) {
        const float length = std::hypot(q.x - p.x, q.y - p.y) * 1.12f;
        const int n = std::max(2, static_cast<int>(length / (22.0f * s)));
        for (int i = 1; i < n; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(n), v = 1.0f - u;
            const ImVec2 dot(v * v * p.x + 2.0f * v * u * bend.x + u * u * q.x, v * v * p.y + 2.0f * v * u * bend.y + u * u * q.y);
            const UiRect &name = L.names[3], &under = L.stars[3]; // The turn passes behind its name
            if (dot.y > name.y - 4.0f * s && dot.y < under.bottom() + 4.0f * s && dot.x > name.x + name.w * 0.12f) continue;
            const double pulse = c.clock > 0.0 && open ? std::max(0.0, std::sin(3.2 * c.clock - 0.55 * i)) : 0.0; // They run along to the next ball
            c.dl->AddCircleFilled(dot, (4.5f + 2.2f * static_cast<float>(pulse * pulse)) * s, withAlpha(kWhite, open ? 0.75f : 0.3f));
        }
    };
    for (int i = 0; i + 1 < story::kChapters; ++i) {
        const ImVec2 p = middle(i), q = middle(i + 1);
        dots(p, q, i == 2 ? ImVec2(q.x, p.y) : i == 3 ? ImVec2(p.x, q.y) : ImVec2((p.x + q.x) * 0.5f, p.y), m.progress.open(story, i + 1));
    }
    const int next = m.progress.next(story);
    std::optional<int> picked;
    for (int i = 0; i < story::kChapters; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const story::ChapterRecord& r = m.progress.at(story, i);
        const UiRect& b = L.balls[k];
        const bool open = m.progress.open(story, i), on = i == t.chosen();
        ImVec2 at = middle(i);
        if (on && c.clock > 0.0) at.y -= 5.0f * s * static_cast<float>(std::abs(std::sin(2.6 * c.clock)));
        const float R = b.w * 0.5f * std::max(0.0f, c.up(i));
        ImGui::PushID(i);
        if (c.hit("chapter", {b.x - 6.0f * s, b.y - 6.0f * s, b.w + 12.0f * s, b.h + 40.0f * s}) && c.ready && open) picked = i;
        ImGui::PopID();
        c.dl->AddCircleFilled(at, R + (on ? 10.0f : c.hot && open ? 7.0f : 4.0f) * s, storyColour(story)); // Off the dots
        if (open) {
            c.dl->AddCircleFilled(at, R + (on ? 8.0f : c.hot ? 5.0f : 3.0f) * s, kWhite);
            theme::ball(c.dl, gui.bold(), at, R, i + 1, kWhite);
        } else {
            c.dl->AddCircleFilled(at, R, withAlpha(kInk, 0.42f));
            theme::text(c.dl, gui.bold(), R * 0.9f, at, 0.5f, withAlpha(kWhite, 0.6f), std::to_string(i + 1).c_str());
        }
        c.line(gui.bold(), 23.0f * s, L.names[k], 0.5f, withAlpha(kWhite, open ? 1.0f : 0.55f), tr(t.what().chapters[k].title));
        if (r.won) {
            for (int n = 0; n < 3; ++n)
                star(c.dl, ImVec2(L.stars[k].x + (static_cast<float>(n) + 0.5f) * 28.0f * s, L.stars[k].y + L.stars[k].h * 0.5f), 12.0f * s,
                     (n == 0 || (n == 1 ? r.clean : r.third)) ? rgb(255, 209, 102) : withAlpha(kInk, 0.3f));
        } else if (i == next) {
            c.line(gui.body(), 21.0f * s, {L.names[k].x, L.stars[k].y, L.names[k].w, L.stars[k].h}, 0.5f, withAlpha(kWhite, 0.85f), tr("You are here"));
        }
    }
    if (picked) a.choose = picked;
    else if (c.keys.right != 0 || c.keys.down != 0) a.choose = std::clamp(t.chosen() + (c.keys.right != 0 ? c.keys.right : c.keys.down), 0, story::kChapters - 1);

    c.fill(L.bar, kWhite);
    const StoryFacts f = storyFacts(story, t.chosen());
    c.line(gui.display(46.0f * s), 46.0f * s, {L.about.x, L.about.y, L.about.w, 54.0f * s}, 0.0f, kInk, f.title);
    c.words(gui.body(), 25.0f * s, {L.about.x, L.about.y + 64.0f * s, L.about.w, L.about.h - 64.0f * s}, kMuted, f.line);
    const story::ChapterRecord& r = m.progress.at(story, t.chosen());
    c.starRow(ImVec2(L.goals.x, L.goals.y + L.goals.h * 0.5f), storyGoals(t.chapter()), {r.won, r.clean, r.third}, kInk, L.goals.w);
    for (std::size_t i = 0; i < f.facts.size(); ++i) {
        const UiRect& b = L.facts[i];
        c.fill(b, kPaper, 22.0f * s);
        c.line(gui.body(), 22.0f * s, {b.x + 18.0f * s, b.y + 14.0f * s, b.w - 36.0f * s, 34.0f * s}, 0.0f, kMuted, f.facts[i][0]);
        c.line(gui.bold(), 29.0f * s, {b.x + 18.0f * s, b.y + 48.0f * s, b.w - 36.0f * s, 38.0f * s}, 0.0f, kInk, f.facts[i][1]);
    }
    if (c.hit("play", L.play) && c.ready) a.play = true;
    c.pill(L.play, c.hot ? kOrange : kInk, kWhite, gui.display(goesOn ? 40.0f * s : 62.0f * s), (goesOn ? 40.0f : 62.0f) * s, goesOn ? tr("Continue") : tr("Play"));
    if (c.keys.ok) a.play = true;
    if (goesOn) {
        const bool key = ImGui::IsKeyPressed(ImGuiKey_R, false) || ImGui::IsKeyPressed(kPadX, false);
        if ((c.hit("again", L.again) || key) && c.ready) a.again = true;
        c.pill(L.again, c.hot ? kPaperHover : kPaper, kInk, gui.body(), 23.0f * s, c.keyed(tr("From the start"), PadSymbol::X));
    }
    if (c.hit("back", L.back)) a.back = true;
    c.pill(L.back, c.hot ? kInk : kWhite, c.hot ? kWhite : kInk, gui.body(), 22.0f * s, c.keyed(tr("Back"), PadSymbol::B));
}

} // namespace snooker::ui
