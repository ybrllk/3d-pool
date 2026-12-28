#pragma once

// What the rules report, as data. The core never writes a sentence for the player: the app words
// these in the player's language (src/app/text/match_text.hpp).

#include "core/types.hpp"

#include <cstdint>

namespace snooker {

enum class FoulCode : uint8_t {
    None,
    CueBallPotted,
    BallOffTable,
    NoBallHit,
    WrongGroupFirst,   // arg: BallGroup that was hit
    WrongBallFirst,    // arg: number of the ball that was on
    NoRail,
    BreakTooFewRails,
    BreakMissedRack,
    BreakRailsShort,   // arg: balls that reached a cushion, of 4
    ClockExpired,
    TouchingBallMoved, // Snooker from here on
    InOff,
    MissedBallOn,
    WrongColourFirst,  // arg: BallColor
    WrongColourPotted, // arg: BallColor
    JumpedBall,        // arg: BallColor
    SnookerClockExpired,
};

struct FoulCause {
    FoulCode code = FoulCode::None;
    int arg = 0;

    bool any() const { return code != FoulCode::None; }
    bool operator==(const FoulCause&) const = default;
};

// What the player at the table has to hit.
enum class BallOnKind : uint8_t {
    None,
    Break,
    OpenTable,
    Solids,
    Stripes,
    Eight,
    Lowest,    // value: ball number
    FreeBall,
    AnyColour,
    Colour,    // value: BallColor
};

struct BallOn {
    BallOnKind kind = BallOnKind::None;
    int value = 0;

    bool operator==(const BallOn&) const = default;
};

// The line under the score bar. `player` is who it is about; the other fields only where noted.
enum class NoticeId : uint8_t {
    None,
    ToBreak,          // Places the cue ball behind the head string first
    ToShoot,          // on (may be None)
    Continues,        // on
    BallInHand,       // foul (may be None), kitchen; warned: this player is on two fouls (-1 nobody)
    EightWins,
    EightLoses,       // player: the winner; a: EightLoss
    NineWins,
    ThirdFoul,        // player: the winner; foul
    PushOutDeclared,
    PushOutPlayed,    // player: who chooses
    RackWon,          // a: RackResult
    BreakFoulChoice,  // player: who chooses; foul
    WeakBreak,        // player: who chooses; a: balls past the line
    Conceded,         // player: who gave up
    MatchWon,         // a, b: the score
    // Snooker
    PlaceToBreakOff,
    ColoursDrill,
    LineUpDrill,
    SoloPractice,
    FreePractice,
    RespottedBlack,
    FoulEndsFrame,    // player: the winner; foul
    ThirdMiss,        // player: the winner
    FoulPoints,       // player: who gets them; foul; a: points; secondMiss, freeBall
    BlackWins,
    BreakContinues,   // a: the break so far; on
    TurnWithOn,       // on
    ClockEndsFrame,   // player: the winner; foul
    MissReplay,       // player: who plays again
    PlaceInD,
    PlayFreeBall,
    ToPlay,
    // American 8-ball
    ShortBreak,       // player: who chooses; a: balls that reached a cushion, of 4
    EightOnBreak,     // player: who chooses; foul (may be None)
    Last = EightOnBreak,
};

enum class EightLoss : uint8_t { OnFoul, Early, NotCalled, WrongPocket };

struct Notice {
    NoticeId id = NoticeId::None;
    int player = 0;
    FoulCause foul{};
    BallOn on{};
    int a = 0;
    int b = 0;
    int warned = -1;
    bool kitchen = false;
    bool secondMiss = false;
    bool freeBall = false;
};

} // namespace snooker
