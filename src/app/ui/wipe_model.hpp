#pragma once

// How one screen gives way to the next. The new one is there at once; a picture of the old one lies on top and is taken
// away: by a ball rolling across on the way into a match, by a circle between the menus. Raylib-free and unit-tested.

#include "app/ui/home_model.hpp"

#include <array>
#include <cstdint>

namespace snooker::ui {

struct Wipe {
    enum class Kind : uint8_t { None, Ball, Open, Close } kind = Kind::None;
    enum class Ball : uint8_t { Eight, Nine, GoldNine, Red } ball = Ball::Eight; // For Kind::Ball
    float x = 0.5f, y = 0.5f; // Where a circle opens from, or closes to, as shares of the window
    int rim = 8;              // Whose colour the circle has: a pool ball, 0 for the white
    double at = 0.0;          // s since it began
    bool on() const { return kind != Kind::None; }
};

inline constexpr double kBallWipe = 0.95, kCircleWipe = 0.34; // s

Wipe::Ball wipeBall(GameRulesetType game);
Wipe ballWipe(GameRulesetType game);
void advance(Wipe& w, double dt); // A frame that took long, while a table was built, counts as a short one. None at the end

// What a frame showed, to know what has become of it in the next.
struct Shown {
    int depth = 0;   // How far in from the home screen: 0 that, 1 its own screens, 2 theirs, kTable a table
    int screen = 0;  // Which one
    int match = 0;   // The how-manieth match
    bool lag = false; // The two are still finding out who breaks
    static constexpr int kTable = 9;
    bool operator==(const Shown&) const = default;
};
// A ball into every new match, a circle that opens on the way in and closes on the way back.
Wipe::Kind wipeBetween(const Shown& was, const Shown& now);

// The ball at that moment, and the bands of colour behind it, which cover the whole height between them.
struct BallWipe {
    float x = 0.0f, y = 0.0f, r = 0.0f; // Pixels. Left of its middle is the new screen, right of it the old one
    float turn = 0.0f;                  // Radians it has rolled, 0 with its number to the front
    std::array<float, 6> tail{};        // How far each band reaches behind the ball's middle, from the top down
};
BallWipe ballWipeAt(const Wipe& w, float width, float height);
// The circle: its radius in pixels, big enough at the end to have the whole window in it. Open: the old picture is
// outside it; Close: inside.
float circleWipeAt(const Wipe& w, float width, float height);
float rimWidth(const Wipe& w, float height);

// A panel over the game comes in: 1 when it appears, 0 when it is in its place.
float panelToGo(double shownFor);
inline constexpr double kPanelRise = 0.20; // s

} // namespace snooker::ui
