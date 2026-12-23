#include "app/input/fast_forward.hpp"

namespace snooker::input {

double FastForward::update(bool rolling, bool held, bool opponentsShot) {
    const bool pressed = held && !wasHeld_ && wasRolling_;
    on_ = rolling && held && (on_ || pressed || opponentsShot);
    wasHeld_ = held;
    wasRolling_ = rolling;
    return on_ ? kRate : 1.0;
}

} // namespace snooker::input
