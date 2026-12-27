#include "app/ui/home_model.hpp"

#include "app/career/rivals.hpp"
#include "app/rank/rank.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::ui {

using text::tr;
using text::trf;

namespace {

constexpr std::array<int, 4> kLengths{1, 3, 5, 9};
constexpr std::array<int, 4> kTargets{20, 30, 50, 100};

int wrap(int i, int n) { return ((i % n) + n) % n; }

int opponentIndex(const StartChoice& c) {
    if (c.play == PlayMode::Local2Player) return 0;
    if (c.play == PlayMode::FreePractice) return 5;
    if (c.ranked) return 4;
    return 1 + static_cast<int>(c.ai);
}

int stepIndex(const std::array<int, 4>& steps, int value) {
    int i = 0;
    while (i + 1 < static_cast<int>(steps.size()) && steps[static_cast<std::size_t>(i)] < value) ++i;
    return i;
}

bool ranked(const StartChoice& c) { return c.ranked && c.play == PlayMode::VsAI; }

bool toPoints(const StartChoice& c) { return playedMode(c) == GameRulesetType::ChineseNineBall; }

} // namespace

GameRulesetType playedMode(const StartChoice& c) {
    return c.mode == GameRulesetType::NineBall && c.chineseNine ? GameRulesetType::ChineseNineBall : c.mode;
}

MatchConfig matchConfig(const StartChoice& c, uint64_t seed) {
    if (ranked(c)) return rank::matchFor(playedMode(c), c.table, 0, seed);
    MatchConfig cfg{};
    cfg.ruleset = playedMode(c);
    cfg.targetPoints = c.target;
    cfg.playMode = c.play;
    cfg.aiDifficulty = c.ai;
    cfg.tableSize = c.mode == GameRulesetType::Snooker ? c.table : TableSizeOption::JoyQ8_9ft;
    cfg.pockets = c.pockets;
    cfg.rngSeed = seed;
    cfg.bestOfFrames = c.play == PlayMode::FreePractice ? 1 : c.bestOf;
    cfg.shotClockEnabled = c.shotClock && c.mode != GameRulesetType::Snooker && c.play != PlayMode::FreePractice;
    return cfg;
}

StartChoice choiceOf(const moments::SavedMatch& match, StartChoice c) {
    if (match.rival >= 0) return c;
    const MatchConfig& m = match.config;
    c.chineseNine = m.ruleset == GameRulesetType::ChineseNineBall || (m.ruleset != GameRulesetType::NineBall && c.chineseNine);
    c.mode = m.ruleset == GameRulesetType::ChineseNineBall ? GameRulesetType::NineBall : m.ruleset;
    c.play = m.playMode;
    c.ranked = false;
    c.ai = m.aiDifficulty;
    if (c.mode == GameRulesetType::Snooker) c.table = m.tableSize;
    else c.shotClock = m.shotClockEnabled;
    c.pockets = m.pockets;
    if (m.ruleset == GameRulesetType::ChineseNineBall) c.target = m.targetPoints;
    else c.bestOf = m.bestOfFrames;
    return c;
}

HomeCard homeCard(bool newHere, const moments::SavedMatch* unfinished, GameRulesetType chosen) {
    HomeCard card{};
    if (!unfinished) {
        if (newHere && chosen == GameRulesetType::Heyball) card.kind = HomeCard::Kind::NewHere; // Its lessons are 8-ball
        return card;
    }
    card.kind = HomeCard::Kind::Unfinished;
    const MatchConfig& m = unfinished->config;
    const RulesState& r = unfinished->at.now.rules;
    const std::string who = unfinished->rival >= 0 ? tr(career::rivals()[static_cast<std::size_t>(unfinished->rival)].name)
                                                   : homeOption(choiceOf(*unfinished, {}), 0).value;
    card.game = std::string(text::modeName(m.ruleset)) + " · " + who;
    const auto pair = [](int a, int b) { return std::to_string(a) + " - " + std::to_string(b); };
    if (m.ruleset == GameRulesetType::ChineseNineBall) {
        card.score = pair(unfinished->at.pointsBefore[0] + r.rackPoints[0], unfinished->at.pointsBefore[1] + r.rackPoints[1]) + " · " +
                     trf("First to {0}", {std::to_string(m.targetPoints)});
        return card;
    }
    const auto& frames = unfinished->at.now.framesWon;
    const std::string points = m.ruleset == GameRulesetType::Snooker ? pair(r.snooker.scores[0], r.snooker.scores[1]) : "";
    card.score = m.bestOfFrames > 1 || points.empty() ? pair(frames[0], frames[1]) + (points.empty() ? "" : " (" + points + ")") : points;
    card.score += " · " + matchLengthText(m.bestOfFrames);
    return card;
}

int homeColumn(GameRulesetType mode) {
    for (int i = 0; i < 3; ++i)
        if (kHomeModes[static_cast<std::size_t>(i)] == mode) return i;
    return 0;
}

std::vector<int> homeTiles(const StartChoice& c) {
    if (c.mode == GameRulesetType::NineBall) return {kRulesTile, 0, 1, 2, 3};
    return {0, 1, 2, 3};
}

float uiScale(float width, float height) { return std::clamp(std::min(height / 900.0f, width / 1400.0f), 0.72f, 1.8f); }

float menuFrameTime(float frameSeconds) { return frameSeconds > 0.0f ? std::min(frameSeconds, 0.095f) : 1.0f / 60.0f; }

HomeLayout homeLayout(float width, float height, float scale, const std::array<float, 3>& grow, int tiles, int cardColumn) {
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

    const float pad = 44.0f * s, gap = 12.0f * s;
    const float roomy = std::clamp((width / s - 1400.0f) / 200.0f, 0.0f, 1.0f); // A squarer window: narrower buttons, so the tiles keep theirs
    const auto wide = [&](float least, float most) { return (least + (most - least) * roomy) * s; };
    const float playW = wide(162.0f, 198.0f), onlineW = wide(150.0f, 168.0f), careerW = onlineW, trainingW = wide(150.0f, 188.0f);
    const float playH = std::min(124.0f * s, barH * 0.7f);
    l.play = {width - pad - playW, l.bar.y + (barH - playH) * 0.5f, playW, playH};
    l.online = {l.play.x - gap - onlineW, l.play.y, onlineW, playH};
    l.career = {l.online.x - gap - careerW, l.play.y, careerW, playH};
    l.training = {l.career.x - gap - trainingW, l.play.y, trainingW, playH};
    const float tileH = std::min(112.0f * s, barH * 0.62f);
    const float tileW = (l.training.x - pad - gap * static_cast<float>(tiles)) / static_cast<float>(tiles);
    for (int i = 0; i < tiles; ++i)
        l.tiles.push_back({pad + (tileW + gap) * static_cast<float>(i), l.bar.y + (barH - tileH) * 0.5f, tileW, tileH});

    const float offerW = 350.0f * s, offerH = 218.0f * s, in = 26.0f * s;
    l.offer = {l.columns[static_cast<std::size_t>(cardColumn)].right() - 28.0f * s - offerW, l.bar.y - 20.0f * s - offerH, offerW, offerH};
    const float buttonH = 52.0f * s, y = l.offer.bottom() - 22.0f * s - buttonH;
    l.offerStart = {l.offer.x + in, y, 118.0f * s, buttonH};
    l.offerSkip = {l.offerStart.right() + gap, y, 104.0f * s, buttonH};
    return l;
}

std::string matchLengthText(int bestOf) {
    if (bestOf <= 1) return tr("1 frame");
    return trf("Best of {0}", {std::to_string(bestOf), std::to_string(bestOf / 2 + 1)});
}

const char* modeBlurb(GameRulesetType mode) {
    switch (mode) {
        case GameRulesetType::Heyball: return tr("Solids or stripes, then call the 8");
        case GameRulesetType::NineBall: return tr("Lowest ball first, 9 to win");
        case GameRulesetType::Snooker: return tr("Reds, then colours");
        case GameRulesetType::ChineseNineBall: return tr("Break and clear for 10 points");
    }
    return "";
}

HomeOption homeOption(const StartChoice& c, int tile) {
    const bool practice = c.play == PlayMode::FreePractice;
    const MatchConfig same = matchConfig(c, 0); // Ranked: the same terms for everyone
    switch (tile) {
        case 0: {
            const std::array<const char*, 6> v{tr("2 players"), tr("Easy AI"), tr("Medium AI"), tr("Pro AI"), tr("Ranked"), tr("Practice")};
            const int i = opponentIndex(c);
            return {ranked(c) ? tr("Against the computer") : tr("Opponent"), v[static_cast<std::size_t>(i)], i, static_cast<int>(v.size()), true};
        }
        case 1: {
            if (practice) return {tr("Match"), tr("Free play"), 0, 1, false};
            if (ranked(c)) return {tr("Match"), toPoints(c) ? trf("First to {0}", {std::to_string(same.targetPoints)}) : matchLengthText(same.bestOfFrames), 0, 1, false};
            if (toPoints(c))
                return {tr("Match"), trf("First to {0}", {std::to_string(c.target)}), stepIndex(kTargets, c.target),
                        static_cast<int>(kTargets.size()), true};
            return {tr("Match"), matchLengthText(c.bestOf), stepIndex(kLengths, c.bestOf),
                    static_cast<int>(kLengths.size()), true};
        }
        case 2: {
            // Corner opening for pool balls; snooker's pockets scale down with its smaller balls
            const std::array<const char*, 3> mm{"85", "100", "114"};
            const int i = static_cast<int>(ranked(c) ? same.pockets : c.pockets);
            const bool narrow = c.mode == GameRulesetType::NineBall; // Its fifth tile leaves no room for the size
            const std::string label = narrow || c.mode == GameRulesetType::Snooker ? tr("Pockets") : trf("Pockets, {0} mm", {mm[static_cast<std::size_t>(i)]});
            return {label, text::pocketsName(static_cast<PocketSize>(i)), i, static_cast<int>(mm.size()), !ranked(c)};
        }
        case 3: {
            if (c.mode == GameRulesetType::Snooker) {
                const bool full = c.table == TableSizeOption::WPBSA_12ft;
                return {tr("Table"), full ? tr("12-ft") : tr("9-ft"), full ? 1 : 0, 2, true};
            }
            if (practice || ranked(c)) return {tr("Shot clock"), tr("Off"), 0, 1, false};
            return {tr("Shot clock"), c.shotClock ? trf("{0} s", {"45"}) : tr("Off"), c.shotClock ? 1 : 0, 2, true};
        }
        case kRulesTile: return {tr("Rules"), c.chineseNine ? tr("Chinese") : tr("American"), c.chineseNine ? 1 : 0, 2, true};
        default: return {};
    }
}

void stepHomeOption(StartChoice& c, int tile, int dir) {
    const HomeOption o = homeOption(c, tile);
    if (!o.enabled || o.count <= 0) return;
    const int i = wrap(o.index + dir, o.count);
    switch (tile) {
        case 0:
            c.play = i == 0 ? PlayMode::Local2Player : (i == 5 ? PlayMode::FreePractice : PlayMode::VsAI);
            c.ranked = i == 4;
            if (c.play == PlayMode::VsAI && !c.ranked) c.ai = static_cast<AIDifficulty>(i - 1);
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

int stepHomeFocus(int focus, int down, int tiles, bool card) {
    if (down == 0) return focus;
    const int top = card ? kFocusOfferStart : kFocusGames;
    if (focus == kFocusNone) return top; // The first press only shows where it is
    if (focus <= kFocusOfferSkip) return down > 0 ? kFocusGames : kFocusControls;
    if (focus < kFocusNone) return down > 0 ? top : focus;
    if (focus == kFocusGames && down < 0) return card ? kFocusOfferStart : kFocusControls;
    return std::clamp(focus + down, 0, tiles + 4);
}

int stepHomeChip(int focus, int right, int cardButtons) {
    if (focus <= kFocusOfferSkip) return std::clamp(focus + right, kFocusOfferStart, kFocusOfferStart + cardButtons - 1);
    return std::clamp(focus + right, kFocusLanguage, kFocusQuit);
}

} // namespace snooker::ui
