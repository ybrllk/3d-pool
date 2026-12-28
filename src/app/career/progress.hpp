#pragma once

// The player's career: who has been beaten, the stars won, and lifetime figures. Kept in its own
// file, apart from the settings. Raylib-free and unit-tested.

#include "app/career/rivals.hpp"

#include "core/match_controller.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace snooker::career {

// Balls in a row, in one visit, that earn the third star.
inline constexpr int kStarRun = 4;

struct RivalRecord {
    int played = 0;
    int won = 0;
    bool clean = false; // Beaten without a single foul
    bool run = false;   // Beaten with a run of kStarRun or more
    int stars() const { return won > 0 ? 1 + (clean ? 1 : 0) + (run ? 1 : 0) : 0; }
    bool operator==(const RivalRecord&) const = default;
};

struct Progress {
    std::array<RivalRecord, kRivals> rivals{};
    int bestRun = 0; // Balls
    int shots = 0;   // Breaks aside
    int pots = 0;    // Shots that legally potted a ball

    // The next rival to beat; kRivals once everyone has been.
    int nextRival() const;
    // Beaten rivals can be played again.
    bool unlocked(int rival) const { return rival >= 0 && rival < kRivals && rival <= nextRival(); }
    bool stageCleared(int stage) const { return nextRival() >= (stage + 1) * kRivalsPerStage; }
    bool champion() const { return nextRival() == kRivals; }
    int stars() const;
    int matchesPlayed() const;
    int matchesWon() const;
    double potRate() const { return shots > 0 ? static_cast<double>(pots) / shots : 0.0; }
    bool operator==(const Progress&) const = default;
};

// Whether the shot just judged counts as a foul by the player in `seat`: a foul, or in pool a ball
// that gave the rack away, such as the 8 too early. Losing a snooker frame on a clean shot does not.
bool playerSpoiled(GameRulesetType mode, const RulesState& after, int seat = 0);

// The balls of the player's own that the shot just judged put down: in 8-ball the other group's do
// not count, though they do while the table is open.
int ownBallsPotted(GameRulesetType mode, const RulesState& after, const TableState& table, const std::vector<int>& pocketed,
                   int seat = 0);

// One visit to the table.
struct Visit {
    int balls = 0;          // Potted
    int shots = 0;
    bool fromBreak = false; // It began with the break
};

// Watches one player's shots through a match.
class MatchTracker {
public:
    explicit MatchTracker(int seat = 0) : seat_(seat) {}
    void reset() { *this = MatchTracker(seat_); }
    // Call every frame of the match. True once: on the frame the match is decided.
    bool observe(const MatchController& match);
    // After each finished shot of theirs. `potted`: object balls that went down on it.
    // `turnOver`: the visit ended with this shot.
    void onPlayerShot(int potted, bool foul, bool turnOver, bool isBreak);
    // The visit ended some other way: the frame finished, or the clock ran out (a foul).
    void onVisitEnd(bool foul);
    void onRacked(); // The break is taken again: what they had potted on the last one is not part of the next visit

    int fouls() const { return fouls_; }
    int bestRun() const { return bestRun_; }
    int shots() const { return shots_; }
    int pots() const { return pots_; }
    int balls() const { return balls_; }          // Potted fairly, off the break too
    int breaks() const { return breaks_; }
    int breakPots() const { return breakPots_; }  // Breaks that potted a ball
    const Visit& lastVisit() const { return lastVisit_; } // The one that ended last

    // Written and read with an unfinished match (net/bytes.hpp). The seat is its owner's to know.
    template <class A> void fields(A& a) {
        constexpr int64_t most = 1000000;
        for (Visit* v : {&visit_, &lastVisit_}) a.whole(v->balls, 0, most), a.whole(v->shots, 0, most), a.flag(v->fromBreak);
        for (int* n : {&bestRun_, &shots_, &pots_, &fouls_, &balls_, &breaks_, &breakPots_}) a.whole(*n, 0, most);
        a.whole(clockOffender_, -1, 1);
        a.choice(last_, TurnPhase::MatchOver);
        a.flag(mine_), a.flag(break_);
    }

private:
    void endVisit();

    int seat_ = 0;
    Visit visit_{}, lastVisit_{};
    int bestRun_ = 0, shots_ = 0, pots_ = 0, fouls_ = 0, balls_ = 0, breaks_ = 0, breakPots_ = 0;
    int clockOffender_ = -1; // Of the time foul last seen
    TurnPhase last_ = TurnPhase::Aiming;
    bool mine_ = false, break_ = false; // The shot now rolling
};

// What one match changed, for the result screen.
struct MatchOutcome {
    bool won = false;
    bool firstWin = false;
    int starsBefore = 0, starsNow = 0;
    int unlockedRival = -1;     // The rival this win opened, or -1
    bool stageCleared = false;  // This win beat a boss for the first time
};

// Books a finished match against `rival`. Stars once won stay won.
MatchOutcome recordMatch(Progress& progress, int rival, bool won, const MatchTracker& match);

std::string serializeProgress(const Progress& progress);
// Nothing when the text is not a complete career file, so that a cut-off one is never trusted.
std::optional<Progress> parseProgress(std::string_view text);

std::filesystem::path progressFile(const std::filesystem::path& userDir);
bool saveProgress(const Progress& progress, const std::filesystem::path& path);
// The saved career, else its backup, else a new one. `unreadable` reports that a file was there
// but neither it nor the backup could be used; it is set aside as "<name>.damaged" so that the
// next save does not destroy it (it may come from a newer version of the game).
Progress loadProgress(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::career
