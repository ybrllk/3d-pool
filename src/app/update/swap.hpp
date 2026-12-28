#pragma once

// The new game takes the place of the old one, which is still running: Windows lets a running program be renamed,
// though not deleted or written over.

#include <filesystem>

namespace snooker::update {

// What an update does to the PC. On Windows: windows_update.cpp.
struct Pc {
    virtual ~Pc() = default;
    virtual bool rename(const std::filesystem::path& from, const std::filesystem::path& to) = 0;
    virtual bool remove(const std::filesystem::path& file) = 0; // True when it is gone, or never was
    virtual bool start(const std::filesystem::path& exe) = 0;   // True once the new game is on the screen; else it is not running
};

// Beside the game, with names that nobody opens by accident.
std::filesystem::path nextFile(const std::filesystem::path& exe);
std::filesystem::path previousFile(const std::filesystem::path& exe);

// Takes a while. On false the old game has its name back, and what was downloaded is gone.
bool swapIn(Pc& pc, const std::filesystem::path& exe);

} // namespace snooker::update
