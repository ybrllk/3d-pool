#pragma once

#include "app/app_settings.hpp"
#include "app/window_policy.hpp"

namespace snooker::app {

// Raylib side of the window: borderless fullscreen toggle (F / F11 / Alt+Enter / HUD),
// focus-loss and minimize guards, FPS cap. Decisions come from WindowPolicy.
class WindowManager {
public:
    void init(const AppSettings& s);
    // Polls hotkeys and window state; `hudToggle` is the HUD fullscreen button this frame.
    // `keyboardFree` is false while a UI text field owns the keyboard.
    WindowActions update(bool hudToggle, bool keyboardFree);

    void setDisplay(DisplayMode m);
    DisplayMode display() const { return display_; }
    void applyFpsCap(FpsCapMode m);
    // Call every frame: holds the frame rate down in menus and in the background.
    void pace(Activity activity);
    // True once VSync runs in adaptive (swap-tear) mode.
    bool adaptiveVsync() const { return adaptiveVsync_; }
    // True while frames wait for VSync or an FPS cap (set by applyFpsCap).
    bool frameLimited() const { return limit_ != FpsCapMode::Uncapped || fpsLimit_ > 0; }
    bool vsyncOn() const { return limit_ == FpsCapMode::VSync; }

private:
    void toggle();

    WindowPolicy policy_{};
    DisplayMode display_ = DisplayMode::Windowed;
    int windowedW_ = 1600, windowedH_ = 900;
    bool adaptiveVsync_ = false;
    Activity activity_ = Activity::Playing;
    int fpsLimit_ = 0;
    FpsCapMode limit_ = FpsCapMode::Uncapped; // Automated runs never call applyFpsCap
};

} // namespace snooker::app
