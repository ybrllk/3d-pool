#pragma once

// What the player has done in Training: lessons ticked off and the best score of each drill. Kept
// in its own file, like the career. Raylib-free and unit-tested.

#include "core/training.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::training {

struct Progress {
    std::array<bool, kLessons> done{};
    std::array<int, kDrills> best{};

    int bestOf(int id) const { return isLesson(id) ? 0 : best[static_cast<std::size_t>(id - kLessons)]; }
    int lessonsDone() const;
    int stars() const; // Of 3 * kDrills
    bool operator==(const Progress&) const = default;
};

// Books a finished exercise, once: as soon as its last shot is judged, so that leaving early loses nothing. True when it beat the drill's best, or did a lesson for the first time.
bool record(Progress& progress, const Session& session);

std::string serializeProgress(const Progress& progress);
// Nothing when the text is not a complete training file.
std::optional<Progress> parseProgress(std::string_view text);

std::filesystem::path progressFile(const std::filesystem::path& userDir);
bool saveProgress(const Progress& progress, const std::filesystem::path& path);
// As career::loadProgress: the file, else its backup, else a new start, with an unreadable one set aside.
Progress loadProgress(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::training
