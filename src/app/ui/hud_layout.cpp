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

} // namespace snooker::ui
