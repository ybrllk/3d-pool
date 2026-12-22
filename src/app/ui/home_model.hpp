#pragma once

// Raylib/ImGui-free half of the home screen: what the options say and where everything goes.

#include "core/ruleset_types.hpp"

#include <array>
#include <string>

namespace snooker::ui {

struct StartChoice {
    GameRulesetType mode = GameRulesetType::Heyball;
    PlayMode play = PlayMode::Local2Player;
    AIDifficulty ai = AIDifficulty::Medium;
    TableSizeOption table = TableSizeOption::JoyQ8_9ft;
    PocketSize pockets = PocketSize::Standard;
    bool shotClock = false;
    int bestOf = 3;
};

// UI scale for a window: 1.0 at 1600x900, limited by whichever side is tighter.
float uiScale(float width, float height);

struct UiRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

inline constexpr std::array<GameRulesetType, 3> kHomeModes{GameRulesetType::Heyball, GameRulesetType::NineBall,
                                                           GameRulesetType::Snooker};
inline constexpr int kHomeOptions = 4;       // Opponent, match, pockets, shot clock (snooker: table)
inline constexpr float kColumnWide = 2.2f;   // The chosen game's column against the others' 1.0

// Three game columns over a bar of options, CAREER and PLAY.
struct HomeLayout {
    std::array<UiRect, 3> columns{};
    UiRect bar;
    std::array<UiRect, kHomeOptions> tiles{};
    UiRect career;
    UiRect play;
    float ball = 0.0f; // Diameter of the big ball in each column
};
HomeLayout homeLayout(float width, float height, float scale, const std::array<float, 3>& grow);

// One line under the chosen game's name.
const char* modeBlurb(GameRulesetType mode);

// The option tiles. Each click steps to the next value; dir -1 steps back. Both ways wrap.
struct HomeOption {
    std::string label;
    std::string value;
    int index = 0;
    int count = 0;
    bool enabled = true; // Practice has no match length or shot clock
};
HomeOption homeOption(const StartChoice& c, int tile);
void stepHomeOption(StartChoice& c, int tile, int dir);
void stepHomeMode(StartChoice& c, int dir);

} // namespace snooker::ui
