#pragma once

// Raylib/ImGui-free half of the home screen: what the options say and where everything goes.

#include "app/moments/saved_match.hpp"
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
    PocketSize pockets = PocketSize::Standard;
    bool shotClock = false;
    int bestOf = 3;
    bool chineseNine = false; // 9-Ball by the Chinese tournament rules, first to `target` points
    int target = 30;
    bool americanEight = false; // 8-Ball by the American rules, on the American table
    bool ranked = false;      // Against the computer the player's rank asks for; `ai` waits
};

// The rule set to play: the column's, or the one picked inside it.
GameRulesetType playedMode(const StartChoice& c);
// The match it asks for.
MatchConfig matchConfig(const StartChoice& c, uint64_t seed);

// The options that ask for this match again, in place of `c`. A career match leaves them alone.
StartChoice choiceOf(const moments::SavedMatch& match, StartChoice c);

// The card in the chosen game's column: "New here?", once and only with the first game, or the match that
// was left unfinished, which comes before it.
struct HomeCard {
    enum class Kind : uint8_t { None, NewHere, Unfinished };
    Kind kind = Kind::None;
    std::string game, score; // Of the unfinished match
    int buttons() const { return kind == Kind::NewHere ? 2 : kind == Kind::Unfinished ? 1 : 0; }
};
HomeCard homeCard(bool newHere, const moments::SavedMatch* unfinished, GameRulesetType chosen);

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
inline constexpr int kRulesTile = 4;         // 8-Ball and 9-Ball: Chinese or American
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
    // The card in the chosen game's column
    UiRect offer, offerStart, offerSkip;
    float ball = 0.0f; // Diameter of the big ball in each column
};
HomeLayout homeLayout(float width, float height, float scale, const std::array<float, 3>& grow, int tiles = kHomeOptions, int cardColumn = 0);
int homeColumn(GameRulesetType mode);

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
// buttons of the card while it shows. Left of the chips the newer version, while there is one.
inline constexpr int kFocusUpdate = -10;
inline constexpr int kFocusOfferStart = -9, kFocusOfferSkip = -8;
inline constexpr int kFocusLanguage = -7, kFocusStore = -6, kFocusCard = -5, kFocusCues = -4, kFocusControls = -3, kFocusQuit = -2, kFocusNone = -1, kFocusGames = 0;
int stepHomeFocus(int focus, int down, int tiles, bool card = false);
int stepHomeChip(int focus, int right, int cardButtons = 2, bool update = false);

} // namespace snooker::ui
