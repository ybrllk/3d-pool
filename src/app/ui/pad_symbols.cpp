#include "app/ui/pad_symbols.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace snooker::ui {

using input::PadStyle;

namespace {

constexpr uint32_t kFirst = 0xE100;
constexpr float kLine = 0.052f; // Half the width of a drawn line

float segment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}
bool box(float x, float y, float hx, float hy) { return std::abs(x) <= hx && std::abs(y) <= hy; }
bool frame(float x, float y, float h) { return box(x, y, h + kLine, h + kLine) && !box(x, y, h - kLine, h - kLine); }

bool faceMark(PadSymbol s, float x, float y) { // Around the centre
    switch (s) {
        case PadSymbol::A: return std::min(segment(x, y, -0.17f, -0.17f, 0.17f, 0.17f), segment(x, y, -0.17f, 0.17f, 0.17f, -0.17f)) < kLine;
        case PadSymbol::B: return std::abs(std::hypot(x, y) - 0.21f) < kLine;
        case PadSymbol::X: return frame(x, y, 0.185f);
        case PadSymbol::Y:
            return std::min({segment(x, y, 0.0f, -0.24f, 0.225f, 0.15f), segment(x, y, 0.225f, 0.15f, -0.225f, 0.15f),
                             segment(x, y, -0.225f, 0.15f, 0.0f, -0.24f)}) < kLine;
        default: return false;
    }
}

bool centreMark(PadSymbol s, PadStyle style, float x, float y) {
    const bool lines = segment(x, y, -0.19f, -0.13f, 0.19f, -0.13f) < kLine || segment(x, y, -0.19f, 0.0f, 0.19f, 0.0f) < kLine ||
                       segment(x, y, -0.19f, 0.13f, 0.19f, 0.13f) < kLine;
    if (style == PadStyle::Nintendo) {
        const bool minus = segment(x, y, -0.2f, 0.0f, 0.2f, 0.0f) < kLine * 1.3f;
        return minus || (s == PadSymbol::Menu && segment(x, y, 0.0f, -0.2f, 0.0f, 0.2f) < kLine * 1.3f);
    }
    if (s == PadSymbol::Menu) return lines;
    if (style == PadStyle::PlayStation) // Three rays
        return segment(x, y, 0.0f, -0.02f, 0.0f, -0.24f) < kLine || segment(x, y, -0.13f, 0.06f, -0.22f, -0.12f) < kLine ||
               segment(x, y, 0.13f, 0.06f, 0.22f, -0.12f) < kLine || segment(x, y, -0.1f, 0.2f, 0.1f, 0.2f) < kLine;
    // Two windows, one over the other
    const bool front = box(x - 0.07f, y - 0.07f, 0.17f, 0.14f);
    return (front && !box(x - 0.07f, y - 0.07f, 0.17f - 2.0f * kLine, 0.14f - 2.0f * kLine)) ||
           (!front && box(x + 0.07f, y + 0.07f, 0.17f, 0.14f) && !box(x + 0.07f, y + 0.07f, 0.17f - 2.0f * kLine, 0.14f - 2.0f * kLine));
}

bool isShoulder(PadSymbol s) { return s == PadSymbol::L1 || s == PadSymbol::R1 || s == PadSymbol::L2 || s == PadSymbol::R2; }

} // namespace

uint32_t padCodepoint(PadSymbol s, PadStyle style) {
    return kFirst + static_cast<uint32_t>(style) * 0x20u + static_cast<uint32_t>(s);
}

std::string padText(PadSymbol s, PadStyle style) {
    const uint32_t c = padCodepoint(s, style);
    return {static_cast<char>(0xE0u | (c >> 12)), static_cast<char>(0x80u | ((c >> 6) & 0x3Fu)), static_cast<char>(0x80u | (c & 0x3Fu))};
}

float padSymbolWidth(PadSymbol s, PadStyle style) {
    if (!isShoulder(s)) return 1.0f;
    return padSymbolLetters(s, style).size() > 1 ? 1.42f : 1.2f;
}

std::string_view padSymbolLetters(PadSymbol s, PadStyle style) {
    const auto i = static_cast<std::size_t>(style); // Xbox, PlayStation, Nintendo
    using Row = std::array<std::string_view, 3>;
    switch (s) {
        case PadSymbol::A: return Row{"A", "", "B"}[i]; // By position: the lowest button
        case PadSymbol::B: return Row{"B", "", "A"}[i];
        case PadSymbol::X: return Row{"X", "", "Y"}[i];
        case PadSymbol::Y: return Row{"Y", "", "X"}[i];
        case PadSymbol::L1: return Row{"LB", "L1", "L"}[i];
        case PadSymbol::R1: return Row{"RB", "R1", "R"}[i];
        case PadSymbol::L2: return Row{"LT", "L2", "ZL"}[i];
        case PadSymbol::R2: return Row{"RT", "R2", "ZR"}[i];
        case PadSymbol::LeftStick: return "L";
        case PadSymbol::RightStick: return "R";
        default: return "";
    }
}

bool padSymbolInk(PadSymbol s, PadStyle style, float x, float y) {
    const float w = padSymbolWidth(s, style);
    x -= w * 0.5f;
    y -= 0.5f;
    const float r = std::hypot(x, y);
    if (isShoulder(s)) { // Bumpers are flat bars, triggers are taller and rounder on top
        const bool trigger = s == PadSymbol::L2 || s == PadSymbol::R2;
        const float hy = trigger ? 0.5f : 0.39f, round = trigger && y < 0.0f ? 0.36f : 0.16f;
        const float qx = std::max(std::abs(x) - (w * 0.5f - round), 0.0f), qy = std::max(std::abs(y) - (hy - round), 0.0f);
        return std::abs(x) <= w * 0.5f && std::abs(y) <= hy && std::hypot(qx, qy) <= round;
    }
    switch (s) {
        case PadSymbol::LeftStick:
        case PadSymbol::RightStick: return r <= 0.385f || (r >= 0.435f && r <= 0.5f); // A cap in its well
        case PadSymbol::DpadSides:
        case PadSymbol::DpadUpDown: {
            if (!box(x, y, 0.48f, 0.175f) && !box(x, y, 0.175f, 0.48f)) return false;
            const float along = std::abs(s == PadSymbol::DpadSides ? x : y), across = std::abs(s == PadSymbol::DpadSides ? y : x);
            return !(along > 0.23f && along < 0.40f && across < (0.40f - along) * 0.7f); // Arrows on the arms in use
        }
        case PadSymbol::View:
        case PadSymbol::Menu: return r <= 0.5f && !centreMark(s, style, x, y);
        default: return r <= 0.5f && !(style == PadStyle::PlayStation && faceMark(s, x, y));
    }
}

std::string keyLabel(const char* label, bool pad, const std::string& symbol) {
    std::string s = label;
    if (!pad) return s;
    if (const auto open = s.rfind('('); open != std::string::npos) s.resize(open);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return symbol.empty() ? s : s + "  " + symbol;
}

} // namespace snooker::ui
