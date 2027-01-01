#include "app/rooms/score_board.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace snooker::rooms;

namespace {
float wide(const std::string& s) { return 0.62f * static_cast<float>(s.size()); }
const BoardText& find(const BoardLayout& l, const std::string& s) {
    const auto it = std::find_if(l.texts.begin(), l.texts.end(), [&](const BoardText& t) { return t.text == s; });
    REQUIRE(it != l.texts.end());
    return *it;
}
} // namespace

TEST_CASE("The arena's screen has both names, the score and the length of the match", "[clubrooms][scoreboard]") {
    const BoardLayout l = layOut({true, {"Alex", "Kai"}, {3, 2}, "Best of 9"}, wide);
    REQUIRE(l.texts.size() == 5);
    CHECK(l.rule);
    CHECK(find(l, "Alex").x < find(l, "3").x);
    CHECK(find(l, "3").x < find(l, "2").x);
    CHECK(find(l, "2").x < find(l, "Kai").x);
    CHECK(find(l, "3").tone == BoardTone::Ahead);
    CHECK(find(l, "2").tone == BoardTone::Behind);
    CHECK(find(l, "Best of 9").y > find(l, "3").y);
    CHECK(find(l, "Alex").size == find(l, "Kai").size);
}

TEST_CASE("The arena's screen: nothing runs into anything else, however long", "[clubrooms][scoreboard]") {
    for (const auto& names : {std::array<std::string, 2>{"You", "Computer (Professional)"}, {"A very very long name of a friend", "B"}, {"", ""}})
        for (const auto& score : {std::array<int, 2>{0, 0}, {147, 88}, {1000, 7}}) {
            const BoardLayout l = layOut({true, names, score, "First to 30"}, wide);
            for (std::size_t i = 0; i < l.texts.size(); ++i) {
                const BoardText& a = l.texts[i];
                const float ha = 0.5f * wide(a.text) * a.size;
                CHECK(a.x - ha > 20.0f);
                CHECK(a.x + ha < kBoardWide - 20.0f);
                for (std::size_t k = i + 1; k < l.texts.size(); ++k) {
                    const BoardText& b = l.texts[k];
                    const float hb = 0.5f * wide(b.text) * b.size;
                    CHECK((a.x + ha <= b.x - hb + 0.01f || b.x + hb <= a.x - ha + 0.01f || std::abs(a.y - b.y) > 0.4f * (a.size + b.size)));
                }
            }
        }
}

TEST_CASE("The arena's screen shows the game's name while nobody plays", "[clubrooms][scoreboard]") {
    const BoardLayout l = layOut({}, wide);
    REQUIRE(l.texts.size() == 1);
    CHECK(l.texts[0].text == "BLACK EIGHT");
    CHECK_FALSE(l.rule);
}
