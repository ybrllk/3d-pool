#pragma once

#include "app/app_settings.hpp"
#include "app/text/language.hpp"
#include "app/ui/career_model.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/moments_model.hpp"
#include "app/ui/training_model.hpp"
#include "core/ruleset_types.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

// What a decision modal needs to show. Only shown when a human must decide.
struct DecisionModel {
    TurnPhase phase = TurnPhase::Aiming;
    std::string foulReason;
    int penalty = 0;
    bool replayAvailable = false;
    bool freeBall = false;
    std::string deciderName;
    std::string frameWinner;
    std::string matchWinner;
    int frameScore[2] = {0, 0};
    int frames[2] = {0, 0};
    // Chinese 9-ball
    uint32_t breakChoices = 0;    // A bit per BreakChoice
    int breakCrossings = 0;
    std::string breakerName;
    RackResult result = RackResult::None;
    int resultPoints = 0;
    int target = 0;               // The match is to this many points, shown in `frames`
    bool practice = false;
    std::optional<CareerResult> career; // Match over: against a career rival
    std::string moment;                 // "Break and run", for the rack that has just ended
    std::array<std::string, 2> names;
    std::vector<StatRow> stats;         // Match over: what both did
    std::string record;                 // A record this match has beaten
};

struct MenuActions {
    bool startMatch = false;
    bool career = false;
    bool training = false;     // The Training screen
    bool offerStart = false, offerSkip = false; // "New here?"
    bool exerciseAgain = false, exerciseNext = false;
    bool resume = false;
    bool restartFrame = false;
    bool concede = false;
    bool mainMenu = false;
    bool quit = false;
    bool settingsChanged = false;
    std::optional<text::Language> language; // Picked
    bool qualityChanged = false;
    bool lookChanged = false; // Cloth or cue
    bool displayToggle = false;
    bool fpsChanged = false;
    bool showControls = false;
    bool replay = false;      // Pause drawer quick actions (the HUD keeps only the menu button)
    bool cycleCamera = false;
    bool mute = false;
    bool foulChoiceMade = false;
    FoulChoice foulChoice = FoulChoice::PlayFromHere;
    bool pushOutChoiceMade = false;
    bool pushOutPlayFromHere = true;
    std::optional<BreakChoice> breakChoice;
    bool nextFrame = false;
    bool newMatch = false;
};

class Menus {
public:
    // Another panel lies over the home or career screen and has the keys
    void setCovered(bool covered) { covered_ = covered; }
    // offer: show the "New here?" card
    MenuActions drawStart(StartChoice& choice, bool offer, const ImGuiRaylibBackend& gui);
    // The ladder. `rival` is the chosen one; startMatch, mainMenu and showControls may come back.
    MenuActions drawCareer(const career::Progress& progress, int& rival, const ImGuiRaylibBackend& gui);
    // Lessons and drills. `chosen` is the one with the marker; startMatch or mainMenu may come back.
    MenuActions drawTraining(const training::Progress& progress, int& chosen, const ImGuiRaylibBackend& gui);
    MenuActions drawTrainingResult(const TrainingResult& r, const ImGuiRaylibBackend& gui);
    // training: an exercise is being played
    MenuActions drawPause(app::AppSettings& settings, const career::Progress& progress, const moments::Records& records, bool fullscreen, bool canRestart, bool canConcede, bool replayAvailable,
                          bool training, const char* cameraName, const ImGuiRaylibBackend& gui);
    void drawControls(bool* open, const ImGuiRaylibBackend& gui);
    MenuActions drawDecision(const DecisionModel& d, const ImGuiRaylibBackend& gui);

private:
    void rackResult(const DecisionModel& d, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void careerResult(const DecisionModel& d, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void settingsBody(app::AppSettings& s, const career::Progress& progress, const moments::Records& records, bool fullscreen, MenuActions& a, const ImGuiRaylibBackend& gui);

    bool covered_ = false;
    int controlsPage_ = 0;        // 0 keyboard and mouse, 1 controller
    std::array<float, 3> grow_{}; // Home columns easing toward the chosen game; 0 = not shown yet
    int focus_ = kFocusNone;      // Home screen, for keys and controllers (home_model.hpp)
    std::array<float, career::kStages> stageGrow_{};
};

} // namespace snooker::ui
