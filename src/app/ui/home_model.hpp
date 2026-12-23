#pragma once

// Raylib/ImGui-free half of the home screen: what the options say and where everything goes.

#include "core/match_controller.hpp"
#include "core/ruleset_types.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace snooker::ui {

struct StartChoice {
    GameRulesetType mode = GameRulesetType::Heyball;
    PlayMode play = PlayMode::Local2Player;
    AIDifficulty ai = AIDifficulty::Medium;
    TableSizeOption table = TableSizeOption::JoyQ8_9ft;
    PocketSize pockets = PocketSize::Standard;
    bool shotClock = false;
    int bestOf = 3;
    bool chineseNine = false; // 9-Ball by the Chinese tournament rules, first to `target` points
    int target = 30;
};

// The rule set to play: the column's, or the one picked inside it.
GameRulesetType playedMode(const StartChoice& c);
// The match it asks for.
MatchConfig matchConfig(const StartChoice& c, uint64_t seed);

// UI scale for a window: 1.0 at 1600x900, limited by whichever side is tighter.
float uiScale(float width, float height);

// The time a frame counts for in the menus. A held button starts repeating after about 0.2 s, so a
// longer frame would make one press move twice.
float menuFrameTime(float frameSeconds);

struct UiRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

inline constexpr std::array<GameRulesetType, 3> kHomeModes{GameRulesetType::Heyball, GameRulesetType::NineBall,
                                                           GameRulesetType::Snooker};
inline constexpr int kHomeOptions = 4;       // Opponent, match, pockets, shot clock (snooker: table)
inline constexpr int kRulesTile = 4;         // 9-Ball only: American or Chinese
// The tiles the chosen game shows, left to right.
std::vector<int> homeTiles(const StartChoice& c);
inline constexpr float kColumnWide = 2.2f;   // The chosen game's column against the others' 1.0

// Three game columns over a bar of options, TRAINING, CAREER, ONLINE and PLAY.
struct HomeLayout {
    std::array<UiRect, 3> columns{};
    UiRect bar;
    std::vector<UiRect> tiles;
    UiRect training;
    UiRect career;
    UiRect online;
    UiRect play;
    // "New here?", once, in the first column
    UiRect offer, offerStart, offerSkip;
    float ball = 0.0f; // Diameter of the big ball in each column
};
HomeLayout homeLayout(float width, float height, float scale, const std::array<float, 3>& grow, int tiles = kHomeOptions);

// "1 frame", "Best of 3".
std::string matchLengthText(int bestOf);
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

// Where the arrow keys or the controller stand on the home screen: 0 the games, 1..tiles the
// options, then Training, Career, Online and Play; below zero the chips along the top, and under them the
// two buttons of the "New here?" card while it shows.
inline constexpr int kFocusOfferStart = -6, kFocusOfferSkip = -5;
inline constexpr int kFocusLanguage = -4, kFocusControls = -3, kFocusQuit = -2, kFocusNone = -1, kFocusGames = 0;
int stepHomeFocus(int focus, int down, int tiles, bool offer = false);
int stepHomeChip(int focus, int right);

} // namespace snooker::ui
