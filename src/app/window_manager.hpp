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

private:
    void toggle();

    WindowPolicy policy_{};
    DisplayMode display_ = DisplayMode::Windowed;
    int windowedW_ = 1600, windowedH_ = 900;
};

} // namespace snooker::app
