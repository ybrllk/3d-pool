#pragma once

#include "app/text/strings.hpp"
#include "core/match_controller.hpp"
#include "core/ruleset_types.hpp"

#include <array>

namespace snooker::career {

inline constexpr int kStages = 4;
inline constexpr int kRivalsPerStage = 5;
inline constexpr int kRivals = kStages * kRivalsPerStage;

// One rung of the career ladder. All names are made up.
struct Rival {
    text::Key name;
    text::Key intro; // One line for the match screen
    AIStyle style;
    double skill; // Strength: 0 Easy, 0.5 Medium, 1 Pro
    GameRulesetType game;
    int bestOf;
    PocketSize pockets;
};

const std::array<Rival, kRivals>& rivals();
const char* stageName(int stage);
const char* styleName(AIStyle style);
constexpr int stageOf(int rival) { return rival / kRivalsPerStage; }
// The last rival of each stage plays a longer match and guards the next stage.
constexpr bool isBoss(int rival) { return rival % kRivalsPerStage == kRivalsPerStage - 1; }

MatchConfig matchFor(int rival, uint64_t seed);

} // namespace snooker::career
