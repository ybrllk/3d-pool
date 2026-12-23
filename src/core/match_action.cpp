#include "core/match_action.hpp"

#include <cmath>
#include <initializer_list>

namespace snooker {

namespace {

bool sound(const ShotInput& s, double topSpeed) {
    for (const double v : {s.aimYaw, s.elevationDeg, s.cueSpeed, s.tipOffsetX, s.tipOffsetY})
        if (!std::isfinite(v)) return false;
    return std::abs(s.aimYaw) < 1e4 && s.elevationDeg >= 0.0 && s.elevationDeg <= 90.0 && s.cueSpeed > 0.0 &&
           s.cueSpeed <= topSpeed * 1.001 && s.tipOffsetX * s.tipOffsetX + s.tipOffsetY * s.tipOffsetY <= 1.0;
}

} // namespace

bool apply(MatchController& m, const MatchAction& a) {
    using Kind = MatchAction::Kind;
    const TurnPhase phase = m.phase();
    switch (a.kind) {
        case Kind::Place:
            return std::isfinite(a.pos.x) && std::isfinite(a.pos.z) && m.placeCueBall(a.pos);
        case Kind::Shot: {
            if (phase != TurnPhase::Aiming || !sound(a.shot, m.geometry().spec().maxCueSpeed)) return false;
            const bool called = m.needsCalledPocket();
            if (a.pocket < -1 || a.pocket >= static_cast<int>(m.geometry().pockets().size())) return false;
            const int before = m.rulesState().calledPocket;
            if (called) m.setCalledPocket(a.pocket);
            if (m.executeShot(a.shot)) return true;
            if (called) m.setCalledPocket(before);
            return false;
        }
        case Kind::PushOut:
            return m.declarePushOut();
        case Kind::PushOutChoice:
            if (phase != TurnPhase::PushOutDecision || a.choice < 0 || a.choice > 1) return false;
            m.applyPushOutChoice(a.choice == 1);
            return true;
        case Kind::Foul: {
            const auto c = static_cast<FoulChoice>(a.choice);
            if (phase != TurnPhase::FoulDecision || a.choice < 0 || a.choice > static_cast<int>(FoulChoice::RestoreAndReplay)) return false;
            if (c == FoulChoice::RestoreAndReplay && !m.rulesState().lastFoul.replayAvailable) return false;
            m.applyFoulChoice(c);
            return true;
        }
        case Kind::Break:
            if (phase != TurnPhase::BreakDecision || a.choice < 0 || a.choice > static_cast<int>(BreakChoice::MakeBreakerRebreak)) return false;
            if (!(m.rulesState().breakChoices & (1u << a.choice))) return false;
            m.applyBreakChoice(static_cast<BreakChoice>(a.choice));
            return true;
        case Kind::MoreTime: {
            const auto& c = m.shotClock();
            if (!c.enabled || playerToAct(m) < 0 || c.extensionUsed[static_cast<std::size_t>(m.activePlayer())]) return false;
            m.requestShotClockExtension();
            return true;
        }
        case Kind::TimeFoul:
            if (!m.shotClock().enabled || (phase != TurnPhase::Aiming && !isPlacementPhase(phase))) return false;
            if (isPlacementPhase(phase) && std::isfinite(a.pos.x) && std::isfinite(a.pos.z)) m.setCueBallPosition(a.pos);
            m.callTimeFoul();
            return true;
        case Kind::Concede:
            if (playerToAct(m) < 0 || m.isPractice()) return false;
            m.concedeFrame();
            return true;
        case Kind::NextRack:
            if (phase != TurnPhase::FrameOver) return false;
            m.startNextFrame();
            return true;
    }
    return false;
}

int playerToAct(const MatchController& m) {
    const TurnPhase p = m.phase();
    return p == TurnPhase::Simulating || isFrameEndPhase(p) ? -1 : m.activePlayer();
}

} // namespace snooker
