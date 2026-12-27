#pragma once

// What the pages of a story share while they are drawn.

#include "app/text/strings.hpp"
#include "app/ui/story_screens.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

namespace snooker::ui {

struct StoryScreens::Canvas {
    ImDrawList* dl;
    const ImGuiRaylibBackend& gui;
    CardView& cards;
    float w, h, s;
    bool ready; // The press that brought this page is over
    theme::MenuKeys keys;
    double clock = 0.0; // s, for what moves all the time; 0: nothing does
    double page = 0.0;  // s since the page came

    bool hot = false;
    bool hit(const char* id, const UiRect& r) {
        ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
        const bool pressed = ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
        hot = ImGui::IsItemHovered();
        return pressed;
    }
    void fill(const UiRect& r, ImU32 col, float rounding = 0.0f, ImDrawFlags corners = 0) const { dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding, corners); }
    // One line in its box, smaller if it has to be.
    void line(ImFont* font, float size, const UiRect& r, float align, ImU32 col, const std::string& str) const {
        theme::text(dl, font, theme::fitSize(font, size, r.w, str.c_str()), ImVec2(r.x + r.w * align, r.y + r.h * 0.5f), align, col, str.c_str());
    }
    // Several lines in their box, smaller if they have to be. Returns the height used.
    float words(ImFont* font, float size, const UiRect& r, ImU32 col, const std::string& str, bool low = false) const {
        const float fit = fitting(font, size, r.w, r.h, str.c_str());
        const float y = low ? r.bottom() - theme::paragraphHeight(font, fit, r.w, str.c_str()) : r.y;
        return theme::paragraph(dl, font, fit, ImVec2(r.x, y), r.w, col, str.c_str());
    }
    static float fitting(ImFont* font, float size, float width, float height, const char* str);
    void pill(const UiRect& r, ImU32 bg, ImU32 fg, ImFont* font, float size, const std::string& label) const {
        fill(r, bg, r.h * 0.5f);
        line(font, size, {r.x + 14.0f * s, r.y, r.w - 28.0f * s, r.h}, 0.5f, fg, label);
    }
    std::string keyed(const char* label, PadSymbol symbol) const { return keyLabel(label, gui.pad().has_value(), gui.pad() ? padText(symbol, *gui.pad()) : std::string{}); }
    // Somebody with their feet on the lower edge of `r`; turned: looking to the left.
    void person(story::Who who, const UiRect& r, bool turned, const story::Pose& pose) const;
    void person(story::Who who, const UiRect& r, bool turned) const { // Only breathing
        story::Pose pose = story::poseOf({.told = true, .clock = clock, .seed = static_cast<int>(who)});
        pose.light = 1.0f;
        person(who, r, turned, pose);
    }
    // How far something that comes up with the page is in its place, the i-th a little after the one before.
    float up(int i) const { return clock > 0.0 ? story::arrival(page - 0.07 * i) : 1.0f; }
    void starRow(ImVec2 left, const std::array<std::string, 3>& goals, const std::array<bool, 3>& got, ImU32 col, float room) const;
};

} // namespace snooker::ui
