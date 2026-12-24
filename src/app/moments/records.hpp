#pragma once

// The player's own records against the computer and friends online, career included. Kept in a file of their own, like
// the career. Raylib-free and unit-tested.

#include "app/moments/match_stats.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::moments {

struct Records {
    int bestRun = 0;      // Balls in one visit
    int highBreak = 0;    // Snooker points
    int played = 0, won = 0;
    int racksCleared = 0;
    bool operator==(const Records&) const = default;
};

// Records this match has beaten; reaching a first one is not news.
struct RecordNews {
    bool bestRun = false;
    bool highBreak = false;
    bool any() const { return bestRun || highBreak; }
};

// Books a finished match.
RecordNews record(Records& records, const PlayerStats& player, bool won);
// A career from before there were records counts towards them. True when that changed anything.
bool adoptCareer(Records& records, const career::Progress& progress);

std::string serializeRecords(const Records& records);
// Nothing when the text is not a complete records file.
std::optional<Records> parseRecords(std::string_view text);

std::filesystem::path recordsFile(const std::filesystem::path& userDir);
bool saveRecords(const Records& records, const std::filesystem::path& path);
// As career::loadProgress: the file, else its backup, else a new start, with an unreadable one set aside.
Records loadRecords(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::moments
