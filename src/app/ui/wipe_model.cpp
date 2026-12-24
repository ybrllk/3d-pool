#include "app/ui/wipe_model.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

Wipe::Ball wipeBall(GameRulesetType game) {
    switch (game) {
        case GameRulesetType::NineBall: return Wipe::Ball::Nine;
        case GameRulesetType::ChineseNineBall: return Wipe::Ball::GoldNine;
        case GameRulesetType::Snooker: return Wipe::Ball::Red;
        default: return Wipe::Ball::Eight;
    }
}

Wipe ballWipe(GameRulesetType game) {
    Wipe w{};
    w.kind = Wipe::Kind::Ball;
    w.ball = wipeBall(game);
    return w;
}

Wipe::Kind wipeBetween(const Shown& was, const Shown& now) {
    if (now.depth == Shown::kTable && now.match != was.match && !was.lag) return Wipe::Kind::Ball;
    if (now.screen == was.screen) return Wipe::Kind::None;
    return now.depth < was.depth ? Wipe::Kind::Close : Wipe::Kind::Open;
}

void advance(Wipe& w, double dt) {
    if (!w.on()) return;
    w.at += std::clamp(dt, 0.0, 1.0 / 30.0);
    if (w.at >= (w.kind == Wipe::Kind::Ball ? kBallWipe : kCircleWipe)) w = {};
}

BallWipe ballWipeAt(const Wipe& w, float width, float height) {
    constexpr std::array<float, 6> kReach{0.22f, 0.46f, 0.12f, 0.50f, 0.30f, 0.16f}; // Behind its edge, in window heights
    BallWipe b{};
    b.r = 0.62f * height;
    b.y = 0.5f * height;
    const float t = static_cast<float>(std::clamp(w.at / kBallWipe, 0.0, 1.0));
    const float along = 0.75f * t + 0.25f * t * t * (3.0f - 2.0f * t); // Nearly steady, as a ball rolls
    const float from = -b.r, to = width + 1.12f * height;
    b.x = from + (to - from) * along;
    b.turn = (b.x - 0.5f * width) / b.r;
    for (std::size_t i = 0; i < kReach.size(); ++i) {
        const float up = ((static_cast<float>(i) + 0.5f) / static_cast<float>(kReach.size()) - 0.5f) * height;
        b.tail[i] = std::sqrt(b.r * b.r - up * up) + kReach[i] * height * std::min(1.0f, 0.35f + 1.1f * t);
    }
    return b;
}

float circleWipeAt(const Wipe& w, float width, float height) {
    const float dx = std::max(w.x, 1.0f - w.x) * width, dy = std::max(w.y, 1.0f - w.y) * height;
    const float whole = std::hypot(dx, dy) + rimWidth(w, height);
    const float t = static_cast<float>(std::clamp(w.at / kCircleWipe, 0.0, 1.0));
    if (w.kind == Wipe::Kind::Close) return whole * (1.0f - t) * (1.0f - t);
    return whole * t * t * (1.6f - 0.6f * t);
}

float panelToGo(double shownFor) {
    const float left = 1.0f - static_cast<float>(std::clamp(shownFor / kPanelRise, 0.0, 1.0));
    return left * left * left;
}

float rimWidth(const Wipe&, float height) { return 0.035f * height; }

} // namespace snooker::ui
