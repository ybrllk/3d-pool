#pragma once

// The screen at the ends of the arena: both names, the score and how long the match is. What stands where; the letters
// are drawn in ui/board_paint.cpp. Free of Raylib and ImGui.

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace snooker::rooms {

struct ScoreBoard {
    bool match = false; // Nobody plays: the game's name stands there
    std::array<std::string, 2> names{};
    std::array<int, 2> score{};
    std::string length; // "Best of 5"
    bool operator==(const ScoreBoard&) const = default;
};

inline constexpr float kBoardWide = 2048.0f, kBoardHigh = 640.0f; // Its measure below; as high as it is wide on the wall
enum class BoardTone { Name, Ahead, Behind, Quiet };
struct BoardText {
    std::string text;
    float x = 0.0f, y = 0.0f; // Middle of its line
    float size = 0.0f;        // Of the font
    BoardTone tone = BoardTone::Name;
};
struct BoardLayout {
    std::vector<BoardText> texts;
    bool rule = false; // The line under the score, and the dash between its two halves
};
// `widthOf`: how wide a text is in a font of size 1
BoardLayout layOut(const ScoreBoard& board, const std::function<float(const std::string&)>& widthOf);

} // namespace snooker::rooms
