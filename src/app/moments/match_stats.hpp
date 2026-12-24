#pragma once

// Follows a match for its result screen: what both players did, and the moments worth calling out.
// Raylib-free and unit-tested.

#include "app/career/progress.hpp"

#include <array>

namespace snooker::moments {

// Balls the winner has to pot in the visit that wins the rack for the table to count as cleared.
inline constexpr int kClearance = 7;

enum class RackMoment : uint8_t {
    None,
    BreakAndRun, // Won in the visit that began with the winner's own break
    Cleared,     // Won with kClearance or more in one visit
    NineOnBreak  // American 9-ball: the 9 on the break
};

// What to call a rack won with a pot at the end of `winning`, the winner's last visit.
RackMoment momentOf(GameRulesetType mode, const career::Visit& winning, bool onBreak);
// The mark a snooker break has just passed on its way from `before` to `now`: 50, 100, 147, or 0.
int breakMark(int before, int now);

// What the last look brought.
struct News {
    bool rackOver = false;
    bool matchOver = false;
    int winner = -1;        // Of the rack
    int decidingBall = -1;  // The winner's own pot won the rack: the ball it was; else -1
    RackMoment moment = RackMoment::None;
    int breakMark = 0;      // Snooker: a break that has just reached 50, 100 or 147
    int breakBy = -1;       // ... and whose
    std::array<int, 2> balls{}; // Potted fairly by each player in the rack that is over
};

struct PlayerStats {
    int balls = 0;
    int shots = 0, pots = 0; // Breaks aside
    int bestRun = 0;         // Balls in one visit
    int highBreak = 0;       // Snooker points
    int fouls = 0;
    int breaks = 0, breakPots = 0;
    int racksCleared = 0;    // Any RackMoment
    int potPercent() const { return shots > 0 ? (200 * pots + shots) / (2 * shots) : 0; }
};

class MatchStats {
public:
    void reset() { *this = MatchStats{}; }
    // Call every frame of the match, after its update.
    News observe(const MatchController& match);
    // The rack is about to be played again from the start: what it brought so far no longer counts.
    void restartRack() { now_ = rackStart_; }

    PlayerStats player(int seat) const;
    const career::MatchTracker& tracker(int seat) const { return now_.seats[static_cast<std::size_t>(seat)]; }

    // Written and read with an unfinished match (net/bytes.hpp)
    template <class A> void fields(A& a) {
        constexpr int64_t most = 1000000;
        for (State* s : {&now_, &rackStart_}) {
            for (auto& seat : s->seats) seat.fields(a);
            for (int& n : s->highBreak) a.whole(n, 0, most);
            for (int& n : s->cleared) a.whole(n, 0, most);
            a.choice(s->last, TurnPhase::MatchOver);
            a.whole(s->striker, -1, 1);
            a.flag(s->breakShot);
            a.whole(s->snookerBreak, 0, most);
        }
        a.whole(rack_, 0, most);
    }

private:
    struct State {
        std::array<career::MatchTracker, 2> seats{career::MatchTracker(0), career::MatchTracker(1)};
        std::array<int, 2> highBreak{}, cleared{};
        TurnPhase last = TurnPhase::Aiming;
        int striker = -1;
        bool breakShot = false;
        int snookerBreak = 0; // The one in progress, before the shot now rolling
    };
    State now_{}, rackStart_{};
    int rack_ = 0; // Frame number of rackStart_
};

} // namespace snooker::moments
