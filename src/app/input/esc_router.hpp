#pragma once
// One owner for the Esc key (Raylib-free, unit-tested). Exactly one thing reacts to each
// press, so the pause drawer can never open and close in the same frame.

namespace snooker::input {

enum class EscAction { None, CloseControls, Resume, CancelStroke, StopMoving, Pause, GoHome };

struct EscContext {
    bool playing = false;       // In a match (not the start screen)
    bool paused = false;        // Pause drawer open
    bool controlsOpen = false;  // Controls sheet open
    bool strokeArmed = false;   // A stroke is armed: Esc cancels it
    bool movingBalls = false;   // Practice: arranging the balls
    bool career = false;        // On the career, training or online screen, or in a room
    bool typing = false;        // ... writing a name or a code: the screen ends that itself
};

EscAction routeEscape(const EscContext& c);

} // namespace snooker::input
