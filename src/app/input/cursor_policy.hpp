#pragma once

namespace snooker::input {

// When the game hides and locks the OS cursor ("mouse-look"). A locked cursor reports unbounded
// relative motion, so aiming can turn a full 360 degrees and a pull-back never stops at the
// bottom of the screen. The cursor stays free whenever something needs pointing at.
struct CursorContext {
    bool focused = true;
    bool playing = false;       // In a match (not the start menu)
    bool overlayOpen = false;   // Pause drawer, controls sheet or a decision dialog
    bool automated = false;     // Screenshot / E2E runs never touch the OS cursor
    bool mouseLookView = false; // Cue Aim or Shot Follow (mouse turns the cue)
    bool canAim = false;        // A human may aim / shoot now
    bool strokeArmed = false;   // Pull-back in progress
    bool placing = false;       // Ball in hand: relative mouse motion moves the ball
    bool cameraDrag = false;    // RMB camera drag (any view)
    bool freeHeld = false;      // Alt held: free the cursor for the HUD (spin dial, buttons)
};

struct CursorDecision {
    bool locked = false;
    bool changed = false;       // Lock state flipped this frame: apply it to the window
    bool suppressDelta = false; // Ignore mouse motion for a moment after a flip (re-centre jump)
};

class CursorPolicy {
public:
    static constexpr int kSettleFrames = 2;

    // Pure rule, no state.
    static bool wantsLock(const CursorContext& c);

    CursorDecision update(const CursorContext& c);
    bool locked() const { return locked_; }

private:
    bool locked_ = false;
    int settle_ = 0;
};

} // namespace snooker::input
