#include "app/ui/hud_layout.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace snooker::ui {

namespace {

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string ballOnPart(const std::string& ballOn) {
    if (ballOn.empty() || ballOn == "-") return {};
    if (ballOn == "Break" || ballOn == "Open table") return ballOn;
    const std::string lowest = "Lowest: ";
    if (ballOn.rfind(lowest, 0) == 0) return "On the " + ballOn.substr(lowest.size());
    return "On " + ballOn;
}

} // namespace

std::string matchHeader(GameRulesetType mode, PlayMode play, int bestOf, const std::string& ballOn) {
    std::string s = rulesetDisplayName(mode);
    if (play == PlayMode::FreePractice) s += "  ·  Practice";
    else if (bestOf <= 1) s += "  ·  Single frame";
    else s += "  ·  Best of " + std::to_string(bestOf);
    const std::string on = ballOnPart(ballOn);
    if (!on.empty()) s += "  ·  " + on;
    return upper(s);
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

StartMenuLayout startMenuLayout(float displayW, float displayH, float scale) {
    StartMenuLayout l{};
    const float s = scale;
    l.width = std::min(460.0f * s, displayW * 0.42f);
    l.x = std::max(40.0f * s, displayW * 0.05f);
    l.titleH = 104.0f * s;
    l.cardH = 84.0f * s;
    l.gap = 12.0f * s;
    l.rowH = 62.0f * s;
    l.playH = 62.0f * s;
    l.footerH = 36.0f * s;
    if (l.height() > displayH * 0.92f) { // Short window: slimmer cards and title
        l.compact = true;
        l.cardH = 62.0f * s;
        l.titleH = 80.0f * s;
        l.rowH = 56.0f * s;
        l.playH = 52.0f * s;
        l.gap = 8.0f * s;
    }
    l.y = std::max(24.0f * s, (displayH - l.height()) * 0.5f);
    return l;
}

const char* modeBlurb(GameRulesetType mode) {
    switch (mode) {
        case GameRulesetType::Heyball: return "Solids or stripes  ·  call the 8  ·  flukes count";
        case GameRulesetType::NineBall: return "Lowest ball first  ·  push-out  ·  three-foul rule";
        case GameRulesetType::Snooker: return "22 balls  ·  free ball  ·  9-ft or 12-ft table";
    }
    return "";
}

} // namespace snooker::ui
