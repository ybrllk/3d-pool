#include "app/ui/career_model.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace career;

CareerLayout careerLayout(float width, float height, float scale, const std::array<float, kStages>& grow) {
    CareerLayout l{};
    const float s = scale;
    const float barH = std::min(200.0f * s, height * 0.3f);
    l.bar = {0.0f, height - barH, width, barH};
    l.headingY = 160.0f * s;

    float total = 0.0f;
    for (const float g : grow) total += g;
    const float top = l.headingY + 50.0f * s, gap = 6.0f * s;
    const float rowH = std::min(92.0f * s, (l.bar.y - 20.0f * s - top) / static_cast<float>(kRivalsPerStage) - gap);
    float x = 0.0f;
    for (std::size_t i = 0; i < l.columns.size(); ++i) {
        const float w = width * grow[i] / total;
        l.columns[i] = {x, 0.0f, w, l.bar.y};
        for (std::size_t k = 0; k < l.rows[i].size(); ++k)
            l.rows[i][k] = {x + 24.0f * s, top + (rowH + gap) * static_cast<float>(k), w - 48.0f * s, rowH};
        x += w;
    }

    const float pad = 44.0f * s, tileGap = 12.0f * s;
    const float playW = std::min(290.0f * s, width * 0.21f), playH = std::min(124.0f * s, barH * 0.7f);
    l.play = {width - pad - playW, l.bar.y + (barH - playH) * 0.5f, playW, playH};
    const std::array<float, 3> tileW{214.0f * s, 158.0f * s, 146.0f * s}; // "Chinese 8-Ball" needs the room
    const float tileH = std::min(112.0f * s, barH * 0.62f);
    float right = l.play.x - 24.0f * s;
    for (std::size_t i = l.facts.size(); i-- > 0;) {
        l.facts[i] = {right - tileW[i], l.bar.y + (barH - tileH) * 0.5f, tileW[i], tileH};
        right -= tileW[i] + tileGap;
    }
    l.about = {pad, l.bar.y, l.facts[0].x - 24.0f * s - pad, barH};
    return l;
}

int careerStart(const Progress& p) { return std::min(p.nextRival(), kRivals - 1); }

int stepRival(int rival, int dir) { return std::clamp(rival + dir, 0, kRivals - 1); }

int stepStage(int rival, int dir) {
    const int stage = std::clamp(stageOf(rival) + dir, 0, kStages - 1);
    return stage * kRivalsPerStage + rival % kRivalsPerStage;
}

std::string matchLengthText(int bestOf) { return bestOf <= 1 ? "1 frame" : "Best of " + std::to_string(bestOf); }

CareerFigures careerFigures(const Progress& p) {
    return {std::to_string(p.stars()) + " of " + std::to_string(3 * kRivals),
            std::to_string(p.matchesWon()) + " of " + std::to_string(p.matchesPlayed()), std::to_string(p.bestRun),
            std::to_string(static_cast<int>(std::lround(100.0 * p.potRate()))) + "%"};
}

std::string resultHeadline(const CareerResult& r) {
    if (!r.outcome.won) return "Not this time";
    return r.outcome.stageCleared ? "Stage cleared" : "You win";
}

std::string resultNews(const CareerResult& r) {
    const auto& list = rivals();
    if (!r.outcome.won) return "You can try again straight away.";
    if (r.outcome.stageCleared && r.outcome.unlockedRival < 0) return "You are the champion.";
    if (r.outcome.stageCleared) return std::string(stageName(stageOf(r.outcome.unlockedRival))) + " is open.";
    if (r.outcome.unlockedRival >= 0)
        return std::string("Next: ") + list[static_cast<std::size_t>(r.outcome.unlockedRival)].name + ".";
    if (r.outcome.starsNow > r.outcome.starsBefore) return "A new star.";
    return "Beaten again.";
}

} // namespace snooker::ui
