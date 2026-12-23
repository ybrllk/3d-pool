#pragma once
// Arranging the balls in Practice with whatever moves the cue ball in hand: mouse, arrow keys or
// controller. A pointer goes over the cloth; it picks up the ball it is on and puts it down again.

#include "app/input/placement_drag.hpp"

namespace snooker::input {

class BallHand {
public:
    static constexpr double kReach = 2.6; // Ball radii from the pointer to the ball it takes

    void begin(const Vec2& at);
    void end() { active_ = false, held_ = -1; }
    bool active() const { return active_; }

    // Moves the pointer. With a ball in hand the answer is where that ball should go.
    Vec2 move(const PlacementInput& in, const PlacementBounds& b) { return drag_.update(in, b); }
    const Vec2& at() const { return drag_.target(); }

    int held() const { return held_; } // -1: nothing
    int over(const TableState& t, double ballRadius) const; // The ball it would pick up, or -1
    bool pickUp(const TableState& t, double ballRadius);    // The pointer goes to the ball's centre
    void putDown(const TableState& t);                      // Where the ball is: the pointer may be on a spot with no room
    const Vec2& home() const { return home_; }              // Where the ball in hand came from

private:
    PlacementDrag drag_;
    Vec2 home_{};
    int held_ = -1;
    bool active_ = false;
};

} // namespace snooker::input
