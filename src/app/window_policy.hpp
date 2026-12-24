#pragma once

#include "app/app_settings.hpp"

// Window focus / minimize / resize / display-toggle policy. Pure C++ so it is unit-tested;
// WindowManager feeds it Raylib state and executes the resulting actions.

namespace snooker::app {

struct WindowEvents {
    bool focused = true;
    bool minimized = false;
    bool resized = false;
    bool toggleRequested = false; // F / F11 / Alt+Enter / HUD button this frame
};

struct WindowActions {
    bool cancelStroke = false;   // Focus or minimize lost mid-stroke: never fire a shot blind
    bool suppressMouse = false;  // Ignore mouse deltas (alt-tab produces a huge jump)
    bool skipRender = false;     // Minimized: keep simulating, draw nothing
    bool resizeTargets = false;  // Re-create render targets / sync ImGui display size
    bool toggleDisplay = false;  // Switch Windowed <-> Borderless Fullscreen
    bool dropTopmost = false;    // Focus lost while fullscreen: release always-on-top
};

class WindowPolicy {
public:
    static constexpr int kSuppressFramesAfterFocus = 3;
    static constexpr int kToggleCooldownFrames = 12; // F11 and Alt+Enter in one press -> one toggle

    WindowActions update(const WindowEvents& ev, bool fullscreen);

private:
    bool wasFocused_ = true;
    bool wasMinimized_ = false;
    int suppress_ = 0;
    int toggleCooldown_ = 0;
};

// The smallest window a player can make: the menus are laid out from this size up. A monitor
// smaller than that can still hold the whole window.
struct WindowSize {
    int w = 1024, h = 576;
};
WindowSize smallestWindow(int monitorW, int monitorH);

// How much is going on, for the frame rate. The game never slows down while a match is in front.
enum class Activity : unsigned char {
    Playing,
    Menu,       // Home screen, or a menu over the match
    Resting,    // Paused and the mouse untouched for a while
    Background, // Another window has the focus
};
constexpr double kRestAfterSeconds = 3.0;
Activity activityOf(bool focused, bool homeScreen, bool paused, double idleSeconds);

// Frames per second to hold (0 = no limit of ours; VSync may still apply). `refreshHz` is the
// monitor's rate, 0 if unknown.
int frameRateLimit(FpsCapMode cap, Activity activity, int refreshHz);

} // namespace snooker::app
