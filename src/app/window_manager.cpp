#include "app/window_manager.hpp"

#include "app/perf_stats.hpp"

#include <raylib.h>

// Raylib links GLFW statically; these two are all we need for adaptive VSync.
extern "C" {
void glfwSwapInterval(int interval);
int glfwExtensionSupported(const char* extension);
}

namespace snooker::app {

void WindowManager::init(const AppSettings& s) {
    windowedW_ = GetScreenWidth();
    windowedH_ = GetScreenHeight();
    const int monitor = GetCurrentMonitor();
    const WindowSize least = smallestWindow(GetMonitorWidth(monitor), GetMonitorHeight(monitor));
    SetWindowMinSize(least.w, least.h);
    applyFpsCap(s.fpsCap);
    if (s.display == DisplayMode::BorderlessFullscreen) setDisplay(DisplayMode::BorderlessFullscreen);
}

void WindowManager::applyFpsCap(FpsCapMode m) {
    adaptiveVsync_ = false;
    limit_ = m;
    switch (m) {
        case FpsCapMode::VSync:
            SetWindowState(FLAG_VSYNC_HINT);
            // Adaptive VSync: a frame that misses the refresh tears a little instead of the
            // rate halving (60 -> 30 FPS on a 60 Hz laptop panel).
            adaptiveVsync_ = glfwExtensionSupported("WGL_EXT_swap_control_tear") ||
                             glfwExtensionSupported("GLX_EXT_swap_control_tear");
            glfwSwapInterval(vsyncSwapInterval(adaptiveVsync_));
            break;
        case FpsCapMode::Cap60:
        case FpsCapMode::Cap120:
        case FpsCapMode::Cap144:
        case FpsCapMode::Uncapped: ClearWindowState(FLAG_VSYNC_HINT); break;
    }
    fpsLimit_ = -1;
    pace(activity_);
}

void WindowManager::pace(Activity activity) {
    activity_ = activity;
    const int fps = frameRateLimit(limit_, activity, GetMonitorRefreshRate(GetCurrentMonitor()));
    if (fps == fpsLimit_) return;
    fpsLimit_ = fps;
    SetTargetFPS(fps);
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
    const bool hotkey = (keyboardFree && IsKeyPressed(KEY_F)) || IsKeyPressed(KEY_F11) || (keyboardFree && alt && IsKeyPressed(KEY_ENTER));
    ev.toggleRequested = hudToggle || hotkey;

    WindowActions a = policy_.update(ev, display_ == DisplayMode::BorderlessFullscreen);
    if (a.dropTopmost && IsWindowState(FLAG_WINDOW_TOPMOST)) ClearWindowState(FLAG_WINDOW_TOPMOST);
    if (a.toggleDisplay) toggle();
    return a;
}

} // namespace snooker::app
