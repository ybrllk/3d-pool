#pragma once

#include "app/app_settings.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "core/ruleset_types.hpp"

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
};

struct MenuActions {
    bool startMatch = false;
    bool resume = false;
    bool restartFrame = false;
    bool concede = false;
    bool mainMenu = false;
    bool quit = false;
    bool settingsChanged = false;
    bool qualityChanged = false;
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
    bool nextFrame = false;
    bool newMatch = false;
};

class Menus {
public:
    MenuActions drawStart(StartChoice& choice, const ImGuiRaylibBackend& gui);
    MenuActions drawPause(app::AppSettings& settings, bool fullscreen, bool canConcede, bool replayAvailable,
                          const char* cameraName, const ImGuiRaylibBackend& gui);
    void drawControls(bool* open, const ImGuiRaylibBackend& gui);
    MenuActions drawDecision(const DecisionModel& d, const ImGuiRaylibBackend& gui);

private:
    void settingsBody(app::AppSettings& s, bool fullscreen, MenuActions& a);
};

} // namespace snooker::ui
