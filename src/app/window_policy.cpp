#include "app/window_policy.hpp"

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

} // namespace snooker::app
