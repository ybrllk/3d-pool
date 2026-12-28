#include "app/ui/hud_layout.hpp"

#include "app/input/fast_forward.hpp"
#include "app/text/match_text.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "core/miscue.hpp"

#include <cstdio>
#include <algorithm>
#include <cmath>

namespace snooker::ui {

using text::tr;
using text::trf;

std::string matchHeader(GameRulesetType mode, PlayMode play, int bestOf, const BallOn& ballOn, int target) {
    std::string s = text::modeName(mode);
    s += "  ·  ";
    if (play == PlayMode::FreePractice) s += tr("Practice");
    else if (target > 0) s += trf("First to {0}", {std::to_string(target)});
    else if (bestOf <= 1) s += tr("Single frame");
    else s += matchLengthText(bestOf);
    const std::string on = text::ballOnText(ballOn);
    if (!on.empty()) s += "  ·  " + on;
    return s;
}

std::string snookerLine(int currentBreak, int pointsRemaining) {
    return trf("Break {0}  ·  {1} remaining", {std::to_string(currentBreak), std::to_string(pointsRemaining)});
}

std::string calledPocketLine(const std::string& pocketName, bool canChange, const Pad& pad) {
    std::string s = trf("8-ball called: {0}", {pocketName});
    if (!canChange) return s;
    s += "  ·  ";
    s += pad ? trf("{0} to change", {padText(PadSymbol::X, *pad)}) : std::string(tr("Q to change"));
    return s;
}

FramePips framePips(PlayMode play, int bestOf, int framesWon) {
    if (play == PlayMode::FreePractice || bestOf <= 1) return {};
    FramePips p;
    p.total = bestOf / 2 + 1;
    p.filled = std::clamp(framesWon, 0, p.total);
    return p;
}

std::string strokeHint(bool pushThrough, bool cursorLocked, const Pad& pad) {
    if (pad) {
        const auto key = [&](PadSymbol p) { return padText(p, *pad); };
        const std::string l2 = key(PadSymbol::L2), r2 = key(PadSymbol::R2);
        std::string p = pushThrough ? trf("Hold {0} to pull back, then squeeze {1}: faster is harder", {l2, r2})
                                    : trf("Hold {0} to pull back, press {1} to shoot", {l2, r2});
        p += "  ·  " + trf("{0}: spin", {key(PadSymbol::R1) + " + " + key(PadSymbol::RightStick)});
        return p + "  ·  " + trf("{0}: menu", {key(PadSymbol::Menu)});
    }
    std::string s = pushThrough ? tr("Hold the left button, pull back, push through") : tr("Hold the left button, pull back, release");
    if (cursorLocked) s += std::string("  ·  ") + tr("Alt: cursor");
    s += std::string("  ·  ") + tr("H: controls");
    return s;
}

std::string skipHint(const Pad& pad) {
    return pad ? trf("{0}: skip the wait", {padText(PadSymbol::A, *pad)}) : tr("Space: skip the wait");
}

std::string fasterHint(bool on, const Pad& pad) {
    if (on) return trf("{0}x speed", {std::to_string(static_cast<int>(input::FastForward::kRate))});
    return trf("Hold {0}: faster", {pad ? padText(PadSymbol::A, *pad) : std::string(tr("Space"))});
}

std::string replayHint(const Pad& pad) {
    return pad ? trf("{0}: replay the last shot", {padText(PadSymbol::View, *pad)}) : tr("R: replay the last shot");
}

std::string opponentLine(const AITurn& turn, const std::string& name) {
    if (turn.pushOut) return trf("{0} calls a push-out", {name});
    if (!turn.cueOut) return trf("{0} is studying the table", {name});
    return turn.hitting ? std::string{} : trf("{0} is lining up", {name});
}

std::string cueRaisedText(bool canShoot, double elevationDeg, double minElevationDeg) {
    const bool overRail = minElevationDeg > 0.5;
    if (!canShoot || (elevationDeg < 0.5 && !overRail)) return {};
    const auto degrees = [](double v) {
        char b[16];
        std::snprintf(b, sizeof(b), "%.1f", v);
        return std::string(b);
    };
    return overRail ? trf("Cue raised {0}° (min {1}°)", {degrees(elevationDeg), degrees(minElevationDeg)})
                    : trf("Cue raised {0}°", {degrees(elevationDeg)});
}

std::string placeHint(const Pad& pad) {
    if (!pad) return tr("Ball in hand: move the mouse or arrows (Shift: fine), click to place");
    return trf("Ball in hand: move with {0} (hold {1}: fine), {2} to place",
               {padText(PadSymbol::RightStick, *pad), padText(PadSymbol::L1, *pad), padText(PadSymbol::A, *pad)});
}

std::string movingHint(Moving now, const Pad& pad) {
    const std::string take = pad ? padText(PadSymbol::A, *pad) : tr("Click"), back = pad ? padText(PadSymbol::B, *pad) : "Esc";
    switch (now) {
        case Moving::Point: return trf("Move balls: point at one  ·  {0}: done", {back});
        case Moving::Over: return trf("{0}: pick it up  ·  {1}: done", {take, back});
        case Moving::Held: return trf("{0}: put it down  ·  {1}: put it back", {take, back});
        case Moving::NoRoom: return tr("There is no room for the ball there");
        case Moving::Off: break;
    }
    return {};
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

TipRisk tipRisk(double tipX, double tipY, double safe) {
    const double r = std::hypot(tipX, tipY);
    return r > safe + 1e-9 ? TipRisk::Slips : (r > safe - 0.06 ? TipRisk::Close : TipRisk::Safe);
}

std::string miscueReason(double tipX, double tipY) {
    const bool power = std::hypot(tipX, tipY) <= kSoftTipLimit; // A softer shot would have held
    if (std::abs(tipY) >= std::abs(tipX)) {
        if (tipY < 0.0) return power ? tr("Too low for that much power") : tr("Too low on the ball");
        return power ? tr("Too high for that much power") : tr("Too high on the ball");
    }
    if (tipX < 0.0) return power ? tr("Too far left for that much power") : tr("Too far left on the ball");
    return power ? tr("Too far right for that much power") : tr("Too far right on the ball");
}

void MiscueNote::update(bool shooting, bool slipped, double tipX, double tipY, double safe, double dt) {
    if (shooting && !wasShooting_) {
        on_ = slipped;
        age_ = 0.0;
        tipX_ = tipX;
        tipY_ = tipY;
        safe_ = safe;
    } else {
        age_ += dt;
    }
    wasShooting_ = shooting;
}

float MiscueNote::alpha() const {
    return on_ ? static_cast<float>(std::clamp((kHold + kFade - age_) / kFade, 0.0, 1.0)) : 0.0f;
}

int powerBand(double power) {
    if (power > 0.85) return 2;
    if (power > 0.55) return 1;
    return 0;
}

int figuresThatFit(float room, float row, int all) {
    return std::clamp(static_cast<int>(room / row), std::min(2, all), all);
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

HudInsets hudInsets(float displayW, float displayH, bool lesson, bool question) {
    const float s = uiScale(displayW, displayH);
    const float top = lesson ? 280.0f * s : scoreBarLayout(displayW, s, 2, true).bottom + (ScoreBarLayout::kInfoHeight + 10.0f) * s;
    const float right = (question ? 24.0f : kGaugeSize + kGaugeEdge + 14.0f) * s; // No gauge beside a question
    const float side = (question ? kQuestionLeft + kQuestionWidth + 24.0f : 24.0f) * s;
    const float bottom = 80.0f * s; // The control hint and the power number
    return {side / displayW, top / displayH, right / displayW, bottom / displayH};
}

float promptTop(const ScoreBarLayout& bar, float scale, bool overhead) {
    return overhead ? bar.bottom : bar.bottom + (ScoreBarLayout::kInfoHeight + 16.0f) * scale;
}

std::pair<float, float> dialCentre(float displayW, float displayH) {
    const float in = (kGaugeEdge + kGaugeSize * 0.5f) * uiScale(displayW, displayH);
    return {displayW - in, displayH - in};
}

double aimTop(float displayW, float displayH) {
    const float s = uiScale(displayW, displayH);
    return (promptTop(scoreBarLayout(displayW, s, 2, true), s, false) + ScoreBarLayout::kPromptHeight * s) / displayH;
}

float trayBallDiameter(int balls, float scale) { return (balls <= 4 ? 36.0f : 29.0f) * scale; }

int pillScore(GameRulesetType mode, PlayMode play, int points, int framesWon) {
    return mode == GameRulesetType::Snooker || mode == GameRulesetType::ChineseNineBall || play == PlayMode::FreePractice ? points : framesWon;
}

std::string foulCountTag(int fouls) { return fouls > 0 ? trf("{0} OF 3 FOULS", {std::to_string(fouls)}) : ""; }

RackResultText rackResultText(RackResult r) {
    switch (r) {
        case RackResult::BigGold: return {text::kRackHanzi[0], tr("rack|Big Gold")};
        case RackResult::SmallGold: return {text::kRackHanzi[1], tr("rack|Small Gold")};
        case RackResult::Win: return {text::kRackHanzi[2], tr("rack|Win")};
        case RackResult::ThreeFouls: return {nullptr, tr("rack|Three fouls")};
        case RackResult::Conceded: return {nullptr, tr("rack|Conceded")};
        case RackResult::None: break;
    }
    return {};
}

std::string breakChoiceLabel(BreakChoice c, const std::string& breaker) {
    switch (c) {
        case BreakChoice::Play: return tr("I play on");
        case BreakChoice::MakeBreakerPlay: return trf("{0} plays on", {breaker});
        case BreakChoice::Rebreak: return tr("I break again");
        case BreakChoice::MakeBreakerRebreak: return trf("{0} breaks again", {breaker});
    }
    return {};
}

std::string weakBreakReason(int crossings) {
    return crossings > 0 ? trf("Only {0} of the 3 needed.", {std::to_string(crossings)}) : tr("None of the 3 needed.");
}

std::string shortBreakReason(int rails) {
    return rails > 0 ? trf("Only {0} of the 4 balls needed reached a cushion.", {std::to_string(rails)}) : tr("No ball reached a cushion, and 4 are needed.");
}

std::string foulPointsText(int points, const std::string& to) {
    std::string name = to;
    if (name == "You") name = "you";
    return points == 1 ? trf("1 point to {0}", {name}) : trf("{0} points to {1}", {std::to_string(points), name});
}

std::string winnerText(const std::string& who, WonWhat what, bool onFoulPoint) {
    if (what == WonWhat::Frame) return trf("{0} wins the frame", {who});
    if (what == WonWhat::Rack) return onFoulPoint ? trf("{0} wins the rack on a foul point", {who}) : trf("{0} wins the rack", {who});
    return onFoulPoint ? trf("{0} wins the match on a foul point", {who}) : trf("{0} wins the match", {who});
}

std::string groupAssignedText(const std::string& name, bool solids) {
    return solids ? trf("{0} is on solids", {name}) : trf("{0} is on stripes", {name});
}

} // namespace snooker::ui
