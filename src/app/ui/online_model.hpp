#pragma once

// Raylib/ImGui-free half of the online screens: where everything goes, what it says, and typing a code
// or a name with keys or with a controller.

#include "app/ui/home_model.hpp"
#include "net/friend_match.hpp"
#include "net/relay_rooms.hpp"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace snooker::ui {

// ---- Play a friend: Steam on the left, room codes on the right, over the settings of a room to make
struct OnlineLayout {
    UiRect steam, codes, bar;
    UiRect card;                                  // What stands where the Steam friends will be
    UiRect make;
    std::array<UiRect, net::kCodeLength> boxes{};
    UiRect join;
    std::vector<UiRect> tiles;
};
OnlineLayout onlineLayout(float width, float height, float scale);

inline constexpr int kOnlineTiles = 5; // Game, match, pockets, shot clock (snooker: table), name
inline constexpr int kNameTile = 4;
HomeOption onlineOption(const StartChoice& c, const std::string& name, int tile);
void stepOnlineOption(StartChoice& c, int tile, int dir);

// Where the arrow keys or the controller stand. Down and up walk through all of them.
inline constexpr int kOnMake = 0, kOnCode = 1, kOnJoin = 2, kOnTiles = 3;
int stepOnlineFocus(int focus, int down);

// ---- The room
struct RoomLayout {
    std::array<UiRect, net::kCodeLength> code{};
    UiRect copy, bar, ready;
    float codeLabelY = 0.0f; // Middle of the line above the code
    float ball = 0.0f;       // Radius of the players' balls
    float ballX[2]{}, ballY = 0.0f, nameY = 0.0f, stateY = 0.0f;
};
RoomLayout roomLayout(float width, float height, float scale);
std::string roomSettings(const MatchConfig& c); // "Best of 3  ·  Standard pockets  ·  45 s a shot"

// ---- Typing
// A key pressed on the keyboard. Letters that no code has are passed over.
void typeCode(std::string& code, unsigned character);
void typeName(std::string& name, unsigned character); // No longer than a name may be
void eraseLast(std::string& text);                    // A whole character
// Without a keyboard: up and down turn the last letter, right adds one, left takes it away.
std::string_view codeLetters();
std::string_view nameLetters();
void turnLetter(std::string& text, int dir, std::string_view letters);
void addLetter(std::string& text, std::size_t most, std::string_view letters);
std::size_t characters(std::string_view text);

// ---- Words
// Why there is no match (any more), in a sentence or two. `server`: a room server is set up.
std::string endText(net::FriendMatch::End end, net::Line::Trouble trouble, const std::string& friendName, bool server);
std::string clockText(double seconds); // "1:24"
int connectionBars(int delayMs);       // 1..4, 0 while it is not known
bool isPlacing(TurnPhase p); // The cue ball is in hand
// What the friend is doing at the table.
// Over a screen that hides a match going on: whose turn it is, and the time they have left.
std::string matchLine(bool mine, TurnPhase phase, const std::string& name, const ShotClockState& clock);
std::string friendLine(TurnPhase phase, const std::string& name);

// The line at the end of a rack or a match against a friend: both have to want the next.
struct FriendWait {
    std::string name;
    bool asked = false;       // The player has, and waits
    bool friendAsked = false;
    bool gone = false;        // They have left: no rematch
};
std::string waitText(const FriendWait& w, bool match); // "" when there is nothing to say

// A panel over the table with one or two buttons.
struct Notice {
    enum class Tone : uint8_t { Warning, Plain };
    Tone tone = Tone::Plain;
    std::string title, text, note;
    double left = -1.0, total = 1.0; // A countdown, unless it is below zero
    std::string first, second;
};

} // namespace snooker::ui
