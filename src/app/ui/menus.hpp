#pragma once

#include "app/app_settings.hpp"
#include "core/match_controller.hpp"

namespace snooker::ui {

struct MenuActions {
    bool startMatch = false;
    MatchConfig newMatchConfig{};
    bool concedeFrame = false;
    bool nextFrame = false;
    bool restartFrame = false;
    bool resolveFoul = false;
    FoulChoice foulChoice = FoulChoice::PlayFromHere;
    bool applyDisplaySettings = false;
    bool quitApp = false;
};

// Manages Main/Pause Menu, Settings modal, WPBSA Foul & a Miss Decision modal, and Frame/Match Over modal
class Menus {
public:
    Menus();

    bool isMainMenuOpen() const { return showMainMenu_; }
    void setMainMenuOpen(bool open) { showMainMenu_ = open; }
    bool isSettingsOpen() const { return showSettings_; }
    void setSettingsOpen(bool open) { showSettings_ = open; }
    bool isAnyModalOpen(const MatchController& match) const;

    MenuActions draw(const MatchController& match, app::AppSettings& settings);

private:
    bool showMainMenu_ = true;
    bool showSettings_ = false;
    bool showControlsHelp_ = false;

    // Match setup scratch state
    int setupModeIdx_ = 0; // 0 = Solo Practice, 1 = Local 2-Player
    int setupDrillIdx_ = 0;
    int setupBestOfIdx_ = 1; // 0=1, 1=3, 2=5, 3=7
    char p1NameBuf_[32] = "Player 1";
    char p2NameBuf_[32] = "Player 2";
};

} // namespace snooker::ui
