#pragma once

// How the player's card moves: in at the start of a match, and beside the result of one that was won.
// Where everything is at a moment, and no drawing. Raylib-free and unit-tested.

#include "core/match_controller.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace snooker::card {

inline constexpr double kEntrance = 3.0; // s, from the first moment to the match
inline constexpr double kWin = 3.0;      // s until the card beside the result rests

enum class Begins : uint8_t { New, Rematch, Continued };
// A match against the computer or a friend, once, and only when it begins.
bool hasEntrance(const MatchConfig& match, Begins how, bool online, bool switchedOn);

struct CardPose {
    float x = 0.0f, y = 0.0f; // From its place, in card widths
    float scale = 1.0f;
    float tilt = 0.0f;        // Degrees, clockwise
    float alpha = 1.0f;
    float shine = -1.0f;      // 0 to 1 while the light crosses it
    float reveal = 1.0f;      // How much of it shows, from the left
};
CardPose entrancePose(int entrance, double t);
CardPose winPose(int entrance, double t);

// What moves with the card.
struct Extra {
    enum class Kind : uint8_t { Ball, Puff, Lantern, Ray } kind = Kind::Ball;
    float x = 0.0f, y = 0.0f; // Its middle, in widths and heights of the card from the top left corner; a ray turns about it
    float size = 0.0f;        // Card widths across; a ray's length
    float turn = 0.0f;        // Degrees
    float alpha = 1.0f;
    int look = 0;             // The number on a ball, 0 for the card's own; the colour of the others
    bool behind = false;      // The card is in front of it
};
struct Extras {
    std::array<Extra, 40> all{};
    int count = 0;
    std::span<const Extra> list() const& { return {all.data(), static_cast<std::size_t>(count)}; }
    std::span<const Extra> list() const&& = delete; // It would point into something already gone
};
Extras entranceExtras(int entrance, double t);
Extras winExtras(int entrance, double t);

} // namespace snooker::card
