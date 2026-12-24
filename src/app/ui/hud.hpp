#pragma once

#include "app/app_settings.hpp"
#include "app/perf_stats.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/moments_model.hpp"
#include "app/ui/toast_queue.hpp"
#include "app/ui/training_model.hpp"
#include "core/cue_room.hpp"
#include "core/messages.hpp"
#include "core/ruleset_types.hpp"
#include "core/types.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

struct TrayBall {
    int number = 0;               // Pool number (1..15) or 0 for snooker
    BallColor color = BallColor::Red;
    bool highlight = false;       // Ball on / next target
};

struct PlayerPanel {
    std::string name;
    int score = 0;
    int frames = 0;
    bool active = false;
    std::string tag;               // "SOLIDS", "STRIPES", "AI · PRO", ...
    int bars = -1;                 // A friend online: how good the line is (0..4)
    std::vector<TrayBall> tray;    // Remaining balls of this player's group (pool)
};

// F3 performance readout.
struct PerfReadout {
    bool show = false;
    app::PerfSummary summary{};
    std::string gpuName;
    const char* bottleneck = "-";
    const char* vsync = "on";
    const char* quality = "";
    int width = 0, height = 0;
};

// Everything the HUD shows, filled by the app each frame (no game logic in the UI).
struct HudModel {
    GameRulesetType mode = GameRulesetType::Heyball;
    PlayMode play = PlayMode::Local2Player;
    std::array<PlayerPanel, 2> players{};
    int frameNumber = 1;
    int bestOf = 3;
    bool besideCard = false; // The player's card is on show: it needs the room
    bool resultShown = false; // The panel at the end of the match has the score, and needs the height
    int target = 0;                  // Points that win the match, 0 when it is best of N
    BallOn ballOn{};
    std::string banner;              // Current rule banner (already faded in/out by the app)
    float bannerAlpha = 1.0f;
    std::string hint;                // Bottom-left control hint
    float hintAlpha = 0.0f;
    bool dial = true;                // Spin and power: not while a question or a result is up
    std::vector<TrayBall> tableTray;  // 9-Ball: balls left in order
    std::string calledPocket;        // Heyball 8-ball: the called pocket's name, "" when none
    bool callChangeable = false;
    int snookerBreak = 0;
    int pointsRemaining = 0;

    bool shotClockOn = false;
    double clockRemaining = 45.0;
    double clockLimit = 45.0;
    bool canExtend = false;

    bool canShoot = false;
    bool strokeArmed = false;
    double power = 0.0;              // 0..1
    double powerLimit = 1.0;         // Of a story's match: the most the player's cue may do
    bool pushThrough = false;
    double tipX = 0.0, tipY = 0.0;   // Ball radii from the centre
    double safeTip = 0.6;            // ... inside which the tip holds
    CueRoom room{};                  // What stands behind the cue ball closes the dial from below...
    double raisedDeg = 0.0;          // ...less so the higher the player has raised the cue
    bool tipBlocked = false;         // The player set the tip lower than the cue can get
    MiscueNote miscue{};             // After a tip that slipped
    double elevationDeg = 0.0;
    double minElevationDeg = 0.0;
    const char* cameraName = "";
    bool overhead = false;       // Top-Down view: the whole table is framed under the score bar
    bool cursorLocked = false;   // Mouse-look aiming: hint that Alt frees the cursor
    app::AimAssistMode assist = app::AimAssistMode::Full;

    bool opponentTurn = false;   // The computer is at the table, or its shot is playing out
    std::string aiLine;          // What it (or a friend online) is doing, "" when there is nothing to say
    double aiProgress = 0.0;
    bool placingCueBall = false;
    bool placementValid = true;
    Moving moving = Moving::Off; // Practice: arranging the balls
    bool simulating = false;

    bool replayAvailable = false;
    bool replayPlaying = false;
    std::string winningShot;    // Its caption, while the winning shot is shown again
    MatchPoint matchPoint{};
    double replaySpeed = 1.0;
    double replayT = 0.0, replayDuration = 0.0;

    bool practice = false;
    bool canUndo = false, canRetry = false;
    bool canPushOut = false;
    bool fullscreen = false;
    bool muted = false;
    bool showFps = false;
    int fps = 0;
    PerfReadout perf{};

    std::optional<TrainingCard> training; // An exercise: its card stands where the score bar would
};

struct HudActions {
    bool pause = false;
    bool cancelShot = false;
    bool replayStop = false;
    bool replayHalf = false;
    bool replayFull = false;
    bool undo = false;
    bool retry = false;
    bool pushOut = false;
    bool extension = false;
    bool skipLesson = false;
    bool spinEdited = false;
    double spinX = 0.0, spinY = 0.0;
};

class Hud {
public:
    void menuToasts(const ToastQueue& toasts, const ImGuiRaylibBackend& gui) { toastsPanel(toasts, gui, 104.0f * gui.scale(), 0.0f, gui.scale()); } // Where there is no table
    HudActions draw(const HudModel& m, const ToastQueue& toasts, const ImGuiRaylibBackend& gui);
    // Spin dial with the circle the tip holds in. Returns true while edited.
    static bool spinDial(const char* id, double& tipX, double& tipY, double safe, float radius, bool interactive,
                         const CueRoom& room, double raisedDeg);

private:
    // Top centre: a pill per player, the clock or ball on between them, the match line below.
    // Returns where the space below it starts.
    // hideFacts leaves the line under the bar to a prompt. Returns where that prompt starts.
    float scoreBar(const HudModel& m, const ImGuiRaylibBackend& gui, float s, bool hideFacts);
    // Top left: the exercise, how it is going and what to do. Returns where it ends.
    float trainingCard(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s);
    // Points at the place on the dial where the lesson wants the tip.
    void tipPointer(const HudModel& m, const ImGuiRaylibBackend& gui, ImVec2 dial, float ballRadius, float s);
    // Bottom right: the cue ball (spin) inside a ring that fills with power.
    void cueGauge(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s);
    void toastsPanel(const ToastQueue& toasts, const ImGuiRaylibBackend& gui, float top, float leftEnd, float s);
    // Left edge: what went wrong in a miscue, with a small cue ball.
    void miscuePanel(const MiscueNote& note, const ImGuiRaylibBackend& gui, float top, float s);
    void perfPanel(const PerfReadout& p, float s);
};

} // namespace snooker::ui
