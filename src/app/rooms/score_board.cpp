#include "app/rooms/score_board.hpp"

#include "app/branding.hpp"

#include <algorithm>

namespace snooker::rooms {

BoardLayout layOut(const ScoreBoard& b, const std::function<float(const std::string&)>& widthOf) {
    const auto fitted = [&](const std::string& s, float size, float room) {
        const float w = widthOf(s);
        return w * size > room ? room / w : size;
    };
    constexpr float kMiddle = kBoardWide * 0.5f, kLine = 284.0f;
    BoardLayout out;
    if (!b.match) {
        const std::string name = app::brand::kTitle;
        out.texts.push_back({name, kMiddle, kBoardHigh * 0.5f, fitted(name, 190.0f, 1700.0f), BoardTone::Name});
        return out;
    }
    out.rule = true;
    // Names keep one size, the one the longer of them needs
    constexpr float kNameRoom = 590.0f, kNameAt = 690.0f;
    const float size = std::min(fitted(b.names[0], 150.0f, kNameRoom), fitted(b.names[1], 150.0f, kNameRoom));
    for (int i = 0; i < 2; ++i) {
        const auto p = static_cast<std::size_t>(i);
        const float side = i == 0 ? -1.0f : 1.0f;
        out.texts.push_back({b.names[p], kMiddle + side * kNameAt, kLine, size, BoardTone::Name});
        const std::string score = std::to_string(b.score[p]);
        out.texts.push_back({score, kMiddle + side * 178.0f, kLine, fitted(score, 250.0f, 250.0f), b.score[p] >= b.score[1 - p] ? BoardTone::Ahead : BoardTone::Behind});
    }
    if (!b.length.empty()) out.texts.push_back({b.length, kMiddle, 522.0f, fitted(b.length, 72.0f, 900.0f), BoardTone::Quiet});
    return out;
}

} // namespace snooker::rooms
