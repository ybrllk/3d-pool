#pragma once

// Raylib/ImGui-free half of the career screen: where everything goes, and which rival is chosen.

#include "app/career/progress.hpp"
#include "app/ui/home_model.hpp"

#include <array>
#include <string>

namespace snooker::ui {

inline constexpr float kStageWide = 2.6f; // The open stage's column against the others' 1.0

// Four stage columns with a row per rival, over a bar about the chosen rival and PLAY.
struct CareerLayout {
    std::array<UiRect, career::kStages> columns{};
    std::array<std::array<UiRect, career::kRivalsPerStage>, career::kStages> rows{};
    UiRect bar;
    UiRect about;                  // Name, intro and star goals
    std::array<UiRect, 3> facts{}; // Game, match length, pockets
    UiRect play;
    float headingY = 0.0f; // Middle of the stage names
};
CareerLayout careerLayout(float width, float height, float scale, const std::array<float, career::kStages>& grow);

// Where the screen opens: the next rival to beat, or the last one for a champion.
int careerStart(const career::Progress& p);
// Arrow keys: up and down walk the whole ladder, left and right change stage at the same height.
int stepRival(int rival, int dir);
int stepStage(int rival, int dir);

std::string matchLengthText(int bestOf);
// "3 of 60", "57%" and so on for the figures along the top.
struct CareerFigures {
    std::string stars, won, bestRun, pots;
};
CareerFigures careerFigures(const career::Progress& p);

// The result pop-up after a career match.
struct CareerResult {
    career::MatchOutcome outcome{};
    career::RivalRecord record{}; // As it stands now
    int rival = -1;
};
std::string resultHeadline(const CareerResult& r);
std::string resultNews(const CareerResult& r); // What it opened, or a word of encouragement

} // namespace snooker::ui
