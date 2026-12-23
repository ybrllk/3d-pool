#include "core/ai_stroke.hpp"

#include "core/det_math.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kApproach = 0.35;
constexpr double kApproachFrom = 0.22; // The cue slides in from here (m)

double smooth(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}
} // namespace

AIStroke AIStroke::plan(const StrokeManner& manner, double ease, double power, double maxSeconds) {
    AIStroke s{};
    s.approach = kApproach;
    s.practiceStrokes = std::max(0, manner.practiceStrokes);
    s.practice = manner.practiceSeconds;
    s.backswing = 0.12 + 0.6 * manner.practiceSeconds;
    s.hold = 0.25 * manner.practiceSeconds;
    s.strike = 0.07;
    s.depth = 0.05 + 0.20 * std::clamp(power, 0.0, 1.0);
    const double whole = manner.hardSeconds + (manner.easySeconds - manner.hardSeconds) * std::clamp(ease, 0.0, 1.0);
    s.study = std::max(kMinStudy, whole - s.total());
    if (const double t = s.total(); t > maxSeconds) {
        const double k = std::max(0.0, maxSeconds) / t;
        for (double* part : {&s.study, &s.approach, &s.practice, &s.backswing, &s.hold, &s.strike}) *part *= k;
    }
    return s;
}

double AIStroke::gapAt(double t) const {
    double u = t - study;
    if (u < approach) return kAddress + (kApproachFrom - kAddress) * (1.0 - smooth(approach > 0.0 ? u / approach : 1.0));
    u -= approach;
    if (u < practiceStrokes * practice) { // Out and back once each, a little short of the real one
        const double phase = std::fmod(u, practice) / practice;
        return kAddress + 0.45 * depth * 0.5 * (1.0 - dm::cos(2.0 * kPi * phase));
    }
    u -= practiceStrokes * practice;
    if (u < backswing) return kAddress + (depth - kAddress) * smooth(u / backswing);
    u -= backswing;
    if (u < hold) return depth;
    u -= hold;
    if (u >= strike) return 0.0;
    const double v = u / strike;
    return depth * (1.0 - v * v); // Speeds up into the ball
}

double AIStroke::drawnAt(double t) const {
    const double u = t - backswingStart();
    if (u <= 0.0) return 0.0;
    return u < backswing ? smooth(u / backswing) : 1.0;
}

} // namespace snooker
