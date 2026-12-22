#pragma once

// Zero-dependency INI persistence for AppSettings. Unknown keys are ignored, malformed or
// out-of-range values fall back to defaults / are clamped, so a hand-edited file never
// breaks start-up.

#include "app/app_settings.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace snooker::app {

std::string serializeSettings(const AppSettings& s);
AppSettings parseSettings(std::string_view text, std::vector<std::string>* warnings = nullptr);

// Safe writes and a backup copy: see user_files.hpp. False when the file could not be written.
bool saveSettings(const AppSettings& s, const std::filesystem::path& path);
AppSettings loadSettings(const std::filesystem::path& path, bool* existed = nullptr);

// Where the settings live. `requested` is --settings ("" for the per-user folder, or the
// working directory when the system has no such folder).
std::filesystem::path settingsFile(const std::string& requested, const std::filesystem::path& userDir);

// First run after an update: older versions kept 3d-pool.ini next to the game. Reads `path`,
// or that old file when `path` does not exist yet.
AppSettings loadSettingsOrLegacy(const std::filesystem::path& path, const std::filesystem::path& legacy);

// Clamps every numeric field into its documented range.
AppSettings sanitized(AppSettings s);

} // namespace snooker::app
