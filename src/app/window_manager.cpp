#include "app/window_manager.hpp"

#include <raylib.h>

namespace snooker::app {

void WindowManager::init(const AppSettings& s) {
    windowedW_ = GetScreenWidth();
    windowedH_ = GetScreenHeight();
    applyFpsCap(s.fpsCap);
    if (s.display == DisplayMode::BorderlessFullscreen) setDisplay(DisplayMode::BorderlessFullscreen);
}

void WindowManager::applyFpsCap(FpsCapMode m) {
    switch (m) {
        case FpsCapMode::VSync: SetWindowState(FLAG_VSYNC_HINT); SetTargetFPS(0); break;
        case FpsCapMode::Cap60: ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(60); break;
        case FpsCapMode::Cap120: ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(120); break;
        case FpsCapMode::Cap144: ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(144); break;
        case FpsCapMode::Uncapped: ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(0); break;
    }
}

void WindowManager::toggle() {
    if (display_ == DisplayMode::Windowed) {
        windowedW_ = GetScreenWidth();
        windowedH_ = GetScreenHeight();
    }
    ToggleBorderlessWindowed();
    display_ = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) ? DisplayMode::BorderlessFullscreen : DisplayMode::Windowed;
    if (display_ == DisplayMode::Windowed && windowedW_ > 0 && windowedH_ > 0) SetWindowSize(windowedW_, windowedH_);
}

void WindowManager::setDisplay(DisplayMode m) {
    if (m != display_) toggle();
}

WindowActions WindowManager::update(bool hudToggle, bool keyboardFree) {
    WindowEvents ev{};
    ev.focused = IsWindowFocused();
    ev.minimized = IsWindowMinimized();
    ev.resized = IsWindowResized();
    const bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    const bool hotkey = keyboardFree && (IsKeyPressed(KEY_F) || IsKeyPressed(KEY_F11) || (alt && IsKeyPressed(KEY_ENTER)));
    ev.toggleRequested = hudToggle || hotkey;

    WindowActions a = policy_.update(ev, display_ == DisplayMode::BorderlessFullscreen);
    if (a.dropTopmost && IsWindowState(FLAG_WINDOW_TOPMOST)) ClearWindowState(FLAG_WINDOW_TOPMOST);
    if (a.toggleDisplay) toggle();
    return a;
}

} // namespace snooker::app
