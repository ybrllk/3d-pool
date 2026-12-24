#include "app/card/titles.hpp"

#include <algorithm>
#include <utility>

namespace snooker::card {

namespace {

using items::bit;
using items::Deed;

uint32_t downNow(const TableState& t) {
    uint32_t mask = 0;
    for (const BallState& b : t.balls)
        if (b.id > 0 && (b.pocketed || !b.inTable)) mask |= 1u << b.id;
    return mask;
}

// Before the shot just played.
uint32_t downAtStart(const ReplayRecorder& replay) {
    if (replay.keyframes().empty()) return ~0u >> 2;
    uint32_t mask = 0;
    const auto& balls = replay.keyframes().front().balls;
    for (std::size_t id = 1; id < balls.size(); ++id)
        if (balls[id].pocketed || !balls[id].inTable) mask |= 1u << id;
    return mask;
}

// What the shot just played tried: read from where the balls stood and how the first one was hit.
Reading readLast(const MatchController& match) {
    const auto& frames = match.replay().keyframes();
    const auto& events = match.lastTelemetry().events;
    const auto hit = std::find_if(events.begin(), events.end(), [](const ImpactEvent& e) {
        return e.type == ImpactType::BallBall && (e.ballA == kCueBallId || e.ballB == kCueBallId);
    });
    if (frames.empty() || hit == events.end()) return {};
    const auto& stood = frames.front().balls;
    const auto at = [&](int id) { return Vec2{stood[static_cast<std::size_t>(id)].x, stood[static_cast<std::size_t>(id)].z}; };
    const Vec2 ball = at(hit->ballA == kCueBallId ? hit->ballB : hit->ballA);
    const Vec2 away = ball - Vec2{hit->position.x, hit->position.z}; // A ball leaves along the line from where it was touched
    const double d = away.length();
    return d > 1e-6 ? readShot(match.geometry(), at(kCueBallId), ball, away / d) : Reading{};
}

} // namespace

bool ranRack(GameRulesetType mode, BallGroup group, const TableState& end, uint32_t downBefore) {
    if (mode == GameRulesetType::Snooker || (mode == GameRulesetType::Heyball && group == BallGroup::Cue)) return false;
    const uint32_t down = downNow(end);
    uint32_t need = 0;
    for (const BallState& b : end.balls) {
        if (b.id < 1) continue;
        const bool wanted = mode == GameRulesetType::Heyball ? b.group == group || b.group == BallGroup::Eight : b.number >= 1 && b.number <= 9;
        if (wanted) need |= 1u << b.id;
    }
    return need != 0 && (need & down) == need && (need & downBefore) == 0;
}

uint32_t wonWith(const MatchConfig& match, bool forPoints, int fouls, bool wasBehind) {
    if (!forPoints && match.bestOfFrames < 3) return 0;
    uint32_t deeds = 0;
    if (fouls == 0) deeds |= bit(Deed::CleanHands);
    if (match.playMode == PlayMode::VsAI && !match.aiPersona && match.aiDifficulty == AIDifficulty::Pro) deeds |= bit(Deed::GiantKiller);
    if (wasBehind) deeds |= bit(Deed::Comeback);
    return deeds;
}

void Watch::begin(const MatchController& match, int seat, ShotLog& log) {
    *this = {};
    seat_ = seat;
    last_ = match.phase();
    log.settle(Shot::Next::None); // Left open by another match
}

void Watch::shotDone(const MatchController& match, ShotLog& log) {
    const RulesState& r = match.rulesState();
    const GameRulesetType mode = r.ruleset;
    const bool mine = striker_ == seat_, rackOver = isFrameEndPhase(match.phase());
    const int balls = career::ownBallsPotted(mode, r, match.table(), match.lastTelemetry().pocketedBallIds, striker_);
    const bool foul = career::playerSpoiled(mode, r, striker_), made = balls > 0 && !foul;

    // How the shot before it went on: a pot is followed by one's own next shot, a safe shot by the other player's
    if (log.pending()) {
        const bool after = log.at(log.size() - 1).made;
        log.settle(after != mine ? Shot::Next::None : made ? Shot::Next::Potted : Shot::Next::Missed);
    }
    if (!mine) return;
    if (mode == GameRulesetType::Snooker && breakShot_) return; // A break there is no try at a pot
    Shot s{};
    s.made = made;
    s.matchPoint = matchPoint_;
    s.breakShot = breakShot_;
    if (breakShot_) {
        s.balls = std::min(balls, 3);
    } else {
        const Reading read = readLast(match);
        s.tried = read.tried || made;
        s.far = read.far;
        if (!rackOver && !foul) s.next = Shot::Next::Pending;
    }
    log.add(s);
}

uint32_t Watch::observe(const MatchController& match, const moments::MatchStats& stats, const moments::News& news, ShotLog& log) {
    ranRack_ = false;
    const TurnPhase now = match.phase(), before = std::exchange(last_, now);
    if (now == before) return 0;
    const RulesState& r = match.rulesState();
    if (now == TurnPhase::Simulating) {
        striker_ = r.activePlayer;
        breakShot_ = r.isBreakShot;
        matchPoint_ = match.atMatchPoint(0) || match.atMatchPoint(1);
        return 0;
    }
    uint32_t deeds = 0;
    const bool shot = before == TurnPhase::Simulating && striker_ >= 0;
    const auto me = static_cast<std::size_t>(seat_);
    if (shot) {
        const bool pushOut = now == TurnPhase::PushOutDecision; // No try at anything
        if (!pushOut) shotDone(match, log);
        if (striker_ == seat_ && !std::exchange(visiting_, true)) downBefore_ = downAtStart(match.replay());
        if (news.rackOver && news.winner == seat_ && news.decidingBall >= 0 && ranRack(r.ruleset, r.playerGroup[me], match.table(), downBefore_))
            ranRack_ = true, deeds |= bit(Deed::RackRunner);
        if (pushOut || striker_ != seat_ || r.activePlayer != seat_ || r.lastFoul.occurred) visiting_ = false;
        if (r.ruleset == GameRulesetType::Snooker && stats.player(seat_).highBreak >= 100) deeds |= bit(Deed::Century);
    }
    if (news.rackOver) {
        visiting_ = false;
        log.settle(Shot::Next::None);
        if (news.winner == seat_ && r.rackResult == RackResult::BigGold) deeds |= bit(Deed::BigGold);
        const bool forPoints = match.ruleset().scoresPoints();
        if (!forPoints && match.framesWon()[1 - me] >= match.framesWon()[me] + 2) behind_ = true;
        if (news.matchOver && match.matchWinner() == seat_) deeds |= wonWith(match.config(), forPoints, stats.player(seat_).fouls, behind_);
    }
    return restarted_ ? 0 : deeds;
}

} // namespace snooker::card
