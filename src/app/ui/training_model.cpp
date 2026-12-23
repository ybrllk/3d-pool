#include "app/ui/training_model.hpp"

#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::ui {

using namespace training;
using text::tr;
using text::trf;

namespace {

constexpr std::array<text::Key, kExercises> kNames{
    "Aim and power", "Stop the white", "Bring it back", "Follow through", "Side spin", "The safe circle", "Jump shots",
    "Straight", "Angles", "Long pots", "Stay put", "Into the circle", "Off a cushion", "The break", "Run three", "Run five",
    "Run seven", "Line-up", "The colours"};
constexpr std::array<text::Key, kExercises> kTexts{
    "Turn the aim until the blue's line runs into the pocket, then play the shot. It does not need to be hard.",
    "Hit the white a little below its centre and pot the blue. The white stops where the blue was.",
    "Hit the white well below its centre and pot the blue. The white rolls back to you.",
    "Hit the white above its centre, gently, and pot the blue. The white rolls on after it, into the circle.",
    "Hit the white right of its centre and send it gently up the table. It comes off the cushion to the right.",
    "The green circle is where the tip holds. It shrinks as you pull back. Stay inside it, low, and pot the blue with a firm shot.",
    "Raise the cue with {0} to about 40° and hit firmly. The white jumps the black and hits the yellow.",
    "Pot the ball. All five shots are dead straight.",
    "Pot the ball, from five different angles.",
    "Pot the ball from far away.",
    "Pot the ball and stop the white in the circle.",
    "Pot the ball and leave the white in the circle.",
    "Pot the ball and bring the white off a cushion into the circle.",
    "Break and pot a ball. The white must stay on the table.",
    "Clear all {0} balls without a miss, in any order.",
    "Clear all {0} balls without a miss, in any order.",
    "Clear all {0} balls without a miss, in any order.",
    "Pot a red, then a colour, then a red again, until you miss.",
    "Pot the six colours in order, from yellow to black."};
constexpr std::array<text::Key, kDrillGroups> kGroups{"Potting", "Position", "Break and clear", "Long runs"};
constexpr int kDrillColumns = kDrills / 2;

std::size_t at(int id) { return static_cast<std::size_t>(std::clamp(id, 0, kExercises - 1)); }
std::string ofMost(int id, int n) { return trf("{0} of {1}", {std::to_string(n), std::to_string(exercise(id).most)}); }

} // namespace

const char* exerciseName(int id) { return tr(kNames[at(id)]); }

std::string exerciseText(int id, const Pad& pad) {
    const bool jump = exercise(id).goal.target;
    const std::string value = jump ? (pad ? padText(PadSymbol::DpadUpDown, *pad) : std::string(tr("the Up key"))) : std::to_string(exercise(id).most);
    return trf(kTexts[at(id)], {value});
}

const char* drillGroupName(int group) { return tr(kGroups[static_cast<std::size_t>(std::clamp(group, 0, kDrillGroups - 1))]); }

TrainingLayout trainingLayout(float width, float height, float s) {
    TrainingLayout l{};
    const float barH = std::min(180.0f * s, height * 0.26f);
    l.side = {0.0f, 0.0f, std::min(500.0f * s, width * 0.32f), height};
    const float top = 178.0f * s, gap = 13.0f * s;
    const float rowH = std::min(86.0f * s, (height - top - 24.0f * s) / static_cast<float>(kLessons) - gap);
    for (std::size_t i = 0; i < l.lessons.size(); ++i)
        l.lessons[i] = {28.0f * s, top + (rowH + gap) * static_cast<float>(i), l.side.w - 56.0f * s, rowH};

    l.bar = {l.side.w, height - barH, width - l.side.w, barH};
    const float x0 = l.side.w + 46.0f * s, between = 40.0f * s;
    const float cell = (width - x0 - 40.0f * s - between) / static_cast<float>(kDrillColumns);
    const float first = 130.0f * s, rowStep = (l.bar.y - first) * 0.5f;
    l.ball = std::min(60.0f * s, cell * 0.42f);
    for (int i = 0; i < kDrills; ++i) {
        const int col = i % kDrillColumns, row = i / kDrillColumns, group = i / kGroupDrills;
        const float x = x0 + cell * static_cast<float>(col) + (col >= kGroupDrills ? between : 0.0f);
        const float y = first + rowStep * static_cast<float>(row);
        if (i % kGroupDrills == 0) l.groups[static_cast<std::size_t>(group)] = {x + 6.0f * s, y, cell * 3.0f, 44.0f * s};
        l.drills[static_cast<std::size_t>(i)] = {x, y + 48.0f * s, cell, l.ball * 2.0f + 100.0f * s};
    }

    const float startW = std::min(240.0f * s, l.bar.w * 0.25f), startH = std::min(120.0f * s, barH * 0.7f);
    l.start = {width - 44.0f * s - startW, l.bar.y + (barH - startH) * 0.5f, startW, startH};
    l.about = {x0, l.bar.y, l.start.x - 28.0f * s - x0, barH};
    return l;
}

int stepTraining(int id, int right, int down) {
    if (isLesson(id)) {
        if (right > 0) return kLessons + (id < (kLessons + 1) / 2 ? 0 : kDrillColumns);
        return std::clamp(id + down, 0, kLessons - 1);
    }
    int col = (id - kLessons) % kDrillColumns, row = (id - kLessons) / kDrillColumns;
    if (right < 0 && col == 0) return row == 0 ? 1 : kLessons - 2; // The lesson beside it
    col = std::clamp(col + right, 0, kDrillColumns - 1);
    row = std::clamp(row + down, 0, 1);
    return kLessons + row * kDrillColumns + col;
}

int trainingOpensAt(const Progress& p) {
    for (int id = 0; id < kLessons; ++id)
        if (!p.done[static_cast<std::size_t>(id)]) return id;
    for (int id = kLessons; id < kExercises; ++id)
        if (starsFor(id, p.bestOf(id)) < 3) return id;
    return kLessons;
}

int nextExercise(int id) {
    const int next = id + 1;
    return next < kExercises && isLesson(next) == isLesson(id) ? next : -1;
}

std::string bestText(int id, int best) {
    if (best <= 0) return {};
    return exercise(id).run ? trf("Best run {0}", {std::to_string(best)})
                            : trf("Best: {0} of {1}", {std::to_string(best), std::to_string(exercise(id).most)});
}

TrainingCard trainingCard(const Flow& flow, const Pad& pad) {
    const Session& s = flow.session();
    const Exercise& e = exercise(s.id());
    TrainingCard c{};
    c.lesson = isLesson(s.id());
    c.number = exerciseNumber(s.id());
    c.title = exerciseName(s.id());
    c.text = exerciseText(s.id(), pad);
    c.snooker = e.balls == GameRulesetType::Snooker;
    if (c.lesson) {
        c.skip = tr("Skip lesson");
        c.counter = trf("Lesson {0} of {1}", {std::to_string(c.number), std::to_string(kLessons)});
        if (e.tip.lengthSq() > 0.0) {
            c.tip = e.tip;
            c.tipKeys = trf("{0} to move it", {pad ? padText(PadSymbol::R1, *pad) + " + " + padText(PadSymbol::RightStick, *pad) : "W A S D"});
        }
    } else if (e.run) {
        c.run = ofMost(s.id(), s.score());
    } else {
        for (const bool good : s.tries()) c.tries.push_back(good ? TrainingCard::Dot::Good : TrainingCard::Dot::Miss);
        c.tries.resize(kTries, TrainingCard::Dot::Left);
    }
    return c;
}

std::string resultScore(const TrainingResult& r) { return ofMost(r.id, r.score); }

std::string resultLine(const TrainingResult& r) {
    if (isLesson(r.id)) return nextExercise(r.id) >= 0 ? tr("You have done this lesson.") : tr("That was the last lesson. The drills are next.");
    const std::string space = text::chinese() ? "" : " ";
    std::string line = r.news ? std::string(tr("New best.")) : bestText(r.id, r.best);
    if (!r.news && !line.empty()) line = text::sentence(line);
    const int stars = starsFor(r.id, r.best);
    const std::string next = stars >= 3 ? std::string(tr("All three stars."))
                                        : trf("{0} more for the next star.", {std::to_string(exercise(r.id).starsAt[static_cast<std::size_t>(stars)] - r.best)});
    return line.empty() ? next : line + space + next;
}

} // namespace snooker::ui
