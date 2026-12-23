#include "app/input/esc_router.hpp"

namespace snooker::input {

EscAction routeEscape(const EscContext& c) {
    if (c.controlsOpen) return EscAction::CloseControls;
    if (c.career) return c.typing ? EscAction::None : EscAction::GoHome;
    if (!c.playing) return EscAction::None;
    if (c.paused) return EscAction::Resume;
    if (c.movingBalls) return EscAction::StopMoving;
    if (c.strokeArmed) return EscAction::CancelStroke;
    return EscAction::Pause;
}

} // namespace snooker::input
