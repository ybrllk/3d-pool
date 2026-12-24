#include "app/window_policy.hpp"

#include <algorithm>

namespace snooker::app {

WindowActions WindowPolicy::update(const WindowEvents& ev, bool fullscreen) {
    WindowActions a{};
    if (toggleCooldown_ > 0) --toggleCooldown_;

    const bool lostFocus = wasFocused_ && !ev.focused;
    const bool becameMinimized = !wasMinimized_ && ev.minimized;
    if (lostFocus || becameMinimized) a.cancelStroke = true;
    if (lostFocus && fullscreen) a.dropTopmost = true;

    if (!ev.focused || ev.minimized) {
        suppress_ = kSuppressFramesAfterFocus; // Keep suppressing a few frames after we return
    } else if (suppress_ > 0) {
        --suppress_;
    }
    a.suppressMouse = !ev.focused || ev.minimized || suppress_ > 0;
    a.skipRender = ev.minimized;
    a.resizeTargets = ev.resized || (wasMinimized_ && !ev.minimized);

    if (ev.toggleRequested && toggleCooldown_ == 0 && !ev.minimized) {
        a.toggleDisplay = true;
        a.resizeTargets = true;
        a.cancelStroke = true;
        toggleCooldown_ = kToggleCooldownFrames;
    }

    wasFocused_ = ev.focused;
    wasMinimized_ = ev.minimized;
    return a;
}

WindowSize smallestWindow(int monitorW, int monitorH) {
    WindowSize least{};
    if (monitorW > 0) least.w = std::min(least.w, monitorW);
    if (monitorH > 0) least.h = std::min(least.h, monitorH);
    return least;
}

Activity activityOf(bool focused, bool homeScreen, bool paused, double idleSeconds) {
    if (!focused) return Activity::Background;
    if (homeScreen || paused) return idleSeconds >= kRestAfterSeconds ? Activity::Resting : Activity::Menu;
    return Activity::Playing;
}

int frameRateLimit(FpsCapMode cap, Activity activity, int refreshHz) {
    int chosen = 0; // The player's own cap
    if (cap == FpsCapMode::Cap60) chosen = 60;
    else if (cap == FpsCapMode::Cap120) chosen = 120;
    else if (cap == FpsCapMode::Cap144) chosen = 144;
    if (activity == Activity::Playing) return chosen;

    const int saving = activity == Activity::Menu ? 60 : 30;
    // A limit close to the refresh rate would fight VSync and make frames uneven
    if (cap == FpsCapMode::VSync && refreshHz > 0 && saving * 5 >= refreshHz * 4) return 0;
    return chosen > 0 && chosen < saving ? chosen : saving;
}

} // namespace snooker::app
