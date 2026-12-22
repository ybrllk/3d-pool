#pragma once

// Raylib/ImGui-free pieces of the corner-card HUD (template C), so the unit tests cover them.

#include "core/ruleset_types.hpp"
#include "core/types.hpp"

#include <string>

namespace snooker::ui {

// The gold line over the player cards: "CHINESE 8-BALL · BEST OF 3 · OPEN TABLE".
// ballOn is the ruleset's label ("Break", "Open table", "Solids", "Lowest: 3", "Red", "-").
std::string matchHeader(GameRulesetType mode, PlayMode play, int bestOf, const std::string& ballOn);

// Snooker's second line: "Break 12 · 135 remaining".
std::string snookerLine(int currentBreak, int pointsRemaining);

// Heyball's called-pocket line on the 8: "8-ball called: Right side · Q to change".
std::string calledPocketLine(const std::string& pocketName, bool canChange);

// Frame pips on a player card: how many to draw (frames needed to win) and how many are filled.
// None for a single frame or practice.
struct FramePips {
    int total = 0;
    int filled = 0;
};
FramePips framePips(PlayMode play, int bestOf, int framesWon);

// Home screen: a column on the left over the live table (the table stays in view on the right).
struct StartMenuLayout {
    float x = 0.0f, y = 0.0f; // Top-left of the column
    float width = 0.0f;
    float titleH = 0.0f;      // Title block
    float cardH = 0.0f;       // One game card
    float gap = 0.0f;         // Between cards and rows
    float rowH = 0.0f;        // A labelled option row (label + buttons)
    float playH = 0.0f;       // PLAY button
    float footerH = 0.0f;
    bool compact = false;     // Short windows: slimmer cards
    // Three cards, up to three option rows (opponent, AI level or table, match), PLAY, footer
    float height() const { return titleH + 3.0f * cardH + 4.0f * gap + 3.0f * rowH + playH + gap + footerH; }
};
StartMenuLayout startMenuLayout(float displayW, float displayH, float scale);

// One line under each game card's name.
const char* modeBlurb(GameRulesetType mode);

// The one control hint, bottom left. It reflects the stroke style and whether the cursor is
// hidden for mouse-look aiming.
std::string strokeHint(bool pushThrough, bool cursorLocked);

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

// Power ring colour band: 0 = gold, 1 = amber (over 55%), 2 = red (over 85%).
int powerBand(double power);

} // namespace snooker::ui
