#pragma once
// The controller's buttons as characters, so any label can hold one: "Hold (L2) to pull back".
// They live in the private-use range of the text font and are drawn in the label's own colour,
// with the letter or shape left open. Raylib/ImGui-free; imgui_raylib.cpp puts them in the font.

#include "app/input/gamepad.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::ui {

// The controller in the player's hands; none while they use the keyboard and mouse.
using Pad = std::optional<input::PadStyle>;

enum class PadSymbol : uint8_t {
    A, B, X, Y, L1, R1, L2, R2, View, Menu, LeftStick, RightStick, DpadSides, DpadUpDown, Count
};
inline constexpr int kPadSymbols = static_cast<int>(PadSymbol::Count);
inline constexpr int kPadStyles = 3;

uint32_t padCodepoint(PadSymbol s, input::PadStyle style);
std::string padText(PadSymbol s, input::PadStyle style); // UTF-8

// How it is drawn, in units of its height.
float padSymbolWidth(PadSymbol s, input::PadStyle style);
std::string_view padSymbolLetters(PadSymbol s, input::PadStyle style); // "" when it is all shape
// Whether the point is inked, before the letters are cut out. y runs down.
bool padSymbolInk(PadSymbol s, input::PadStyle style, float x, float y);

// "Undo  (U)" for the keyboard. With a controller the key goes, and the button's symbol, if there
// is one for it, takes its place.
std::string keyLabel(const char* label, bool pad, const std::string& symbol = {});

} // namespace snooker::ui
