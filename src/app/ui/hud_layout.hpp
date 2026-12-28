#pragma once

// Raylib/ImGui-free pieces of the match HUD, so the unit tests cover them.

#include "app/ui/home_model.hpp"
#include "app/ui/pad_symbols.hpp"
#include "core/match_controller.hpp"
#include "core/messages.hpp"
#include "core/ruleset_types.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace snooker::ui {

// The line under the score bar: "Chinese 8-Ball · Best of 3 · Open table".
// A match played to points says "First to 30" instead.
std::string matchHeader(GameRulesetType mode, PlayMode play, int bestOf, const BallOn& ballOn, int target = 0);

// Snooker's second line: "Break 12 · 135 remaining".
std::string snookerLine(int currentBreak, int pointsRemaining);

// Heyball's called-pocket line on the 8: "8-ball called: Right side · Q to change".
std::string calledPocketLine(const std::string& pocketName, bool canChange, const Pad& pad = {});

// Frame pips on a player's pill (snooker, where the big number is points): how many to draw (frames needed to win) and how many are filled.
// None for a single frame or practice.
struct FramePips {
    int total = 0;
    int filled = 0;
};
FramePips framePips(PlayMode play, int bestOf, int framesWon);

// The score bar, top centre: a pill per player with a disc between them (shot clock or ball on).
struct ScoreBarLayout {
    UiRect pill[2]{};      // Practice uses only the first, centred
    float discX = 0.0f;    // Disc centre
    float discR = 0.0f;    // 0 when there is no disc
    float bottom = 0.0f;   // Where the info line starts
    static constexpr float kInfoText = 20.0f, kInfoHeight = 38.0f; // The info line, unscaled
    static constexpr float kPromptText = 24.0f, kPromptHeight = 45.6f; // The prompt under it
};
// How many of a result's figures fit into the height left for them; the first two always show.
int figuresThatFit(float room, float row, int all);
inline constexpr float kResultEdge = 20.0f; // Free above and below a result, unscaled

ScoreBarLayout scoreBarLayout(float displayW, float scale, int players, bool disc);

// Bottom-right cue gauge: its diameter and its gap to the window's edges.
inline constexpr float kGaugeSize = 240.0f, kGaugeEdge = 36.0f;
// The middle of the spin dial, in window pixels.
std::pair<float, float> dialCentre(float displayW, float displayH);

// What the match HUD covers at each edge, as fractions of the window, so that whole-table views
// can keep every pocket clear of it: the score bar and its line on top, the gauge on the
// right, the control hint and power number at the bottom.
struct HudInsets {
    double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
};
// `lesson`: the card of a lesson hangs lower than the score bar. `question`: a panel at the left
// asks the player to decide something about the balls, so they are shown beside it.
HudInsets hudInsets(float displayW, float displayH, bool lesson = false, bool question = false);
// That panel, from the left edge, unscaled.
inline constexpr float kQuestionLeft = 24.0f, kQuestionWidth = 560.0f;

// Where the prompt ("Ball in hand ...") starts. Normally that is under the info line; in the
// overhead view it takes the info line's place, or it would sit on the top middle pocket.
float promptTop(const ScoreBarLayout& bar, float scale, bool overhead);

// What the score bar, its line and the prompt cover of a view along the cue, as a fraction of the window's height.
double aimTop(float displayW, float displayH);

// Size of a player's remaining-ball tray: seven balls must leave room for the name.
float trayBallDiameter(int balls, float scale);

// The big number on a pill: frames won, except points in snooker and Chinese 9-ball, and balls potted in practice.
int pillScore(GameRulesetType mode, PlayMode play, int points, int framesWon);

// Under a player's name in Chinese 9-ball: "2 OF 3 FOULS", "" with none.
std::string foulCountTag(int fouls);

// The end of a Chinese 9-ball rack. hanzi is null for one that was not won at the table.
struct RackResultText {
    const char* hanzi = nullptr;
    const char* name = "";
};
RackResultText rackResultText(RackResult r);

// The choices after a break that does not stand, for the player choosing: "I play on",
// "Player 1 breaks again".
std::string breakChoiceLabel(BreakChoice c, const std::string& breaker);
// Why: "Only 2 of the 3 needed."
std::string weakBreakReason(int crossings);
std::string shortBreakReason(int rails); // American 8-ball: "Only 2 of the 4 balls needed reached a cushion."
// What a foul cost: "1 point to Player 2".
std::string foulPointsText(int points, const std::string& to);

// "Player 1 wins the rack", at the end of one.
enum class WonWhat { Rack, Frame, Match };
std::string winnerText(const std::string& who, WonWhat what, bool onFoulPoint = false);
// Once the table is decided in Chinese 8-ball: "You are on solids".
std::string groupAssignedText(const std::string& name, bool solids);

// The one control hint, bottom left. It reflects the stroke style and whether the cursor is
// hidden for mouse-look aiming.
std::string strokeHint(bool pushThrough, bool cursorLocked, const Pad& pad = {});
// On the computer's turn: how to skip the wait, and what the computer is doing ("" once it draws
// back for the hit).
std::string skipHint(const Pad& pad = {});
// While the balls roll: how to hurry them, or that they are being hurried.
std::string fasterHint(bool on, const Pad& pad = {});
std::string replayHint(const Pad& pad = {}); // While a friend is at the table
std::string opponentLine(const AITurn& turn, const std::string& name);
// The cue's angle beside the power, or "" when it is level or nobody here has a shot to play.
std::string cueRaisedText(bool canShoot, double elevationDeg, double minElevationDeg);

// Miscues. The spin dial's safe circle: how near its edge the tip is.
enum class TipRisk { Safe, Close, Slips };
TipRisk tipRisk(double tipX, double tipY, double safe);
// Why the tip slipped: "Too low for that much power", or "Too low on the ball" where no power would do.
std::string miscueReason(double tipX, double tipY);
// The note after a miscue: shown at once, faded out a few seconds later, gone with the next shot.
class MiscueNote {
public:
    static constexpr double kHold = 4.5; // s
    static constexpr double kFade = 0.6; // s

    // shooting: balls are moving after a shot; slipped: that shot was a miscue.
    void update(bool shooting, bool slipped, double tipX, double tipY, double safe, double dt);
    void clear() { *this = {}; }
    bool visible() const { return alpha() > 0.0f; }
    float alpha() const;
    double tipX() const { return tipX_; }
    double tipY() const { return tipY_; }
    double safe() const { return safe_; }

private:
    bool on_ = false, wasShooting_ = false;
    double age_ = 0.0, tipX_ = 0.0, tipY_ = 0.0, safe_ = 0.0;
};

// Ball in hand: what moves the cue ball and what puts it down.
std::string placeHint(const Pad& pad = {});

// Practice, arranging the balls: what the pointer is on, and what the buttons do now.
enum class Moving { Off, Point, Over, Held, NoRoom };
std::string movingHint(Moving now, const Pad& pad = {});

// Shows the control hint for the player's first few shots, then fades it out for good
// (H still opens the full controls sheet).
class HintFader {
public:
    static constexpr int kShots = 3;
    static constexpr double kFade = 1.0; // s

    void update(int shotsTaken, double dt);
    float alpha() const { return static_cast<float>(alpha_); }
    bool visible() const { return alpha_ > 0.0; }

private:
    double alpha_ = 1.0;
};

// Rule banners ("Player 2 to shoot", "Foul: ...") show for a few seconds when they change, then
// fade so the top of the screen stays clear. Time only runs while the banner may be shown, so a
// banner raised during a shot still gets its full time once the balls stop.
class BannerFader {
public:
    static constexpr double kHold = 3.0; // s
    static constexpr double kFade = 0.6; // s

    void update(const std::string& text, bool showable, double dt);
    float alpha() const;
    const std::string& text() const { return text_; }

private:
    std::string text_;
    double age_ = 0.0;
};

// Power ring colour band: 0 = amber, 1 = orange (over 55%), 2 = red (over 85%).
int powerBand(double power);

// The lesson card, from the left edge, unscaled.
inline constexpr float kTrainingCardEnd = 604.0f;
// The middle of something `width` wide at the top of the screen: centred, or beside what ends at
// `leftEnd` when it would lie on it.
inline float centreClearOf(float leftEnd, float screenWidth, float width) { return std::max(screenWidth * 0.5f, leftEnd + width * 0.5f); }

} // namespace snooker::ui
