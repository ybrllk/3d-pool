#pragma once

// Names of modes, sizes and players in the language in use.

#include "app/app_settings.hpp"
#include "core/ruleset_types.hpp"

#include <array>
#include <string>

namespace snooker::text {

const char* modeName(GameRulesetType mode);
const char* pocketsName(PocketSize size);
const char* graphicsName(app::GraphicsQuality q);

// Who is at the table: "Player 1" and "Player 2", or "You" against the AI or a career rival.
// Practice has nobody to name. Asked for every frame, so a change of language shows at once.
std::array<std::string, 2> playerNames(PlayMode play, AIDifficulty ai, const char* rival = nullptr);

} // namespace snooker::text
