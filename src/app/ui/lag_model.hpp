#pragma once

// Raylib/ImGui-free words for the lag for the break (core/lag_rules.hpp).

#include "app/ui/training_model.hpp"
#include "core/ruleset.hpp"

#include <array>
#include <string>

namespace snooker::ui {

using PlayerNames = std::array<std::string, 2>;

std::string lagDistance(double gap); // "6.2 cm", "No good", "" before it is played
// A coin can take its place until the first ball is rolled.
bool coinOnOffer(const RulesState& rules);
// The card beside the table.
TrainingCard lagCard(const RulesState& rules, const PlayerNames& names);
// A roll that needs a word before the next one, "" when it speaks for itself.
std::string lagNews(const RulesState& before, const RulesState& now, const PlayerNames& names);

// The panel at its end. A person who wins chooses who breaks; a computer has chosen.
struct LagResult {
    std::string headline;
    PlayerNames names, distances;
    int winner = 0;
    bool chooses = false;
    std::string decision; // What the computer chose, "" for a person
    int breaker = 0;      // ... which is this player
};
LagResult lagResult(const RulesState& rules, const PlayerNames& names, bool computerWon, bool computerBreaks);

} // namespace snooker::ui
