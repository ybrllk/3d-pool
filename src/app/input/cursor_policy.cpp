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
    CursorContext now = c;
    now.freeHeld = c.freeHeld || (pointing_ && c.buttonDown); // Alt let go in the middle of a drag: finish it first
    const bool want = wantsLock(now);
    const bool table = !c.automated && c.focused && c.playing && !c.overlayOpen && !c.strokeArmed && !c.cameraDrag;
    const bool pointing = table && now.freeHeld;
    if (pointing && !pointing_ && c.dial) d.pointer = PointerMove::ToDial;
    if (!pointing && onDial_ && table && !want) d.pointer = PointerMove::Back;
    if (d.pointer != PointerMove::None) settle_ = kSettleFrames;
    onDial_ = pointing && (onDial_ || d.pointer == PointerMove::ToDial);
    pointing_ = pointing;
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
