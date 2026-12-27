#include "app/story/acting.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::story {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kPace = 52.0; // Letters a second

// One letter as it stands in the text: its bytes, and the time it takes in letters.
struct Letter {
    std::size_t bytes;
    double takes;
};
Letter letterAt(std::string_view text) {
    const auto c = static_cast<unsigned char>(text.front());
    const std::size_t bytes = std::min<std::size_t>(text.size(), c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4);
    if (c == '.' || c == '?' || c == '!') return {bytes, 9.0};
    if (c == ',' || c == ':' || c == ';') return {bytes, 5.0};
    if (bytes < 3) return {bytes, 1.0};
    const std::string_view one = text.substr(0, bytes);
    for (const std::string_view stop : {"。", "？", "！"})
        if (one == stop) return {bytes, 10.0};
    return {bytes, one == "，" || one == "、" ? 6.0 : 3.0};
}

} // namespace

Manner mannerOf(std::string_view english) {
    while (!english.empty() && (english.back() == '"' || english.back() == ' ')) english.remove_suffix(1);
    if (english.ends_with("...")) return Manner::Trails;
    if (english.ends_with('?')) return Manner::Asks;
    if (english.ends_with('!')) return Manner::Calls;
    return Manner::Says;
}

Pose poseOf(const Act& a) {
    Pose p{};
    const float front = std::clamp(a.front, 0.0f, 1.0f);
    p.aside = 0.05f * front;
    p.size = 1.0f + 0.06f * front;
    p.light = a.told ? 0.82f : 0.58f + 0.42f * front;
    if (a.clock <= 0.0) return p;
    const auto wave = [](double at) { return static_cast<float>(std::sin(at)); };
    p.breath = 0.006f * wave(1.7 * a.clock + a.seed);
    p.tilt = 0.012f * wave(0.55 * a.clock + 1.3 * a.seed);
    if (!a.speaks) {
        const double nod = std::fmod(a.line + 0.7 * (a.seed % 3), 3.4); // They follow what is said
        if (!a.told && a.line > 1.0 && nod < 0.5) p.bow += 0.009f * wave(kPi * nod / 0.5);
        return p;
    }
    if (a.saying) p.tilt += 0.020f * wave(6.3 * a.line), p.bow += 0.005f * std::abs(wave(5.1 * a.line));
    const float in = static_cast<float>(std::clamp(a.line / 0.3, 0.0, 1.0)), held = in * in * (3.0f - 2.0f * in);
    switch (a.manner) {
        case Manner::Asks: p.tilt += 0.070f * held; break;
        case Manner::Calls:
            if (a.line < 0.6) p.lift = (a.line < 0.35 ? 0.034f : 0.014f) * wave(kPi * (a.line < 0.35 ? a.line / 0.35 : (a.line - 0.35) / 0.25));
            break;
        case Manner::Trails: p.bow += 0.012f * held, p.tilt -= 0.030f * held; break;
        case Manner::Says: break;
    }
    return p;
}

float arrival(double since) {
    const auto x = static_cast<float>(std::clamp(since / 0.5, 0.0, 1.0)) - 1.0f;
    return 1.0f + 2.4f * x * x * x + 1.4f * x * x;
}

void Words::begin(std::string_view text) {
    total_ = said_ = 0.0;
    for (; !text.empty(); text.remove_prefix(letterAt(text).bytes)) total_ += letterAt(text).takes;
}

void Words::update(double dt) { said_ = std::min(total_, said_ + kPace * std::max(0.0, dt)); }

std::size_t Words::shown(std::string_view text) const {
    if (done()) return text.size();
    std::size_t at = 0;
    for (double left = said_; at < text.size();) {
        const Letter l = letterAt(text.substr(at));
        if (left < 1.0) break;
        left -= l.takes; // The pause comes after the stop, not before it
        at += l.bytes;
    }
    return at;
}

} // namespace snooker::story
