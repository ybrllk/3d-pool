#pragma once

// The ranks: matches against a computer that is as good as the player's rank says. One rank for all games.
// Raylib-free and unit-tested.

#include "core/match_controller.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::rank {

enum class Tier : uint8_t { Chalk, Bronze, Silver, Gold, Jade, Diamond, Master, BlackEight };
inline constexpr int kTiers = 8;
inline constexpr int kDivision = 100, kPerTier = 3 * kDivision; // Points
inline constexpr int kTop = (kTiers - 1) * kPerTier;            // Where Black Eight begins, which has no divisions and no end
inline constexpr int kMostPoints = 1'000'000;

struct Place {
    Tier tier = Tier::Chalk;
    int division = 3; // III is the first, I the last; 0 in Black Eight
    int points = 0;   // Within the division
    bool operator==(const Place&) const = default;
};
Place placeOf(int points);
const char* tierName(Tier tier);
std::string placeName(const Place& place); // "Gold II"
const char* numeral(int division);         // "II"; empty for 0
// Small letters and figures, for a friend's game: "gold2". Nothing for a word that is none.
std::string word(const Place& place);
std::optional<Place> placeNamed(std::string_view word);

struct Standing {
    int points = 0;
    int inARow = 0;    // Matches won since the last one lost
    int played = 0, won = 0;
    uint64_t last = 0; // The match booked last, by its seed: none counts twice
    Tier tier() const { return placeOf(points).tier; }
    bool operator==(const Standing&) const = default;
};

// What a match changed, for the result.
struct Change {
    bool won = false;
    int before = 0, after = 0; // Points
    int inARow = 0;
    bool newTier() const { return placeOf(after).tier != placeOf(before).tier; }
    bool newDivision() const { return placeOf(after).tier != placeOf(before).tier || placeOf(after).division != placeOf(before).division; }
};
// What the next match is dealt from. The same until one is booked: whoever leaves before the first shot meets the same
// rival and the same coin again.
uint64_t nextSeed(const Standing& s);
int forWin(int inARow);  // Points for a win that makes so many in a row
int forLoss(Tier tier);  // Taken, but never below the first point of the tier
std::optional<Change> book(Standing& s, uint64_t match, bool won); // Nothing for a match that has been booked

// How good the computer is there: AIPlayer's measure, from 0 for an easy one to 1.18 for the best the game has.
double skillAt(int points);
AIPersona rivalAt(int points, uint64_t match);
// Best of three, or one frame of snooker, or first to 20; pockets of the club size. `table` is for snooker.
MatchConfig matchFor(GameRulesetType game, TableSizeOption table, int points, uint64_t seed);
// Whether an unfinished match could have been a ranked one.
bool fits(const MatchConfig& match);

std::string serialize(const Standing& s);
std::optional<Standing> parse(std::string_view text); // Nothing when it is not a complete file
std::filesystem::path file(const std::filesystem::path& userDir);
bool save(const Standing& s, const std::filesystem::path& path);
Standing load(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::rank
