#pragma once

#include "core/match_controller.hpp"

#include <cstdint>

namespace snooker {

// All a player can do to a match, as one value: a match is its settings and the list of these, so
// online play sends them to the other PC, where the same list makes the same match.
struct MatchAction {
    enum class Kind : uint8_t {
        Place,        // pos: puts the cue ball down there
        Shot,         // shot, pocket (-1: none called)
        PushOut,      // Declares one
        PushOutChoice,// choice: 1 plays from here, 0 passes it back
        Foul,         // choice: FoulChoice
        Break,        // choice: BreakChoice
        MoreTime,
        TimeFoul,     // The clock ran out. pos: where the cue ball was, if it was being placed
        Concede,      // Gives up the rack
        NextRack,
        Last = NextRack
    };
    Kind kind = Kind::Shot;
    Vec2 pos{};
    ShotInput shot{};
    int pocket = -1;
    int choice = 0;

    static MatchAction of(Kind k, int choice = 0) {
        MatchAction a;
        a.kind = k;
        a.choice = choice;
        return a;
    }
    static MatchAction place(const Vec2& p) {
        MatchAction a = of(Kind::Place);
        a.pos = p;
        return a;
    }
    static MatchAction play(const ShotInput& s, int pocket = -1) {
        MatchAction a = of(Kind::Shot);
        a.shot = s;
        a.pocket = pocket;
        return a;
    }
};

// False, with nothing changed, if the match does not allow it now or its numbers make no sense.
bool apply(MatchController& match, const MatchAction& action);

// Who may act now: the player at the table or with the choice, -1 while the balls run or after the match.
// Between racks it is nobody's turn, and this is -1 too.
int playerToAct(const MatchController& match);

} // namespace snooker
