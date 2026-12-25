#pragma once

// Raylib/ImGui-free half of the ranks on the screen: what the home screen says about the player's, how the bar fills
// after a match, and where the lights round an emblem are.

#include "app/moments/saved_match.hpp"
#include "app/rank/rank.hpp"
#include "app/ui/home_model.hpp"

#include <array>
#include <span>
#include <string>

namespace snooker::ui {

// The home screen's card while Ranked is chosen.
struct RankCard {
    rank::Place place{};
    std::string name;     // "Gold II"
    float fill = 0.0f;    // Of the bar to the next division; always full in Black Eight
    std::string points;   // "45 / 100"
    std::string stakes;   // "Win +35  ·  Loss -15"
    std::string game, score; // Of an unfinished ranked match
    bool unfinished() const { return !game.empty(); }
};
RankCard rankCard(const rank::Standing& s, const moments::SavedMatch* unfinished);
// The home screen's options for an unfinished ranked match: its game, and the rest as it was.
StartChoice rankedChoiceOf(const moments::SavedMatch& match, StartChoice c);

float rankFill(const rank::Place& place);
std::string rankPoints(const rank::Place& place);
// "+35  ·  Gold II 80 / 100", for the result.
std::string rankLine(const rank::Change& change);

// After a ranked match: the emblem comes, the points count up or down, and a new tier flashes in.
inline constexpr double kRankIn = 0.45, kRankCount = 1.5, kRankShow = 6.0; // s; then it goes by itself
struct RankShow {
    int points = 0;       // Shown now
    rank::Place place{};
    float in = 0.0f;      // 0 to 1, the whole of it coming
    float flash = 0.0f;   // 1 when the tier changes, and fades
    double sinceNew = -1.0; // s since the new tier or division came up; below zero before
    bool counted = false; // The points stand still
};
RankShow rankShow(const rank::Change& change, double t);

// A light that moves with an emblem, in shares of its width from its middle; y down.
struct Mote {
    enum class Kind : uint8_t { Dust, Spark, Star, Petal } kind = Kind::Dust;
    float x = 0.0f, y = 0.0f, size = 0.0f, alpha = 0.0f, turn = 0.0f; // Degrees
};
struct Aura {
    float light = 0.0f; // Strength of the soft light behind
    int rays = 0;       // Turning beams
    float turn = 0.0f;  // Degrees
    std::array<Mote, 28> motes{};
    int count = 0;
    std::span<const Mote> list() const& { return {motes.data(), static_cast<std::size_t>(count)}; }
    std::span<const Mote> list() const&& = delete; // It would point into something already gone
};
Aura auraOf(rank::Tier tier, double t);

} // namespace snooker::ui
