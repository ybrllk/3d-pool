#include "app/rank/rank.hpp"

#include "app/text/strings.hpp"
#include "app/user_files.hpp"

#include <algorithm>
#include <array>
#include <charconv>

namespace snooker::rank {

namespace {

constexpr std::array<std::string_view, kTiers> kWords{"chalk", "bronze", "silver", "gold", "jade", "diamond", "master", "blackeight"};
constexpr int kMostCount = 1'000'000'000;

template <class N> bool whole(std::string_view v, N most, N& out) {
    const auto r = std::from_chars(v.data(), v.data() + v.size(), out);
    return r.ec == std::errc() && r.ptr == v.data() + v.size() && out >= 0 && out <= most;
}

} // namespace

Place placeOf(int points) {
    points = std::clamp(points, 0, kMostPoints);
    if (points >= kTop) return {Tier::BlackEight, 0, points - kTop};
    return {static_cast<Tier>(points / kPerTier), 3 - points % kPerTier / kDivision, points % kDivision};
}

const char* tierName(Tier tier) {
    static constexpr std::array<text::Key, kTiers> kNames{"rank|Chalk", "rank|Bronze", "rank|Silver", "rank|Gold", "rank|Jade", "rank|Diamond", "rank|Master", "rank|Black Eight"};
    return text::tr(kNames[static_cast<std::size_t>(tier)]);
}

const char* numeral(int division) {
    static constexpr std::array<const char*, 4> kNumerals{"", "I", "II", "III"};
    return kNumerals[static_cast<std::size_t>(std::clamp(division, 0, 3))];
}

std::string placeName(const Place& p) { return p.division > 0 ? std::string(tierName(p.tier)) + " " + numeral(p.division) : tierName(p.tier); }

std::string word(const Place& p) { return std::string(kWords[static_cast<std::size_t>(p.tier)]) + (p.division > 0 ? std::to_string(p.division) : ""); }

std::optional<Place> placeNamed(std::string_view w) {
    for (int points = 0; points <= kTop; points += kDivision)
        if (const Place p = placeOf(points); word(p) == w) return p;
    return std::nullopt;
}

int forWin(int inARow) { return 30 + 5 * std::clamp(inARow - 1, 0, 3); }

int forLoss(Tier tier) {
    switch (tier) {
        case Tier::Chalk: return 0;
        case Tier::Bronze:
        case Tier::Silver: return 10;
        case Tier::Gold:
        case Tier::Jade: return 15;
        default: return 20;
    }
}

std::optional<Change> book(Standing& s, uint64_t match, bool won) {
    if (match != 0 && match == s.last) return std::nullopt;
    s.last = match;
    Change c{won, s.points, s.points, 0};
    s.played = std::min(kMostCount, s.played + 1);
    if (won) {
        s.won = std::min(kMostCount, s.won + 1);
        s.inARow = std::min(kMostCount, s.inARow + 1);
        s.points = std::min(kMostPoints, s.points + forWin(s.inARow));
    } else {
        s.inARow = 0;
        const Tier tier = s.tier();
        s.points = std::max(static_cast<int>(tier) * kPerTier, s.points - forLoss(tier));
    }
    c.after = s.points;
    c.inARow = s.inARow;
    return c;
}

uint64_t nextSeed(const Standing& s) {
    uint64_t x = s.last + 0x9E37'79B9'7F4A'7C15ULL * (static_cast<uint64_t>(s.played) + 1);
    x = (x ^ (x >> 30)) * 0xBF58'476D'1CE4'E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D0'49BB'1331'11EBULL;
    x ^= x >> 31;
    return x == s.last || x == 0 ? x + 1 : x; // One that is booked already would not count
}

double skillAt(int points) { return 1.18 * std::clamp(static_cast<double>(points) / kTop, 0.0, 1.0); }

AIPersona rivalAt(int points, uint64_t match) {
    constexpr std::array kStyles{AIStyle::Balanced, AIStyle::Attacker, AIStyle::SafetyPlayer, AIStyle::BigBreaker, AIStyle::PositionPlayer, AIStyle::Gambler};
    // Another part of the seed than what the match itself is dealt from. A beginner's rival plays plainly
    const std::size_t style = points < kPerTier ? 0 : static_cast<std::size_t>((match * 0x9E37'79B9'7F4A'7C15ULL) >> 32) % kStyles.size();
    return {skillAt(points), kStyles[style]};
}

MatchConfig matchFor(GameRulesetType game, int points, uint64_t seed) {
    MatchConfig c{};
    c.ruleset = game;
    c.playMode = PlayMode::VsAI;
    c.aiPersona = rivalAt(points, seed);
    c.tableSize = tournamentSize(game);
    c.pockets = PocketSize::Club;
    c.bestOfFrames = game == GameRulesetType::Snooker ? 1 : 3;
    c.targetPoints = 20;
    c.rngSeed = seed;
    return c;
}

bool fits(const MatchConfig& m) {
    const MatchConfig like = matchFor(m.ruleset, 0, m.rngSeed);
    return m.playMode == PlayMode::VsAI && m.pockets == like.pockets && // Whatever the table: snooker was once played on the 9-ft one too
           (m.tableSize == like.tableSize || m.ruleset == GameRulesetType::Snooker) && !m.shotClockEnabled &&
           (m.ruleset == GameRulesetType::ChineseNineBall ? m.targetPoints == like.targetPoints : m.bestOfFrames == like.bestOfFrames);
}

std::string serialize(const Standing& s) {
    return "[rank]\nversion=1\npoints=" + std::to_string(s.points) + "\nin_a_row=" + std::to_string(s.inARow) + "\nplayed=" + std::to_string(s.played) +
           "\nwon=" + std::to_string(s.won) + "\nlast=" + std::to_string(s.last) + "\n\n[end]\n"; // A file without it was cut off
}

std::optional<Standing> parse(std::string_view text) {
    static constexpr std::array<std::string_view, 6> kKeys{"version", "points", "in_a_row", "played", "won", "last"};
    Standing s{};
    unsigned seen = 0;
    bool ended = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line == "[rank]") continue;
        if (line == "[end]") {
            ended = true;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view value = line.substr(eq + 1);
        const auto k = static_cast<std::size_t>(std::find(kKeys.begin(), kKeys.end(), line.substr(0, eq)) - kKeys.begin());
        bool good = false;
        switch (k) {
            case 0: good = value == "1"; break;
            case 1: good = whole(value, kMostPoints, s.points); break;
            case 2: good = whole(value, kMostCount, s.inARow); break;
            case 3: good = whole(value, kMostCount, s.played); break;
            case 4: good = whole(value, kMostCount, s.won); break;
            case 5: good = whole(value, ~uint64_t{0}, s.last); break;
            default: break;
        }
        if (!good || (seen >> k & 1u) != 0) return std::nullopt;
        seen |= 1u << k;
    }
    const bool possible = s.won <= s.played && s.inARow <= s.won && s.points <= static_cast<int64_t>(s.won) * forWin(9);
    return ended && seen == (1u << kKeys.size()) - 1u && possible ? std::optional(s) : std::nullopt;
}

std::filesystem::path file(const std::filesystem::path& userDir) { return userDir.empty() ? std::filesystem::path("3d-pool-rank.ini") : userDir / "rank.ini"; }

bool save(const Standing& s, const std::filesystem::path& path) { return app::writeFileSafely(path, serialize(s)); }

Standing load(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parse(t).has_value(); }, unreadable, fromBackup);
    return text ? parse(*text).value_or(Standing{}) : Standing{};
}

} // namespace snooker::rank
