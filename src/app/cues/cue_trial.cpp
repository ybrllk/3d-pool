#include "app/cues/cue_trial.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::cues {

ui::StartChoice trialChoice(Type type, ui::StartChoice last) {
    last.play = PlayMode::FreePractice;
    if (type == Type::Snooker) last.mode = GameRulesetType::Snooker;
    else if (last.mode == GameRulesetType::Snooker) last.mode = GameRulesetType::Heyball;
    return last;
}

moments::Position trialTable(Type type, const MatchConfig& practice) {
    MatchController m;
    m.startMatch(practice);
    if (type == Type::Break) return moments::positionOf(m);
    // Hard into the rack from a slightly other place each time, until the white stays up and is not in hand
    for (int i = 0; i < 12; ++i) {
        m.startMatch(practice);
        const TurnPhase ph = m.phase();
        const Vec2 spot = m.geometry().findValidCueBallSpot(ph == TurnPhase::BallInHandBehindHeadString, ph == TurnPhase::PlaceCueInD, m.table());
        if (isPlacementPhase(ph) && !m.placeCueBall(spot + Vec2{0.02 * i, 0.0})) m.placeCueBall(spot);
        const Vec3 white = m.table().cueBall().pos;
        const bool snooker = practice.ruleset == GameRulesetType::Snooker;
        Vec3 near{-1e9, 0.0, 1e9}; // The front of the rack; at Snooker its corner, past the blue
        for (const auto& b : m.table().balls) {
            if (b.id == kCueBallId || !pool::isOnTable(b)) continue;
            if (snooker ? b.id >= kFirstRedId && b.id <= kLastRedId && b.pos.x > near.x : (b.pos - white).length() < (near - white).length()) near = b.pos;
        }
        ShotInput s{};
        s.aimYaw = std::atan2(near.x - white.x, -(near.z - white.z)) + 0.002 * i;
        s.cueSpeed = 0.9 * m.geometry().spec().maxCueSpeed;
        s.elevationDeg = m.geometry().computeMinCueElevationDeg(m.table(), s.aimYaw);
        if (!m.executeShot(s)) continue;
        for (int k = 0; k < 60 * 60 && m.phase() == TurnPhase::Simulating; ++k) m.update(1.0 / 60.0);
        if (m.phase() == TurnPhase::Aiming && pool::isOnTable(m.table().cueBall()) && moments::canKeepPosition(m)) break;
    }
    return moments::positionOf(m);
}

} // namespace snooker::cues
