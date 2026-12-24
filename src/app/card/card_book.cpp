#include "app/card/card_book.hpp"

#include "app/user_files.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <utility>

namespace snooker::card {

namespace {

using items::bit;
using items::Deed;

// In the file for good: never change one
constexpr std::array<std::string_view, items::kDeeds> kDeedWords{"champion", "rackrunner", "century", "cleanhands",
                                                                 "biggold", "giantkiller", "comeback", "straightshooter"};
constexpr int kDigits = 3; // A shot is three figures, in base 16

unsigned packShot(const Shot& s) {
    return (s.tried ? 1u : 0u) | (s.made ? 2u : 0u) | (s.far ? 4u : 0u) | (s.breakShot ? 8u : 0u) | (s.matchPoint ? 16u : 0u) |
           static_cast<unsigned>(std::clamp(s.balls, 0, 3)) << 5 | static_cast<unsigned>(s.next) << 7;
}

Shot unpackShot(unsigned n) {
    return {(n & 1u) != 0, (n & 2u) != 0, (n & 4u) != 0, (n & 8u) != 0, (n & 16u) != 0, static_cast<int>(n >> 5 & 3u), static_cast<Shot::Next>(n >> 7 & 3u)};
}

bool readTitles(std::string_view words, uint32_t& deeds) {
    while (!words.empty()) {
        const std::size_t comma = words.find(',');
        const auto it = std::find(kDeedWords.begin(), kDeedWords.end(), words.substr(0, comma));
        if (it == kDeedWords.end()) return false;
        deeds |= 1u << (it - kDeedWords.begin());
        words = comma == std::string_view::npos ? std::string_view{} : words.substr(comma + 1);
    }
    return true;
}

bool readShots(std::string_view digits, ShotLog& log) {
    if (digits.size() % kDigits != 0 || digits.size() > kDigits * static_cast<std::size_t>(kShotsKept)) return false;
    for (; !digits.empty(); digits.remove_prefix(kDigits)) {
        unsigned n = 0;
        const auto r = std::from_chars(digits.data(), digits.data() + kDigits, n, 16);
        if (r.ec != std::errc() || r.ptr != digits.data() + kDigits || n >= 512) return false;
        log.add(unpackShot(n));
    }
    return true;
}

} // namespace

uint32_t adopt(Book& book, const career::Progress& career, const training::Progress& trained, const moments::Records* old) {
    uint32_t deserved = 0;
    if (career.champion()) deserved |= bit(Deed::Champion);
    if (trained.stars() >= 3 * training::kDrills) deserved |= bit(Deed::StraightShooter);
    if (old && old->highBreak >= 100) deserved |= bit(Deed::Century);
    const uint32_t fresh = deserved & ~book.deeds;
    book.deeds |= fresh;
    return fresh;
}

std::string serializeBook(const Book& book) {
    std::string out = "[card]\nversion=1\ntitles=";
    bool first = true;
    for (std::size_t d = 0; d < kDeedWords.size(); ++d) {
        if ((book.deeds >> d & 1u) == 0) continue;
        if (!std::exchange(first, false)) out += ',';
        out += kDeedWords[d];
    }
    out += "\nshots=";
    for (int i = 0; i < book.shots.size(); ++i) {
        const unsigned n = packShot(book.shots.at(i));
        for (int shift = 8; shift >= 0; shift -= 4) out += "0123456789abcdef"[n >> shift & 15u];
    }
    return out + "\n\n[end]\n"; // A file without it was cut off
}

std::optional<Book> parseBook(std::string_view text) {
    Book out{};
    bool version = false, titles = false, shots = false, ended = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line == "[card]") continue;
        if (line == "[end]") {
            ended = true;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "version") version = value == "1";
        else if (key == "titles" && !titles) titles = readTitles(value, out.deeds);
        else if (key == "shots" && !shots) shots = readShots(value, out.shots);
        else return std::nullopt;
    }
    return version && titles && shots && ended ? std::optional(out) : std::nullopt;
}

std::filesystem::path bookFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-card.ini") : userDir / "card.ini";
}

bool saveBook(const Book& book, const std::filesystem::path& path) { return app::writeFileSafely(path, serializeBook(book)); }

std::optional<Book> loadBook(const std::filesystem::path& path, bool* unreadable) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parseBook(t).has_value(); }, unreadable);
    return text ? parseBook(*text) : std::nullopt;
}

} // namespace snooker::card
