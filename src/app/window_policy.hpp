#pragma once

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

} // namespace snooker::app
