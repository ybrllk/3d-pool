#include "app/ui/hud_layout.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace snooker::ui {

namespace {

std::string ballOnPart(const std::string& ballOn) {
    if (ballOn.empty() || ballOn == "-") return {};
    if (ballOn == "Break" || ballOn == "Open table" || ballOn == "Free ball") return ballOn;
    const std::string lowest = "Lowest: ";
    if (ballOn.rfind(lowest, 0) == 0) return "On the " + ballOn.substr(lowest.size());
    std::string on = ballOn; // "Solids" reads as "On solids"
    on[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(on[0])));
    return "On " + on;
}

} // namespace

std::string matchHeader(GameRulesetType mode, PlayMode play, int bestOf, const std::string& ballOn, int target) {
    std::string s = rulesetDisplayName(mode);
    if (play == PlayMode::FreePractice) s += "  ·  Practice";
    else if (target > 0) s += "  ·  First to " + std::to_string(target);
    else if (bestOf <= 1) s += "  ·  Single frame";
    else s += "  ·  Best of " + std::to_string(bestOf);
    const std::string on = ballOnPart(ballOn);
    if (!on.empty()) s += "  ·  " + on;
    return s;
}

std::string snookerLine(int currentBreak, int pointsRemaining) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Break %d  ·  %d remaining", currentBreak, pointsRemaining);
    return buf;
}

std::string calledPocketLine(const std::string& pocketName, bool canChange) {
    std::string s = "8-ball called: " + pocketName;
    if (canChange) s += "  ·  Q to change";
    return s;
}

FramePips framePips(PlayMode play, int bestOf, int framesWon) {
    if (play == PlayMode::FreePractice || bestOf <= 1) return {};
    FramePips p;
    p.total = bestOf / 2 + 1;
    p.filled = std::clamp(framesWon, 0, p.total);
    return p;
}

std::string strokeHint(bool pushThrough, bool cursorLocked) {
    std::string s = pushThrough ? "Hold the left button, pull back, push through" : "Hold the left button, pull back, release";
    if (cursorLocked) s += "  ·  Alt: cursor";
    s += "  ·  H: controls";
    return s;
}

void HintFader::update(int shotsTaken, double dt) {
    if (shotsTaken < kShots) {
        alpha_ = 1.0;
        return;
    }
    alpha_ = std::max(0.0, alpha_ - std::max(dt, 0.0) / kFade);
}

void BannerFader::update(const std::string& text, bool showable, double dt) {
    if (text != text_) {
        text_ = text;
        age_ = 0.0;
    }
    if (showable) age_ += std::max(dt, 0.0);
}

float BannerFader::alpha() const {
    if (text_.empty()) return 0.0f;
    if (age_ <= kHold) return 1.0f;
    return static_cast<float>(std::clamp(1.0 - (age_ - kHold) / kFade, 0.0, 1.0));
}

int powerBand(double power) {
    if (power > 0.85) return 2;
    if (power > 0.55) return 1;
    return 0;
}

ScoreBarLayout scoreBarLayout(float displayW, float scale, int players, bool disc) {
    ScoreBarLayout l{};
    const float s = scale;
    const float h = 100.0f * s, y = 30.0f * s;
    l.discR = disc ? 62.0f * s : 0.0f;
    const float gap = disc ? 2.0f * (l.discR + 18.0f * s) : 28.0f * s;
    // Leave the top right corner to the menu button, and the same on the left so the bar is centred
    const float room = (displayW - 2.0f * 124.0f * s - gap) * 0.5f;
    const float w = std::clamp(room, 240.0f * s, 520.0f * s);
    l.discX = displayW * 0.5f;
    if (players < 2) {
        l.pill[0] = {displayW * 0.5f - w * 0.5f, y, w, h};
        l.discR = 0.0f;
    } else {
        l.pill[0] = {displayW * 0.5f - gap * 0.5f - w, y, w, h};
        l.pill[1] = {displayW * 0.5f + gap * 0.5f, y, w, h};
    }
    l.bottom = y + h + 24.0f * s;
    return l;
}

HudInsets hudInsets(float displayW, float displayH) {
    const float s = uiScale(displayW, displayH);
    const float top = scoreBarLayout(displayW, s, 2, true).bottom + (ScoreBarLayout::kInfoHeight + 10.0f) * s;
    const float right = (kGaugeSize + kGaugeEdge + 14.0f) * s;
    const float side = 24.0f * s;
    const float bottom = 80.0f * s; // The control hint and the power number
    return {side / displayW, top / displayH, right / displayW, bottom / displayH};
}

float promptTop(const ScoreBarLayout& bar, float scale, bool overhead) {
    return overhead ? bar.bottom : bar.bottom + (ScoreBarLayout::kInfoHeight + 16.0f) * scale;
}

float trayBallDiameter(int balls, float scale) { return (balls <= 4 ? 36.0f : 29.0f) * scale; }

int pillScore(GameRulesetType mode, PlayMode play, int points, int framesWon) {
    return mode == GameRulesetType::Snooker || mode == GameRulesetType::ChineseNineBall || play == PlayMode::FreePractice ? points : framesWon;
}

std::string foulCountTag(int fouls) { return fouls > 0 ? std::to_string(fouls) + " OF 3 FOULS" : ""; }

RackResultText rackResultText(RackResult r) {
    switch (r) {
        case RackResult::BigGold: return {"大金", "Big Gold"};
        case RackResult::SmallGold: return {"小金", "Small Gold"};
        case RackResult::Win: return {"普胜", "Win"};
        case RackResult::ThreeFouls: return {nullptr, "Three fouls"};
        case RackResult::Conceded: return {nullptr, "Conceded"};
        case RackResult::None: break;
    }
    return {};
}

std::string breakChoiceLabel(BreakChoice c, const std::string& breaker) {
    const std::string s = breaker == "You" ? "" : "s"; // "You play on", "Player 1 plays on"
    switch (c) {
        case BreakChoice::Play: return "I play on";
        case BreakChoice::MakeBreakerPlay: return breaker + " play" + s + " on";
        case BreakChoice::Rebreak: return "I break again";
        case BreakChoice::MakeBreakerRebreak: return breaker + " break" + s + " again";
    }
    return {};
}

std::string weakBreakReason(int crossings) {
    return (crossings > 0 ? "Only " + std::to_string(crossings) : std::string("None")) + " of the 3 needed.";
}

std::string foulPointsText(int points, const std::string& to) {
    std::string name = to;
    if (name == "You") name = "you";
    return std::to_string(points) + (points == 1 ? " point to " : " points to ") + name;
}

SnookerBallOn snookerBallOn(const std::string& ballOn) {
    if (ballOn == "Free ball") return {BallOnDisc::FreeBall, BallColor::Red};
    if (ballOn == "Colour") return {BallOnDisc::AnyColour, BallColor::Red};
    for (const BallColor c : {BallColor::Red, BallColor::Yellow, BallColor::Green, BallColor::Brown, BallColor::Blue,
                              BallColor::Pink, BallColor::Black})
        if (ballOn == ballColorName(c)) return {BallOnDisc::One, c};
    return {};
}

} // namespace snooker::ui
