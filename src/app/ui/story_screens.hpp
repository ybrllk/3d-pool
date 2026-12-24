#pragma once

// Draws the stories: the heroes, a story's path, its scenes and choices, the card before a match and the ending.

#include "app/ui/card_view.hpp"
#include "app/ui/story_model.hpp"

namespace snooker::ui {

struct StoryActions {
    bool home = false, ladder = false; // From the heroes
    bool open = false;                 // The story of the hero on show
    bool back = false;                 // One page up
    bool play = false, again = false;  // The marked chapter: where it was left, or from its start
    bool next = false, skip = false;   // In a scene, and off the last page
    std::optional<int> choose;
    bool start = false;                // The match
    bool other = false;                // The other ending
};

struct StoryPage {
    const story::Telling& telling;
    const story::Progress& progress;
    const moments::SavedMatch* kept = nullptr; // The story match that was left
    const CardFace* prize = nullptr;           // The player's card with what the ending gave
    bool first = false;                        // It is new
};

class StoryScreens {
public:
    void setCovered(bool covered) { covered_ = covered; }
    void turned() { turning_.turned(), mark_ = 0; } // Another page: what is still held does nothing there
    StoryActions drawStories(const story::Progress& progress, int& shown, CardView& cards, const ImGuiRaylibBackend& gui);
    StoryActions drawPage(const StoryPage& m, CardView& cards, const ImGuiRaylibBackend& gui);
    // The largest size the words of a line fit their box at, against the one they are meant to have. For the checks.
    static float wordsFit(const ImGuiRaylibBackend& gui, const char* words);
    int marked() const { return mark_; }

private:
    struct Canvas;
    void path(Canvas& c, const StoryPage& m, StoryActions& a);
    void scene(Canvas& c, const StoryPage& m, StoryActions& a);
    void choice(Canvas& c, const StoryPage& m, StoryActions& a);
    void card(Canvas& c, const StoryPage& m, StoryActions& a);
    void ending(Canvas& c, const StoryPage& m, StoryActions& a);

    bool covered_ = false;
    story::Turning turning_;
    int mark_ = 0;             // Of two ways
    int story_ = -1;           // The page seen last
    story::Place seen_{};
    std::vector<float> grow_;
};

ImU32 storyColour(int story);
ImU32 storyDark(int story);

// The two halves of the career, on both of their screens: 0 the ladder, 1 the stories, 2 home, -1 none of them.
struct CareerTabPress {
    int pressed = -1, hot = -1;
};
CareerTabPress pressCareerTabs(bool stories, bool covered);
void drawCareerTabs(ImDrawList* dl, const ImGuiRaylibBackend& gui, bool stories, int hot);

} // namespace snooker::ui
