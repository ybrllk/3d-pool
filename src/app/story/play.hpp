#pragma once

// From a chapter to a match and back: how its matches start, what the player's cue may do in them, and what a
// finished one is worth. Raylib-free and unit-tested.

#include "app/moments/match_stats.hpp"
#include "app/story/progress.hpp"
#include "core/match_controller.hpp"

#include <algorithm>

namespace snooker::story {

// Which match of which chapter.
struct At {
    int story = 0, chapter = 0, option = 0, bout = 0;
    bool operator==(const At&) const = default;
};
const Chapter& chapterAt(const At& at);
const Option& optionAt(const At& at);
const Bout* boutAt(const At& at); // Nothing when the hero is alone at the table, or there is no such match
At nextMatch(const Progress& progress, int story, int chapter, int option); // The first, or the one after those won

MatchConfig matchFor(const Bout& bout, double skill, uint64_t seed);
// Where it begins, for MatchController::resumeMatch(): the score, and the balls when it is not with a rack.
MatchStanding startOf(const Bout& bout, const MatchConfig& match);
// The rack from its beginning again: the first from the chapter's own start.
void restartRack(MatchController& match, const Bout& bout);
// The most the player's cue does on this shot, as a share of its top speed.
double powerLimit(const Bout& bout, const RulesState& rules);

// What the figures of a match do not tell but a star asks for. Kept with an unfinished match.
struct Watch {
    At at{};
    double skill = 0.0;
    int foulsBefore = 0;     // Of the racks before this one
    bool cleanFrame = false; // One has been won without a foul
    bool cleanBefore = false; // ... before the rack that is over

    void observe(const moments::News& news, const moments::MatchStats& stats);
    // The rack is played again, with the figures as they were before it. `over`: it had already been won or lost.
    void restarted(const moments::MatchStats& stats, bool over);
    Result result(const MatchController& match, const moments::MatchStats& stats) const;

    template <class A> void fields(A& a) {
        a.whole(at.story, 0, kStories - 1), a.whole(at.chapter, 0, kChapters - 1), a.whole(at.option, 0, 1), a.whole(at.bout, 0, 9);
        a.real(skill, 2.0);
        a.whole(foulsBefore, 0, 1000000);
        a.flag(cleanFrame);
        a.flag(cleanBefore);
    }
};
// A kept match is one the chapter could be in.
bool fits(const Watch& watch, const MatchConfig& match);

// The hero alone: so many points in one visit at snooker, in five tries. A visit that has them goes on for the third star.
class Solo {
public:
    static constexpr int kTries = 5;
    static constexpr double kPause = 1.6, kFoulPause = 2.4; // s the balls lie still before they are put up again
    enum class Event : uint8_t { None, Scored, Reached, Missed, SetUp, Finished };

    Solo(int points, int third) : points_(points), third_(third) {}
    static MatchConfig match(uint64_t seed);
    void begun(const MatchController& match); // Once match() has started
    // Every frame. `held`: something else is on the screen, so the pause waits.
    Event observe(const MatchController& match, double dt, bool held);

    int points() const { return points_; }
    int visit() const { return visit_; } // Of this try so far
    int best() const { return best_; }
    int tries() const { return tries_; } // Finished
    bool waiting() const { return pause_ > 0.0 || finished(); } // No shot may be played
    bool finished() const { return tries_ >= kTries || best_ >= points_; }
    bool reached() const { return std::max(best_, visit_) >= points_; } // Also in the middle of the visit
    Result result() const { return {reached(), !fouled_, std::max(best_, visit_) >= third_}; }

private:
    int points_, third_;
    int visit_ = 0, best_ = 0, tries_ = 0;
    bool fouled_ = false;
    double pause_ = 0.0;
    TurnPhase last_ = TurnPhase::Aiming;
};

} // namespace snooker::story
