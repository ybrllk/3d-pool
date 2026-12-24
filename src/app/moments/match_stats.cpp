#include "app/moments/match_stats.hpp"

#include <algorithm>
#include <utility>

namespace snooker::moments {

namespace {

// The ball that won the rack for its potter: the 8 or the 9 where there is one, else the last to drop.
int decidingBall(const TableState& table, const std::vector<int>& pocketed) {
    int last = -1;
    for (const int id : pocketed) {
        if (id == kCueBallId) continue;
        const BallGroup g = table.balls[static_cast<std::size_t>(id)].group;
        if (g == BallGroup::Eight || g == BallGroup::Nine) return id;
        last = id;
    }
    return last;
}

} // namespace

RackMoment momentOf(GameRulesetType mode, const career::Visit& winning, bool onBreak) {
    // Chinese 9-ball has names of its own for this, and snooker its breaks
    if (mode != GameRulesetType::Heyball && mode != GameRulesetType::NineBall) return RackMoment::None;
    if (onBreak) return RackMoment::NineOnBreak;
    if (winning.fromBreak) return RackMoment::BreakAndRun;
    return winning.balls >= kClearance ? RackMoment::Cleared : RackMoment::None;
}

int breakMark(int before, int now) {
    int passed = 0;
    for (const int mark : {50, 100, 147})
        if (before < mark && now >= mark) passed = mark;
    return passed;
}

News MatchStats::observe(const MatchController& match) {
    if (match.frameNumber() != rack_) {
        rack_ = match.frameNumber();
        rackStart_ = now_;
    }
    News news{};
    const RulesState& r = match.rulesState();
    const TurnPhase phase = match.phase(), before = std::exchange(now_.last, match.phase());
    for (auto& t : now_.seats) t.observe(match);
    if (phase == before) return news;
    if (phase == TurnPhase::Simulating) {
        now_.striker = r.activePlayer;
        now_.breakShot = r.isBreakShot;
        now_.snookerBreak = r.snooker.currentBreak;
        return news;
    }
    const bool shot = before == TurnPhase::Simulating && now_.striker >= 0;
    if (r.ruleset == GameRulesetType::Snooker) {
        for (std::size_t p = 0; p < 2; ++p) now_.highBreak[p] = std::max(now_.highBreak[p], r.snooker.highestBreak[p]);
        if (shot) news.breakMark = breakMark(now_.snookerBreak, r.snooker.currentBreak);
        if (news.breakMark > 0) news.breakBy = now_.striker;
    }
    if (!isFrameEndPhase(phase)) return news;
    news.rackOver = true;
    news.matchOver = phase == TurnPhase::MatchOver;
    news.winner = r.frameWinner >= 0 ? r.frameWinner : match.matchWinner();
    for (std::size_t p = 0; p < 2; ++p) news.balls[p] = now_.seats[p].balls() - rackStart_.seats[p].balls();
    if (shot && now_.striker == r.frameWinner && !r.lastFoul.occurred) {
        news.decidingBall = decidingBall(match.table(), match.lastTelemetry().pocketedBallIds);
        if (news.decidingBall >= 0) news.moment = momentOf(r.ruleset, tracker(r.frameWinner).lastVisit(), now_.breakShot);
        if (news.moment != RackMoment::None) ++now_.cleared[static_cast<std::size_t>(r.frameWinner)];
    }
    return news;
}

PlayerStats MatchStats::player(int seat) const {
    const auto i = static_cast<std::size_t>(seat);
    const career::MatchTracker& t = now_.seats[i];
    PlayerStats s{};
    s.balls = t.balls();
    s.shots = t.shots();
    s.pots = t.pots();
    s.bestRun = t.bestRun();
    s.highBreak = now_.highBreak[i];
    s.fouls = t.fouls();
    s.breaks = t.breaks();
    s.breakPots = t.breakPots();
    s.racksCleared = now_.cleared[i];
    return s;
}

} // namespace snooker::moments
