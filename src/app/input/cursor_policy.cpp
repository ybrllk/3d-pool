#include "app/input/cursor_policy.hpp"

namespace snooker::input {

bool CursorPolicy::wantsLock(const CursorContext& c) {
    if (c.automated || !c.focused || !c.playing || c.overlayOpen) return false;
    if (c.cameraDrag) return true;                 // Orbit / look drag never hits the screen edge
    if (c.strokeArmed) return c.mouseLookView || c.canAim; // Never free the cursor mid-stroke
    if (c.freeHeld) return false;
    if (c.placing) return true; // Ball in hand moves by relative mouse motion (PlacementDrag)
    return c.mouseLookView && c.canAim;
}

CursorDecision CursorPolicy::update(const CursorContext& c) {
    CursorDecision d{};
    const bool want = wantsLock(c);
    if (want != locked_) {
        locked_ = want;
        d.changed = true;
        settle_ = kSettleFrames;
    }
    d.locked = locked_;
    d.suppressDelta = settle_ > 0;
    if (settle_ > 0) --settle_;
    return d;
}

} // namespace snooker::input
