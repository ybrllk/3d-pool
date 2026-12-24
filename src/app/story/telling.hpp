#pragma once

// Where the player is in a story: on its path, in a scene, at a choice, before a match or at its end.
// Raylib-free and unit-tested.

#include "app/story/play.hpp"

namespace snooker::story {

class Telling {
public:
    Telling() = default;
    Telling(int story, const Progress& progress) : story_(story) { toPath(progress); }

    int story() const { return story_; }
    const Place& place() const { return place_; }
    Page page() const { return place_.page; }
    int chosen() const { return place_.chapter; } // The chapter marked on the path, and told on the other pages
    const Story& what() const { return stories()[static_cast<std::size_t>(story_)]; }
    const Chapter& chapter() const { return what().chapters[static_cast<std::size_t>(place_.chapter)]; }
    const std::vector<Line>* lines() const; // Of a page on which somebody speaks
    const Line* line() const;

    void toPath(const Progress& progress);            // The next chapter is marked
    void mark(const Progress& progress, int chapter); // On the path; only one that is open
    void play(const Progress& progress);              // The marked chapter from its scene, or before its next match
    bool goesOn(const Progress& progress) const;      // The marked chapter was left in the middle
    void goOn(const Progress& progress);              // There
    void next();                                      // A line on, or to what comes after the last one
    void skip();                                      // To what comes after the last line
    void choose(int which);                           // One of two ways, or of two endings
    void atCard(int option);                          // Before the marked chapter's next match
    void otherEnding();                               // From the end back to the two of them
    void won();                                       // The match of the marked chapter, or its last one

private:
    int story_ = 0;
    Place place_{};
    void turn(Page page);
};

// A key, a button or the mouse in a scene. A press goes on, holding it leaves the scene; and what is still held or
// pressed once more when the next page comes does nothing there.
class Turning {
public:
    static constexpr double kHold = 0.7, kSettle = 0.35; // s
    enum class Does : uint8_t { Nothing, Next, Skip };
    void turned() { since_ = 0.0, held_ = 0.0, letGo_ = false; } // Another page has come
    Does update(bool down, double dt);
    bool ready() const { return letGo_ && since_ >= kSettle; } // A choice or a button may be taken
    double held() const { return held_ / kHold; }              // 0 to 1, for the ring that fills

private:
    double since_ = 0.0, held_ = 0.0;
    bool letGo_ = false, down_ = false;
};

} // namespace snooker::story
