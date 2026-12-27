#include "app/ui/theme.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace snooker::ui::theme {

ImU32 withAlpha(ImU32 c, float a) {
    const int alpha = static_cast<int>(static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.0f, 1.0f));
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

ImVec4 vec(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void text(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float alignX, ImU32 col, const char* str) {
    const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, str);
    dl->AddText(font, size, ImVec2(p.x - sz.x * alignX, p.y - sz.y * 0.5f), col, str);
}

float textWidth(ImFont* font, float size, const char* str) { return font->CalcTextSizeA(size, 1e9f, 0.0f, str).x; }

float paragraph(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float maxW, ImU32 col, const char* str) {
    dl->AddText(font, size, p, col, str, nullptr, maxW);
    return paragraphHeight(font, size, maxW, str);
}

void paragraphSoFar(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float maxW, ImU32 col, const char* str, std::size_t shown) {
    const char *end = str + std::strlen(str), *stop = str + std::min(shown, std::strlen(str));
    for (const char* at = str; at < stop; p.y += size) {
        const char* broken = font->CalcWordWrapPositionA(size / font->FontSize, at, end, maxW);
        const char* hard = std::find(at, broken, '\n');
        dl->AddText(font, size, p, col, at, std::min(hard, stop));
        at = hard;
        if (hard == broken) while (at < end && *at == ' ') ++at; // As ImGui does it
        if (at < end && *at == '\n') ++at;
    }
}

float paragraphHeight(ImFont* font, float size, float maxW, const char* str) { return font->CalcTextSizeA(size, 1e9f, maxW, str).y; }

float fitSize(ImFont* font, float size, float maxW, const char* str) {
    const float w = textWidth(font, size, str);
    return w > maxW && w > 0.0f ? size * std::max(maxW, 1.0f) / w : size;
}

ImU32 poolBallColor(int number) {
    switch ((number - 1) % 8 + 1) {
        case 1: return rgb(242, 183, 28);
        case 2: return rgb(31, 79, 208);
        case 3: return rgb(211, 34, 45);
        case 4: return rgb(91, 42, 157);
        case 5: return rgb(238, 122, 24);
        case 6: return rgb(18, 122, 69);
        case 7: return rgb(125, 22, 32);
        default: return kInk;
    }
}

ImU32 snookerBallColor(BallColor c) {
    switch (c) {
        case BallColor::Cue: return rgb(249, 246, 238);
        case BallColor::Red: return rgb(192, 29, 38);
        case BallColor::Yellow: return rgb(246, 206, 30);
        case BallColor::Green: return rgb(18, 122, 69);
        case BallColor::Brown: return rgb(120, 66, 30);
        case BallColor::Blue: return rgb(31, 79, 208);
        case BallColor::Pink: return rgb(240, 140, 170);
        case BallColor::Black: return kInk;
    }
    return kMuted;
}

void ball(ImDrawList* dl, ImFont* font, ImVec2 c, float r, int number, ImU32 plain) {
    const ImU32 col = number > 0 ? poolBallColor(number) : plain;
    if (number >= 9) {
        dl->AddCircleFilled(c, r, rgb(233, 229, 216));
        dl->PushClipRect(ImVec2(c.x - r, c.y - r * 0.5f), ImVec2(c.x + r, c.y + r * 0.5f), true);
        dl->AddCircleFilled(c, r, col);
        dl->PopClipRect();
    } else {
        dl->AddCircleFilled(c, r, col);
    }
    if (number > 0) {
        dl->AddCircleFilled(c, r * 0.48f, rgb(249, 246, 238));
        char num[12];
        std::snprintf(num, sizeof(num), "%d", number);
        const float size = r * (number > 9 ? 0.62f : 0.76f);
        if (size >= 6.0f) text(dl, font, size, c, 0.5f, kInk, num);
    } else if (r > 30.0f) { // A big plain ball needs something to read as round
        dl->AddCircleFilled(ImVec2(c.x - r * 0.36f, c.y - r * 0.42f), r * 0.17f, withAlpha(kWhite, 0.45f));
    }
}

void star(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    constexpr float kStep = 3.14159265f / 5.0f;
    ImVec2 p[10];
    for (int i = 0; i < 10; ++i) {
        const float a = -1.5707963f + kStep * static_cast<float>(i), d = i % 2 == 0 ? r : r * 0.48f;
        p[i] = ImVec2(c.x + d * std::cos(a), c.y + d * std::sin(a));
    }
    dl->AddConcavePolyFilled(p, 10, col);
}

void chalkCube(ImDrawList* dl, ImVec2 c, float size) {
    const float h = size * 0.5f;
    dl->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), rgb(96, 164, 214), size * 0.16f);
    dl->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y - h * 0.62f), rgb(140, 196, 232), size * 0.16f, ImDrawFlags_RoundCornersTop);
    dl->AddCircleFilled(ImVec2(c.x, c.y + h * 0.12f), size * 0.23f, rgb(24, 66, 138)); // Where the tips have been
}

void goldenEight(ImDrawList* dl, ImFont* font, ImVec2 c, float r) {
    dl->AddCircleFilled(c, r, kAmber);
    dl->AddCircleFilled(ImVec2(c.x - r * 0.3f, c.y - r * 0.42f), r * 0.42f, withAlpha(kWhite, 0.3f));
    dl->AddCircleFilled(c, r * 0.56f, rgb(249, 246, 238));
    text(dl, font, r * 0.98f, c, 0.5f, kInk, "8");
}

void colourWheel(ImDrawList* dl, ImVec2 c, float r) {
    const BallColor colours[] = {BallColor::Yellow, BallColor::Green, BallColor::Brown,
                                 BallColor::Blue,   BallColor::Pink,  BallColor::Black};
    constexpr float kStep = 6.2831853f / static_cast<float>(std::size(colours));
    float a = -1.5707963f;
    for (const BallColor col : colours) {
        dl->PathLineTo(c);
        dl->PathArcTo(c, r, a, a + kStep);
        dl->PathFillConvex(snookerBallColor(col));
        a += kStep;
    }
}

float chipWidth(ImFont* font, float size, const char* str) { return textWidth(font, size, str) + size * 1.5f; }

float chip(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float alignX, ImU32 bg, ImU32 fg, const char* str) {
    const float w = chipWidth(font, size, str), h = size * 1.9f;
    const ImVec2 a(p.x - w * alignX, p.y - h * 0.5f);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), bg, h * 0.5f);
    text(dl, font, size, ImVec2(a.x + w * 0.5f, p.y), 0.5f, fg, str);
    return w;
}

bool button(const char* label, ImVec2 size, ImU32 bg, ImU32 hover, ImU32 fg) {
    ImGui::PushStyleColor(ImGuiCol_Button, bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, hover);
    ImGui::PushStyleColor(ImGuiCol_Text, fg);
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
}

MenuKeys menuKeys() {
    const auto hit = [](ImGuiKey key, ImGuiKey pad) { return ImGui::IsKeyPressed(key) || ImGui::IsKeyPressed(pad) ? 1 : 0; };
    MenuKeys k;
    k.right = hit(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight) - hit(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft);
    k.down = hit(ImGuiKey_DownArrow, ImGuiKey_GamepadDpadDown) - hit(ImGuiKey_UpArrow, ImGuiKey_GamepadDpadUp);
    k.ok = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false);
    return k;
}

void applyStyle(float scale) {
    ImGuiStyle style{};
    style.CircleTessellationMaxError = 0.06f; // The home screen's balls are big enough to show corners
    style.WindowRounding = 26.0f;
    style.ChildRounding = 18.0f;
    style.FrameRounding = 14.0f;
    style.GrabRounding = 12.0f;
    style.PopupRounding = 14.0f;
    style.ScrollbarRounding = 8.0f;
    style.TabRounding = 12.0f;
    style.WindowBorderSize = 0.0f;
    style.PopupBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(24.0f, 22.0f);
    style.FramePadding = ImVec2(14.0f, 9.0f);
    style.ItemSpacing = ImVec2(10.0f, 10.0f);
    style.ItemInnerSpacing = ImVec2(10.0f, 6.0f);
    style.CellPadding = ImVec2(8.0f, 4.0f);
    style.GrabMinSize = 20.0f;
    style.ScrollbarSize = 14.0f;
    style.DisabledAlpha = 0.45f;
    style.CircleTessellationMaxError = 0.2f; // Big flat circles are the look: keep them round
    style.ScaleAllSizes(scale);

    ImGui::StyleColorsLight(&style);
    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = vec(kInk);
    c[ImGuiCol_TextDisabled] = vec(kMuted);
    c[ImGuiCol_WindowBg] = vec(kWhite);
    c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg] = vec(kInk);
    c[ImGuiCol_FrameBg] = vec(kPaper);
    c[ImGuiCol_FrameBgHovered] = vec(kPaperHover);
    c[ImGuiCol_FrameBgActive] = vec(kPaperHover);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = vec(kWhite);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = vec(kPaperHover);
    c[ImGuiCol_Button] = vec(kPaper);
    c[ImGuiCol_ButtonHovered] = vec(kPaperHover);
    c[ImGuiCol_ButtonActive] = vec(kPaperHover);
    c[ImGuiCol_CheckMark] = vec(kBlue);
    c[ImGuiCol_SliderGrab] = vec(kBlue);
    c[ImGuiCol_SliderGrabActive] = vec(kBlueHover);
    c[ImGuiCol_PlotHistogram] = vec(kAmber);
    c[ImGuiCol_Separator] = vec(kPaperHover);
    c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = vec(withAlpha(kPaper, 0.65f));
    c[ImGuiCol_NavCursor] = vec(kBlue);
    ImGui::GetStyle() = style;
}

} // namespace snooker::ui::theme
