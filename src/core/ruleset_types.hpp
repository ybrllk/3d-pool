#pragma once

#include <cstdint>

namespace snooker {

// Shared enums for every game mode (WPA Heyball, WPA 9-Ball, WPBSA Snooker).

enum class GameRulesetType : uint8_t {
    Heyball = 0,
    NineBall = 1,
    Snooker = 2,
    ChineseNineBall = 3,  // Tournament 9-ball for points; chosen inside the 9-Ball menu
    AmericanEightBall = 4 // On the American table; chosen inside the 8-Ball menu
};
enum class PlayMode : uint8_t { FreePractice = 0, Local2Player = 1, VsAI = 2 };
enum class AIDifficulty : uint8_t { Easy = 0, Medium = 1, Pro = 2 };
// How a career rival likes to play. Balanced is the plain Easy / Medium / Pro opponent.
enum class AIStyle : uint8_t {
    Balanced = 0,
    Attacker,       // Hits hard and never thinks of defence
    SafetyPlayer,   // Turns down risky pots to leave the opponent nothing
    BigBreaker,     // The hardest break in the room, looser afterwards
    PositionPlayer, // Tidy and patient: every shot sets up the next ball
    Gambler         // Brilliant one shot, wild the next
};
enum class TableSizeOption : uint8_t { JoyQ8_9ft = 0, WPBSA_12ft = 1 };
// The table a game is played on at tournaments: snooker on the full size, the rest on theirs.
constexpr TableSizeOption tournamentSize(GameRulesetType game) {
    return game == GameRulesetType::Snooker ? TableSizeOption::WPBSA_12ft : TableSizeOption::JoyQ8_9ft;
}
// Pocket openings. Pro keeps the table's own tight tournament cut (85/88 mm on the JOY Q8);
// Club and Standard (WPA pool, 114/127 mm) open them up. Sizes scale with the ball.
enum class PocketSize : uint8_t { Pro = 0, Club = 1, Standard = 2 };

constexpr const char* pocketSizeName(PocketSize p) {
    switch (p) {
        case PocketSize::Pro:      return "Pro";
        case PocketSize::Club:     return "Club";
        case PocketSize::Standard: return "Standard";
    }
    return "Pro";
}

enum class TurnPhase : uint8_t {
    PlaceCueInD,                // Snooker: break-off, in-off, re-spotted black
    BallInHandBehindHeadString, // Pool: break and break-scratch placement (kitchen)
    BallInHandAnywhere,         // Pool: ball in hand after a foul
    Aiming,                     // Ready to shoot
    Simulating,                 // Balls moving
    PushOutDecision,            // 9-Ball: opponent accepts or passes back a push-out
    FoulDecision,               // Snooker: non-offender chooses after a foul
    BreakDecision,              // Chinese 9-Ball, American 8-Ball: a player chooses after a break that does not stand
    FrameOver,
    MatchOver
};

enum class FoulChoice : uint8_t {
    PlayFromHere,     // Non-offender plays from current positions
    MakeOpponentPlay, // Offender plays again from current positions
    RestoreAndReplay  // Foul & a Miss: restore pre-shot positions, offender replays
};

// Chinese 9-Ball and American 8-Ball, after a break that does not stand. "I" is the player choosing.
enum class BreakChoice : uint8_t {
    Play,              // I play on
    MakeBreakerPlay,   // They play on
    Rebreak,           // Re-rack, I break
    MakeBreakerRebreak // Re-rack, they break
};

// How a rack scored in points was won.
enum class RackResult : uint8_t { None, BigGold, SmallGold, Win, ThreeFouls, Conceded };

constexpr bool isNineBall(GameRulesetType r) {
    return r == GameRulesetType::NineBall || r == GameRulesetType::ChineseNineBall;
}

// Solids, stripes and the 8.
constexpr bool isEightBall(GameRulesetType r) {
    return r == GameRulesetType::Heyball || r == GameRulesetType::AmericanEightBall;
}

constexpr const char* rulesetDisplayName(GameRulesetType r) {
    switch (r) {
        case GameRulesetType::Heyball:  return "Chinese 8-Ball"; // The generic name of the game
        case GameRulesetType::NineBall: return "9-Ball";
        case GameRulesetType::Snooker:  return "Snooker";
        case GameRulesetType::ChineseNineBall: return "Chinese 9-Ball";
        case GameRulesetType::AmericanEightBall: return "American 8-Ball";
    }
    return "Unknown";
}

constexpr bool isPlacementPhase(TurnPhase p) {
    return p == TurnPhase::PlaceCueInD || p == TurnPhase::BallInHandBehindHeadString ||
           p == TurnPhase::BallInHandAnywhere;
}

constexpr bool isFrameEndPhase(TurnPhase p) {
    return p == TurnPhase::FrameOver || p == TurnPhase::MatchOver;
}

} // namespace snooker
