#include "app/ui/menus.hpp"

#include "app/ui/rank_view.hpp"
#include "app/branding.hpp"
#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/rank_view.hpp"
#include "app/ui/story_screens.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace snooker::ui {

namespace {

using namespace theme;
using text::tr;
using text::trf;

bool segmented(const char* id, int& value, const char* const* labels, int count, float width) {
    bool changed = false;
    ImGui::PushID(id);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, ImGui::GetStyle().FramePadding.y));
    const float gap = ImGui::GetStyle().ItemSpacing.x * 0.6f;
    const float w = (width - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        const bool sel = value == i;
        if (theme::button(labels[i], ImVec2(w, 0.0f), sel ? kBlue : kPaper, sel ? kBlueHover : kPaperHover,
                          sel ? kWhite : kInk) &&
            !sel) {
            value = i;
            changed = true;
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}

// Round swatches, and under them the name of the chosen (or pointed at) one. True when the choice changed.
bool clothRow(const char* id, int& value, const items::Holdings& mine, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale(), room = ImGui::GetContentRegionAvail().x;
    const float step = std::min(50.0f * s, (room - 6.0f * s) / static_cast<float>(career::kLooks)), d = 0.8f * step;
    const int current = career::usableLook(mine, value);
    int shown = current;
    bool changed = false;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    for (int i = 0; i < career::kLooks; ++i) {
        const auto n = static_cast<std::size_t>(i);
        const bool open = career::lookUnlocked(mine, i);
        const ImVec2 c(p.x + d * 0.5f + step * static_cast<float>(i) + 6.0f * s, p.y + d * 0.5f + 4.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(c.x - d * 0.5f, c.y - d * 0.5f));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("look", ImVec2(d, d), ImGuiButtonFlags_EnableNav) && open && i != current) {
            value = i;
            changed = true;
        }
        if (ImGui::IsItemHovered() || (gui.pad() && ImGui::IsItemFocused())) shown = i;
        ImGui::PopID();
        const career::Rgb col = career::cloths()[n].swatch;
        dl->AddCircleFilled(c, d * 0.5f, rgb(col.r, col.g, col.b, open ? 255 : 70));
        if (i == (changed ? value : current)) dl->AddCircle(c, d * 0.5f + 3.0f * s, kInk, 0, 3.0f * s);
        if (!open) dl->AddLine(ImVec2(c.x - d * 0.2f, c.y + d * 0.2f), ImVec2(c.x + d * 0.2f, c.y - d * 0.2f), kMuted, 3.0f * s);
    }
    ImGui::PopID();
    const auto n = static_cast<std::size_t>(shown);
    const char* name = tr(career::cloths()[n].name);
    const std::string how = career::howToGetLook(mine, shown), line = how.empty() ? std::string(name) : name + std::string("  ·  ") + how;
    theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, room - 6.0f * s, line.c_str()), ImVec2(p.x + 6.0f * s, p.y + d + 25.0f * s), 0.0f, kInk, line.c_str());
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(step * static_cast<float>(career::kLooks), d + 40.0f * s));
    return changed;
}

// A small drawing of it: the wall and what hangs there, the floor, the table under its lamp.
void roomPicture(ImDrawList* dl, rooms::Room room, ImVec2 at, ImVec2 size, float s) {
    struct Paint {
        ImU32 wall, floor, lamp;
    };
    static constexpr Paint kPaint[rooms::kRooms] = {{rgb(38, 38, 46), rgb(64, 48, 38), rgb(255, 250, 235)}, {rgb(112, 60, 34), rgb(150, 98, 58), rgb(255, 214, 140)},
                                                    {rgb(14, 22, 54), rgb(26, 32, 62), rgb(214, 232, 255)}, {rgb(74, 44, 92), rgb(56, 46, 70), rgb(255, 236, 250)},
                                                    {rgb(240, 240, 244), rgb(214, 216, 222), rgb(255, 255, 255)}};
    const Paint& p = kPaint[static_cast<std::size_t>(room)];
    const auto pt = [&](float x, float y) { return ImVec2(at.x + x * size.x, at.y + y * size.y); };
    const float r = 8.0f * s;
    dl->AddRectFilled(at, pt(1.0f, 0.62f), p.wall, r, ImDrawFlags_RoundCornersTop);
    dl->AddRectFilled(pt(0.0f, 0.62f), pt(1.0f, 1.0f), p.floor, r, ImDrawFlags_RoundCornersBottom);
    const auto block = [&](float x0, float y0, float x1, float y1, ImU32 c) { dl->AddRectFilled(pt(x0, y0), pt(x1, y1), c); };
    switch (room) {
        case rooms::Room::Plain:
            for (int i = 0; i < 4; ++i) block(0.06f + 0.23f * static_cast<float>(i), 0.14f, 0.25f + 0.23f * static_cast<float>(i), 0.52f, rgb(50, 50, 60));
            break;
        case rooms::Room::Club: // The bar, and pictures under brass lamps
            block(0.30f, 0.20f, 0.70f, 0.60f, rgb(78, 38, 20));
            for (int i = 0; i < 6; ++i) block(0.33f + 0.06f * static_cast<float>(i), 0.27f, 0.36f + 0.06f * static_cast<float>(i), 0.42f, i % 2 ? rgb(240, 176, 70) : rgb(206, 92, 48));
            for (const float x : {0.07f, 0.78f}) block(x, 0.20f, x + 0.15f, 0.46f, rgb(214, 170, 96)), block(x + 0.02f, 0.25f, x + 0.13f, 0.42f, rgb(40, 96, 74));
            break;
        case rooms::Room::Arena: // The screens over the crowd
            for (const float x : {0.08f, 0.53f}) block(x, 0.12f, x + 0.39f, 0.36f, rgb(42, 120, 235));
            for (int i = 0; i < 13; ++i) dl->AddCircleFilled(pt(0.04f + 0.077f * static_cast<float>(i), i % 2 ? 0.52f : 0.56f), 0.035f * size.x, rgb(58, 74, 128));
            break;
        case rooms::Room::Loft: // Neon on the bricks, the city behind the glass
            block(0.28f, 0.14f, 0.72f, 0.58f, rgb(24, 24, 60));
            for (int i = 0; i < 6; ++i) block(0.31f + 0.07f * static_cast<float>(i), 0.26f + 0.05f * static_cast<float>(i * 5 % 4), 0.36f + 0.07f * static_cast<float>(i), 0.58f, rgb(96, 84, 168));
            dl->AddCircle(pt(0.14f, 0.34f), 0.07f * size.x, rgb(255, 72, 176), 0, 2.5f * s);
            dl->AddCircle(pt(0.86f, 0.34f), 0.07f * size.x, rgb(64, 224, 255), 0, 2.5f * s);
            break;
        case rooms::Room::Studio: // The columns of the menus
            for (int i = 0; i < 5; ++i) {
                static constexpr ImU32 kColumns[] = {kBlue, kRed, kGreen, kOrange, rgb(94, 46, 160)};
                block(0.2f * static_cast<float>(i) + 0.02f, 0.16f, 0.2f * static_cast<float>(i) + 0.18f, 0.62f, kColumns[i]);
            }
            break;
    }
    dl->AddQuadFilled(pt(0.26f, 0.60f), pt(0.74f, 0.60f), pt(0.90f, 0.86f), pt(0.10f, 0.86f), rgb(48, 26, 16));
    dl->AddQuadFilled(pt(0.29f, 0.625f), pt(0.71f, 0.625f), pt(0.84f, 0.825f), pt(0.16f, 0.825f), rgb(24, 150, 84));
    dl->AddRectFilled(pt(0.33f, 0.05f), pt(0.67f, 0.10f), p.lamp, 2.0f * s);
}

// One picture for each, the chosen one with a ring. The one clicked, if it is another.
std::optional<rooms::Room> roomRow(rooms::Room now, std::array<UiRect, rooms::kRooms>& tiles, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale(), wide = ImGui::GetContentRegionAvail().x, gap = 8.0f * s, edge = 4.0f * s;
    const ImVec2 size((wide - 2.0f * edge - gap * static_cast<float>(rooms::kRooms - 1)) / static_cast<float>(rooms::kRooms), 62.0f * s);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::optional<rooms::Room> picked;
    ImGui::PushID("room");
    for (int i = 0; i < rooms::kRooms; ++i) {
        const auto room = static_cast<rooms::Room>(i);
        const ImVec2 at(p.x + edge + (size.x + gap) * static_cast<float>(i), p.y + edge), end(at.x + size.x, at.y + size.y);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("pick", ImVec2(size.x, size.y + 24.0f * s), ImGuiButtonFlags_EnableNav) && room != now) picked = room;
        const bool over = ImGui::IsItemHovered() || (gui.pad() && ImGui::IsItemFocused());
        ImGui::PopID();
        roomPicture(dl, room, at, size, s);
        tiles[static_cast<std::size_t>(i)] = {at.x, at.y, size.x, size.y};
        if (room == now || over) dl->AddRect(ImVec2(at.x - edge, at.y - edge), ImVec2(end.x + edge, end.y + edge), room == now ? kInk : kMuted, 11.0f * s, 0, 3.0f * s);
        const char* name = rooms::nameOf(room);
        const float px = fitSize(gui.body(), 19.0f * s, size.x, name);
        theme::text(dl, gui.body(), px, ImVec2(at.x + 0.5f * size.x, end.y + 16.0f * s), 0.5f, kInk, name);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(wide, size.y + 32.0f * s));
    return picked;
}

void heading(const char* label, const ImGuiRaylibBackend& gui) {
    ImGui::Dummy(ImVec2(0.0f, 4.0f * gui.scale()));
    ImGui::PushFont(gui.bold());
    ImGui::SetWindowFontScale(0.82f);
    ImGui::TextUnformatted(label);
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopFont();
}

void centreNext(ImVec2 size) {
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(d.x * 0.5f, d.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
}

constexpr ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;

// Colour block across the top of a panel with its title in it. The window must have been begun.
void titleBlock(const char* title, ImU32 bg, ImU32 fg, float height, ImDrawFlags corners, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetWindowPos();
    const float w = ImGui::GetWindowWidth();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + height), bg, ImGui::GetStyle().WindowRounding, corners);
    const float pad = ImGui::GetStyle().WindowPadding.x;
    const float size = fitSize(gui.display(62.0f * s), 62.0f * s, w - pad * 2.0f, title);
    theme::text(dl, gui.display(size), size, ImVec2(p.x + pad, p.y + height * 0.5f), 0.0f, fg, title);
    ImGui::SetCursorPosY(height + ImGui::GetStyle().WindowPadding.y);
}

// What both players did, side by side, under their names. Returns its height. Below it come so many
// rows of buttons; the last figures give way when the panel would not fit the window.
float matchFigures(ImDrawList* dl, const DecisionModel& d, ImVec2 p, float inner, const ImGuiRaylibBackend& gui, int buttonRows = 1) {
    const float s = gui.scale(), row = 38.0f * s, left = p.x + inner * 0.17f, right = p.x + inner * 0.83f;
    float y = p.y + 14.0f * s;
    const auto chalk = [&] {
        if (d.chalk.empty()) return;
        const float cube = 26.0f * s, room = inner - cube - 52.0f * s, size = fitSize(gui.bold(), 24.0f * s, room, d.chalk.c_str());
        const float w = cube + 12.0f * s + textWidth(gui.bold(), size, d.chalk.c_str()), x = p.x + 0.5f * (inner - w);
        dl->AddRectFilled(ImVec2(x - 18.0f * s, y - 4.0f * s), ImVec2(x + w + 18.0f * s, y + 38.0f * s), kPaper, 21.0f * s);
        chalkCube(dl, ImVec2(x + 0.5f * cube, y + 17.0f * s), cube);
        theme::text(dl, gui.bold(), size, ImVec2(x + cube + 12.0f * s, y + 17.0f * s), 0.0f, kInk, d.chalk.c_str());
        y += 50.0f * s;
    };
    if (!d.rank.empty()) {
        chip(dl, gui.bold(), fitSize(gui.bold(), 24.0f * s, inner - 40.0f * s, d.rank.c_str()), ImVec2(p.x + inner * 0.5f, y + 10.0f * s), 0.5f, kInk, kWhite, d.rank.c_str());
        y += 56.0f * s;
    }
    if (d.stats.empty()) {
        chalk();
        return y - p.y;
    }
    for (const int side : {0, 1}) {
        const char* name = d.names[static_cast<std::size_t>(side)].c_str();
        theme::text(dl, gui.bold(), fitSize(gui.bold(), 25.0f * s, inner * 0.32f, name), ImVec2(side == 0 ? left : right, y), 0.5f, kInk, name);
    }
    y += 32.0f * s;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float below = (4.0f + (d.record.empty() ? 0.0f : 44.0f) + (d.chalk.empty() ? 0.0f : 50.0f)) * s +
                        static_cast<float>(buttonRows) * (style.ItemSpacing.y + 56.0f * s) + style.WindowPadding.y;
    const float taken = y - 0.5f * row - ImGui::GetWindowPos().y + below;
    const int shown = figuresThatFit(ImGui::GetIO().DisplaySize.y - 2.0f * kResultEdge * s - taken, row, static_cast<int>(d.stats.size()));
    for (std::size_t i = 0; i < static_cast<std::size_t>(shown); ++i, y += row) {
        const StatRow& r = d.stats[i];
        if (i % 2 == 0) dl->AddRectFilled(ImVec2(p.x, y - row * 0.5f), ImVec2(p.x + inner, y + row * 0.5f), kPaper, 12.0f * s);
        theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, inner * 0.44f, r.label.c_str()), ImVec2(p.x + inner * 0.5f, y), 0.5f, kMuted, r.label.c_str());
        theme::text(dl, gui.bold(), 27.0f * s, ImVec2(left, y), 0.5f, r.better == 0 ? kBlue : kInk, r.left.c_str());
        theme::text(dl, gui.bold(), 27.0f * s, ImVec2(right, y), 0.5f, r.better == 1 ? kBlue : kInk, r.right.c_str());
    }
    y += 4.0f * s;
    if (!d.record.empty()) {
        const float size = fitSize(gui.bold(), 24.0f * s, inner - 40.0f * s, d.record.c_str());
        chip(dl, gui.bold(), size, ImVec2(p.x + inner * 0.5f, y + 14.0f * s), 0.5f, kAmber, kInk, d.record.c_str());
        y += 44.0f * s;
    }
    chalk();
    return y - p.y;
}

// "Break and run" on a gold plate. Returns its height.
float momentPlate(ImDrawList* dl, const std::string& moment, ImVec2 p, float inner, const ImGuiRaylibBackend& gui) {
    if (moment.empty()) return 0.0f;
    const float s = gui.scale(), h = 72.0f * s;
    dl->AddRectFilled(p, ImVec2(p.x + inner, p.y + h), kAmber, 26.0f * s);
    ImFont* f = gui.display(46.0f * s);
    theme::text(dl, f, fitSize(f, 46.0f * s, inner - 40.0f * s, moment.c_str()), ImVec2(p.x + inner * 0.5f, p.y + h * 0.5f), 0.5f, kInk, moment.c_str());
    return h + 18.0f * s;
}

struct ColumnLook {
    ImU32 bg;
    ImU32 fg;
};
ColumnLook columnLook(GameRulesetType mode) {
    switch (mode) {
        case GameRulesetType::Heyball:
        case GameRulesetType::AmericanEightBall: return {kBlue, kWhite};
        case GameRulesetType::NineBall:
        case GameRulesetType::ChineseNineBall: return {kAmber, kInk};
        case GameRulesetType::Snooker: return {kGreen, kWhite};
    }
    return {kBlue, kWhite};
}

// The newer version: its number on a ball, and a badge that says what a press does.
void newerBall(ImDrawList* dl, const ImGuiRaylibBackend& gui, const UiRect& at, const update::Shown& u, bool hot, bool marked) {
    using update::Stage;
    const ImVec2 c(at.x + at.w * 0.5f, at.y + at.h * 0.5f);
    const float r = at.w * 0.5f * (hot ? 1.08f : 1.0f);
    dl->AddCircleFilled(ImVec2(c.x + r * 0.08f, c.y + r * 0.16f), r * 1.1f, withAlpha(kInk, 0.25f));
    dl->AddCircleFilled(c, r * 1.1f, kWhite);
    theme::ball(dl, gui.bold(), c, r, u.number, kInk);
    const bool loading = u.stage == Stage::Loading || u.stage == Stage::Loaded || u.stage == Stage::Starting;
    if (loading) {
        constexpr float kTop = -1.5707963f;
        dl->AddCircle(c, r * 1.3f, withAlpha(kInk, 0.35f), 0, r * 0.2f);
        dl->PathArcTo(c, r * 1.3f, kTop, kTop + 6.2831853f * u.done, 48);
        dl->PathStroke(kWhite, 0, r * 0.2f);
    }
    if (marked) dl->AddCircle(c, r * 1.54f, kWhite, 0, r * 0.13f);
    if (loading && u.stage != Stage::Loaded) return;
    const ImVec2 b(c.x + r * 0.78f, c.y + r * 0.72f);
    const float q = r * 0.5f, k = q * 0.42f, w = q * 0.24f;
    dl->AddCircleFilled(b, q * 1.18f, kWhite);
    dl->AddCircleFilled(b, q, u.stage == Stage::Failed ? kBlue : kGreen);
    const auto line = [&](float x0, float y0, float x1, float y1) { dl->AddLine(ImVec2(b.x + x0 * k, b.y + y0 * k), ImVec2(b.x + x1 * k, b.y + y1 * k), kWhite, w); };
    if (u.stage == Stage::Offered) { // Down
        line(0.0f, -1.2f, 0.0f, 1.0f);
        const ImVec2 v[3]{{b.x - k, b.y + 0.1f * k}, {b.x, b.y + 1.15f * k}, {b.x + k, b.y + 0.1f * k}};
        dl->AddPolyline(v, 3, kWhite, 0, w);
    } else if (u.stage == Stage::Loaded) { // Play
        dl->AddTriangleFilled(ImVec2(b.x - 0.7f * k, b.y - 1.1f * k), ImVec2(b.x - 0.7f * k, b.y + 1.1f * k), ImVec2(b.x + 1.2f * k, b.y), kWhite);
    } else { // Out, to the website
        line(-0.95f, 0.95f, 0.85f, -0.85f);
        const ImVec2 v[3]{{b.x - 0.45f * k, b.y - 0.95f * k}, {b.x + 0.95f * k, b.y - 0.95f * k}, {b.x + 0.95f * k, b.y + 0.45f * k}};
        dl->AddPolyline(v, 3, kWhite, 0, w);
    }
}

} // namespace

MenuActions Menus::drawStart(StartChoice& c, bool newHere, const moments::SavedMatch* unfinished, const HomeRank& mine, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();

    // Keyboard: left/right change the focused row, up/down move between the games and the tiles
    std::vector<int> tiles = homeTiles(c);
    int nTiles = static_cast<int>(tiles.size());
    const text::Language otherLanguage = text::chinese() ? text::Language::English : text::Language::Chinese;
    const bool ranked = c.ranked && c.play == PlayMode::VsAI;
    const HomeCard about = ranked ? homeCard(false, mine.unfinished, c.mode) : homeCard(newHere, unfinished, c.mode);
    const bool offer = about.kind != HomeCard::Kind::None, resumes = about.kind == HomeCard::Kind::Unfinished;
    if (resumes && focus_ == kFocusOfferSkip) focus_ = kFocusOfferStart;
    const bool newer = update_.stage != update::Stage::None;
    if ((!newer && focus_ == kFocusUpdate) || (!offer && (focus_ == kFocusOfferStart || focus_ == kFocusOfferSkip))) focus_ = gui.pad() ? kFocusGames : kFocusNone;
    if (gui.pad() && focus_ == kFocusNone) focus_ = offer ? kFocusOfferStart : kFocusGames;
    if (!io.WantTextInput && !covered_) {
        const MenuKeys k = menuKeys();
        focus_ = stepHomeFocus(focus_, k.down, nTiles, offer);
        if (k.right != 0) {
            if (focus_ == kFocusNone) focus_ = kFocusGames;
            if (focus_ < kFocusNone) focus_ = stepHomeChip(focus_, k.right, about.buttons(), newer);
            else if (focus_ == kFocusGames) stepHomeMode(c, k.right);
            else if (focus_ <= nTiles) stepHomeOption(c, tiles[static_cast<std::size_t>(focus_ - 1)], k.right);
            else focus_ = std::clamp(focus_ + k.right, nTiles + 1, nTiles + 4);
        }
        if (k.ok) {
            if (focus_ == kFocusLanguage) a.language = otherLanguage;
            else if (focus_ == kFocusControls) a.showControls = true;
            else if (focus_ == kFocusCues) a.cues = true;
            else if (focus_ == kFocusCard) a.myCard = true;
            else if (focus_ == kFocusStore) a.store = true;
            else if (focus_ == kFocusQuit) a.quit = true;
            else if (focus_ == kFocusUpdate) a.update = true;
            else if (focus_ == kFocusOfferStart) (resumes ? a.resumeMatch : a.offerStart) = true;
            else if (focus_ == kFocusOfferSkip) a.offerSkip = true;
            else if (focus_ == nTiles + 1) a.training = true;
            else if (focus_ == nTiles + 2) a.career = true;
            else if (focus_ == nTiles + 3) a.online = true;
            else a.startMatch = true;
        }
    }
    tiles = homeTiles(c); // The game may have changed
    nTiles = static_cast<int>(tiles.size());
    if (!gui.pad() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) focus_ = kFocusNone;
    focus_ = std::min(focus_, nTiles + 4);

    // The chosen game's column eases open
    for (std::size_t i = 0; i < 3; ++i) {
        const float target = c.mode == kHomeModes[i] ? kColumnWide : 1.0f;
        if (grow_[i] <= 0.0f) grow_[i] = target;
        grow_[i] += (target - grow_[i]) * (1.0f - std::exp(-io.DeltaTime * 14.0f));
        if (std::abs(target - grow_[i]) < 0.002f) grow_[i] = target;
    }
    const auto chosenColumn = static_cast<std::size_t>(homeColumn(c.mode));
    const HomeLayout L = homeLayout(io.DisplaySize.x, io.DisplaySize.y, s, grow_, nTiles, static_cast<int>(chosenColumn));

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##start", nullptr,
                     kPanelFlags | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus |
                         ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const auto hit = [](const char* id, const UiRect& r) {
            ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
            return ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
        };
        const auto fill = [dl](const UiRect& r, ImU32 col, float rounding) {
            dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding);
        };

        // Top right, over the last column: kept above it so clicks reach these first
        const float chipSize = 22.0f * s, chipH = chipSize * 1.9f;
        const float quitW = chipWidth(gui.body(), chipSize, tr("Quit")), helpW = chipWidth(gui.body(), chipSize, tr("Controls"));
        const UiRect quit{io.DisplaySize.x - 44.0f * s - quitW, 36.0f * s, quitW, chipH};
        const UiRect help{quit.x - 10.0f * s - helpW, quit.y, helpW, chipH};
        const char* other = text::chinese() ? text::kEnglishName : text::kChineseName;
        const float langW = chipWidth(gui.body(), chipSize, other);
        const float cuesW = chipWidth(gui.body(), chipSize, tr("Cues"));
        const UiRect cuesChip{help.x - 10.0f * s - cuesW, quit.y, cuesW, chipH};
        const float cardW = chipWidth(gui.body(), chipSize, tr("My card"));
        const UiRect cardChip{cuesChip.x - 10.0f * s - cardW, quit.y, cardW, chipH};
        const float storeW = chipWidth(gui.body(), chipSize, tr("Store"));
        const UiRect storeChip{cardChip.x - 10.0f * s - storeW, quit.y, storeW, chipH};
        const UiRect lang{storeChip.x - 10.0f * s - langW, quit.y, langW, chipH};
        if (hit("quit", quit)) a.quit = true;
        const bool quitHot = ImGui::IsItemHovered() || focus_ == kFocusQuit;
        if (hit("controls", help)) a.showControls = true;
        const bool helpHot = ImGui::IsItemHovered() || focus_ == kFocusControls;
        if (hit("cues", cuesChip)) a.cues = true;
        const bool cuesHot = ImGui::IsItemHovered() || focus_ == kFocusCues;
        if (hit("mycard", cardChip)) a.myCard = true;
        const bool cardHot = ImGui::IsItemHovered() || focus_ == kFocusCard;
        if (hit("store", storeChip)) a.store = true;
        const bool storeHot = ImGui::IsItemHovered() || focus_ == kFocusStore;
        if (hit("language", lang)) a.language = otherLanguage;
        const bool langHot = ImGui::IsItemHovered() || focus_ == kFocusLanguage;

        // The name, and beside it the newer version of the game
        const float ns = 66.0f * s;
        ImFont* nf = gui.display(ns);
        const float nameW = textWidth(nf, ns, app::brand::kName), ballR = 30.0f * s;
        updateBall_ = newer ? UiRect{44.0f * s + nameW + 36.0f * s, 58.0f * s - ballR, 2.0f * ballR, 2.0f * ballR} : UiRect{};
        if (newer && hit("update", updateBall_)) a.update = true;
        const bool updateHot = newer && ImGui::IsItemHovered();

        // The game picked with this frame's press has its card from the next one
        const bool card = offer && grow_[chosenColumn] >= kColumnWide && c.mode == kHomeModes[chosenColumn];
        UiRect first = L.offerStart;
        if (resumes) first.w = L.offer.right() - 26.0f * s - first.x;
        if (card && hit("offer_start", first)) (resumes ? a.resumeMatch : a.offerStart) = true;
        const bool startHot = card && ImGui::IsItemHovered();
        if (card && !resumes && hit("offer_skip", L.offerSkip)) a.offerSkip = true;
        const bool skipHot = card && !resumes && ImGui::IsItemHovered();
        if (card) hit("offer", L.offer); // Clicks on the card itself choose nothing

        // Three games
        for (std::size_t i = 0; i < 3; ++i) {
            const UiRect& r = L.columns[i];
            const GameRulesetType mode = kHomeModes[i];
            const ColumnLook look = columnLook(mode);
            const bool chosen = c.mode == mode;
            ImGui::PushID(static_cast<int>(i));
            if (hit("game", r)) {
                c.mode = mode;
                focus_ = kFocusNone;
            }
            const bool hot = ImGui::IsItemHovered() && !chosen;
            ImGui::PopID();
            fill(r, look.bg, 0.0f);
            dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), true);
            const float R = L.ball * 0.5f;
            const ImVec2 bc(r.right() + 70.0f * s - R, -60.0f * s + R + (hot ? 10.0f * s : 0.0f));
            if (mode == GameRulesetType::Heyball) dl->AddCircle(bc, R + 4.0f * s, withAlpha(kWhite, 0.28f), 0, 9.0f * s);
            theme::ball(dl, gui.ballDigits(), bc, R,
                        mode == GameRulesetType::Heyball ? 8 : (mode == GameRulesetType::NineBall ? 9 : 0),
                        snookerBallColor(BallColor::Red));

            // Name (two lines when it has two words) and, for the chosen game, one line about it
            const float t = std::clamp((grow_[i] - 1.0f) / (kColumnWide - 1.0f), 0.0f, 1.0f);
            const float x = r.x + 44.0f * s, room = ((offer || ranked) && i == chosenColumn ? std::min(r.right(), L.offer.x + 24.0f * s) - r.x : r.w) - 88.0f * s;
            std::string word = text::modeName(mode == GameRulesetType::Heyball && c.americanEight ? GameRulesetType::AmericanEightBall : mode), second; // "Chinese" or "American" 8-Ball
            if (const auto sp = word.find(' '); sp != std::string::npos) {
                second = word.substr(sp + 1);
                word.resize(sp);
            }
            const float want = (74.0f + 50.0f * t) * s;
            ImFont* tf = gui.display(want);
            const float size = std::min(fitSize(tf, want, room, word.c_str()),
                                        second.empty() ? want : fitSize(tf, want, room, second.c_str()));
            float y = r.bottom() - 68.0f * s - size * 0.42f; // The font leaves a wide margin around its letters
            if (!second.empty()) {
                theme::text(dl, tf, size, ImVec2(x, y), 0.0f, look.fg, second.c_str());
                y -= size * 0.68f;
            }
            theme::text(dl, tf, size, ImVec2(x, y), 0.0f, look.fg, word.c_str());
            const char* blurb = modeBlurb(chosen ? playedMode(c) : mode);
            const float bs = fitSize(gui.body(), 30.0f * s, room, blurb);
            if (t > 0.02f)
                theme::text(dl, gui.body(), bs, ImVec2(x, r.bottom() - 52.0f * s), 0.0f, withAlpha(look.fg, t * t),
                            blurb);
            if (chosen && focus_ == kFocusGames)
                dl->AddRect(ImVec2(r.x + 8.0f * s, r.y + 8.0f * s), ImVec2(r.right() - 8.0f * s, r.bottom() - 8.0f * s),
                            look.fg, 18.0f * s, 0, 5.0f * s);
            dl->PopClipRect();
        }
        if (ranked && grow_[chosenColumn] >= kColumnWide && c.mode == kHomeModes[chosenColumn]) {
            const RankCard rank = rankCard(mine.standing, mine.unfinished);
            rankCardPicture(dl, gui, mine.cards, rank, L.offer, mine.t);
            if (card) {
                const float w = first.w;
                theme::text(dl, gui.body(), fitSize(gui.body(), 19.0f * s, w, (rank.game + "  \u00b7  " + rank.score).c_str()), ImVec2(first.x, first.y - 13.0f * s), 0.0f, withAlpha(kWhite, 0.86f), (rank.game + "  \u00b7  " + rank.score).c_str());
                fill(first, startHot ? rgb(20, 146, 87) : kGreen, first.h * 0.5f);
                if (focus_ == kFocusOfferStart) dl->AddRect(ImVec2(first.x - 5.0f * s, first.y - 5.0f * s), ImVec2(first.right() + 5.0f * s, first.bottom() + 5.0f * s), kWhite, first.h * 0.5f + 5.0f * s, 0, 4.0f * s);
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 25.0f * s, first.w - 24.0f * s, tr("Continue")), ImVec2(first.x + first.w * 0.5f, first.y + first.h * 0.5f), 0.5f, kWhite, tr("Continue"));
            }
        } else if (card) {
            fill(L.offer, kWhite, 26.0f * s);
            const float x = L.offerStart.x, w = L.offer.right() - 26.0f * s - x;
            const char* title = resumes ? tr("Unfinished match") : tr("New here?");
            theme::text(dl, gui.display(36.0f * s), fitSize(gui.display(36.0f * s), 36.0f * s, w, title), ImVec2(x, L.offer.y + 44.0f * s), 0.0f, kInk, title);
            if (resumes) {
                const auto line = [&](ImFont* font, float at, ImU32 col, const std::string& what) {
                    theme::text(dl, font, fitSize(font, 22.0f * s, w, what.c_str()), ImVec2(x, L.offer.y + at * s), 0.0f, col, what.c_str());
                };
                line(gui.body(), 85.0f, kMuted, about.game);
                line(gui.bold(), 114.0f, kInk, about.score);
            } else {
                theme::paragraph(dl, gui.body(), 22.0f * s, ImVec2(x, L.offer.y + 74.0f * s), w, kMuted, tr("Learn the shots in 7 short lessons."));
            }
            const auto pill = [&](const UiRect& r, bool hot, bool marked, ImU32 bg, ImU32 hover, ImU32 fg, const char* label) {
                fill(r, hot ? hover : bg, r.h * 0.5f);
                if (marked) dl->AddRect(ImVec2(r.x - 5.0f * s, r.y - 5.0f * s), ImVec2(r.right() + 5.0f * s, r.bottom() + 5.0f * s), kBlue, r.h * 0.5f + 5.0f * s, 0, 4.0f * s);
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 25.0f * s, r.w - 24.0f * s, label), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, fg, label);
            };
            pill(first, startHot, focus_ == kFocusOfferStart, kGreen, rgb(20, 146, 87), kWhite, resumes ? tr("Continue") : tr("Start"));
            if (!resumes) pill(L.offerSkip, skipHot, focus_ == kFocusOfferSkip, kPaper, kPaperHover, kInk, tr("Skip"));
        }
        // The name sits on the first column's ball once that column narrows, so it gets a dark plate there
        const float narrow = 1.0f - std::clamp((grow_[0] - 1.0f) / (kColumnWide - 1.0f), 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(20.0f * s, 26.0f * s), ImVec2(68.0f * s + nameW, 90.0f * s),
                          withAlpha(kInk, narrow), 32.0f * s);
        theme::text(dl, nf, ns, ImVec2(44.0f * s, 58.0f * s), 0.0f, kWhite, app::brand::kName);
        if (newer) newerBall(dl, gui, updateBall_, update_, updateHot, focus_ == kFocusUpdate);
        if (testAccount_) chip(dl, gui.body(), chipSize, ImVec2(44.0f * s, 122.0f * s), 0.0f, kOrange, kWhite, tr("Test account: everything unlocked"));
        chip(dl, gui.body(), chipSize, ImVec2(quit.x, quit.y + chipH * 0.5f), 0.0f, quitHot ? kInk : kWhite,
             quitHot ? kWhite : kInk, tr("Quit"));
        chip(dl, gui.body(), chipSize, ImVec2(help.x, help.y + chipH * 0.5f), 0.0f, helpHot ? kInk : kWhite,
             helpHot ? kWhite : kInk, tr("Controls"));
        chip(dl, gui.body(), chipSize, ImVec2(cuesChip.x, cuesChip.y + chipH * 0.5f), 0.0f, cuesHot ? kInk : kWhite, cuesHot ? kWhite : kInk, tr("Cues"));
        chip(dl, gui.body(), chipSize, ImVec2(cardChip.x, cardChip.y + chipH * 0.5f), 0.0f, cardHot ? kInk : kWhite, cardHot ? kWhite : kInk, tr("My card"));
        chip(dl, gui.body(), chipSize, ImVec2(storeChip.x, storeChip.y + chipH * 0.5f), 0.0f, storeHot ? kInk : kWhite, storeHot ? kWhite : kInk, tr("Store"));
        chip(dl, gui.body(), chipSize, ImVec2(lang.x, lang.y + chipH * 0.5f), 0.0f, langHot ? kInk : kWhite,
             langHot ? kWhite : kInk, other);

        if (gui.pad() && !covered_) {
            const auto key = [&](PadSymbol p) { return padText(p, *gui.pad()); };
            const bool plays = focus_ >= kFocusGames && (focus_ <= nTiles || focus_ == nTiles + 4);
            std::string keys = key(PadSymbol::A) + " " + (plays ? tr("Play") : tr("Choose"));
            if (plays && focus_ <= nTiles) keys += "    " + key(PadSymbol::DpadSides) + " " + tr("Change");
            chip(dl, gui.body(), 20.0f * s, ImVec2(quit.right(), quit.bottom() + 32.0f * s), 1.0f, withAlpha(kInk, 0.88f), kWhite, keys.c_str());
        }

        // Options: click for the next value, right-click for the one before
        fill(L.bar, kWhite, 0.0f);
        for (int i = 0; i < nTiles; ++i) {
            const UiRect& r = L.tiles[static_cast<std::size_t>(i)];
            const int tile = tiles[static_cast<std::size_t>(i)];
            ImGui::PushID(100 + i);
            if (hit("option", r)) stepHomeOption(c, tile, 1);
            const bool hot = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) stepHomeOption(c, tile, -1);
            ImGui::PopID();
            const HomeOption o = homeOption(c, tile);
            const float fade = o.enabled ? 1.0f : 0.45f;
            fill(r, hot && o.enabled ? kPaperHover : withAlpha(kPaper, o.enabled ? 1.0f : 0.6f), 22.0f * s);
            if (focus_ == i + 1)
                dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), kBlue, 22.0f * s, 0, 4.0f * s);
            const float x = r.x + 24.0f * s, room = r.w - 48.0f * s;
            theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, room, o.label.c_str()),
                        ImVec2(x, r.y + r.h * 0.30f), 0.0f, withAlpha(kMuted, fade), o.label.c_str());
            theme::text(dl, gui.bold(), fitSize(gui.bold(), 36.0f * s, room, o.value.c_str()),
                        ImVec2(x, r.y + r.h * 0.58f), 0.0f, withAlpha(kInk, fade), o.value.c_str());
            // How many choices there are, and which one this is
            if (o.enabled)
                for (int k = 0; k < o.count; ++k)
                    dl->AddCircleFilled(ImVec2(x + 3.0f * s + static_cast<float>(k) * 12.0f * s, r.y + r.h * 0.84f),
                                        3.2f * s, k == o.index ? kBlue : rgb(187, 193, 210));
        }

        const auto wide = [&](const char* id, const UiRect& r, int focus, ImU32 bg, ImU32 hover, const char* label) {
            const bool clicked = hit(id, r);
            fill(r, ImGui::IsItemHovered() ? hover : bg, r.h * 0.5f);
            if (focus_ == focus)
                dl->AddRect(ImVec2(r.x - 5.0f * s, r.y - 7.0f * s), ImVec2(r.right() + 5.0f * s, r.bottom() + 7.0f * s), bg, r.h * 0.5f + 7.0f * s, 0, 4.0f * s);
            const float size = fitSize(gui.display(50.0f * s), 50.0f * s, r.w - 36.0f * s, label);
            theme::text(dl, gui.display(50.0f * s), size, ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, kWhite, label);
            return clicked;
        };
        if (wide("training", L.training, nTiles + 1, kGreen, rgb(20, 146, 87), tr("Training"))) a.training = true;
        if (wide("career", L.career, nTiles + 2, kBlue, kBlueHover, tr("Career"))) a.career = true;
        if (wide("online", L.online, nTiles + 3, kRed, rgb(222, 48, 60), tr("Online"))) a.online = true;

        if (hit("play", L.play)) a.startMatch = true;
        fill(L.play, ImGui::IsItemHovered() || focus_ == nTiles + 4 ? kOrange : kInk, L.play.h * 0.5f);
        const float ps = fitSize(gui.display(80.0f * s), 80.0f * s, L.play.w - 48.0f * s, tr("Play"));
        theme::text(dl, gui.display(80.0f * s), ps, ImVec2(L.play.x + L.play.w * 0.5f, L.play.y + L.play.h * 0.5f), 0.5f,
                    kWhite, tr("Play"));
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return a;
}

void Menus::settingsBody(app::AppSettings& st, const items::Holdings& mine, const moments::Records& records, bool fullscreen, rooms::Place place, rooms::Room room, MenuActions& a, const ImGuiRaylibBackend& gui) {
    const float inner = ImGui::GetContentRegionAvail().x;
    heading(tr("Language"), gui);
    int lang = static_cast<int>(text::language());
    const char* langs[] = {text::kEnglishName, text::kChineseName};
    if (segmented("language", lang, langs, 2, inner)) a.language = static_cast<text::Language>(lang);

    heading(tr("looks|Room"), gui);
    ImGui::TextDisabled("%s", rooms::nameOf(place));
    a.room = roomRow(room, roomTiles_, gui);
    const float half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    ImGui::BeginDisabled(rooms::everywhere(st.rooms, room));
    if (ImGui::Button(tr("Use in every match"), ImVec2(half, 0))) a.roomEverywhere = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(st.rooms == rooms::Choices{});
    if (ImGui::Button(tr("Usual rooms"), ImVec2(half, 0))) a.usualRooms = true;
    ImGui::EndDisabled();

    heading(tr("Graphics"), gui);
    int q = static_cast<int>(st.quality);
    const char* qs[] = {tr("Low"), tr("Medium"), tr("High"), tr("Ultra")};
    if (segmented("quality", q, qs, 4, inner)) {
        st.quality = static_cast<app::GraphicsQuality>(q);
        a.qualityChanged = a.settingsChanged = true;
    }
    const bool pad = gui.pad().has_value();
    if (ImGui::Button((keyLabel(fullscreen ? tr("Switch to Windowed  (F)") : tr("Borderless Fullscreen  (F)"), pad) + "###display").c_str(), ImVec2(inner, 0))) {
        a.displayToggle = true;
    }
    int fps = static_cast<int>(st.fpsCap);
    const char* fpss[] = {tr("VSync"), "60", "120", "144", tr("Max")};
    ImGui::TextDisabled("%s", tr("Frame rate"));
    if (segmented("fps", fps, fpss, 5, inner)) {
        st.fpsCap = static_cast<app::FpsCapMode>(fps);
        a.fpsChanged = a.settingsChanged = true;
    }
    if (ImGui::Checkbox(tr("Show FPS"), &st.showFps)) a.settingsChanged = true;

    heading(tr("Cloth and cue"), gui);
    if (clothRow("cloth", st.cloth, mine, gui)) a.lookChanged = a.settingsChanged = true;
    if (ImGui::Button(tr("Cues"), ImVec2(inner, 0))) a.cues = true;

    heading(tr("Aim and stroke"), gui);
    int aim = static_cast<int>(st.aimAssist);
    const char* aims[] = {tr("aim|Full"), tr("aim|Short"), tr("aim|Pro (Off)")};
    if (segmented("aim", aim, aims, 3, inner)) {
        st.aimAssist = static_cast<app::AimAssistMode>(aim);
        a.settingsChanged = true;
    }
    int stroke = static_cast<int>(st.stroke);
    const char* strokes[] = {tr("Pull-Back & Release"), tr("Velocity Push-Through")};
    if (segmented("stroke", stroke, strokes, 2, inner)) {
        st.stroke = static_cast<app::StrokeStyle>(stroke);
        a.settingsChanged = true;
    }
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Stroke sensitivity"), &st.strokeSensitivity, 0.4f, 2.5f, "%.2f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Aim sensitivity"), &st.aimSensitivity, 0.3f, 2.0f, "%.2f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Controller aim speed"), &st.padAimSpeed, 0.3f, 2.0f, "%.2f")) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("Controller vibration"), &st.vibration)) a.settingsChanged = a.vibrationChanged = true;
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Micro-aim step"), &st.microAimStepDeg, 0.01f, 0.30f, "%.2f°")) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("Miscues: the tip can slip"), &st.miscues)) a.settingsChanged = true;

    heading(tr("Camera"), gui);
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Smoothing"), &st.cameraDamping, 2.0f, 30.0f, "%.0f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.56f);
    if (ImGui::SliderFloat(tr("Field of view"), &st.fieldOfView, 30.0f, 75.0f, "%.0f°")) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("TV camera during shots"), &st.tvCamera)) a.settingsChanged = true;
    ImGui::BeginDisabled(st.tvCamera); // What the cue view does without it
    if (ImGui::Checkbox(tr("Pull back after the shot"), &st.shotOverview)) a.settingsChanged = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Checkbox(tr("Ball trails"), &st.ballTrails)) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("Replay the winning shot"), &st.winReplay)) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("Screen animations"), &st.animations)) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("My card moves in before a match and at a win"), &st.entrances)) a.settingsChanged = true;
    if (ImGui::Checkbox(tr("Lag for the break (off: a coin toss)"), &st.lag)) a.settingsChanged = true;

    heading(tr("Sound"), gui);
    if (ImGui::Checkbox((keyLabel(tr("Mute (M)"), pad) + "###muted").c_str(), &st.muted)) a.settingsChanged = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(inner * 0.5f);
    if (ImGui::SliderFloat(tr("Volume"), &st.masterVolume, 0.0f, 1.0f, "%.2f")) a.settingsChanged = true;
    for (const auto& [label, value] : {std::pair{tr("Room and crowd"), &st.roomVolume}, std::pair{tr("Music"), &st.musicVolume}}) {
        ImGui::SetNextItemWidth(inner * 0.56f);
        if (ImGui::SliderFloat(label, value, 0.0f, 1.0f, *value > 0.0f ? "%.2f" : tr("Off"))) a.settingsChanged = true;
    }

    heading(tr("Your records"), gui);
    if (ImGui::BeginTable("##records", 2)) {
        ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("figure", ImGuiTableColumnFlags_WidthFixed);
        for (const StatRow& r : recordRows(records)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(r.label.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(r.left.c_str());
        }
        ImGui::EndTable();
    }
}

MenuActions Menus::drawPause(app::AppSettings& settings, const items::Holdings& mine, const moments::Records& records, bool fullscreen, bool snooker, bool canRestart, bool canConcede, bool replayAvailable,
                             std::optional<bool> moveBalls, bool positions, bool training, bool online, const char* cameraName, rooms::Place place, rooms::Room room, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const float W = std::min(520.0f * s, d.x * 0.9f);
    // Drawer docked to the right edge, full height
    ImGui::SetNextWindowPos(ImVec2(d.x, 0.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, d.y), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (ImGui::Begin("##pause", nullptr, kPanelFlags)) {
        titleBlock(online ? tr("Menu") : tr("Paused"), kBlue, kWhite, 104.0f * s, ImDrawFlags_RoundCornersNone, gui);
        const float inner = ImGui::GetContentRegionAvail().x;
        const bool pad = gui.pad().has_value();
        const auto named = [pad](const char* label, const char* id) { return keyLabel(label, pad) + id; }; // Same button whatever it says
        const float gap = 8.0f * s;
        const float half = (inner - gap) * 0.5f, third = (inner - gap * 2.0f) / 3.0f;
        ImGui::PushFont(gui.bold());
        ImGui::SetWindowFontScale(0.86f);
        if (theme::button(tr("Resume"), ImVec2(inner, 56.0f * s), kInk, kInkHover, kWhite)) a.resume = true;
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopFont();
        if (online) ImGui::TextUnformatted(tr("The match goes on while this is open."));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
        ImGui::BeginDisabled(!canRestart);
        if (ImGui::Button(training ? tr("Again") : snooker ? tr("Restart frame") : tr("Restart rack"), ImVec2(half, 0))) a.restartFrame = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (training) { // Nobody to concede to: the way back to the list instead
            if (ImGui::Button(tr("Training"), ImVec2(half, 0))) a.training = true;
        } else if (moveBalls) { // Practice: nobody there either
            ImGui::BeginDisabled(!*moveBalls);
            if (ImGui::Button(tr("Move balls"), ImVec2(half, 0))) a.moveBalls = true;
            ImGui::EndDisabled();
        } else {
            ImGui::BeginDisabled(!canConcede);
            if (ImGui::Button(snooker ? tr("Concede frame") : tr("Concede rack"), ImVec2(half, 0))) a.concede = true;
            ImGui::EndDisabled();
        }
        if (ImGui::Button(named(tr("Controls  (H)"), "###controls").c_str(), ImVec2(half, 0))) a.showControls = true;
        ImGui::SameLine();
        if (ImGui::Button(online ? tr("Leave match") : tr("Main menu"), ImVec2(half, 0))) a.mainMenu = true;
        // Quick actions that used to sit on the HUD
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * s, ImGui::GetStyle().FramePadding.y));
        ImGui::BeginDisabled(!replayAvailable);
        if (ImGui::Button(named(tr("Replay  (R)"), "###replay").c_str(), ImVec2(third, 0))) a.replay = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(named((std::string(cameraName) + "  (C)").c_str(), "###camera").c_str(), ImVec2(third, 0))) a.cycleCamera = true;
        ImGui::SameLine();
        if (ImGui::Button(named(settings.muted ? tr("Unmute  (M)") : tr("Mute  (M)"), "###mute").c_str(), ImVec2(third, 0))) a.mute = true;
        if (positions && ImGui::Button(tr("Saved positions"), ImVec2(inner, 0))) a.positions = true;
        ImGui::PopStyleVar(2);
        if (ImGui::BeginChild("##settings", ImVec2(0, -(56.0f * s)), ImGuiChildFlags_NavFlattened)) settingsBody(settings, mine, records, fullscreen, place, room, a, gui);
        ImGui::EndChild();
        if (theme::button(tr("Quit game"), ImVec2(-1.0f, 44.0f * s), kRed, rgb(222, 48, 60), kWhite)) a.quit = true;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    gui.padLegend(true);
    return a;
}

namespace {
// The table from above, turned on its side to fit a card.
void tablePicture(ImDrawList* dl, const moments::Position& p, ImVec2 at, ImVec2 size) {
    const TableGeometry g(tableSpecFor(p.table.ruleset, p.table.tableSize, p.table.pockets));
    const TableSpec& spec = g.spec();
    const float rail = size.y * 0.07f;
    const float k = std::min((size.x - rail * 2.0f) / static_cast<float>(spec.halfLength() * 2.0), (size.y - rail * 2.0f) / static_cast<float>(spec.halfWidth() * 2.0));
    const ImVec2 mid(at.x + size.x * 0.5f, at.y + size.y * 0.5f);
    const ImVec2 half(static_cast<float>(spec.halfLength()) * k, static_cast<float>(spec.halfWidth()) * k);
    dl->AddRectFilled(ImVec2(mid.x - half.x - rail, mid.y - half.y - rail), ImVec2(mid.x + half.x + rail, mid.y + half.y + rail), kInk, rail * 1.4f);
    dl->AddRectFilled(ImVec2(mid.x - half.x, mid.y - half.y), ImVec2(mid.x + half.x, mid.y + half.y), rgb(142, 204, 172)); // Pale, so that the green balls show
    // As the player stands at the head end: that end on the left, their left at the top
    const auto spot = [&](double x, double z) { return ImVec2(mid.x - static_cast<float>(z) * k, mid.y + static_cast<float>(x) * k); };
    for (const auto& pocket : g.pockets()) dl->AddCircleFilled(spot(pocket.mouthCenter.x, pocket.mouthCenter.z), rail * 0.95f, kInk);
    const float r = std::max(static_cast<float>(spec.ballRadius) * k * 1.6f, 4.0f); // Large, to be told apart
    const bool snooker = p.table.ruleset == GameRulesetType::Snooker;
    for (const BallState& b : p.at.table.balls) {
        if (!b.inTable || b.pocketed) continue;
        const ImVec2 c = spot(b.pos.x, b.pos.z);
        const bool cue = b.id == kCueBallId, stripe = !snooker && b.number > 8;
        const ImU32 col = cue ? kWhite : snooker ? theme::snookerBallColor(b.color) : theme::poolBallColor(b.number);
        dl->AddCircleFilled(c, r + 1.0f, kInk);
        dl->AddCircleFilled(c, r, stripe ? kWhite : col);
        if (stripe) { // Too small for a number
            dl->PushClipRect(ImVec2(c.x - r, c.y - r * 0.5f), ImVec2(c.x + r, c.y + r * 0.5f), true);
            dl->AddCircleFilled(c, r, col);
            dl->PopClipRect();
        }
    }
}
} // namespace

MenuActions Menus::drawPositions(bool* open, const moments::PositionBook& book, bool canKeep, bool practice, bool matchWaits, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const float W = std::min(1040.0f * s, d.x * 0.94f);
    centreNext(ImVec2(W, 0.0f));
    if (ImGui::Begin("##positions", open, kPanelFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) forgetAsked_ = -1;
        titleBlock(tr("Saved positions"), kAmber, kInk, 84.0f * s, ImDrawFlags_RoundCornersTop, gui);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(positionsHelp(canKeep, practice, matchWaits).c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
        const float inner = ImGui::GetContentRegionAvail().x, gap = 14.0f * s;
        constexpr int kAcross = 3;
        const float w = (inner - gap * (kAcross - 1)) / kAcross, picture = w * 0.52f, words = 64.0f * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, 8.0f * s));
        for (int i = 0; i < moments::PositionBook::kPlaces; ++i) {
            if (i % kAcross != 0) ImGui::SameLine();
            const auto& p = book.at(i);
            ImGui::PushID(i);
            ImGui::BeginGroup();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::BeginDisabled(!p && !canKeep);
            if (ImGui::Button("##place", ImVec2(w, picture + words))) (p ? a.playPosition : a.keepPosition) = i;
            ImGui::EndDisabled();
            const float m = 8.0f * s, x = at.x + m * 1.5f, y = at.y + picture + words * 0.5f;
            if (p) {
                tablePicture(dl, *p, ImVec2(at.x + m, at.y + m), ImVec2(w - m * 2.0f, picture - m));
                const std::string game = positionGame(*p), balls = positionBalls(*p);
                const float room = w - m * 3.0f;
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 23.0f * s, room, game.c_str()), ImVec2(x, y - 13.0f * s), 0.0f, kInk, game.c_str());
                theme::text(dl, gui.body(), fitSize(gui.body(), 20.0f * s, room, balls.c_str()), ImVec2(x, y + 13.0f * s), 0.0f, kMuted, balls.c_str());
            } else {
                const ImVec2 c(at.x + w * 0.5f, at.y + picture * 0.5f + m);
                const float arm = 22.0f * s;
                const ImU32 col = canKeep ? kBlue : withAlpha(kMuted, 0.4f);
                if (canKeep) {
                    dl->AddRectFilled(ImVec2(c.x - arm, c.y - 3.0f * s), ImVec2(c.x + arm, c.y + 3.0f * s), col, 3.0f * s);
                    dl->AddRectFilled(ImVec2(c.x - 3.0f * s, c.y - arm), ImVec2(c.x + 3.0f * s, c.y + arm), col, 3.0f * s);
                }
                const char* words2 = canKeep ? tr("Save this position") : tr("Empty");
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 23.0f * s, w - m * 3.0f, words2), ImVec2(at.x + w * 0.5f, y), 0.5f, col, words2);
            }
            ImGui::BeginDisabled(!p);
            const bool asked = forgetAsked_ == i && p;
            const std::string label = std::string(asked ? tr("Press again to delete") : p ? tr("Delete") : " ") + "###delete";
            if (asked ? theme::button(label.c_str(), ImVec2(w, 0.0f), kRed, rgb(222, 48, 60), kWhite) : ImGui::Button(label.c_str(), ImVec2(w, 0.0f))) {
                if (asked) a.forgetPosition = i;
                forgetAsked_ = asked ? -1 : i;
            }
            ImGui::EndDisabled();
            ImGui::EndGroup();
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
        const Pad& pad = gui.pad();
        const std::string close = pad ? keyLabel(tr("Close"), true, padText(PadSymbol::B, *pad)) + "###close" : std::string(tr("Close"));
        if (theme::button(close.c_str(), ImVec2(-1.0f, 44.0f * s), kInk, kInkHover, kWhite)) *open = false;
        ImGui::SetItemDefaultFocus();
    }
    ImGui::End();
    return a;
}

void Menus::drawControls(bool* open, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale();
    centreNext(ImVec2(880.0f * s, 0.0f));
    if (ImGui::Begin("##controls", open, kPanelFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        titleBlock(tr("Controls"), kAmber, kInk, 84.0f * s, ImDrawFlags_RoundCornersTop, gui);
        if (ImGui::IsWindowAppearing()) controlsPage_ = gui.pad() ? 1 : 0; // The one in the player's hands
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) controlsPage_ = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) controlsPage_ = 1;
        const char* pages[] = {tr("Keyboard and mouse"), tr("Controller")};
        segmented("page", controlsPage_, pages, 2, ImGui::GetContentRegionAvail().x);
        struct Row {
            std::string key;
            const char* what;
        };
        const auto key = [&gui](PadSymbol p) { return padText(p, gui.padStyle()); };
        const auto hold = [](const std::string& k) { return trf("Hold {0}", {k}); };
        const std::vector<Row> buttons = {
            {key(PadSymbol::RightStick), tr("Aim, or move the cue ball in hand")},
            {key(PadSymbol::LeftStick), tr("Camera height and zoom; round the table in Free Orbit")},
            {key(PadSymbol::L2), tr("Pull the cue back: further is harder")},
            {key(PadSymbol::R2), tr("Shoot with that power (Pull-Back & Release)")},
            {"", tr("Squeeze through: faster is harder (Velocity Push-Through)")},
            {key(PadSymbol::A), tr("Confirm; shoot while pulled back; skip a wait; hold: balls roll faster")},
            {key(PadSymbol::B), tr("Cancel the shot, or go back")},
            {hold(key(PadSymbol::L1)), tr("Slow, precise aim")},
            {hold(key(PadSymbol::R1)) + "  +  " + key(PadSymbol::RightStick), tr("Spin; click the stick to centre it")},
            {key(PadSymbol::DpadSides), tr("Tiny aim steps, live even while pulled back")},
            {key(PadSymbol::DpadUpDown), tr("Cue elevation; from 25° you hold the jump cue")},
            {key(PadSymbol::X), tr("Called pocket or push-out; practice: undo")},
            {key(PadSymbol::Y), tr("Change the camera view")},
            {key(PadSymbol::View), tr("Extra 30 s; practice: retry; lesson: skip; lag: coin; else replay")},
            {key(PadSymbol::Menu), tr("Pause & settings; practice: Move balls")},
        };
        const std::vector<Row> keys = {
            {tr("Mouse move"), tr("Aim (Cue view) / point to aim (Top-Down, Orbit)")},
            {tr("Hold Alt"), tr("Set the spin: the cursor goes to the dial, your aim stays put")},
            {tr("Scroll  ·  Left / Right"), tr("Micro-aim, live even while pulled back")},
            {"Shift", tr("0.15x precision aiming")},
            {tr("Shift + Scroll  ·  Up / Down"), tr("Cue elevation; from 25° you hold the jump cue")},
            {tr("Hold LMB, draw back"), tr("Stroke: release to shoot (Pull-Back & Release)")},
            {"", tr("Push forward through the ball (Velocity Push-Through)")},
            {tr("Space"), tr("Touchpad stroke (press, glide, press); skip a wait or replay")},
            {tr("Hold Space"), tr("While the balls roll: faster")},
            {tr("RMB  ·  Esc  ·  Cancel button"), tr("Cancel an armed stroke")},
            {tr("W A S D  ·  Spin dial"), tr("Tip offset (spin); outside the circle the tip slips")},
            {tr("RMB drag"), tr("Orbit (Free Orbit) / eye height (Cue view)")},
            {tr("Ctrl + Scroll"), tr("Zoom (Cue view); plain scroll zooms in Free Orbit")},
            {"1  2  3  4  ·  C", tr("Cue Aim · Free Orbit · Top-Down · Shot Follow")},
            {"Tab", tr("Aim assist: Full / Short / Pro")},
            {"R", tr("Instant replay (0.5x / 1x)")},
            {tr("Ctrl + LMB drag"), tr("Practice: move any ball (or Move balls in the pause menu)")},
            {"U  ·  T", tr("Practice: undo / retry shot")},
            {"E  ·  P", tr("Shot-clock extension  ·  9-Ball push-out")},
            {"Q  ·  Shift + Q", tr("8-Ball: change the called pocket")},
            {"N", tr("Training: skip the lesson. Before a lag: toss a coin")},
            {"F  ·  F11  ·  Alt+Enter", tr("Borderless fullscreen")},
            {"F3", tr("Performance readout (GPU, frame times)")},
            {tr("Mouse  ·  arrows  ·  Shift"), tr("Ball in hand: move the cue ball (Shift = fine)")},
            {"M", tr("Mute")},
            {"Esc", tr("Pause & settings")},
        };
        // The button symbols stand taller than the text. A long list closes up as far as the window needs.
        const ImGuiStyle& style = ImGui::GetStyle();
        const float below = style.ItemSpacing.y + 44.0f * s + style.WindowPadding.y + 40.0f * s; // Close, and free space round the sheet
        const float room = ImGui::GetIO().DisplaySize.y - ImGui::GetCursorPosY() - ImGui::GetScrollY() - below;
        const float row = room / static_cast<float>((controlsPage_ == 1 ? buttons : keys).size());
        const ImVec2 cell = style.CellPadding;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(cell.x, std::clamp(std::floor(row - ImGui::GetTextLineHeight()) * 0.5f, 0.0f, cell.y * (controlsPage_ == 1 ? 2.2f : 0.7f))));
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, 250.0f * s);
            ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
            for (const auto& r : controlsPage_ == 1 ? buttons : keys) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(vec(kBlue), "%s", r.key.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(r.what);
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();
        const Pad& pad = gui.pad();
        const std::string close = pad ? keyLabel(tr("Close"), true, padText(PadSymbol::B, *pad)) + "###close" : std::string(tr("Close"));
        if (theme::button(close.c_str(), ImVec2(-1.0f, 44.0f * s), kInk, kInkHover, kWhite)) *open = false;
        ImGui::SetItemDefaultFocus();
    }
    ImGui::End();
}

void Menus::careerResult(const DecisionModel& d, MenuActions& a, float W, const ImGuiRaylibBackend& gui) {
    const CareerResult& r = *d.career;
    const float s = gui.scale(), inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f;
    const float half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f, bh = 56.0f * s;
    titleBlock(resultHeadline(r).c_str(), r.outcome.won ? kGreen : kSlate, kWhite, 104.0f * s, ImDrawFlags_RoundCornersTop, gui);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float top = p.y, cx = p.x + inner * 0.5f;
    p.y += momentPlate(dl, d.moment, p, inner, gui);
    const std::string against = trf("You - {0}", {tr(career::rivals()[static_cast<std::size_t>(r.rival)].name)});
    if (d.stats.empty()) theme::text(dl, gui.bold(), fitSize(gui.bold(), 30.0f * s, inner, against.c_str()), ImVec2(cx, p.y + 14.0f * s), 0.5f, kMuted, against.c_str());
    else p.y -= 28.0f * s; // The names stand over the figures
    char score[24];
    std::snprintf(score, sizeof(score), "%d - %d", d.frames[0], d.frames[1]);
    theme::text(dl, gui.display(110.0f * s), 110.0f * s, ImVec2(cx, p.y + 78.0f * s), 0.5f, kInk, score);
    // The three stars, filled once earned in any match against this rival
    const std::array<std::string, 3> goals{tr("goal|Win"), tr("No fouls"), trf("{0} in a row", {std::to_string(career::kStarRun)})};
    const std::array<bool, 3> got{r.record.won > 0, r.record.clean, r.record.run};
    for (std::size_t i = 0; i < goals.size(); ++i) {
        const float x = cx + (static_cast<float>(i) - 1.0f) * inner * 0.32f;
        theme::star(dl, ImVec2(x, p.y + 168.0f * s), 32.0f * s, got[i] ? kAmber : kPaperHover);
        theme::text(dl, gui.body(), 23.0f * s, ImVec2(x, p.y + 216.0f * s), 0.5f, got[i] ? kInk : kMuted, goals[i].c_str());
    }
    const std::string news = resultNews(r);
    theme::text(dl, gui.bold(), fitSize(gui.bold(), 28.0f * s, inner, news.c_str()), ImVec2(cx, p.y + 258.0f * s), 0.5f, kInk, news.c_str());
    float used = 286.0f * s;
    if (r.outcome.stageCleared) { // The prize
        const int stage = career::stageOf(r.rival);
        const std::string prize = trf("New: {0} cloth, {1} cue", {tr(career::cloths()[static_cast<std::size_t>(stage + 1)].name),
                                                                   tr(cues::styles()[static_cast<std::size_t>(cues::bossPrize(stage))].name)});
        const float size = fitSize(gui.body(), 24.0f * s, inner, prize.c_str());
        theme::text(dl, gui.body(), size, ImVec2(cx, p.y + 292.0f * s), 0.5f, kInk, prize.c_str());
        theme::text(dl, gui.body(), 21.0f * s, ImVec2(cx, p.y + 320.0f * s), 0.5f, kMuted, tr("Choose them in the pause menu"));
        used = 346.0f * s;
    }
    used += matchFigures(dl, d, ImVec2(p.x, p.y + used), inner, gui);
    ImGui::Dummy(ImVec2(inner, p.y + used - top));
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    const auto primary = [&](const char* label) { return theme::button(label, ImVec2(half, bh), kInk, kInkHover, kWhite) || enter; };
    if (r.outcome.won) {
        if (primary(tr("Continue"))) a.career = true;
        ImGui::SameLine();
        if (ImGui::Button(tr("Play again"), ImVec2(half, bh))) a.newMatch = true;
    } else {
        if (primary(tr("Try again"))) a.newMatch = true;
        ImGui::SameLine();
        if (ImGui::Button(tr("Career"), ImVec2(half, bh))) a.career = true;
    }
}

void Menus::storyResult(const DecisionModel& d, MenuActions& a, float W, const ImGuiRaylibBackend& gui) {
    const StoryResult& r = *d.story;
    const float s = gui.scale(), inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f;
    const float half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f, bh = 56.0f * s;
    titleBlock(r.headline.c_str(), r.won ? storyColour(r.story) : kSlate, kWhite, 104.0f * s, ImDrawFlags_RoundCornersTop, gui);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float top = p.y, cx = p.x + inner * 0.5f;
    p.y += momentPlate(dl, d.moment, p, inner, gui);
    if (d.stats.empty()) theme::text(dl, gui.bold(), fitSize(gui.bold(), 30.0f * s, inner, r.against.c_str()), ImVec2(cx, p.y + 14.0f * s), 0.5f, kMuted, r.against.c_str());
    else p.y -= 28.0f * s; // The names stand over the figures
    theme::text(dl, gui.display(110.0f * s), 110.0f * s, ImVec2(cx, p.y + 78.0f * s), 0.5f, kInk, r.score.c_str());
    for (std::size_t i = 0; i < r.goals.size(); ++i) { // Filled once earned, in any match of the chapter
        const float x = cx + (static_cast<float>(i) - 1.0f) * inner * 0.32f, room = inner * 0.31f;
        theme::star(dl, ImVec2(x, p.y + 168.0f * s), 32.0f * s, r.got[i] ? kAmber : kPaperHover);
        theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, room, r.goals[i].c_str()), ImVec2(x, p.y + 216.0f * s), 0.5f, r.got[i] ? kInk : kMuted, r.goals[i].c_str());
    }
    theme::text(dl, gui.bold(), fitSize(gui.bold(), 28.0f * s, inner, r.news.c_str()), ImVec2(cx, p.y + 258.0f * s), 0.5f, kInk, r.news.c_str());
    float used = 286.0f * s;
    used += matchFigures(dl, d, ImVec2(p.x, p.y + used), inner, gui, !r.won && (r.mayEase || r.mayGoOn) ? 2 : 1);
    ImGui::Dummy(ImVec2(inner, p.y + used - top));
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    const auto primary = [&](const char* label, float w) { return theme::button(label, ImVec2(w, bh), kInk, kInkHover, kWhite) || enter; };
    if (r.won) {
        if (primary(r.chapter ? tr("Continue") : tr("Next match"), inner)) a.storyOn = true;
        return;
    }
    if (primary(tr("Try again"), half)) a.newMatch = true;
    ImGui::SameLine();
    if (ImGui::Button(tr("The story"), ImVec2(half, bh))) a.storyPath = true;
    if (r.mayEase && ImGui::Button(tr("Easier rival"), ImVec2(r.mayGoOn ? half : inner, bh))) a.easierRival = true;
    if (r.mayEase && r.mayGoOn) ImGui::SameLine();
    if (r.mayGoOn && ImGui::Button(tr("Go on without it"), ImVec2(r.mayEase ? half : inner, bh))) a.goOnWithout = true;
}

// The buttons after a rack or match against a friend: what comes next takes both.
void Menus::onwards(const DecisionModel& d, MenuActions& a, float inner, const char* next, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale(), h = 56.0f * s, half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const bool match = d.phase == TurnPhase::MatchOver;
    if (const std::string line = waitText(*d.online, match); !line.empty()) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        theme::text(ImGui::GetWindowDrawList(), gui.body(), fitSize(gui.body(), 25.0f * s, inner, line.c_str()), ImVec2(p.x + inner * 0.5f, p.y + 12.0f * s), 0.5f, kMuted, line.c_str());
        ImGui::Dummy(ImVec2(inner, 30.0f * s));
    }
    const bool over = d.online->gone, enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    if (!over) {
        ImGui::BeginDisabled(d.online->asked);
        const bool on = theme::button(match ? tr("Rematch") : next, ImVec2(match ? half : inner, h), kInk, kInkHover, kWhite) || (enter && !match);
        ImGui::EndDisabled();
        if (on && !d.online->asked) (match ? a.newMatch : a.nextFrame) = true;
    }
    if (match) {
        if (!over) ImGui::SameLine();
        if (ImGui::Button(over ? tr("Main menu") : tr("Leave"), ImVec2(over ? inner : half, h))) a.mainMenu = true;
    }
}

// The end of a rack or match played for points: what won it, what it paid and the score.
void Menus::rackResult(const DecisionModel& d, MenuActions& a, float W, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale();
    const float inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f;
    const float half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const ImVec2 big(inner, 56.0f * s), small(half, 56.0f * s);
    const bool match = d.phase == TurnPhase::MatchOver;
    titleBlock(match ? tr("Match over") : tr("Rack over"), match ? kGreen : kBlue, kWhite, 104.0f * s, ImDrawFlags_RoundCornersTop, gui);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float cx = p.x + inner * 0.5f;
    float y = p.y;

    // Big Gold and Small Gold sit on a gold plate, a plain win on a grey one
    const RackResultText r = rackResultText(d.result);
    const bool gold = d.result == RackResult::BigGold || d.result == RackResult::SmallGold;
    char pts[16];
    std::snprintf(pts, sizeof(pts), "+%d", d.resultPoints);
    if (r.hanzi != nullptr) {
        const float h = 152.0f * s;
        dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + inner, y + h), gold ? kAmber : kPaper, 26.0f * s);
        const float hs = 128.0f * s;
        const float x = d.practice ? cx : p.x + inner * 0.36f;
        theme::text(dl, gui.hanzi(), hs, ImVec2(x, y + 60.0f * s), 0.5f, kInk, r.hanzi);
        theme::text(dl, gui.bold(), 28.0f * s, ImVec2(x, y + 130.0f * s), 0.5f, kInk, r.name);
        if (!d.practice) theme::text(dl, gui.display(104.0f * s), 104.0f * s, ImVec2(p.x + inner * 0.8f, y + h * 0.5f), 0.5f, kInk, pts);
        y += h + 16.0f * s;
    } else if (d.result != RackResult::None) {
        const float h = 76.0f * s;
        dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + inner, y + h), kPaper, 26.0f * s);
        theme::text(dl, gui.bold(), 34.0f * s, ImVec2(p.x + 28.0f * s, y + h * 0.5f), 0.0f, kInk, r.name);
        theme::text(dl, gui.display(52.0f * s), 52.0f * s, ImVec2(p.x + inner - 28.0f * s, y + h * 0.5f), 1.0f, kInk, pts);
        y += h + 16.0f * s;
    }

    if (!d.practice) {
        const std::string& who = match ? d.matchWinner : d.frameWinner;
        const std::string line = winnerText(who, match ? WonWhat::Match : WonWhat::Rack, d.result == RackResult::None);
        theme::text(dl, gui.bold(), fitSize(gui.bold(), 32.0f * s, inner, line.c_str()), ImVec2(cx, y + 14.0f * s), 0.5f, kInk,
                    line.c_str());
        char score[24];
        std::snprintf(score, sizeof(score), "%d - %d", d.frames[0], d.frames[1]);
        theme::text(dl, gui.display(96.0f * s), 96.0f * s, ImVec2(cx, y + 68.0f * s), 0.5f, kInk, score);
        y += 110.0f * s;
        if (!match) {
            const std::string to = trf("First to {0}", {std::to_string(d.target)});
            theme::text(dl, gui.body(), 24.0f * s, ImVec2(cx, y), 0.5f, kMuted, to.c_str());
            y += 14.0f * s;
        }
        y += matchFigures(dl, d, ImVec2(p.x, y), inner, gui, d.online ? 2 : 1); // A friend's line takes a row
    }
    ImGui::Dummy(ImVec2(inner, y - p.y));
    if (d.online) {
        onwards(d, a, inner, tr("Next rack"), gui);
    } else if (match) {
        if (theme::button(tr("Rematch"), small, kInk, kInkHover, kWhite)) a.newMatch = true;
        ImGui::SameLine();
        if (ImGui::Button(tr("Main menu"), small)) a.mainMenu = true;
    } else if (theme::button(tr("Next rack"), big, kInk, kInkHover, kWhite) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
        a.nextFrame = true;
    }
}

void Menus::lagOver(const LagResult& r, MenuActions& a, float W, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale(), inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f, bh = 56.0f * s;
    titleBlock(r.headline.c_str(), r.chooses ? kGreen : kSlate, kWhite, 104.0f * s, ImDrawFlags_RoundCornersTop, gui);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    for (std::size_t i = 0; i < 2; ++i) { // How far each ball stopped from the cushion
        const float x = p.x + inner * (i == 0 ? 0.25f : 0.75f), w = inner * 0.46f;
        const bool won = static_cast<int>(i) == r.winner;
        theme::text(dl, gui.bold(), fitSize(gui.bold(), 28.0f * s, w, r.names[i].c_str()), ImVec2(x, p.y + 16.0f * s), 0.5f, kMuted, r.names[i].c_str());
        ImFont* f = gui.display(68.0f * s);
        theme::text(dl, f, fitSize(f, 68.0f * s, w, r.distances[i].c_str()), ImVec2(x, p.y + 68.0f * s), 0.5f, won ? kInk : kMuted, r.distances[i].c_str());
    }
    ImGui::Dummy(ImVec2(inner, 116.0f * s));
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    if (r.chooses) {
        const std::string pass = trf("{0} breaks", {r.names[static_cast<std::size_t>(1 - r.winner)]});
        if (theme::button(tr("Break first"), ImVec2(inner, bh), kInk, kInkHover, kWhite)) a.firstBreaker = r.winner;
        if (ImGui::Button(pass.c_str(), ImVec2(inner, bh))) a.firstBreaker = 1 - r.winner;
        if (enter && !a.firstBreaker) a.firstBreaker = r.winner;
    } else {
        const ImVec2 q = ImGui::GetCursorScreenPos();
        theme::text(dl, gui.bold(), fitSize(gui.bold(), 30.0f * s, inner, r.decision.c_str()), ImVec2(q.x + inner * 0.5f, q.y + 14.0f * s), 0.5f, kInk, r.decision.c_str());
        ImGui::Dummy(ImVec2(inner, 36.0f * s));
        if (theme::button(tr("Continue"), ImVec2(inner, bh), kInk, kInkHover, kWhite) || enter) a.firstBreaker = r.breaker;
    }
}

MenuActions Menus::drawDecision(const DecisionModel& d, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const bool question = d.phase != TurnPhase::FrameOver && d.phase != TurnPhase::MatchOver;
    const float W = question ? kQuestionWidth * s : resultWidth(!d.stats.empty(), s), bh = 56.0f * s;
    centreNext(ImVec2(W, 0.0f));
    if (d.besideCard) ImGui::SetNextWindowPos(ImVec2(winLayout(ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y, s, W).panelX, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (question) // Beside the table: the answer depends on how the balls lie
        ImGui::SetNextWindowPos(ImVec2(kQuestionLeft * s, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.0f, 0.5f));
    // One panel for each question: one that takes the place of another starts with its own first button marked
    const std::string name = "##decision/" + std::to_string(static_cast<int>(d.phase));
    if (ImGui::Begin(name.c_str(), nullptr, kPanelFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        const float inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f;
        const float half = (inner - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        const auto title = [&](const char* t, ImU32 bg, ImU32 fg) {
            titleBlock(t, bg, fg, 104.0f * s, ImDrawFlags_RoundCornersTop, gui);
        };
        const auto primary = [&](const char* label, float w) {
            return theme::button(label, ImVec2(w, bh), kInk, kInkHover, kWhite);
        };
        const auto other = [&](const char* label, float w) { return ImGui::Button(label, ImVec2(w, bh)); };
        switch (d.phase) {
            case TurnPhase::FoulDecision: {
                title(tr("Foul"), kRed, kWhite);
                ImGui::TextWrapped("%s", d.foulReason.c_str());
                if (d.penalty > 0) ImGui::TextUnformatted(text::sentence(foulPointsText(d.penalty, d.deciderName)).c_str());
                if (d.freeBall) ImGui::TextColored(vec(kGreen), "%s", tr("Free ball available."));
                if (d.secondMiss) ImGui::TextColored(vec(kRed), "%s", tr("WARNING: 2nd Miss!"));
                ImGui::Spacing();
                ImGui::TextUnformatted(trf("{0}, your choice:", {d.deciderName}).c_str());
                if (primary(tr("Play from here"), inner)) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::PlayFromHere;
                }
                if (other(tr("Make opponent play again"), inner)) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::MakeOpponentPlay;
                }
                if (d.replayAvailable && other(tr("Foul and a miss: put the balls back"), inner)) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::RestoreAndReplay;
                }
                break;
            }
            case TurnPhase::PushOutDecision: {
                title(tr("Push-out"), kAmber, kInk);
                ImGui::TextWrapped("%s", trf("{0}, your opponent pushed out. Take the table from here, or pass the shot back?", {d.deciderName}).c_str());
                ImGui::Spacing();
                if (primary(tr("Play from here"), half)) {
                    a.pushOutChoiceMade = true;
                    a.pushOutPlayFromHere = true;
                }
                ImGui::SameLine();
                if (other(tr("Pass it back"), half)) {
                    a.pushOutChoiceMade = true;
                    a.pushOutPlayFromHere = false;
                }
                break;
            }
            case TurnPhase::BreakDecision: {
                const bool foul = !d.foulReason.empty();
                const bool eight = d.why == NoticeId::EightOnBreak;
                title(foul ? tr("Break foul") : eight ? tr("8-ball on the break") : tr("Weak break"), foul ? kRed : kAmber, foul ? kWhite : kInk);
                if (foul) {
                    ImGui::TextWrapped("%s", text::sentence(d.foulReason).c_str());
                    if (d.penalty > 0) ImGui::TextUnformatted(text::sentence(foulPointsText(d.penalty, d.deciderName)).c_str());
                }
                if (eight) ImGui::TextWrapped("%s", tr("The 8 is back on its spot."));
                else if (!foul && d.why == NoticeId::ShortBreak) ImGui::TextWrapped("%s", shortBreakReason(d.breakRails).c_str());
                else if (!foul) {
                    ImGui::TextWrapped("%s%s%s", weakBreakReason(d.breakCrossings).c_str(), text::chinese() ? "" : " ",
                                       tr("Each ball that gets past the head line counts one, and each potted ball one more."));
                }
                ImGui::Spacing();
                ImGui::TextUnformatted(trf("{0}, your choice:", {d.deciderName}).c_str());
                bool first = true;
                for (const BreakChoice c : {BreakChoice::Play, BreakChoice::MakeBreakerPlay, BreakChoice::Rebreak, BreakChoice::MakeBreakerRebreak}) {
                    if ((d.breakChoices & (uint32_t{1} << static_cast<int>(c))) == 0) continue;
                    const std::string label = breakChoiceLabel(c, d.breakerName);
                    if (first ? primary(label.c_str(), inner) : other(label.c_str(), inner)) a.breakChoice = c;
                    first = false;
                }
                break;
            }
            case TurnPhase::FrameOver:
            case TurnPhase::MatchOver: {
                if (d.lag) {
                    lagOver(*d.lag, a, W, gui);
                    break;
                }
                if (d.story) {
                    storyResult(d, a, W, gui);
                    break;
                }
                if (d.target > 0 || d.result != RackResult::None) {
                    rackResult(d, a, W, gui);
                    break;
                }
                const bool match = d.phase == TurnPhase::MatchOver;
                if (match && d.career) {
                    careerResult(d, a, W, gui);
                    break;
                }
                title(match ? tr("Match over") : d.snooker ? tr("Frame over") : tr("Rack over"), match ? kGreen : kBlue, kWhite);
                const std::string& who = match ? d.matchWinner : d.frameWinner;
                const std::string line = winnerText(who, match ? WonWhat::Match : d.snooker ? WonWhat::Frame : WonWhat::Rack);
                const char* next = d.snooker ? tr("Next frame") : tr("Next rack");
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p = ImGui::GetCursorScreenPos();
                const float plate = momentPlate(dl, d.moment, p, inner, gui);
                p.y += plate;
                theme::text(dl, gui.bold(), fitSize(gui.bold(), 34.0f * s, inner, line.c_str()),
                            ImVec2(p.x + inner * 0.5f, p.y + 16.0f * s), 0.5f, kInk, line.c_str());
                char score[24];
                std::snprintf(score, sizeof(score), "%d - %d", d.frames[0], d.frames[1]);
                theme::text(dl, gui.display(124.0f * s), 124.0f * s, ImVec2(p.x + inner * 0.5f, p.y + 88.0f * s), 0.5f, kInk,
                            score);
                const float table = matchFigures(dl, d, ImVec2(p.x, p.y + 142.0f * s), inner, gui, d.online ? 2 : 1);
                ImGui::Dummy(ImVec2(inner, plate + 142.0f * s + table));
                if (d.online) {
                    onwards(d, a, inner, next, gui);
                } else if (match) {
                    if (primary(tr("Rematch"), half)) a.newMatch = true;
                    ImGui::SameLine();
                    if (other(tr("Main menu"), half)) a.mainMenu = true;
                } else if (primary(next, inner) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
                    a.nextFrame = true;
                }
                break;
            }
            default: break;
        }
    }
    ImGui::End();
    gui.padLegend(false);
    return a;
}

} // namespace snooker::ui
