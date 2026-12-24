#include "app/training/progress.hpp"

#include "app/user_files.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <system_error>

namespace snooker::training {

namespace {

constexpr int kVersion = 1;

std::optional<int> number(std::string_view s) {
    int n = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && n >= 0 ? std::optional(n) : std::nullopt;
}

} // namespace

int Progress::lessonsDone() const { return static_cast<int>(std::count(done.begin(), done.end(), true)); }

int Progress::stars() const {
    int n = 0;
    for (int id = kLessons; id < kExercises; ++id) n += starsFor(id, bestOf(id));
    return n;
}

bool record(Progress& progress, const Session& session) {
    const int id = session.id();
    if (!session.finished() || id < 0 || id >= kExercises) return false;
    if (isLesson(id)) {
        bool& done = progress.done[static_cast<std::size_t>(id)];
        const bool first = !done;
        done = true;
        return first;
    }
    int& best = progress.best[static_cast<std::size_t>(id - kLessons)];
    if (session.score() <= best) return false;
    best = std::min(session.score(), exercise(id).most);
    return true;
}

std::string serializeProgress(const Progress& p) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << "[training]\nversion=" << kVersion << "\n\n[lessons]\n; 1 once done\n";
    for (std::size_t i = 0; i < p.done.size(); ++i) o << i + 1 << '=' << p.done[i] << '\n';
    o << "\n[drills]\n; best score\n";
    for (std::size_t i = 0; i < p.best.size(); ++i) o << i + 1 << '=' << p.best[i] << '\n';
    o << "\n[end]\n"; // A file without it was cut off
    return o.str();
}

std::optional<Progress> parseProgress(std::string_view text) {
    Progress p{};
    std::array<bool, kExercises> seen{};
    bool ended = false;
    int version = 0;
    std::string_view section;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line.front() == ';') continue;
        if (line.front() == '[') {
            section = line;
            ended = section == "[end]";
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, eq);
        const auto value = number(line.substr(eq + 1));
        if (!value) return std::nullopt;
        if (section == "[training]") {
            if (key == "version") version = *value;
            continue;
        }
        const bool lesson = section == "[lessons]";
        if (!lesson && section != "[drills]") continue;
        const auto n = number(key);
        if (!n || *n < 1 || *n > (lesson ? kLessons : kDrills)) return std::nullopt;
        const int id = *n - 1 + (lesson ? 0 : kLessons);
        if (*value > (lesson ? 1 : exercise(id).most)) return std::nullopt;
        seen[static_cast<std::size_t>(id)] = true;
        if (lesson) p.done[static_cast<std::size_t>(id)] = *value == 1;
        else p.best[static_cast<std::size_t>(id - kLessons)] = *value;
    }
    if (!ended || version != kVersion || std::find(seen.begin(), seen.end(), false) != seen.end()) return std::nullopt;
    return p;
}

std::filesystem::path progressFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-training.ini") : userDir / "training.ini";
}

bool saveProgress(const Progress& progress, const std::filesystem::path& path) {
    return app::writeFileSafely(path, serializeProgress(progress));
}

Progress loadProgress(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parseProgress(t).has_value(); }, unreadable, fromBackup);
    return text ? *parseProgress(*text) : Progress{};
}

} // namespace snooker::training
