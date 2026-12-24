#include "app/moments/records.hpp"

#include "app/user_files.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>
#include <system_error>
#include <utility>

namespace snooker::moments {

namespace {

constexpr int kVersion = 1;
constexpr int kMaxCount = 1000000000;

int add(int a, int b) { return std::min(kMaxCount, a + b); }

struct Field {
    std::string_view key;
    int Records::* value;
};
constexpr std::array<Field, 5> kFields{{{"best_run", &Records::bestRun},
                                        {"high_break", &Records::highBreak},
                                        {"played", &Records::played},
                                        {"won", &Records::won},
                                        {"racks_cleared", &Records::racksCleared}}};

std::optional<int> number(std::string_view s) {
    int n = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && n >= 0 && n <= kMaxCount ? std::optional(n) : std::nullopt;
}

} // namespace

RecordNews record(Records& records, const PlayerStats& p, bool won) {
    RecordNews news{};
    news.bestRun = records.bestRun > 0 && p.bestRun > records.bestRun;
    news.highBreak = records.highBreak > 0 && p.highBreak > records.highBreak;
    records.bestRun = std::max(records.bestRun, p.bestRun);
    records.highBreak = std::max(records.highBreak, p.highBreak);
    records.played = add(records.played, 1);
    if (won) records.won = add(records.won, 1);
    records.racksCleared = add(records.racksCleared, p.racksCleared);
    return news;
}

bool adoptCareer(Records& records, const career::Progress& progress) {
    const Records before = records;
    records.bestRun = std::max(records.bestRun, progress.bestRun);
    if (progress.matchesPlayed() > records.played) {
        records.played = progress.matchesPlayed();
        records.won = std::max(records.won, progress.matchesWon());
    }
    return !(records == before);
}

std::string serializeRecords(const Records& r) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << "[records]\nversion=" << kVersion << '\n';
    for (const Field& f : kFields) o << f.key << '=' << r.*f.value << '\n';
    o << "\n[end]\n"; // A file without it was cut off
    return o.str();
}

std::optional<Records> parseRecords(std::string_view text) {
    Records out{};
    std::array<bool, kFields.size()> seen{};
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
        if (section != "[records]") continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const auto value = number(line.substr(eq + 1));
        if (!value) return std::nullopt;
        const std::string_view key = line.substr(0, eq);
        if (key == "version") version = *value;
        for (std::size_t i = 0; i < kFields.size(); ++i)
            if (kFields[i].key == key) {
                out.*kFields[i].value = *value;
                seen[i] = true;
            }
    }
    if (!ended || version != kVersion || std::find(seen.begin(), seen.end(), false) != seen.end()) return std::nullopt;
    if (out.won > out.played) return std::nullopt;
    return out;
}

std::filesystem::path recordsFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-records.ini") : userDir / "records.ini";
}

bool saveRecords(const Records& records, const std::filesystem::path& path) {
    return app::writeFileSafely(path, serializeRecords(records));
}

Records loadRecords(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parseRecords(t).has_value(); }, unreadable, fromBackup);
    return text ? *parseRecords(*text) : Records{};
}

} // namespace snooker::moments
