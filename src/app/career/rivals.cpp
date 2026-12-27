#include "app/career/rivals.hpp"

#include <algorithm>

namespace snooker::career {

namespace {
constexpr auto kEight = GameRulesetType::Heyball;
constexpr auto kNine = GameRulesetType::NineBall;
constexpr auto kSnooker = GameRulesetType::Snooker;
constexpr auto kStandard = PocketSize::Standard;
constexpr auto kClub = PocketSize::Club;
constexpr auto kPro = PocketSize::Pro;
} // namespace

const std::array<Rival, kRivals>& rivals() {
    static const std::array<Rival, kRivals> list = {{
        // Back Room
        {"Teacup Benny", "Plays for the company. A gentle first match.", AIStyle::Balanced, 0.00, kEight, 1, kStandard},
        {"Loud Marlow", "You will hear the break from the street.", AIStyle::BigBreaker, 0.08, kEight, 1, kStandard},
        {"Auntie Fen", "Never leaves you an easy ball.", AIStyle::SafetyPlayer, 0.15, kEight, 1, kStandard},
        {"Quick Dominic", "Shoots first, thinks later.", AIStyle::Attacker, 0.22, kEight, 1, kStandard},
        {"The Landlord", "Owns the table, and knows every inch of it.", AIStyle::PositionPlayer, 0.32, kEight, 3, kStandard},
        // City League
        {"Ruby Vance", "The league's top scorer hits everything hard.", AIStyle::Attacker, 0.35, kEight, 3, kStandard},
        {"Coin-Flip Carlo", "Perfect or hopeless. Nobody knows which is next.", AIStyle::Gambler, 0.40, kNine, 3, kStandard},
        {"Mei Harrow", "Three balls ahead of you, always.", AIStyle::PositionPlayer, 0.45, kEight, 3, kClub},
        {"Hammer Ostrow", "One break can decide the rack.", AIStyle::BigBreaker, 0.50, kNine, 3, kClub},
        {"Captain Sable", "Will wait all night for your mistake.", AIStyle::SafetyPlayer, 0.58, kEight, 5, kClub},
        // National Tour
        {"Professor Quill", "Treats every frame like a chess game.", AIStyle::SafetyPlayer, 0.60, kSnooker, 3, kClub},
        {"Jet Moreno", "The fastest cue on the tour.", AIStyle::Attacker, 0.65, kNine, 3, kClub},
        {"Lin Ashdown", "Makes hard tables look easy.", AIStyle::PositionPlayer, 0.70, kEight, 3, kClub},
        {"Wildcard Ines", "Goes for the shot nobody else would.", AIStyle::Gambler, 0.75, kSnooker, 3, kClub},
        {"Thunder Brandt", "The biggest break in the country.", AIStyle::BigBreaker, 0.84, kNine, 5, kClub},
        // The Masters
        {"Silk Okoro", "The cue ball does exactly as it is told.", AIStyle::PositionPlayer, 0.88, kSnooker, 5, kPro},
        {"Ace Delacroix", "Give away one chance and the rack is gone.", AIStyle::Attacker, 0.92, kEight, 5, kPro},
        {"The Locksmith", "Every shot closes another door.", AIStyle::SafetyPlayer, 0.97, kNine, 5, kPro},
        {"Storm Calloway", "Genius on most shots, chaos on the rest.", AIStyle::Gambler, 1.04, kEight, 5, kPro},
        {"Grandmaster Yun", "The champion. Undefeated at this table.", AIStyle::PositionPlayer, 1.18, kEight, 7, kPro},
    }};
    return list;
}

const char* stageName(int stage) {
    static constexpr text::Key kNames[kStages] = {"Back Room", "City League", "National Tour", "The Masters"};
    return text::tr(kNames[std::clamp(stage, 0, kStages - 1)]);
}

const char* styleName(AIStyle style) {
    switch (style) {
        case AIStyle::Balanced:       return text::tr("All-rounder");
        case AIStyle::Attacker:       return text::tr("Attacker");
        case AIStyle::SafetyPlayer:   return text::tr("Safety player");
        case AIStyle::BigBreaker:     return text::tr("Big breaker");
        case AIStyle::PositionPlayer: return text::tr("Position player");
        case AIStyle::Gambler:        return text::tr("Gambler");
    }
    return "";
}

MatchConfig matchFor(int rival, uint64_t seed) {
    const Rival& r = rivals()[static_cast<std::size_t>(std::clamp(rival, 0, kRivals - 1))];
    MatchConfig c{};
    c.ruleset = r.game;
    c.playMode = PlayMode::VsAI;
    c.aiPersona = AIPersona{r.skill, r.style};
    c.tableSize = tournamentSize(r.game);
    c.pockets = r.pockets;
    c.bestOfFrames = r.bestOf;
    c.rngSeed = seed;
    return c;
}

} // namespace snooker::career
