#pragma once

// Raylib/ImGui-free half of Training: the words, the screen's layout and marker, the card over the
// table and the result pop-up.

#include "app/training/flow.hpp"
#include "app/training/progress.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/pad_symbols.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

const char* exerciseName(int id);
// What to do, for the list and over the table. Names the keys, or the controller's buttons.
std::string exerciseText(int id, const Pad& pad = {});
// 1..7 for a lesson, 1..12 for a drill
constexpr int exerciseNumber(int id) { return training::isLesson(id) ? id + 1 : id - training::kLessons + 1; }

// Four groups of three drills
inline constexpr int kDrillGroups = 4, kGroupDrills = 3;
const char* drillGroupName(int group);

// The lessons in a column on the left, the drills beside it, and a bar about the chosen one.
struct TrainingLayout {
    UiRect side; // Behind the lessons
    std::array<UiRect, training::kLessons> lessons{};
    std::array<UiRect, training::kDrills> drills{}; // Ball, name and stars
    std::array<UiRect, kDrillGroups> groups{};      // The line of each group's name
    float ball = 0.0f;                              // Radius
    UiRect bar;
    UiRect about;
    UiRect start;
};
TrainingLayout trainingLayout(float width, float height, float scale);

// Arrow keys and controller: the lessons are a column, the drills two rows of six right of it.
int stepTraining(int id, int right, int down);
// Where the screen opens: the first lesson not done, else the first drill without all its stars.
int trainingOpensAt(const training::Progress& p);
// The next of the same kind, or -1 after the last.
int nextExercise(int id);

std::string bestText(int id, int best); // "Best: 4 of 5"; "" before the first point

// Over the table, in place of the score bar.
struct TrainingCard {
    bool lesson = false;
    int number = 1;
    std::string counter;    // "Lesson 3 of 7"
    std::string title, text;
    enum class Dot { Left, Good, Miss };
    std::vector<Dot> tries; // Drills with a set number of shots
    std::string run;        // ... and the others: "2 of 5"
    bool snooker = false;   // Shows the ball on
    std::optional<Vec2> tip; // Lessons in spin: where to put the tip, in ball radii
    std::string tipKeys;
    std::string skip;        // The button under a lesson's card, "" for none
};
TrainingCard trainingCard(const training::Flow& flow, const Pad& pad);

struct TrainingResult {
    int id = 0;
    int score = 0;
    int best = 0; // As it stands now
    bool news = false; // A new best, or a lesson done for the first time
};
std::string resultScore(const TrainingResult& r); // "4 of 5"
std::string resultLine(const TrainingResult& r);

} // namespace snooker::ui
