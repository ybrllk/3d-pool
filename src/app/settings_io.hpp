#pragma once

// Zero-dependency INI persistence for AppSettings. Unknown keys are ignored, malformed or
// out-of-range values fall back to defaults / are clamped, so a hand-edited file never
// breaks start-up.

#include "app/app_settings.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace snooker::app {

std::string serializeSettings(const AppSettings& s);
AppSettings parseSettings(std::string_view text, std::vector<std::string>* warnings = nullptr);

// Writes via a temporary file + rename so a crash never leaves a half-written INI.
bool saveSettings(const AppSettings& s, const std::string& path);
AppSettings loadSettings(const std::string& path, bool* existed = nullptr);

// Clamps every numeric field into its documented range.
AppSettings sanitized(AppSettings s);

} // namespace snooker::app
