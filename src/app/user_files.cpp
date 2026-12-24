#include "app/user_files.hpp"

#include <fstream>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace snooker::app {

namespace fs = std::filesystem;

namespace {

constexpr const char* kFolder = "3d-pool";

// Wide on Windows: a user name such as 小明 does not survive the narrow code page.
fs::path environment(const char* name) {
#ifdef _WIN32
    const std::wstring wide(name, name + std::char_traits<char>::length(name));
    const DWORD size = GetEnvironmentVariableW(wide.c_str(), nullptr, 0);
    if (size == 0) return {};
    std::wstring value(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(wide.c_str(), value.data(), size);
    if (length == 0 || length >= size) return {};
    value.resize(length);
    return fs::path(value);
#else
    const char* value = std::getenv(name);
    return value ? fs::path(value) : fs::path{};
#endif
}

std::optional<std::string> readAll(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    if (f.bad()) return std::nullopt;
    return text;
}

} // namespace

fs::path userDataDirFrom(const fs::path& appData, const fs::path& xdgConfig, const fs::path& home) {
    if (!appData.empty()) return appData / kFolder;
    if (!xdgConfig.empty()) return xdgConfig / kFolder;
    if (!home.empty()) return home / ".config" / kFolder;
    return {};
}

fs::path userDataDir() {
#ifdef _WIN32
    return userDataDirFrom(environment("APPDATA"), {}, {});
#else
    return userDataDirFrom({}, environment("XDG_CONFIG_HOME"), environment("HOME"));
#endif
}

bool writeFileSafely(const fs::path& path, const std::string& text) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    fs::path tmp = path, bak = path;
    tmp += ".tmp";
    bak += ".bak";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        f.close(); // Flushes: a full disk shows up here
        if (!f) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    // Best effort: a missing backup must not stop the save
    if (fs::exists(path, ec)) fs::copy_file(path, bak, fs::copy_options::overwrite_existing, ec);
    ec.clear();
    fs::rename(tmp, path, ec); // Replaces the old file in one step, on Windows too
    if (!ec) return true;
    std::error_code ignored;
    fs::remove(tmp, ignored);
    return false;
}

std::optional<std::string> readFileOrBackup(const fs::path& path,
                                            const std::function<bool(const std::string&)>& valid) {
    fs::path bak = path;
    bak += ".bak";
    for (const fs::path& p : {path, bak}) {
        std::optional<std::string> text = readAll(p);
        if (text && valid(*text)) return text;
    }
    return std::nullopt;
}

std::optional<std::string> readFileOrSetAside(const std::filesystem::path& path,
                                              const std::function<bool(const std::string&)>& valid, bool* unreadable, bool* fromBackup) {
    if (unreadable) *unreadable = false;
    if (fromBackup) *fromBackup = false;
    auto text = readAll(path);
    const bool bad = text && !valid(*text);
    if (!text || bad) text = readFileOrBackup(path, valid);
    std::error_code ec;
    if (bad || (!text && std::filesystem::exists(path, ec))) {
        std::filesystem::path aside = path;
        aside += ".damaged";
        std::filesystem::rename(path, aside, ec);
        if (unreadable) *unreadable = !text;
        if (fromBackup) *fromBackup = text.has_value();
    }
    return text;
}

} // namespace snooker::app
