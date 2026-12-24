#include "app/story/progress.hpp"

#include "app/user_files.hpp"

#include <algorithm>
#include <charconv>

namespace snooker::story {

namespace {

constexpr int kMostLosses = 9999, kMostEased = 99;
// The stories by their names in the file. Never change one, or put one in between.
constexpr std::array<std::string_view, kStories> kIds{"four", "night", "noname", "hand", "rules", "quiet"};

const std::vector<Option>& optionsOf(int story, int chapter) { return stories()[static_cast<std::size_t>(story)].chapters[static_cast<std::size_t>(chapter)].options; }
const Option& optionOf(int story, int chapter, int option) {
    const auto& all = optionsOf(story, chapter);
    return all[static_cast<std::size_t>(std::clamp(option, 0, static_cast<int>(all.size()) - 1))];
}

} // namespace

int Progress::next(int story) const {
    int c = 0;
    while (c < kChapters && at(story, c).done()) ++c;
    return c;
}

bool Progress::begun(int story) const {
    const auto& c = chapters[static_cast<std::size_t>(story)];
    return std::any_of(c.begin(), c.end(), [](const ChapterRecord& r) { return !(r == ChapterRecord{}); });
}

uint32_t Progress::finishedStories() const {
    uint32_t bits = 0;
    for (int s = 0; s < kStories; ++s) bits |= finished(s) ? 1u << s : 0u;
    return bits;
}

int Progress::stars(int story) const {
    int n = 0;
    for (int c = 0; c < kChapters; ++c) n += at(story, c).stars();
    return n;
}

int Progress::chaptersWon() const {
    int n = 0;
    for (const auto& s : chapters)
        for (const ChapterRecord& c : s) n += c.won ? 1 : 0;
    return n;
}

News record(Progress& progress, int story, int chapter, int option, const Result& result) {
    ChapterRecord& r = progress.at(story, chapter);
    News n{};
    n.starsBefore = n.starsNow = r.stars();
    if (option != r.choice) r.choice = option, r.bout = 0; // Another way starts from its beginning
    if (r.bout == 0) r.fouled = r.starred = false;
    if (!result.won) {
        r.bout = 0;
        r.losses = std::min(kMostLosses, r.losses + 1);
        return n;
    }
    r.fouled = r.fouled || !result.clean;
    r.starred = r.starred || result.third;
    if (++r.bout < static_cast<int>(optionOf(story, chapter, option).bouts.size())) {
        n.next = News::Next::NextBout;
        return n;
    }
    n.next = News::Next::Won;
    n.firstWin = !r.won;
    r.won = true;
    r.clean = r.clean || !r.fouled;
    r.third = r.third || r.starred;
    r.passed = false;
    r.losses = r.eased = r.bout = 0;
    r.fouled = r.starred = false;
    n.starsNow = r.stars();
    return n;
}

double skillOf(const Bout& bout, const ChapterRecord& record) { return std::max(0.0, bout.skill - kEase * record.eased); }

bool mayEase(const Progress& progress, int story, int chapter) {
    const ChapterRecord& r = progress.at(story, chapter);
    const auto& bouts = optionOf(story, chapter, r.choice).bouts;
    return r.losses >= kLossesForHelp && std::any_of(bouts.begin(), bouts.end(), [&](const Bout& b) { return skillOf(b, r) > 0.0; });
}

bool mayGoOn(const Progress& progress, int story, int chapter) {
    const ChapterRecord& r = progress.at(story, chapter);
    return chapter + 1 < kChapters && r.losses >= kLossesForHelp && !r.done();
}

void ease(Progress& progress, int story, int chapter) {
    if (mayEase(progress, story, chapter)) ++progress.at(story, chapter).eased;
}

void goOn(Progress& progress, int story, int chapter) {
    if (mayGoOn(progress, story, chapter)) progress.at(story, chapter).passed = true;
}

bool end(Progress& progress, int story, int ending) {
    uint8_t& seen = progress.endings[static_cast<std::size_t>(story)];
    if (!progress.at(story, kChapters - 1).won || ending < 0 || ending > 1) return false;
    const bool first = seen == 0;
    seen = static_cast<uint8_t>(seen | (1u << ending));
    return first;
}

// ------------------------------------------------------------------------------------------- the file
// A line for each chapter that was begun: "four.3=1 1 0 0 1 2 0 0 0 0", its values in the order of `fields`.
namespace {

template <class F> bool fields(ChapterRecord& r, F&& f) {
    return f(r.won, 1) && f(r.clean, 1) && f(r.third, 1) && f(r.passed, 1) && f(r.choice, 1) && f(r.losses, kMostLosses) && f(r.eased, kMostEased) && f(r.bout, 9) &&
           f(r.fouled, 1) && f(r.starred, 1);
}

bool readNumber(std::string_view& rest, int most, int& out) {
    while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
    const auto r = std::from_chars(rest.data(), rest.data() + rest.size(), out);
    if (r.ec != std::errc() || out < 0 || out > most) return false;
    rest.remove_prefix(static_cast<std::size_t>(r.ptr - rest.data()));
    return true;
}

// Told of a story that is played as a whole: nothing in it could not have come about.
bool possible(const std::array<ChapterRecord, kChapters>& chapters, uint8_t endings) {
    for (std::size_t c = 0; c < chapters.size(); ++c) {
        const ChapterRecord& r = chapters[c];
        if (c > 0 && !(r == ChapterRecord{}) && !chapters[c - 1].done()) return false;
        if ((!r.won && (r.clean || r.third)) || (r.won && r.passed)) return false;
    }
    return !chapters.back().passed && (endings == 0 || chapters.back().won);
}

// A place in a story that can be there, seen from what has been done. If not it is only forgotten.
bool possible(const Progress& p, int story, const Place& at) {
    if (at.page == Page::Path || !p.open(story, at.chapter) || at.option >= static_cast<int>(optionsOf(story, at.chapter).size())) return false;
    const bool won = p.at(story, at.chapter).won, last = at.chapter == kChapters - 1;
    if (at.page == Page::After && !won) return false;
    if (at.page == Page::Choice && optionsOf(story, at.chapter).size() < 2) return false;
    if (at.page >= Page::EndChoice && !(won && last)) return false;
    if (at.page == Page::End && !p.finished(story)) return false;
    const auto* lines = linesAt(story, at);
    return at.line == 0 || (lines && at.line < static_cast<int>(lines->size()));
}

} // namespace

std::string serializeProgress(const Progress& p) {
    std::string out = "[stories]\nversion=1\n; won clean third passed choice losses eased bout fouled starred\n";
    for (std::size_t s = 0; s < p.chapters.size(); ++s) {
        for (std::size_t c = 0; c < p.chapters[s].size(); ++c) {
            ChapterRecord r = p.chapters[s][c];
            if (r == ChapterRecord{}) continue;
            out += std::string(kIds[s]) + '.' + std::to_string(c + 1) + '=';
            fields(r, [&](auto& v, int) { return out += std::to_string(static_cast<int>(v)) + ' ', true; });
            out.back() = '\n';
        }
        if (p.endings[s] != 0) out += std::string(kIds[s]) + ".endings=" + std::to_string(p.endings[s]) + '\n';
        if (const Place& at = p.places[s]; at.page != Page::Path) {
            out += std::string(kIds[s]) + ".left=";
            for (const int v : {at.chapter + 1, static_cast<int>(at.page), at.option, at.line, at.ending}) out += std::to_string(v) + ' ';
            out.back() = '\n';
        }
    }
    return out + "\n[end]\n"; // A file without it was cut off
}

std::optional<Progress> parseProgress(std::string_view text) {
    Progress p{};
    bool ended = false, version = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line.front() == ';' || line == "[stories]") continue;
        if (line == "[end]") {
            ended = true;
            continue;
        }
        if (line == "version=1") {
            version = true;
            continue;
        }
        const std::size_t dot = line.find('.'), eq = line.find('=');
        if (dot == std::string_view::npos || eq == std::string_view::npos || eq < dot) return std::nullopt;
        const auto id = std::find(kIds.begin(), kIds.end(), line.substr(0, dot));
        if (id == kIds.end()) return std::nullopt;
        const auto s = static_cast<std::size_t>(id - kIds.begin());
        std::string_view part = line.substr(dot + 1, eq - dot - 1), value = line.substr(eq + 1);
        int n = 0;
        if (part == "endings") {
            if (!readNumber(value, 3, n) || !value.empty()) return std::nullopt;
            p.endings[s] = static_cast<uint8_t>(n);
            continue;
        }
        if (part == "left") {
            int chapter = 0, page = 0;
            Place& at = p.places[s];
            if (!readNumber(value, kChapters, chapter) || chapter < 1 || !readNumber(value, static_cast<int>(Page::End), page) || !readNumber(value, 1, at.option) ||
                !readNumber(value, 99, at.line) || !readNumber(value, 1, at.ending) || !value.empty())
                return std::nullopt;
            at.chapter = chapter - 1, at.page = static_cast<Page>(page);
            continue;
        }
        if (!readNumber(part, kChapters, n) || n < 1 || !part.empty()) return std::nullopt;
        const bool good = fields(p.chapters[s][static_cast<std::size_t>(n - 1)], [&](auto& v, int most) {
            int read = 0;
            if (!readNumber(value, most, read)) return false;
            v = static_cast<std::remove_reference_t<decltype(v)>>(read);
            return true;
        });
        if (!good || !value.empty()) return std::nullopt;
    }
    for (std::size_t s = 0; s < p.chapters.size(); ++s)
        if (!possible(p.chapters[s], p.endings[s])) return std::nullopt;
    for (std::size_t s = 0; s < stories().size(); ++s)
        for (std::size_t c = 0; c < p.chapters[s].size(); ++c) { // A way or a match it does not have: it starts from its beginning
            ChapterRecord& r = p.chapters[s][c];
            const auto& ways = optionsOf(static_cast<int>(s), static_cast<int>(c));
            if (r.choice < static_cast<int>(ways.size()) && (r.bout == 0 || r.bout < static_cast<int>(ways[static_cast<std::size_t>(r.choice)].bouts.size()))) continue;
            r.choice = r.bout = 0;
            r.fouled = r.starred = false;
        }
    for (int s = 0; s < kStories; ++s)
        if (Place& at = p.places[static_cast<std::size_t>(s)]; s >= static_cast<int>(stories().size()) || !possible(p, s, at)) at = {};
    return ended && version ? std::optional(p) : std::nullopt;
}

std::filesystem::path progressFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-stories.ini") : userDir / "stories.ini";
}

bool saveProgress(const Progress& progress, const std::filesystem::path& path) { return app::writeFileSafely(path, serializeProgress(progress)); }

Progress loadProgress(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parseProgress(t).has_value(); }, unreadable, fromBackup);
    return text ? *parseProgress(*text) : Progress{};
}

} // namespace snooker::story
