#include "app/ui/home_model.hpp"

#include <algorithm>

namespace snooker::ui {

namespace {

constexpr std::array<int, 4> kLengths{1, 3, 5, 9};
constexpr std::array<int, 4> kTargets{20, 30, 50, 100};

int wrap(int i, int n) { return ((i % n) + n) % n; }

int opponentIndex(const StartChoice& c) {
    if (c.play == PlayMode::Local2Player) return 0;
    if (c.play == PlayMode::FreePractice) return 4;
    return 1 + static_cast<int>(c.ai);
}

int stepIndex(const std::array<int, 4>& steps, int value) {
    int i = 0;
    while (i + 1 < static_cast<int>(steps.size()) && steps[static_cast<std::size_t>(i)] < value) ++i;
    return i;
}

bool toPoints(const StartChoice& c) { return playedMode(c) == GameRulesetType::ChineseNineBall; }

} // namespace

GameRulesetType playedMode(const StartChoice& c) {
    return c.mode == GameRulesetType::NineBall && c.chineseNine ? GameRulesetType::ChineseNineBall : c.mode;
}

std::vector<int> homeTiles(const StartChoice& c) {
    if (c.mode == GameRulesetType::NineBall) return {kRulesTile, 0, 1, 2, 3};
    return {0, 1, 2, 3};
}

float uiScale(float width, float height) { return std::clamp(std::min(height / 900.0f, width / 1400.0f), 0.72f, 1.8f); }

HomeLayout homeLayout(float width, float height, float scale, const std::array<float, 3>& grow, int tiles) {
    HomeLayout l{};
    const float s = scale;
    const float barH = std::min(200.0f * s, height * 0.3f);
    l.bar = {0.0f, height - barH, width, barH};

    const float total = grow[0] + grow[1] + grow[2];
    float x = 0.0f;
    for (std::size_t i = 0; i < 3; ++i) {
        const float w = width * grow[i] / total;
        l.columns[i] = {x, 0.0f, w, l.bar.y};
        x += w;
    }
    l.ball = std::min(470.0f * s, l.bar.y * 0.67f);

    const float pad = 44.0f * s, gap = 16.0f * s;
    const float playW = std::min(260.0f * s, width * 0.19f), careerW = std::min(250.0f * s, width * 0.18f);
    const float playH = std::min(124.0f * s, barH * 0.7f);
    l.play = {width - pad - playW, l.bar.y + (barH - playH) * 0.5f, playW, playH};
    l.career = {l.play.x - gap - careerW, l.play.y, careerW, playH};
    const float tileH = std::min(112.0f * s, barH * 0.62f);
    const float tileW = (l.career.x - pad - gap * static_cast<float>(tiles)) / static_cast<float>(tiles);
    for (int i = 0; i < tiles; ++i)
        l.tiles.push_back({pad + (tileW + gap) * static_cast<float>(i), l.bar.y + (barH - tileH) * 0.5f, tileW, tileH});
    return l;
}

const char* modeBlurb(GameRulesetType mode) {
    switch (mode) {
        case GameRulesetType::Heyball: return "Solids or stripes, then call the 8";
        case GameRulesetType::NineBall: return "Lowest ball first, 9 to win";
        case GameRulesetType::Snooker: return "Reds, then colours";
        case GameRulesetType::ChineseNineBall: return "Break and clear for 10 points";
    }
    return "";
}

HomeOption homeOption(const StartChoice& c, int tile) {
    const bool practice = c.play == PlayMode::FreePractice;
    switch (tile) {
        case 0: {
            const std::array<const char*, 5> v{"2 players", "Easy AI", "Medium AI", "Pro AI", "Practice"};
            const int i = opponentIndex(c);
            return {"Opponent", v[static_cast<std::size_t>(i)], i, static_cast<int>(v.size()), true};
        }
        case 1: {
            if (practice) return {"Match", "Free play", 0, 1, false};
            if (toPoints(c))
                return {"Match", "First to " + std::to_string(c.target), stepIndex(kTargets, c.target),
                        static_cast<int>(kTargets.size()), true};
            return {"Match", c.bestOf <= 1 ? "1 frame" : "Best of " + std::to_string(c.bestOf), stepIndex(kLengths, c.bestOf),
                    static_cast<int>(kLengths.size()), true};
        }
        case 2: {
            // Corner opening for pool balls; snooker's pockets scale down with its smaller balls
            const std::array<const char*, 3> mm{"85 mm", "100 mm", "114 mm"};
            const int i = static_cast<int>(c.pockets);
            std::string label = "Pockets";
            if (c.mode != GameRulesetType::Snooker) label += std::string(", ") + mm[static_cast<std::size_t>(i)];
            return {label, pocketSizeName(c.pockets), i, static_cast<int>(mm.size()), true};
        }
        case 3: {
            if (c.mode == GameRulesetType::Snooker) {
                const bool full = c.table == TableSizeOption::WPBSA_12ft;
                return {"Table", full ? "12-ft" : "9-ft", full ? 1 : 0, 2, true};
            }
            if (practice) return {"Shot clock", "Off", 0, 1, false};
            return {"Shot clock", c.shotClock ? "45 s" : "Off", c.shotClock ? 1 : 0, 2, true};
        }
        case kRulesTile: return {"Rules", c.chineseNine ? "Chinese" : "American", c.chineseNine ? 1 : 0, 2, true};
        default: return {};
    }
}

void stepHomeOption(StartChoice& c, int tile, int dir) {
    const HomeOption o = homeOption(c, tile);
    if (!o.enabled || o.count <= 0) return;
    const int i = wrap(o.index + dir, o.count);
    switch (tile) {
        case 0:
            c.play = i == 0 ? PlayMode::Local2Player : (i == 4 ? PlayMode::FreePractice : PlayMode::VsAI);
            if (c.play == PlayMode::VsAI) c.ai = static_cast<AIDifficulty>(i - 1);
            break;
        case 1:
            if (toPoints(c)) c.target = kTargets[static_cast<std::size_t>(i)];
            else c.bestOf = kLengths[static_cast<std::size_t>(i)];
            break;
        case kRulesTile: c.chineseNine = i == 1; break;
        case 2: c.pockets = static_cast<PocketSize>(i); break;
        case 3:
            if (c.mode == GameRulesetType::Snooker) c.table = i == 1 ? TableSizeOption::WPBSA_12ft : TableSizeOption::JoyQ8_9ft;
            else c.shotClock = i == 1;
            break;
        default: break;
    }
}

void stepHomeMode(StartChoice& c, int dir) {
    int i = 0;
    while (kHomeModes[static_cast<std::size_t>(i)] != c.mode) ++i;
    c.mode = kHomeModes[static_cast<std::size_t>(wrap(i + dir, 3))];
}

} // namespace snooker::ui
