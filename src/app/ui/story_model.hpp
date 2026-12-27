#pragma once

// Raylib/ImGui-free half of the stories' screens: what they say and where everything goes.

#include "app/story/telling.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/training_model.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

// ------------------------------------------------------------------------------------------- what they say
// What is special about a match, worded from what will happen in it: "20 seconds a shot".
std::vector<std::string> storySpecials(const story::Chapter& chapter, const story::Option& option, int bout);
std::string storySpecialLine(const story::Chapter& chapter, const story::Option& option, int bout); // In one line; never empty
// "Best of 3", "First to 30", "Five tries".
std::string storyLength(const story::Chapter& chapter, const story::Bout* bout);
std::string storyGame(const story::Chapter& chapter, const story::Bout* bout);
std::array<std::string, 3> storyGoals(const story::Chapter& chapter); // Of the three stars
std::string storyHero(const story::Story& s, const story::Bout* bout); // As the scoreboard has it

// The bar under the path, about the marked chapter.
struct StoryFacts {
    std::string title, line;
    std::array<std::array<std::string, 2>, 3> facts; // Game, match, against
};
StoryFacts storyFacts(int story, int chapter);

// Who stands where while a line is said.
struct StoryStage {
    story::Who left = story::Who::Nobody, right = story::Who::Nobody;
    bool leftSpeaks = false, rightSpeaks = false;
};
StoryStage storyStage(const story::Story& s, const std::vector<story::Line>& lines, int line);

// The card before a match.
struct StoryCard {
    std::string above, title;       // "Chapter 5", "City Cup"
    std::vector<std::string> lines; // What is special
    std::string from;               // "Wen Qiao 0 - 2 Ruby Vance"
    std::string length;
    bool pays = false;              // Its Chalk is still to be had
    bool goesOn = false;            // The match was left in the middle
};
StoryCard storyCard(const story::Telling& t, const story::Progress& progress, const moments::SavedMatch* kept);

// The pop-up after a story match.
struct StoryResult {
    int story = 0;
    bool won = false;     // This match
    bool chapter = false; // And its chapter with it
    std::string headline, against, score, news;
    std::array<std::string, 3> goals;
    std::array<bool, 3> got{};
    bool mayEase = false, mayGoOn = false;
};
StoryResult storyResult(const story::At& at, const story::Progress& progress, const story::News& news, bool won);
TrainingCard soloCard(const story::Solo& solo); // Beside the table while the hero is alone at it

// ------------------------------------------------------------------------------------------- where it goes
inline constexpr float kHeroWide = 3.0f; // The open hero's column against the others' 1.0
// Along the top of both halves of the career.
struct CareerTabs {
    UiRect title, ladder, stories, home;
};
CareerTabs careerTabs(float width, float scale);

struct StoriesLayout {
    std::vector<UiRect> columns, people; // A hero stands on the lower edge
    UiRect name, who, pitch, go, about;  // Of the open one
};
StoriesLayout storiesLayout(float width, float height, float scale, const std::vector<float>& grow);

struct StoryPathLayout {
    UiRect title, who, back, person;
    std::array<UiRect, story::kChapters> balls{}, names{}, stars{};
    UiRect bar, about, goals, again, play;
    std::array<UiRect, 3> facts{};
};
StoryPathLayout storyPathLayout(float width, float height, float scale, bool again);

struct SceneLayout {
    UiRect stage, left, right, box; // The box is the band along the bottom
    UiRect bubble, name, words, hint, count, back;
    UiRect above, chapter;    // Which chapter this is
    UiRect title, options[2]; // At a choice
};
SceneLayout sceneLayout(float width, float height, float scale);
inline constexpr float kSceneWords = 29.0f; // Their size at scale 1

struct StoryCardLayout {
    UiRect panel, head, words, from, pays, play, back;
};
StoryCardLayout storyCardLayout(float width, float height, float scale, int lines);

struct StoryEndLayout {
    UiRect person, above, title, card, prize, bar, other, all;
};
StoryEndLayout storyEndLayout(float width, float height, float scale);

} // namespace snooker::ui
