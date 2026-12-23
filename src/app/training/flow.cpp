#include "app/training/flow.hpp"

#include <algorithm>
#include <utility>

namespace snooker::training {

void Flow::begun(const MatchController& match) {
    layout_ = layoutOf(session_.id(), session_.attempt(), match.geometry());
    last_ = match.phase();
    pause_ = 0.0;
}

Flow::Event Flow::observe(const MatchController& match, double dt, bool held) {
    if (pause_ > 0.0) {
        if (!held) pause_ -= dt;
        if (pause_ > 0.0) return Event::None;
        pause_ = 0.0;
        return session_.finished() ? Event::Finished : Event::SetUp;
    }
    const TurnPhase now = match.phase(), before = std::exchange(last_, now);
    if (before != TurnPhase::Simulating || now == TurnPhase::Simulating || session_.finished()) return Event::None;

    const ShotTelemetry& t = match.lastTelemetry();
    const TableState& table = match.table();
    const bool foul = match.rulesState().lastFoul.occurred;
    good_ = isGood(session_.id(), layout_, match.lastShot(), t, table, foul, match.geometry().spec().maxCueSpeed);
    const auto potted = std::count_if(t.pocketedBallIds.begin(), t.pocketedBallIds.end(), [](int id) { return id != kCueBallId; });
    const bool clear = std::none_of(table.balls.begin(), table.balls.end(),
                                    [](const BallState& b) { return b.id != kCueBallId && b.inTable && !b.pocketed; });
    if (session_.shotDone(good_, static_cast<int>(potted), clear) != Session::Next::PlayOn) pause_ = foul ? kFoulPause : kPause;
    return Event::Judged;
}

} // namespace snooker::training
