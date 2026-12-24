#pragma once

// Which cues a player has and uses. Raylib-free and unit-tested.

#include "app/cues/cue_styles.hpp"
#include "app/rank/rank.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace snooker::cues {

// One cue: a style in one of its types.
struct Choice {
    int style = 0;
    Type type = Type::Play;
    bool operator==(const Choice&) const = default;
};

// Asks items::has, the one place that says what a player has.
bool owned(const items::Holdings& mine, int style, Type type);
// The chosen four, with the house cue for any that is not theirs (any more).
CueSet usable(const items::Holdings& mine, CueSet chosen);
int bossPrize(int stage); // The style that beating the stage's boss gives
int rankPrize(rank::Tier tier); // The one that reaching the tier gives; the house cue for none
// A cue by its words, "porcelain:jump" (the type may be left out); nothing if either is unknown.
std::optional<Choice> parseChoice(std::string_view words);
// "Beat The Landlord"; empty for one that is owned.
std::string howToGet(const items::Holdings& mine, int style, Type type);
items::Thing thing(int style, Type type);

CueSet known(const CueSet& styles); // The house cue for a number that is no style

// What decides which cue is picked up.
struct Moment {
    bool snooker = false;
    bool breakShot = false;
    bool lag = false;
    double raisedDeg = 0.0; // By the player's own hand: a cue that only rises over a ball behind the white is no jump
    double jumpDeg = 25.0;  // From here on a stroke can jump
};
Type inHand(const Moment& m);

int rivalStyle(int rival);              // A career rival's; a boss has the one that beating them gives
int computerStyle(AIDifficulty level);

} // namespace snooker::cues
