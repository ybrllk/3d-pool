#pragma once

// Files that belong to the player (settings, and later career progress): where they live and how
// they are written so that a crash or power cut never loses them. Raylib-free and unit-tested.

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace snooker::app {

// The per-user folder: %APPDATA%\3d-pool on Windows, $XDG_CONFIG_HOME/3d-pool or
// ~/.config/3d-pool elsewhere. Empty when the system names none. It keeps the program's
// name, not the public title, so renaming the game never strands anyone's files.
std::filesystem::path userDataDir();

// The rule behind it, with the environment passed in ("" for an unset variable).
std::filesystem::path userDataDirFrom(const std::filesystem::path& appData, const std::filesystem::path& xdgConfig,
                                      const std::filesystem::path& home);

// Writes a temporary file, keeps the previous version as "<name>.bak", then swaps the new one in
// with a single replace. Creates missing folders. False on failure, with the old file untouched.
bool writeFileSafely(const std::filesystem::path& path, const std::string& text);

// The file's text if `valid` accepts it, else its backup's, else nothing.
std::optional<std::string> readFileOrBackup(const std::filesystem::path& path,
                                            const std::function<bool(const std::string&)>& valid);

// The same for a file that cannot be made again. `unreadable` reports that one was there but neither
// it nor its backup could be used; it is then renamed "<name>.damaged", so that the next save does
// not destroy it (it may come from a newer version of the game). `fromBackup`: the file was there and is
// renamed in the same way, but its backup served.
std::optional<std::string> readFileOrSetAside(const std::filesystem::path& path,
                                              const std::function<bool(const std::string&)>& valid, bool* unreadable, bool* fromBackup = nullptr);

} // namespace snooker::app
