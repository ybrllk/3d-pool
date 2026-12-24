#pragma once

// Follows one player's match for their card: the titles it wins them, and how their shots went. Works for
// matches against the computer and against a friend online. Raylib-free and unit-tested.

#include "app/card/how_you_play.hpp"
#include "app/items/ownership.hpp"
#include "app/moments/match_stats.hpp"

namespace snooker::card {

// Whether the winner of a rack potted all it takes, with `downBefore` (a bit per ball) down before their visit.
bool ranRack(GameRulesetType mode, BallGroup group, const TableState& end, uint32_t downBefore);
// The deeds that lie in having won a whole match.
uint32_t wonWith(const MatchConfig& match, bool forPoints, int fouls, bool wasBehind);

class Watch {
public:
    void begin(const MatchController& match, int seat, ShotLog& log);
    // Call every frame of the match, after MatchStats::observe, whose news this is. Returns the deeds just done.
    uint32_t observe(const MatchController& match, const moments::MatchStats& stats, const moments::News& news, ShotLog& log);
    bool rackJustRun() const { return ranRack_; } // Whether the last observe() saw the player finish a rack in one visit, restarted or not
    // A rack is played again from the start: this match brings no more titles, or one could try until it went well.
    void restarted() { restarted_ = true, visiting_ = false; }

    // Written and read with an unfinished match (net/bytes.hpp)
    template <class A> void fields(A& a) {
        a.whole(seat_, 0, 1);
        a.whole(downBefore_, 0, int64_t{1} << 30);
        a.flag(visiting_), a.flag(behind_), a.flag(restarted_);
        a.choice(last_, TurnPhase::MatchOver);
    }

private:
    void shotDone(const MatchController& match, ShotLog& log);

    int seat_ = 0;
    uint32_t downBefore_ = 0; // When the visit began
    bool visiting_ = false;
    bool behind_ = false;     // By two racks, at some time
    bool restarted_ = false;
    TurnPhase last_ = TurnPhase::Aiming;
    bool ranRack_ = false;
    // Of the shot now rolling
    int striker_ = -1;
    bool breakShot_ = false, matchPoint_ = false;
};

} // namespace snooker::card
