#pragma once

// "Ball colours": flat, saturated blocks taken from the balls, ink and white around them,
// chunky round shapes. Every colour and shared shape of the interface lives here.

#include "app/ui/home_model.hpp"
#include "core/types.hpp"

#include <cstddef>
#include <imgui.h>

namespace snooker::ui::theme {

constexpr ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

inline constexpr ImU32 kInk = rgb(23, 23, 27);        // The 8: text, primary buttons, dark pills
inline constexpr ImU32 kInkHover = rgb(56, 58, 70);
inline constexpr ImU32 kWhite = rgb(255, 255, 255);
inline constexpr ImU32 kPaper = rgb(236, 238, 244);   // Quiet buttons and tiles
inline constexpr ImU32 kPaperHover = rgb(219, 223, 234);
inline constexpr ImU32 kMuted = rgb(85, 91, 110);     // Secondary text on white or paper
inline constexpr ImU32 kSlate = rgb(58, 61, 74);      // The player who is waiting
inline constexpr ImU32 kBlue = rgb(31, 79, 208);      // The 2: whose turn, selected
inline constexpr ImU32 kBlueHover = rgb(52, 101, 232);
inline constexpr ImU32 kAmber = rgb(248, 165, 27);    // Clock, warnings, the called pocket
inline constexpr ImU32 kGreen = rgb(15, 122, 72);     // The 6: success, snooker
inline constexpr ImU32 kOrange = rgb(238, 77, 24);    // Power
inline constexpr ImU32 kRed = rgb(200, 30, 42);       // The 3: fouls, quit

ImU32 withAlpha(ImU32 c, float a);
ImVec4 vec(ImU32 c);

// Text by its middle: alignX 0 = starts at x, 0.5 = centred on x, 1 = ends at x.
void text(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float alignX, ImU32 col, const char* str);
float textWidth(ImFont* font, float size, const char* str);
// Wrapped at maxW, from its top left corner. Returns the height it takes.
float paragraph(ImDrawList* dl, ImFont* font, float size, ImVec2 topLeft, float maxW, ImU32 col, const char* str);
// Only its first `shown` bytes, each where it stands in the whole.
void paragraphSoFar(ImDrawList* dl, ImFont* font, float size, ImVec2 topLeft, float maxW, ImU32 col, const char* str, std::size_t shown);
float paragraphHeight(ImFont* font, float size, float maxW, const char* str);
// The largest size up to `size` at which the text fits in maxW.
float fitSize(ImFont* font, float size, float maxW, const char* str);

ImU32 poolBallColor(int number);
ImU32 snookerBallColor(BallColor c);
// A flat ball: number 1-15 for pool, 0 for a plain ball of the given colour. No number is drawn
// when it would be too small to read.
void ball(ImDrawList* dl, ImFont* font, ImVec2 c, float r, int number, ImU32 plain);
// A five-pointed star.
void star(ImDrawList* dl, ImVec2 c, float r, ImU32 col);
// The two coins: a cube of chalk, `size` across, and a gold ball with an 8.
void chalkCube(ImDrawList* dl, ImVec2 c, float size);
void goldenEight(ImDrawList* dl, ImFont* font, ImVec2 c, float r);
// Six wedges, for snooker's "any colour".
void colourWheel(ImDrawList* dl, ImVec2 c, float r);

// Rounded label; p is the middle of its left edge (alignX 0), its centre (0.5) or right edge (1).
// Returns its width.
float chip(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float alignX, ImU32 bg, ImU32 fg, const char* str);
float chipWidth(ImFont* font, float size, const char* str);

// Full-colour button. Pushes and pops its own colours.
bool button(const char* label, ImVec2 size, ImU32 bg, ImU32 hover, ImU32 fg);

// The arrow keys and Enter, or the controller's D-pad, left stick and A, on the screens that move
// their own marker. Arrows repeat while held; Enter does not.
struct MenuKeys {
    int right = 0, down = 0; // -1, 0, 1
    bool ok = false;
};
MenuKeys menuKeys();
// The controller's X and Y. ImGui's own navigation acts on the real face keys, so these stand in for them.
inline constexpr ImGuiKey kPadX = ImGuiKey_GamepadL3, kPadY = ImGuiKey_GamepadR3;

// Applies the light ImGui style at the given UI scale.
void applyStyle(float scale);

} // namespace snooker::ui::theme
