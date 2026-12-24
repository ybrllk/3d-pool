#include "app/card/entrance.hpp"

#include "app/card/card_items.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace snooker::card {

namespace {

constexpr float kTurnOf = 6.2831853f;

float mix(float a, float b, float t) { return a + (b - a) * t; }
// How far through a move that starts at `from` and takes `length` seconds.
float through(double t, double from, double length) { return static_cast<float>(std::clamp((t - from) / length, 0.0, 1.0)); }
float landing(float t) { return 1.0f - std::pow(1.0f - t, 4.0f); } // Quick, then settling
float both(float t) { return t * t * (3.0f - 2.0f * t); }          // Slow at either end

struct At {
    float t, value;
};
float along(std::initializer_list<At> stops, float t) {
    const At* last = stops.begin();
    for (const At& s : stops) {
        if (t <= s.t) return s.t > last->t ? mix(last->value, s.value, both((t - last->t) / (s.t - last->t))) : s.value;
        last = &s;
    }
    return last->value;
}
float steps(std::initializer_list<At> stops, float t) { // Each value holds until the next
    float v = stops.begin()->value;
    for (const At& s : stops)
        if (t >= s.t) v = s.value;
    return v;
}

std::string_view idOf(int entrance) {
    Look look{};
    look[static_cast<std::size_t>(Part::Entrance)] = entrance;
    return itemsOf(Part::Entrance)[static_cast<std::size_t>(known(look)[static_cast<std::size_t>(Part::Entrance)])].id;
}

float light(double t, double from) { return t < from ? -1.0f : both(through(t, from, 1.0)); }

void add(Extras& e, const Extra& x) {
    if (x.alpha > 0.004f && x.size > 0.002f && e.count < static_cast<int>(e.all.size())) e.all[static_cast<std::size_t>(e.count++)] = x;
}

// Balls thrown out from the middle of the card, all round.
void scatter(Extras& e, int balls, double t) {
    if (t <= 0.0 || t >= 1.3) return;
    const float k = landing(through(t, 0.0, 1.3)), out = mix(0.0f, 1.0f, k);
    const float alpha = 1.0f - both(through(t, 0.85, 0.45));
    for (int i = 0; i < balls; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(balls) * kTurnOf + 0.2f;
        add(e, {Extra::Kind::Ball, 0.5f + 0.68f * std::cos(a) * out, 0.5f + 0.74f * std::sin(a) * out, 0.09f * mix(0.7f, 1.0f, std::min(1.0f, 2.0f * k)), 90.0f * a * k, alpha, i % 12 + 1, true});
    }
}

void puffs(Extras& e, double t) {
    for (int i = 0; i < 22; ++i) {
        const double from = 0.012 * i;
        const float k = through(t, from, 1.5);
        if (k <= 0.0f || k >= 1.0f) continue;
        const float size = 0.14f + 0.05f * static_cast<float>(i % 5), grown = along({{0.0f, 0.2f}, {0.35f, 1.0f}, {1.0f, 1.7f}}, k);
        const float up = size * (0.30f + 0.20f * static_cast<float>(i % 4)) * both(through(t, from + 0.5, 1.0));
        add(e, {Extra::Kind::Puff, 0.01f * static_cast<float>((i * 37) % 86) + 0.5f * size, 0.01f * static_cast<float>((i * 23) % 70) + 0.8f * size - up, size * grown, 0.0f,
                along({{0.0f, 0.0f}, {0.35f, 0.85f}, {1.0f, 0.0f}}, k), i % 3 == 0 ? 1 : 0});
    }
}

void lanterns(Extras& e, double t) {
    constexpr float kAt[4] = {0.085f, 0.305f, 0.625f, 0.845f};
    for (int i = 0; i < 4; ++i) {
        const float k = through(t, 0.11 * i, 2.4);
        if (k <= 0.0f || k >= 1.0f) continue;
        const float y = along({{0.0f, -0.62f}, {0.35f, 0.16f}, {0.62f, 0.16f}, {1.0f, -0.66f}}, k), sway = along({{0.0f, 0.0f}, {0.35f, 5.0f}, {0.6f, -4.0f}, {1.0f, 0.0f}}, k);
        add(e, {Extra::Kind::Lantern, kAt[i], y, 0.13f, sway, 1.0f, i % 2});
    }
}

void rays(Extras& e, double t) {
    const float k = through(t, 0.0, 1.8);
    if (k <= 0.0f || k >= 1.0f) return;
    for (int i = 0; i < 14; ++i) {
        const float turn = 13.0f * static_cast<float>(i) + 34.0f * k;
        add(e, {Extra::Kind::Ray, 0.5f, 0.5f, 1.15f * std::sin(0.25f * kTurnOf * std::min(1.0f, 2.0f * k)), turn, 0.67f * (1.0f - both(std::max(0.0f, 2.0f * k - 1.0f))), 0, true});
    }
}

} // namespace

bool hasEntrance(const MatchConfig& match, Begins how, bool online, bool switchedOn) {
    return switchedOn && how == Begins::New && (online || match.playMode == PlayMode::VsAI);
}

CardPose entrancePose(int entrance, double t) {
    const std::string_view id = idOf(entrance);
    CardPose p{};
    if (id == "ballfirst") { // It rolls across and uncovers the card
        p.reveal = both(through(t, 0.26, 1.15));
        p.shine = light(t, 1.5);
    } else if (id == "chalkcloud") {
        const float k = landing(through(t, 0.48, 0.5));
        p.alpha = k;
        p.scale = mix(0.94f, 1.0f, k);
        p.shine = light(t, 1.6);
    } else if (id == "thebreak") {
        const float k = through(t, 0.2, 0.9);
        p.scale = along({{0.0f, 0.0f}, {0.7f, 1.05f}, {1.0f, 1.0f}}, k);
        p.tilt = along({{0.0f, -12.0f}, {0.7f, 0.0f}}, k);
        p.shine = light(t, 1.0);
    } else if (id == "crowned") { // It comes down onto the rays
        const float k = landing(through(t, 0.35, 0.6));
        p.alpha = k;
        p.scale = mix(1.7f, 1.0f, k);
        p.shine = light(t, 1.1);
    } else if (id == "neon") {
        p.alpha = steps({{0.0f, 0.0f}, {0.1f, 0.9f}, {0.16f, 0.1f}, {0.3f, 0.8f}, {0.38f, 0.15f}, {0.5f, 0.3f}, {0.6f, 1.0f}, {0.68f, 0.6f}, {0.76f, 1.0f}}, through(t, 0.0, 1.3));
        p.shine = light(t, 1.5);
    } else if (id == "lanterns") { // Let down between them
        const float k = landing(through(t, 0.35, 0.9));
        p.y = mix(-0.28f, 0.0f, k);
        p.alpha = k;
        p.shine = light(t, 1.1);
    } else {
        const float k = landing(through(t, 0.0, 0.9));
        p.y = mix(0.38f, 0.0f, k);
        p.tilt = mix(-7.0f, 0.0f, k);
        p.alpha = k;
        p.shine = light(t, 0.6);
    }
    return p;
}

CardPose winPose(int entrance, double t) {
    CardPose p{};
    if (t <= 0.0) return p;
    const float k = through(t, 0.0, 1.1);
    p.scale = along({{0.0f, 1.0f}, {0.35f, 1.06f}, {1.0f, 1.0f}}, k);
    p.tilt = along({{0.0f, 0.0f}, {0.35f, -1.5f}, {1.0f, 0.0f}}, k);
    if (idOf(entrance) == "neon") p.alpha = steps({{0.0f, 1.0f}, {0.1f, 0.9f}, {0.16f, 0.35f}, {0.3f, 0.8f}, {0.38f, 0.4f}, {0.5f, 0.5f}, {0.6f, 1.0f}, {0.68f, 0.6f}, {0.76f, 1.0f}}, through(t, 0.0, 1.3));
    p.shine = light(t, 0.1);
    return p;
}

Extras entranceExtras(int entrance, double t) {
    Extras e{};
    const std::string_view id = idOf(entrance);
    if (t <= 0.0 || t >= kEntrance) return e;
    if (id == "ballfirst" && t < 1.5) {
        const float k = both(through(t, 0.0, 1.5));
        add(e, {Extra::Kind::Ball, mix(-0.18f, 1.18f, k), 0.5f, 0.16f, mix(-360.0f, 900.0f, k), 1.0f, 0});
    }
    if (id == "chalkcloud") puffs(e, t);
    if (id == "thebreak") scatter(e, 12, t - 0.15);
    if (id == "crowned") rays(e, t);
    if (id == "lanterns") lanterns(e, t);
    return e;
}

Extras winExtras(int entrance, double t) {
    Extras e{};
    const std::string_view id = idOf(entrance);
    if (t <= 0.0 || t >= kWin) return e;
    if (id == "chalkcloud") puffs(e, t);
    if (id == "crowned") rays(e, t);
    if (id == "lanterns") lanterns(e, t);
    scatter(e, id == "thebreak" ? 12 : 8, id == "thebreak" ? t : t - 0.25);
    return e;
}

} // namespace snooker::card
