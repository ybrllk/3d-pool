#include "app/career/progress.hpp"

#include "app/user_files.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <system_error>
#include <utility>

namespace snooker::career {

namespace {

constexpr int kVersion = 1;
constexpr int kMaxCount = 1000000000;

// "a b c d": exactly n whole numbers from 0 to a billion.
template <std::size_t N>
bool parseCounts(std::string_view v, std::array<int, N>& out) {
    for (std::size_t i = 0; i < N; ++i) {
        const auto r = std::from_chars(v.data(), v.data() + v.size(), out[i]);
        if (r.ec != std::errc() || out[i] < 0 || out[i] > kMaxCount) return false;
        v.remove_prefix(static_cast<std::size_t>(r.ptr - v.data()));
        const bool last = i + 1 == N;
        if (last) return v.empty();
        if (v.empty() || v.front() != ' ') return false;
        v.remove_prefix(1);
    }
    return true;
}

int add(int a, int b) { return std::min(kMaxCount, a + b); }

} // namespace

int Progress::nextRival() const {
    int i = 0;
    while (i < kRivals && rivals[static_cast<std::size_t>(i)].won > 0) ++i;
    return i;
}

int Progress::stars() const {
    int n = 0;
    for (const auto& r : rivals) n += r.stars();
    return n;
}

int Progress::matchesPlayed() const {
    int n = 0;
    for (const auto& r : rivals) n = add(n, r.played);
    return n;
}

int Progress::matchesWon() const {
    int n = 0;
    for (const auto& r : rivals) n = add(n, r.won);
    return n;
}

bool playerSpoiled(GameRulesetType mode, const RulesState& after, int seat) {
    if (after.lastFoul.occurred && after.lastFoul.offender == seat) return true;
    return mode != GameRulesetType::Snooker && isFrameEndPhase(after.phase) && after.frameWinner == 1 - seat;
}

int ownBallsPotted(GameRulesetType mode, const RulesState& after, const TableState& table, const std::vector<int>& pocketed,
                   int seat) {
    const bool groups = isEightBall(mode) && !after.tableOpen;
    return static_cast<int>(std::count_if(pocketed.begin(), pocketed.end(), [&](int id) {
        if (id == kCueBallId) return false;
        const BallState& b = table.balls[static_cast<std::size_t>(id)];
        const BallGroup g = b.group;
        if (g == BallGroup::Eight && pool::isOnTable(b)) return false; // Potted on the break: back on its spot
        return !groups || g == after.playerGroup[static_cast<std::size_t>(seat)] || g == BallGroup::Eight;
    }));
}

bool MatchTracker::observe(const MatchController& match) {
    const TurnPhase now = match.phase(), before = std::exchange(last_, now);
    const RulesState& r = match.rulesState();
    // The clock can run out without the phase changing
    const int late = r.lastFoul.occurred && r.lastFoul.cause.code == FoulCode::ClockExpired ? r.lastFoul.offender : -1;
    if (std::exchange(clockOffender_, late) != late && late == seat_) onVisitEnd(true);
    if (now == before) return false;
    if (now == TurnPhase::Simulating) {
        mine_ = r.activePlayer == seat_;
        break_ = r.isBreakShot;
        return false;
    }
    const bool ended = isFrameEndPhase(now);
    if (before == TurnPhase::Simulating && mine_) {
        const GameRulesetType mode = match.config().ruleset;
        if (now == TurnPhase::PushOutDecision) onVisitEnd(false); // A push-out is no attempt at a pot
        else onPlayerShot(ownBallsPotted(mode, r, match.table(), match.lastTelemetry().pocketedBallIds, seat_), playerSpoiled(mode, r, seat_),
                          ended || r.activePlayer != seat_, break_);
    }
    if (ended && visit_.shots > 0) onVisitEnd(false);
    if (before == TurnPhase::BreakDecision && r.isBreakShot) onRacked();
    return now == TurnPhase::MatchOver;
}

void MatchTracker::onPlayerShot(int potted, bool foul, bool turnOver, bool isBreak) {
    const bool legalPot = potted > 0 && !foul;
    if (!isBreak) {
        ++shots_;
        if (legalPot) ++pots_;
    } else {
        ++breaks_;
        if (legalPot) ++breakPots_;
    }
    if (visit_.shots++ == 0) visit_.fromBreak = isBreak;
    if (legalPot) {
        visit_.balls += potted;
        balls_ += potted;
    }
    bestRun_ = std::max(bestRun_, visit_.balls);
    if (foul) ++fouls_;
    if (foul || turnOver) endVisit();
}

void MatchTracker::endVisit() { lastVisit_ = std::exchange(visit_, Visit{}); }

void MatchTracker::onRacked() {
    if (visit_.shots > 0) endVisit();
}

void MatchTracker::onVisitEnd(bool foul) {
    if (foul) ++fouls_;
    endVisit();
}

MatchOutcome recordMatch(Progress& progress, int rival, bool won, const MatchTracker& match) {
    MatchOutcome out{};
    if (rival < 0 || rival >= kRivals) return out;
    RivalRecord& r = progress.rivals[static_cast<std::size_t>(rival)];
    out.won = won;
    out.firstWin = won && r.won == 0;
    out.starsBefore = r.stars();
    const int nextBefore = progress.nextRival();
    r.played = add(r.played, 1);
    if (won) {
        r.won = add(r.won, 1);
        r.clean = r.clean || match.fouls() == 0;
        r.run = r.run || match.bestRun() >= kStarRun;
    }
    out.starsNow = r.stars();
    const int next = progress.nextRival();
    if (next > nextBefore) {
        if (next < kRivals) out.unlockedRival = next;
        out.stageCleared = isBoss(rival);
    }
    progress.bestRun = std::max(progress.bestRun, match.bestRun());
    progress.shots = add(progress.shots, match.shots());
    progress.pots = add(progress.pots, match.pots());
    return out;
}

std::string serializeProgress(const Progress& p) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << "[career]\nversion=" << kVersion << "\nbest_run=" << p.bestRun << "\nshots=" << p.shots
      << "\npots=" << p.pots << "\n\n[rivals]\n; played won clean run\n";
    for (std::size_t i = 0; i < p.rivals.size(); ++i) {
        const RivalRecord& r = p.rivals[i];
        o << i + 1 << '=' << r.played << ' ' << r.won << ' ' << r.clean << ' ' << r.run << '\n';
    }
    o << "\n[end]\n"; // A file without it was cut off
    return o.str();
}

std::optional<Progress> parseProgress(std::string_view text) {
    Progress p{};
    std::array<bool, kRivals> seen{};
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
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        std::array<int, 1> one{};
        if (section == "[rivals]") {
            std::array<int, 4> v{};
            int number = 0;
            const auto r = std::from_chars(key.data(), key.data() + key.size(), number);
            if (r.ec != std::errc() || r.ptr != key.data() + key.size()) return std::nullopt;
            if (number < 1 || number > kRivals) return std::nullopt;
            if (!parseCounts(value, v) || v[1] > v[0]) return std::nullopt;
            const auto i = static_cast<std::size_t>(number - 1);
            seen[i] = true;
            p.rivals[i] = {v[0], v[1], v[1] > 0 && v[2] != 0, v[1] > 0 && v[3] != 0};
        } else if (section == "[career]") {
            if (!parseCounts(value, one)) return std::nullopt;
            if (key == "version") version = one[0];
            else if (key == "best_run") p.bestRun = one[0];
            else if (key == "shots") p.shots = one[0];
            else if (key == "pots") p.pots = one[0];
        }
    }
    if (!ended || version != kVersion || std::find(seen.begin(), seen.end(), false) != seen.end()) return std::nullopt;
    p.pots = std::min(p.pots, p.shots);
    return p;
}

std::filesystem::path progressFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-career.ini") : userDir / "career.ini";
}

bool saveProgress(const Progress& progress, const std::filesystem::path& path) {
    return app::writeFileSafely(path, serializeProgress(progress));
}

Progress loadProgress(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parseProgress(t).has_value(); }, unreadable, fromBackup);
    return text ? *parseProgress(*text) : Progress{};
}

} // namespace snooker::career
