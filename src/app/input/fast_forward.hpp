#pragma once

namespace snooker::input {

// Holding a key while the balls roll makes them roll faster. The press that played the player's own
// shot does not count until it is let go of; held through the opponent's turn, it does.
class FastForward {
public:
    static constexpr double kRate = 3.0;
    double update(bool rolling, bool held, bool opponentsShot);
    bool on() const { return on_; }

private:
    bool on_ = false, wasHeld_ = false, wasRolling_ = false;
};

} // namespace snooker::input
