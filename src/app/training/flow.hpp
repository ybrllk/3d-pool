#pragma once

// One go at an exercise on the table: watches the match, judges each shot, and says when to put the
// next balls up. Raylib-free and unit-tested.

#include "core/training.hpp"

namespace snooker::training {

class Flow {
public:
    enum class Event {
        None,
        Judged,  // A shot has just been judged; see good()
        SetUp,   // Start match() and call begun()
        Finished // Nothing more to play
    };
    // The balls lie still this long (s) after a shot before they are put up again; longer after a
    // foul, which has something to say.
    static constexpr double kPause = 1.2, kFoulPause = 2.4;

    explicit Flow(int id) : session_(id) {}

    MatchConfig match() const { return matchFor(session_.id(), session_.attempt()); }
    // Once match() has started
    void begun(const MatchController& match);
    // Every frame. `held`: something else is on the screen (a replay), so the pause waits.
    Event observe(const MatchController& match, double dt, bool held);

    // No shot may be played: between tries, or after the end
    bool waiting() const { return pause_ > 0.0 || session_.finished(); }
    bool good() const { return good_; }
    const Session& session() const { return session_; }
    const Layout& layout() const { return layout_; }

private:
    Session session_;
    Layout layout_{};
    TurnPhase last_ = TurnPhase::Aiming;
    double pause_ = 0.0;
    bool good_ = false;
};

} // namespace snooker::training
