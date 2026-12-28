#include "app/text/names.hpp"

#include "app/text/strings.hpp"

namespace snooker::text {

const char* modeName(GameRulesetType mode) {
    switch (mode) {
        case GameRulesetType::Heyball: return tr("Chinese 8-Ball");
        case GameRulesetType::NineBall: return tr("9-Ball");
        case GameRulesetType::Snooker: return tr("Snooker");
        case GameRulesetType::AmericanEightBall: return tr("American 8-Ball");
        case GameRulesetType::ChineseNineBall: return tr("Chinese 9-Ball");
    }
    return "";
}

const char* pocketsName(PocketSize size) {
    switch (size) {
        case PocketSize::Pro: return tr("Pro");
        case PocketSize::Club: return tr("Club");
        case PocketSize::Standard: return tr("Standard");
    }
    return "";
}

const char* graphicsName(app::GraphicsQuality q) {
    switch (q) {
        case app::GraphicsQuality::Low: return tr("Low");
        case app::GraphicsQuality::Medium: return tr("Medium");
        case app::GraphicsQuality::High: return tr("High");
        case app::GraphicsQuality::Ultra: return tr("Ultra");
    }
    return "";
}

std::array<std::string, 2> playerNames(PlayMode play, AIDifficulty ai, const char* rival) {
    if (play == PlayMode::Local2Player) return {tr("Player 1"), tr("Player 2")};
    if (play == PlayMode::FreePractice) return {tr("Practice"), ""};
    if (rival != nullptr) return {tr("You"), rival};
    switch (ai) {
        case AIDifficulty::Easy: return {tr("You"), tr("AI  Easy")};
        case AIDifficulty::Medium: return {tr("You"), tr("AI  Medium")};
        case AIDifficulty::Pro: return {tr("You"), tr("AI  Pro")};
    }
    return {tr("You"), tr("AI")};
}

} // namespace snooker::text
